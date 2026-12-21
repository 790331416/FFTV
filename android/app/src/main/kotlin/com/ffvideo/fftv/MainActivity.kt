package com.ffvideo.fftv

import android.Manifest
import android.app.Activity
import android.content.ActivityNotFoundException
import java.io.BufferedInputStream
import java.io.ByteArrayOutputStream
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    private lateinit var channel: MethodChannel
    private var subtitleResult: MethodChannel.Result? = null
    private var asked = false
    private var playback: PlayerBridge? = null

    override fun configureFlutterEngine(engine: FlutterEngine) {
        super.configureFlutterEngine(engine)
        playback = PlayerBridge(this, engine)
        MethodChannel(engine.dartExecutor.binaryMessenger, "com.ffvideo.fftv/updates")
            .setMethodCallHandler { call, result ->
                when (call.method) {
                    "info" -> result.success(mapOf(
                        "version" to packageManager.getPackageInfo(packageName, 0).versionName,
                        "package" to packageName))
                    "open" -> {
                        val uri = android.net.Uri.parse(call.arguments as String)
                        try {
                            startActivity(Intent(Intent.ACTION_VIEW, uri))
                            result.success(true)
                        } catch (_: ActivityNotFoundException) {
                            result.success(false)
                        }
                    }
                    else -> result.notImplemented()
                }
            }
        MethodChannel(engine.dartExecutor.binaryMessenger, "com.ffvideo.fftv/subtitles")
            .setMethodCallHandler { call, result ->
                if (call.method == "pick") pickSubtitle(result) else result.notImplemented()
            }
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
                        .putExtra("detail", call.argument<String>("detail"))
                        .putExtra("percent", call.argument<Int>("percent") ?: 0)
                    try {
                        startForegroundService(update)
                        reply.success(android.os.Process.getElapsedCpuTime())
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

    private fun pickSubtitle(result: MethodChannel.Result) {
        if (subtitleResult != null) return result.error("busy", "已有字幕选择窗口", null)
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")
        try {
            subtitleResult = result
            startActivityForResult(intent, 141)
        } catch (_: ActivityNotFoundException) {
            subtitleResult = null
            result.error("picker", "此设备没有可用的文件选择器", null)
        }
    }

    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode != 141) {
            super.onActivityResult(requestCode, resultCode, data)
            return
        }
        val result = subtitleResult ?: return
        subtitleResult = null
        val uri = data?.data
        if (resultCode != Activity.RESULT_OK || uri == null) return result.success(null)
        Thread {
            try {
                val bytes = ByteArrayOutputStream()
                BufferedInputStream(requireNotNull(contentResolver.openInputStream(uri))).use { stream ->
                    val buffer = ByteArray(8192)
                    while (true) {
                        val n = stream.read(buffer)
                        if (n < 0) break
                        require(bytes.size() + n <= 4 * 1024 * 1024)
                        bytes.write(buffer, 0, n)
                    }
                }
                val content = bytes.toByteArray()
                runOnUiThread { result.success(content) }
            } catch (_: Exception) {
                runOnUiThread { result.error("file", "请选择可读取且不超过 4 MB 的字幕文件", null) }
            }
        }.start()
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
