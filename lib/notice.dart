import 'dart:async';
import 'dart:io';
import 'package:flutter/services.dart';
import 'offline.dart';
import 'library.dart';

class DownloadNotice {
  final Downloads q;
  final void Function(String) open;
  final void Function(String) report;
  DownloadNotice(this.q, this.open, this.report);
  static const bridge = MethodChannel('com.ffvideo.fftv/downloads');
  String? last;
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
    timer ??= Timer(const Duration(milliseconds: 500), () {
      timer = null;
      update();
    });
  }

  Future<void> update() async {
    final j = q.active;
    try {
      if (j == null) {
        if (last != null) await bridge.invokeMethod('stop');
        last = null;
        return;
      }
      final p = (j.progress * 100).floor();
      final stamp = '${j.id}:$p';
      if (stamp == last) return;
      final f = q.film(j);
      await bridge.invokeMethod('progress', {
        'title': '${f.title} · ${episodeName(f, j.line, j.index)}',
        'film': j.film,
        'percent': p
      });
      last = stamp;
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
