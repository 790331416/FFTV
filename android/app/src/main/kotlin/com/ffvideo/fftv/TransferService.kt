package com.ffvideo.fftv

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Intent
import android.os.PowerManager
import android.os.SystemClock

class TransferService : Service() {
    private val cpu by lazy {
        getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "FFTV:episode-download")
            .apply { setReferenceCounted(false) }
    }
    private var renewAt = 0L
    override fun onBind(intent: Intent?) = null

    override fun onCreate() {
        super.onCreate()
        getSystemService(NotificationManager::class.java).createNotificationChannel(
            NotificationChannel("downloads", "缓存进度", NotificationManager.IMPORTANCE_LOW)
        )
    }

    override fun onStartCommand(intent: Intent, flags: Int, startId: Int): Int {
        val open = Intent(this, MainActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP)
            .putExtra("film", intent.getStringExtra("film"))
        val pending = PendingIntent.getActivity(this, 0, open,
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val percent = intent.getIntExtra("percent", 0)
        val note = Notification.Builder(this, "downloads")
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(intent.getStringExtra("title"))
            .setContentText(intent.getStringExtra("detail") ?: "正在缓存 $percent% · 点击查看剧集")
            .setContentIntent(pending)
            .setOnlyAlertOnce(true)
            .setOngoing(true)
            .setProgress(100, percent, percent == 0)
            .build()
        startForeground(71, note)
        // 有进度才续期，下载停滞时不无限阻止休眠。
        val now = SystemClock.elapsedRealtime()
        if (now >= renewAt) {
            cpu.acquire(120_000L)
            renewAt = now + 60_000L
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        if (cpu.isHeld) cpu.release()
        super.onDestroy()
    }

    override fun onTimeout(startId: Int, fgsType: Int) {
        stopSelf()
    }
}
