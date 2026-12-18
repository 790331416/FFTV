package com.ffvideo.fftv

import android.app.Activity
import android.app.PendingIntent
import android.app.PictureInPictureParams
import android.app.RemoteAction
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.graphics.drawable.Icon
import android.os.Build
import android.util.Rational
import androidx.media3.common.Player

internal class PipControls(
    private val activity: Activity,
    private val changeEpisode: (Int,Int) -> Unit
) : BroadcastReceiver(), Player.Listener {
    private val command = "${activity.packageName}.PIP_CONTROL"
    private var current: Player? = null
    private var session = -1
    private var previous = false
    private var next = false

    init {
        val filter = IntentFilter(command)
        if (Build.VERSION.SDK_INT >= 33) {
            activity.registerReceiver(this, filter, Context.RECEIVER_NOT_EXPORTED)
        } else {
            activity.registerReceiver(this, filter, "${activity.packageName}.DYNAMIC_RECEIVER_NOT_EXPORTED_PERMISSION", null)
        }
    }

    fun bind(id:Int, player:Player, hasPrevious:Boolean, hasNext:Boolean) {
        current?.removeListener(this)
        session = id
        previous = hasPrevious
        next = hasNext
        current = player
        player.addListener(this)
        refresh()
    }

    fun unbind(id:Int) {
        if (session != id) return
        current?.removeListener(this)
        current = null
        session = -1
    }

    private fun button(code:Int, res:Int, title:String):RemoteAction {
        val intent = Intent(command).setPackage(activity.packageName)
            .putExtra("session", session).putExtra("code", code)
        val pending = PendingIntent.getBroadcast(activity,code,intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        return RemoteAction(Icon.createWithResource(activity,res),title,title,pending)
    }

    fun params():PictureInPictureParams {
        val player = checkNotNull(current)
        val size = player.videoSize
        val ratio = if (size.height > 0) Rational((size.width * 100 / size.height).coerceIn(50,200),100)
                    else Rational(16,9)
        val actions = buildList {
            if (previous) add(button(-1,android.R.drawable.ic_media_previous,"上一集"))
            if (player.playWhenReady && player.playbackState != Player.STATE_ENDED) {
                add(button(1,android.R.drawable.ic_media_pause,"暂停"))
            } else {
                add(button(2,android.R.drawable.ic_media_play,"播放"))
            }
            if (next) add(button(3,android.R.drawable.ic_media_next,"下一集"))
        }
        return PictureInPictureParams.Builder().setAspectRatio(ratio).setActions(actions).build()
    }

    override fun onReceive(context:Context,intent:Intent) {
        val player = current ?: return
        if (!activity.isInPictureInPictureMode || intent.getIntExtra("session",-1) != session) return
        when (intent.getIntExtra("code",0)) {
            1 -> player.pause()
            2 -> {
                if (player.playbackState == Player.STATE_ENDED) player.seekTo(0)
                player.play()
            }
            -1 -> if (previous) changeEpisode(session,-1)
            3 -> if (next) changeEpisode(session,1)
        }
        refresh()
    }

    private fun refresh() {
        if (current != null && activity.isInPictureInPictureMode) {
            activity.setPictureInPictureParams(params())
        }
    }

    override fun onPlayWhenReadyChanged(playWhenReady:Boolean,reason:Int) = refresh()
    override fun onPlaybackStateChanged(playbackState:Int) = refresh()

    fun close() {
        unbind(session)
        activity.unregisterReceiver(this)
    }
}
