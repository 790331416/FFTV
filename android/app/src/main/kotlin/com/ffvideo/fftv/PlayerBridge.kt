package com.ffvideo.fftv

import android.app.Activity
import android.content.ContentValues
import android.content.Context
import android.graphics.Bitmap
import android.provider.MediaStore
import android.view.TextureView
import android.view.View
import android.view.WindowManager
import androidx.media3.common.*
import androidx.media3.common.text.CueGroup
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.DefaultDataSource
import androidx.media3.datasource.DataSource
import androidx.media3.datasource.DefaultHttpDataSource
import androidx.media3.exoplayer.*
import androidx.media3.exoplayer.mediacodec.MediaCodecSelector
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory
import androidx.media3.exoplayer.trackselection.DefaultTrackSelector
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodCall
import io.flutter.plugin.common.MethodChannel
import io.flutter.plugin.common.StandardMessageCodec
import io.flutter.plugin.platform.PlatformView
import io.flutter.plugin.platform.PlatformViewFactory

@UnstableApi
class PlayerBridge(private val host: Activity, engine: FlutterEngine) :
    PlatformViewFactory(StandardMessageCodec.INSTANCE), MethodChannel.MethodCallHandler {
    private val channel = MethodChannel(engine.dartExecutor.binaryMessenger, "com.ffvideo.fftv/player")
    private val players = mutableMapOf<Int, Session>()
    private val original = OriginalLibrary(host.applicationContext)
    private val controls = PipControls(host) { id, step ->
        channel.invokeMethod("pipEpisode",mapOf("id" to id,"step" to step))
    }

    init {
        channel.setMethodCallHandler(this)
        engine.platformViewsController.registry.registerViewFactory("fftv/video", this)
    }

    override fun create(context: Context, viewId: Int, args: Any?): PlatformView {
        val s = players[(args as Map<*, *>)["id"] as Int]
        val screen = TextureView(context)
        s?.surface = screen
        s?.player?.setVideoTextureView(screen)
        return object : PlatformView {
            override fun getView(): View = screen
            override fun dispose() {
                if (s?.surface === screen) {
                    s.player.clearVideoTextureView(screen)
                    s.surface = null
                }
            }
        }
    }

    override fun onMethodCall(call: MethodCall, reply: MethodChannel.Result) {
        if(call.method=="original") {
            if(host.packageName!="com.ffvideo.app")return reply.success(emptyList<Any>())
            Thread {
                val result=runCatching { original.read() }
                host.runOnUiThread {
                    result.fold({reply.success(it)},{reply.error("migration","旧版索引无法读取，原文件已保留",null)})
                }
            }.start()
            return
        }
        val id = call.argument<Int>("id")!!
        try {
            when (call.method) {
                "create" -> players[id] = Session(host, call, original)
                "dispose" -> {
                    controls.unbind(id)
                    players.remove(id)?.release()
                }
                "pip", "pipUpdate" -> {
                    controls.bind(id,players.getValue(id).player,call.argument<Boolean>("previous")==true,
                        call.argument<Boolean>("next")==true)
                    if(call.method == "pip" && !host.isInPictureInPictureMode && !host.enterPictureInPictureMode(controls.params())) {
                        return reply.error("pip","系统未允许画中画",null)
                    }
                }
                else -> {
                    val s = players[id] ?: return reply.error("gone", "播放已结束", null)
                    when(call.method) {
                        "state" -> return reply.success(s.state(host.isInPictureInPictureMode))
                        "play" -> s.player.play()
                        "pause" -> s.player.pause()
                        "speed" -> s.player.setPlaybackSpeed(call.argument<Double>("speed")!!.toFloat())
                        "seek" -> s.player.seekTo(call.argument<Number>("position")!!.toLong())
                        "tracks" -> return reply.success(s.tracks())
                        "select" -> s.select(call.argument<String>("kind")!!,call.argument<Int>("track")!!)
                        "capture" -> return capture(s.surface?.bitmap,reply)
                        else -> return reply.notImplemented()
                    }
                }
            }
            reply.success(null)
        } catch (e: Exception) { reply.error(call.method, "当前设备或片源无法执行此操作", null) }
    }

    private fun capture(bitmap: Bitmap?, result: MethodChannel.Result) {
        if(bitmap == null) return result.error("capture","请等待画面加载完成",null)
        val store = host.contentResolver
        Thread {
            val saved = runCatching {
                val fields = ContentValues().apply {
                    put(MediaStore.Images.Media.DISPLAY_NAME,"FFTV_${System.currentTimeMillis()}.png")
                    put(MediaStore.Images.Media.MIME_TYPE,"image/png")
                    put(MediaStore.Images.Media.RELATIVE_PATH,"Pictures/FFTV")
                    put(MediaStore.Images.Media.IS_PENDING,1)
                }
                val uri = checkNotNull(store.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, fields))
                try {
                    store.openOutputStream(uri).use { out -> check(bitmap.compress(Bitmap.CompressFormat.PNG,100,checkNotNull(out))) }
                    fields.clear()
                    fields.put(MediaStore.Images.Media.IS_PENDING,0)
                    store.update(uri,fields,null,null)
                } catch (e: Exception) {
                    store.delete(uri,null,null)
                    throw e
                }
            }.isSuccess
            bitmap.recycle()
            host.runOnUiThread { if(saved) result.success(null) else result.error("capture","无法写入相册",null) }
        }.start()
    }
    fun pause() = players.values.forEach { it.player.pause() }
    fun close() {
        controls.close()
        players.values.forEach { it.release() }
        players.clear()
        channel.setMethodCallHandler(null)
    }
}

