package com.ffvideo.fftv

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    private lateinit var channel: MethodChannel
    private var asked = false
    private var playback: PlayerBridge? = null

    override fun configureFlutterEngine(engine: FlutterEngine) {
        super.configureFlutterEngine(engine)
        playback = PlayerBridge(this, engine)
        channel = MethodChannel(engine.dartExecutor.binaryMessenger, "com.ffvideo.fftv/downloads")
        channel.setMethodCallHandler { call, reply ->
            when (call.method) {
                "initial" -> {
                    reply.success(intent.getStringExtra("film"))
                    intent.removeExtra("film")
                }
                "progress" -> {
                    if (!asked && Build.VERSION.SDK_INT >= 33 && hasWindowFocus() &&
                        checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                        asked = true
                        requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 8)
                    }
                    val update = Intent(this, TransferService::class.java)
                        .putExtra("film", call.argument<String>("film"))
                        .putExtra("title", call.argument<String>("title"))
                        .putExtra("percent", call.argument<Int>("percent") ?: 0)
                    try {
                        startForegroundService(update)
                        reply.success(null)
                    } catch (e: IllegalStateException) {
                        reply.error("foreground", "请打开应用以继续后台下载", null)
                    }
                }
                "stop" -> {
                    stopService(Intent(this, TransferService::class.java))
                    reply.success(null)
                }
                else -> reply.notImplemented()
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        intent.getStringExtra("film")?.let { channel.invokeMethod("open", it) }
    }

    override fun onStop() {
        if (!isInPictureInPictureMode) playback?.pause()
        super.onStop()
    }

    override fun cleanUpFlutterEngine(flutterEngine: FlutterEngine) {
        playback?.close()
        super.cleanUpFlutterEngine(flutterEngine)
    }
}
