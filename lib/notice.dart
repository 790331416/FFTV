import 'dart:async';
import 'dart:io';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'offline.dart';
import 'download_task.dart';
import 'library.dart';

class DownloadNotice {
  final Downloads q;
  final void Function(String) open;
  final void Function(String) report;
  DownloadNotice(this.q, this.open, this.report);
  static const bridge = MethodChannel('com.ffvideo.fftv/downloads');
  String? last;
  final clock = Stopwatch()..start();
  int lastUpdate = 0;
  bool warned = false;
  Timer? timer;
  Future<void> start() async {
    if (!Platform.isAndroid) return;
    bridge.setMethodCallHandler((call) async {
      if (call.method == 'open') open(call.arguments as String);
    });
    final initial = await bridge.invokeMethod<String>('initial');
    if (initial != null) open(initial);
    q.addListener(changed);
    changed();
  }

  void changed() {
    timer ??= Timer(const Duration(seconds: 1), () {
      timer = null;
      update();
    });
  }

  Future<void> update() async {
    final j = q.active ?? q.waitingRetry;
    try {
      if (j == null) {
        q.backgroundLoad.reset();
        if (last != null) await bridge.invokeMethod('stop');
        last = null;
        return;
      }
      final p = (j.progress * 100).floor();
      final count = q.running.length;
      final rate = formatRate(q.totalSpeed);
      final stamp = '${j.id}:$count';
      final state = WidgetsBinding.instance.lifecycleState;
      final background = state == AppLifecycleState.paused ||
          state == AppLifecycleState.hidden;
      if (!background || count == 0) q.backgroundLoad.reset();
      if (stamp == last && clock.elapsedMilliseconds - lastUpdate < 3000) {
        return;
      }
      final f = q.film(j);
      final cpu = await bridge.invokeMethod<int>('progress', {
        'title': '${f.title} · ${episodeName(f, j.line, j.index)}',
        'film': j.film,
        'percent': p,
        'detail': count == 0 ? j.error : '$count 集下载中 · $rate · 点击查看剧集'
      });
      last = stamp;
      lastUpdate = clock.elapsedMilliseconds;
      if (background && count > 0 && cpu != null) {
        q.backgroundLoad.sample(cpu, lastUpdate);
      }
      warned = false;
    } on PlatformException catch (e) {
      if (!warned) report(e.message ?? '无法显示下载通知');
      warned = true;
    }
  }

  void dispose() {
    timer?.cancel();
    q.removeListener(changed);
    if (Platform.isAndroid) bridge.setMethodCallHandler(null);
  }
}