@UnstableApi
private class Session(private val host: Activity, call: MethodCall, original: OriginalLibrary) : Player.Listener {
    var surface: TextureView? = null
    private var software = call.argument<Boolean>("software")==true
    private var subtitle = ""
    private val selector = DefaultTrackSelector(host)
    val player: ExoPlayer
    init {
        val renderer = DefaultRenderersFactory(host).setEnableDecoderFallback(true)
            .setMediaCodecSelector { type, secure, tunnel ->
                val list = MediaCodecSelector.DEFAULT.getDecoderInfos(type,secure,tunnel)
                if (software && type.startsWith("video/") && !secure && !tunnel) list.sortedByDescending { it.softwareOnly } else list
            }
        selector.setParameters(selector.buildUponParameters()
            .setAllowVideoNonSeamlessAdaptiveness(false)
            .setAllowVideoMixedMimeTypeAdaptiveness(false)
            .setForceHighestSupportedBitrate(call.argument<Boolean>("sharp")==true))
        val http = DefaultHttpDataSource.Factory().setUserAgent(call.argument("agent"))
        val legacy = call.argument<Boolean>("original")==true
        val factory = if(legacy) DataSource.Factory { CachedSpanSource(original) } else DefaultDataSource.Factory(host,http)
        val source = DefaultMediaSourceFactory(factory)
        val builder = ExoPlayer.Builder(host,renderer).setTrackSelector(selector).setMediaSourceFactory(source)
            .setHandleAudioBecomingNoisy(true).setAudioAttributes(AudioAttributes.DEFAULT,true)
        if (call.argument<Boolean>("online")==true) {
            val loadControl = DefaultLoadControl.Builder()
                .setBufferDurationsMs(30_000, 60_000, 800, 1_500)
                .setBackBuffer(10_000, true)
                .setTargetBufferBytes(48 * 1024 * 1024)
                .build()
            builder.setLoadControl(loadControl)
        }
        player = builder.build()
        player.addListener(this)
        val media=MediaItem.Builder().setUri(call.argument<String>("url")!!)
        if (call.argument<Boolean>("hls")==true) media.setMimeType(MimeTypes.APPLICATION_M3U8)
        player.setMediaItem(media.build(), call.argument<Number>("startMs")?.toLong() ?: 0L)
        player.prepare()
    }
    override fun onCues(cues: CueGroup) {
        subtitle = cues.cues.mapNotNull { it.text }.joinToString("\n")
    }
    override fun onIsPlayingChanged(isPlaying: Boolean) {
        if(isPlaying)host.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        else host.window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
    override fun onPlayerError(error: PlaybackException) {
        if(software || error.errorCode !in listOf(PlaybackException.ERROR_CODE_DECODING_FAILED, PlaybackException.ERROR_CODE_DECODER_INIT_FAILED))return
        software = true
        val item = player.currentMediaItem ?: return
        player.setMediaItem(item,player.currentPosition.coerceAtLeast(0))
        player.prepare()
    }
    fun state(pip: Boolean): Map<String,Any?> {
        val size = player.videoSize
        return mapOf("position" to player.currentPosition.coerceAtLeast(0),"duration" to player.duration.coerceAtLeast(0),
            "bufferedMs" to (player.bufferedPosition - player.currentPosition).coerceAtLeast(0),
            "width" to size.width,"height" to size.height,"pip" to pip,"subtitle" to subtitle,
            "ready" to (player.playbackState!=Player.STATE_IDLE && (player.duration>0 || player.playbackState==Player.STATE_READY)),
            "playing" to player.playWhenReady,"buffering" to (player.playbackState==Player.STATE_BUFFERING),
            "ended" to (player.playbackState==Player.STATE_ENDED),"error" to player.playerError?.errorCodeName)
    }
    fun tracks() = buildList {
        player.currentTracks.groups.forEachIndexed { g, group ->
            if (group.type!=C.TRACK_TYPE_TEXT && group.type!=C.TRACK_TYPE_AUDIO) return@forEachIndexed
            for(i in 0 until group.length) {
                if (!group.isTrackSupported(i)) continue
                val format = group.getTrackFormat(i)
                add(mapOf("track" to ((g shl 16) or i), "kind" to if(group.type==C.TRACK_TYPE_TEXT)"text" else "audio",
                    "label" to (format.label ?: format.language ?: "轨道 ${size+1}"),"selected" to group.isTrackSelected(i)))
            }
        }
    }
    fun select(kind:String, track:Int) {
        val type = if(kind=="text") C.TRACK_TYPE_TEXT else C.TRACK_TYPE_AUDIO
        val p = player.trackSelectionParameters.buildUpon().clearOverridesOfType(type).setTrackTypeDisabled(type,track<0)
        if (track>=0) {
            val group = player.currentTracks.groups[track shr 16]
            p.setOverrideForType(TrackSelectionOverride(group.mediaTrackGroup,track and 65535))
        }
        player.trackSelectionParameters=p.build()
    }
    fun release(){
        surface=null
        player.release()
        host.window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
}
