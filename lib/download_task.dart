import 'dart:async';
import 'dart:io';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'catalog.dart';

const maxRetries = 8;

bool retryableDownload(Object error) {
  if (error is HttpException) {
    final code = int.tryParse(error.message.replaceFirst('HTTP ', ''));
    return code == null || code == 408 || code == 429 || code >= 500;
  }
  return error is TimeoutException ||
      error is SocketException ||
      error is PlatformException ||
      error is HandshakeException;
}

String downloadCause(Object e) {
  if (e is TimeoutException) return e.message == '等待响应超时' ? e.message! : '传输超时';
  if (e is PlatformException) return e.message ?? '系统下载失败';
  return errorLabel(e);
}

// 用一段时间内的进程 CPU 增量判断负载，短暂峰值不影响并发。
class BackgroundLoad {
  int segments = 3;
  int? _startCpu;
  int _startTime = 0;

  void reset() {
    _startCpu = null;
    segments = 3;
  }

  void sample(int cpuMs, int timeMs) {
    final elapsed = timeMs - _startTime;
    if (_startCpu != null) {
      if (elapsed < 12000) return;
      final usage = (cpuMs - _startCpu!) / elapsed;
      final before = segments;
      if (usage > .75 && segments > 1) segments--;
      if (usage < .40 && segments < 3) segments++;
      if (segments != before) {
        debugPrint(
            'FFTV downloads: cpu=${(usage * 100).round()}% segments=$segments');
      }
    }
    _startCpu = cpuMs;
    _startTime = timeMs;
  }
}

class DownloadTask {
  final client = HttpClient()
    ..connectionTimeout = const Duration(seconds: 15)
    ..userAgent = agent;
  final finished = Completer<void>();
  final _cancelled = Completer<void>();
  final _elapsed = Stopwatch()..start();
  final int Function() _segmentLimit;
  int attempts;
  int _bytes = 0, _lastTime = 0;
  int? remaining;
  double? _lastProgress;
  double bytesPerSecond = 0;
  String retry = '';
  bool segmented = false;
  bool get stopped => _cancelled.isCompleted;
  int get segmentLimit => _segmentLimit();

  DownloadTask(this._segmentLimit, this.attempts);

  void cancel() {
    if (stopped) return;
    _cancelled.complete();
    client.close(force: true);
  }

  void checkRunning() {
    if (stopped) throw const HttpException('任务已停止');
  }

  void addBytes(int count) {
    _bytes += count;
  }

  void sample(double progress) {
    final time = _elapsed.elapsedMilliseconds;
    final seconds = (time - _lastTime) / 1000;
    if (seconds < .45) return;
    final rate = _bytes / seconds;
    bytesPerSecond =
        bytesPerSecond == 0 ? rate : bytesPerSecond * .6 + rate * .4;
    _bytes = 0;
    _lastTime = time;
    final previous = _lastProgress;
    if (previous == null) {
      _lastProgress = progress;
      _progressTime = time;
    } else if (progress > previous && time - _progressTime >= 3000) {
      final secondsLeft = (1 - progress) *
          (time - _progressTime) /
          1000 /
          (progress - previous);
      remaining = ((remaining ?? secondsLeft) * .6 + secondsLeft * .4).round();
      _lastProgress = progress;
      _progressTime = time;
    }
    if (bytesPerSecond < 1024 && progress == previous) remaining = null;
  }

  int _progressTime = 0;

  Future<void> retrySegment(Object error) async {
    checkRunning();
    if (attempts >= maxRetries) throw error;
    final number = ++attempts;
    retry = '分片${downloadCause(error)} · 重试 $number/$maxRetries';
    await Future.any([
      _cancelled.future,
      Future<void>.delayed(Duration(seconds: number.clamp(1, 3)))
    ]);
    checkRunning();
    if (number == attempts) retry = '';
  }
}

String formatRate(double bytes) {
  if (bytes < 1024) return '0 KB/s';
  if (bytes < 1048576) return '${(bytes / 1024).round()} KB/s';
  return '${(bytes / 1048576).toStringAsFixed(1)} MB/s';
}

String formatEta(int? seconds) {
  if (seconds == null || seconds < 1) return '';
  if (seconds < 60) return '约 $seconds 秒';
  if (seconds < 3600) return '约 ${(seconds / 60).ceil()} 分钟';
  return '约 ${seconds ~/ 3600} 小时 ${seconds % 3600 ~/ 60} 分钟';
}
