import 'dart:io';
import 'package:fftv/catalog.dart';
import 'package:fftv/cast.dart';
import 'package:fftv/library.dart';
import 'package:fftv/offline.dart';
import 'package:fftv/playlist.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('buffer levels protect streaming without oscillating at a boundary', () {
    final q = Downloads(Library(Directory.systemTemp));
    q.setStreaming(true, buffering: true);
    expect(q.limit, 1);
    q.setStreaming(true, bufferedMs: 17999);
    expect(q.limit, 1);
    q.setStreaming(true, bufferedMs: 18000);
    expect(q.limit, 3);
    q.setStreaming(true, bufferedMs: 7500);
    expect(q.limit, 3);
    q.setStreaming(true, bufferedMs: 5999);
    expect(q.limit, 1);
    q.setStreaming(true, bufferedMs: 3200, bufferedToEnd: true);
    expect(q.limit, 3);
    q.setStreaming(true, bufferedMs: 20000, buffering: true);
    expect(q.limit, 1);
    q.setStreaming(false);
    expect(q.limit, 3);
    q.dispose();
  });

  test(
      'sustained background CPU adjusts fragments without reducing episode slots',
      () {
    final q = Downloads(Library(Directory.systemTemp));
    final load = q.backgroundLoad;
    load.sample(100, 0);
    load.sample(8000, 8000);
    expect(load.segments, 3);
    load.sample(11000, 12000);
    expect(load.segments, 2);
    load.sample(21000, 24000);
    expect(load.segments, 1);
    expect(q.limit, 3);
    load.sample(28000, 36000);
    expect(load.segments, 1);
    load.sample(31000, 48000);
    expect(load.segments, 2);
    load.reset();
    expect(load.segments, 3);
    q.dispose();
  });

  test(
      'cached cast uses the selected remote episode and never sends local media',
      () async {
    final series = Film('test', {
      'vod_play_url':
          r'01$https://media.example/1.m3u8#02$https://media.example/2.m3u8?ts=42'
    });
    final episode = series.lines.single[1];
    expect((await castStream(episode, null)).toString(),
        'https://media.example/2.m3u8?ts=42');
    final resolved = Uri.parse('https://cdn.example/2.mp4');
    expect(await castStream(episode, resolved), resolved);
    for (final local in [
      'http://127.0.0.1:8080/2.m3u8',
      'file:///cache/2.mp4'
    ]) {
      await expectLater(
          castStream(Episode('02', local), null), throwsStateError);
    }
  });

  late HttpServer origin;
  late Uri source;
  late PlaylistSession session;
  final hits = <String, int>{};
  var wifi = true;
  var failOnce = false;

  setUp(() async {
    hits.clear();
    wifi = true;
    failOnce = false;
    session = PlaylistSession();
    origin = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    source = Uri.parse('http://127.0.0.1:${origin.port}/list.m3u8');
    origin.listen((req) async {
      final name = req.uri.pathSegments.last;
      final res = req.response;
      hits[name] = (hits[name] ?? 0) + 1;
      if (name.endsWith('.m3u8')) {
        res.write('#EXTM3U\n#EXT-X-TARGETDURATION:4\n');
        if (name == 'range.m3u8') res.write('#EXT-X-BYTERANGE:4@0\n');
        for (int i = 0; i < 9; i++) {
          res.write('#EXTINF:4,\n$i.ts\n');
        }
        if (name != 'live.m3u8') res.write('#EXT-X-ENDLIST\n');
      } else {
        await Future<void>.delayed(const Duration(milliseconds: 100));
        if (failOnce && name == '1.ts' && hits[name] == 1) {
          res.statusCode = 503;
        } else if (req.headers.value('range') == 'bytes=2-') {
          res.statusCode = 206;
          res.headers.set('content-range', 'bytes 2-3/4');
          res.write(name.substring(2));
        } else {
          res.write(name);
        }
      }
      try {
        await res.close();
      } on IOException {/* Client closed on seek. */}
    });
  });
  tearDown(() async {
    session.close();
    await origin.close(force: true);
  });

  Future<List<Uri>> open(String path) async {
    final local =
        await session.start(source.resolve(path), allowReadAhead: () => wifi);
    final list = await fetch(local);
    return list
        .split('\n')
        .where((s) => s.startsWith('http'))
        .map(Uri.parse)
        .toList();
  }

  test('same VOD playlist with sequential playback and two-part read-ahead',
      () async {
    final list = await open('list.m3u8');
    for (final direct in [true, false]) {
      hits.clear();
      final clock = Stopwatch()..start();
      for (int i = 0; i < 9; i++) {
        final uri = direct ? source.resolve('$i.ts') : list[i];
        expect(await fetch(uri), '$i.ts');
        if (i == 0 && !direct) {
          expect(hits.keys, unorderedEquals(['0.ts', '1.ts', '2.ts']));
        }
      }
      clock.stop();
      expect(hits.length, 9);
      expect(hits.values.every((n) => n == 1), true);
      debugPrint(
          'VOD 9 segments, direct=$direct, ${clock.elapsedMilliseconds} ms');
    }
  });
  test(
      'prefetch failure falls back, seek and Wi-Fi change stop speculative requests',
      () async {
    failOnce = true;
    final list = await open('list.m3u8');
    expect(await fetch(list[0]), '0.ts');
    expect(await fetch(list[1]), '1.ts');
    expect(hits['1.ts'], 2);
    expect(await fetch(list[5]), '5.ts');
    expect(hits['4.ts'], isNull);
    wifi = false;
    expect(await fetch(list[6]), '6.ts');
    expect(hits['8.ts'], isNull);
    final client = HttpClient();
    try {
      final req = await client.getUrl(list[7]);
      req.headers.set('range', 'bytes=2-');
      final res = await req.close();
      expect(res.statusCode, 206);
      expect(res.headers.value('content-range'), 'bytes 2-3/4');
      expect(await res.expand((part) => part).toList(), [116, 115]);
    } finally {
      client.close(force: true);
    }
  });
  for (final path in ['live.m3u8', 'range.m3u8']) {
    test('$path keeps direct media URLs', () async {
      final list = await open(path);
      expect(list.first, source.resolve('0.ts'));
      expect(hits.length, 1);
    });
  }
}
