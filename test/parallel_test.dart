import 'dart:async';
import 'dart:io';
import 'package:connectivity_plus/connectivity_plus.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:flutter/foundation.dart' show debugPrint;
import 'package:fftv/catalog.dart';
import 'package:fftv/download_task.dart';
import 'package:fftv/library.dart';
import 'package:fftv/offline.dart';

Future<void> until(bool Function() ready) async {
  final clock = Stopwatch()..start();
  while (!ready()) {
    if (clock.elapsed.inSeconds > 12) {
      fail('download did not reach expected state');
    }
    await Future<void>.delayed(const Duration(milliseconds: 15));
  }
}

void main() {
  late Directory root;
  late HttpServer server;
  late Downloads queue;
  final hits = <String, int>{};
  final active = <String, int>{};
  int peak = 0;
  String? failure;
  int status = 503;
  int delay = 80;
  int payloadSize = 32768;
  Completer<void>? firstWave;
  Film series(String name, int count) => Film('本地', {
        'vod_name': name,
        'vod_id': name,
        'vod_play_url': List.generate(
                count,
                (i) =>
                    '第${i + 1}集\$http://127.0.0.1:${server.port}/$name$i/index.m3u8')
            .join('#')
      });

  setUp(() async {
    root = await Directory.systemTemp.createTemp('fftv-parallel-');
    queue = Downloads(Library(root));
    hits.clear();
    active.clear();
    peak = 0;
    failure = null;
    delay = 80;
    payloadSize = 32768;
    status = 503;
    server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    server.listen((req) async {
      final path = req.uri.path;
      final key = req.uri.pathSegments.first;
      final res = req.response;
      hits[path] = (hits[path] ?? 0) + 1;
      if (path.endsWith('.m3u8')) {
        res.write('#EXTM3U\n#EXT-X-TARGETDURATION:4\n');
        for (int i = 0; i < 12; i++) {
          res.write('#EXTINF:4,\n$i.ts\n');
        }
        res.write('#EXT-X-ENDLIST\n');
      } else {
        active[key] = (active[key] ?? 0) + 1;
        final inflight = active.values.fold<int>(0, (n, i) => n + i);
        if (inflight > peak) peak = inflight;
        if (firstWave != null) await firstWave!.future;
        await Future<void>.delayed(Duration(milliseconds: delay));
        active[key] = active[key]! - 1;
        if (path == failure && hits[path] == 1) {
          res.statusCode = status;
        } else {
          res.add(List<int>.filled(payloadSize,
              int.parse(req.uri.pathSegments.last.split('.').first)));
        }
      }
      try {
        await res.close();
      } on IOException {/* cancellation by the client */}
    });
  });
  tearDown(() async {
    if (firstWave != null && !firstWave!.isCompleted) firstWave!.complete();
    firstWave = null;
    queue.dispose();
    await server.close(force: true);
    await Future<void>.delayed(const Duration(milliseconds: 150));
    await root.delete(recursive: true);
  });

  test('same three playlists with one serial transfer and default concurrency',
      () async {
    final f = series('Speed', 3);
    for (final serial in [true, false]) {
      final folder = await root.createTemp('sample-');
      final q = Downloads(Library(folder));
      q.setStreaming(serial);
      q.updateNetwork([ConnectivityResult.wifi]);
      peak = 0;
      hits.clear();
      final clock = Stopwatch()..start();
      q.enqueue(f, 0, [0, 1, 2]);
      await until(() => q.jobs.values.every((j) => j.done));
      clock.stop();
      expect(peak, serial ? 1 : 9);
      expect(hits.length, 39);
      expect(hits.values.every((count) => count == 1), true);
      for (final job in q.jobs.values) {
        final sizes = q
            .dir(job)
            .listSync()
            .whereType<File>()
            .where((f) => f.path.endsWith('.ts'))
            .map((f) => f.lengthSync());
        expect(sizes, List.filled(12, 32768));
      }
      debugPrint(
          '3 x 12 segments, 80ms each, peak=$peak, ${clock.elapsedMilliseconds} ms');
      q.dispose();
    }
  });

  test('three shows share the queue, each with up to three concurrent segments',
      () async {
    final a = series('A', 3), b = series('B', 1), c = series('C', 1);
    queue.enqueue(a, 0, [0, 1, 2]);
    queue.enqueue(b, 0, [0]);
    queue.enqueue(c, 0, [0]);
    queue.updateNetwork([ConnectivityResult.wifi]);
    expect(queue.running.map((j) => j.film), [a.key, b.key, c.key]);
    await until(() => peak == 9);
    expect(active, {'A0': 3, 'B0': 3, 'C0': 3});
    await until(() => queue.jobs.values.every((j) => j.done));
    expect(peak, 9);
    for (final j in queue.jobs.values) {
      expect(j.progress, 1);
      final folder = queue.dir(j);
      final list = File('${folder.path}/index.m3u8')
          .readAsLinesSync()
          .where((s) => s.endsWith('.ts'));
      expect(list, List.generate(12, (i) => '$i.ts'));
      expect(File('${folder.path}/7.ts').readAsBytesSync().first, 7);
    }
  });

  test('multi-chunk segment writes preserve the last partial block', () async {
    payloadSize = 512 * 1024 + 137;
    delay = 2;
    final f = series('G', 1);
    queue.updateNetwork([ConnectivityResult.wifi]);
    queue.enqueue(f, 0, [0]);
    await until(() => queue.jobs.values.single.done);
    final file = File('${queue.dir(queue.jobs.values.single).path}/7.ts');
    final data = await file.readAsBytes();
    expect(data.length, payloadSize);
    expect(data.every((v) => v == 7), isTrue);
  });

  test('transient segment failure retries only that part, 404 is terminal',
      () async {
    final f = series('D', 2);
    failure = '/D0/4.ts';
    queue.updateNetwork([ConnectivityResult.wifi]);
    queue.enqueue(f, 0, [0]);
    await until(() => queue.jobs.values.first.done);
    expect(hits[failure], 2);
    expect(hits['/D0/index.m3u8'], 1);
    expect(hits['/D0/2.ts'], 1);
    status = 404;
    failure = '/D1/1.ts';
    queue.enqueue(f, 0, [1]);
    final second = queue.lookup(f, 0, 1)!;
    await until(() => second.error.isNotEmpty);
    expect(second.error, 'HTTP 404');
    expect(queue.retrying(second), false);
    expect(retryableDownload(TimeoutException('网络')), isTrue);
    expect(retryableDownload(const HttpException('HTTP 403')), isFalse);
  });

  test('pause, resume, Wi-Fi loss and deletion affect only the intended tasks',
      () async {
    delay = 160;
    final f = series('E', 5);
    queue.updateNetwork([ConnectivityResult.wifi]);
    queue.enqueue(f, 0, [0, 1, 2, 3, 4]);
    final first = queue.lookup(f, 0, 0)!;
    final second = queue.lookup(f, 0, 1)!;
    await until(() => first.progress > 0);
    queue.change(first, true);
    await until(() => queue.isActive(queue.lookup(f, 0, 3)!));
    expect(queue.status(first), '已暂停');
    expect(queue.isActive(second), true);
    await queue.remove([second]);
    expect(queue.dir(second).existsSync(), false);
    queue.updateNetwork([ConnectivityResult.mobile]);
    expect(queue.running, isEmpty);
    expect(queue.status(queue.jobs.values.last), '等待 Wi-Fi');
    await Future<void>.delayed(const Duration(milliseconds: 230));
    final stopped = hits.values.fold<int>(0, (n, i) => n + i);
    await Future<void>.delayed(const Duration(milliseconds: 200));
    expect(hits.values.fold<int>(0, (n, i) => n + i), stopped);
    queue.pauseAll(true);
    queue.updateNetwork([ConnectivityResult.wifi]);
    expect(queue.running, isEmpty);
    queue.pauseAll(false);
    await until(() => queue.jobs.values.every((j) => j.done));
    expect(hits['/E0/0.ts'], 1);
    expect(queue.dir(second).existsSync(), false);
  });

  test('playback and concurrency settings constrain downloads and persist',
      () async {
    // 等首批请求到齐再放行，避免机器忙时先到的分片已在 80ms 内完成。
    firstWave = Completer<void>();
    final f = series('F', 8);
    queue.setConcurrency(5);
    queue.enqueue(f, 0, List.generate(8, (i) => i));
    queue.updateNetwork([ConnectivityResult.wifi]);
    await until(() => peak == 15);
    firstWave!.complete();
    queue.setStreaming(true);
    expect(queue.running.length, 1);
    await Future<void>.delayed(const Duration(milliseconds: 165));
    expect(active.values.fold<int>(0, (n, i) => n + i), lessThanOrEqualTo(1));
    queue.setConcurrency(2);
    queue.setStreaming(false);
    await until(() => queue.running.length == 2);
    await until(() => queue.jobs.values.every((j) => j.done));
    await Future<void>.delayed(const Duration(milliseconds: 120));
    expect(Downloads(Library(root)..load()).concurrency, 2);
  });
}
