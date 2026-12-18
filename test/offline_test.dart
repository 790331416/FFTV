import 'package:fftv/playlist.dart';
import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:connectivity_plus/connectivity_plus.dart';
import 'package:fftv/catalog.dart';
import 'package:fftv/cover_image.dart';
import 'package:fftv/library.dart';
import 'package:fftv/offline.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('poster rejects an HTML response and accepts a real image', () async {
    final server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    final client = HttpClient();
    final bytes = await File('assets/brand.png').readAsBytes();
    server.listen((request) {
      final image = request.uri.path == '/poster';
      request.response.headers.contentType =
          image ? ContentType('image', 'png') : ContentType.html;
      request.response
          .add(image ? bytes : utf8.encode('<html>empty response</html>'));
      request.response.close();
    });
    try {
      final origin = Uri.parse('http://127.0.0.1:${server.port}');
      await expectLater(readPoster(client, origin.resolve('/empty')),
          throwsA(isA<HttpException>()));
      expect(await readPoster(client, origin.resolve('/poster')), bytes);
    } finally {
      client.close(force: true);
      await server.close(force: true);
    }
  });

  test('removing one episode leaves the other episode and file intact',
      () async {
    final root = await Directory.systemTemp.createTemp('fftv-remove-');
    final q = Downloads(Library(root));
    final f = Film('测试', {'vod_id': '7', 'vod_name': '测试剧'});
    final files = <File>[];
    try {
      for (int i = 0; i < 2; i++) {
        final id = cacheId(f, 0, i);
        final j = Job(f.key, 0, i, id, true)..file = 'local.mp4';
        q.jobs[id] = j;
        final d = await q.dir(j).create(recursive: true);
        files
            .add(await File('${d.path}/local.mp4').writeAsString('episode $i'));
      }
      await q.remove([q.jobs.values.first]);
      expect(q.jobs.values.single.index, 1);
      expect(await files.first.exists(), false);
      expect(await files.last.readAsString(), 'episode 1');
      while (!q.lib.index.existsSync() && q.lib.saveError == null) {
        await Future<void>.delayed(const Duration(milliseconds: 10));
      }
      expect(q.lib.saveError, isNull);
    } finally {
      q.dispose();
      await root.delete(recursive: true);
    }
  });

  test('HLS interrupted, retry, reload, serve locally after origin stops',
      () async {
    final root = await Directory.systemTemp.createTemp('fftv-hls-');
    final fixture = Platform.environment['FFTV_HLS_FIXTURE'];
    final client = HttpClient();
    final origin = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    final host = 'http://127.0.0.1:${origin.port}';
    bool interrupt = true;
    int first = 0;
    origin.listen((req) async {
      final name = req.uri.pathSegments.last;
      final out = req.response;
      if (name == 'source.m3u8') {
        out.write(
            '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=100\nlow.m3u8\n#EXT-X-STREAM-INF:BANDWIDTH=500\nhigh.m3u8\n');
      } else if (name == 'high.m3u8') {
        if (fixture != null) {
          out.add(await File('$fixture/high.m3u8').readAsBytes());
        } else {
          out.write(
              '#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXTINF:2,\n0.ts\n#EXTINF:2,\n1.ts\n#EXT-X-ENDLIST\n');
        }
      } else if (name == '1.ts' && interrupt) {
        out.statusCode = 404;
      } else if (name.endsWith('.ts')) {
        if (name == '0.ts') first++;
        out.add(fixture == null
            ? utf8.encode(name)
            : await File('$fixture/$name').readAsBytes());
      } else {
        out.statusCode = 404;
      }
      await out.close();
    });
    final f = Film('测试', {
      'vod_id': 31,
      'vod_name': '本地样片',
      'vod_play_url': '第1集\$$host/source.m3u8'
    });
    final q = Downloads(Library(root));
    final id = cacheId(f, 0, 0);
    final d = Directory('${root.path}/media/$id');
    await d.create(recursive: true);
    try {
      await expectLater(
          saveMedia(client, Uri.parse('$host/source.m3u8'), d, (_) {}),
          throwsA(isA<HttpException>()
              .having((e) => e.message, 'status', 'HTTP 404')));
      interrupt = false;
      q.updateNetwork([ConnectivityResult.wifi]);
      final complete = Completer<void>();
      q.addListener(() {
        if (q.jobs[id]?.done == true && !complete.isCompleted) {
          complete.complete();
        }
      });
      q.enqueue(f, 0, [0]);
      await complete.future.timeout(const Duration(seconds: 7));
      expect(first, 1);
      await origin.close(force: true);
      await Future<void>.delayed(const Duration(milliseconds: 180));
      final restored = Downloads(Library(root)..load())..restore();
      final uri = (await restored.local(restored.jobs[id]))!;
      final list = await fetch(uri);
      expect(list, contains('1.ts'));
      expect(list, isNot(contains(host)));
      final firstPart =
          await (await (await client.getUrl(uri.resolve('0.ts'))).close())
              .expand((l) => l)
              .toList();
      expect(
          firstPart,
          fixture == null
              ? utf8.encode('0.ts')
              : await File('$fixture/0.ts').readAsBytes());
      if (fixture != null) {
        final result =
            await Process.run(Platform.environment['FFTV_FFPROBE']!, [
          '-v',
          'error',
          '-show_entries',
          'stream=codec_name',
          '-of',
          'csv=p=0',
          uri.toString()
        ]);
        expect(result.exitCode, 0, reason: result.stderr.toString());
        expect(result.stdout, contains('h264'));
      }
      await restored.remove([restored.jobs[id]!]);
      expect(d.existsSync(), isFalse);
      restored.dispose();
    } finally {
      q.dispose();
      client.close(force: true);
      await origin.close(force: true);
      await Future<void>.delayed(const Duration(milliseconds: 100));
      await root.delete(recursive: true);
    }
  });
  test(
      'playlist URLs resolve against the right child playlist and unknown paths cannot proxy',
      () async {
    final origin = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    final host = 'http://127.0.0.1:${origin.port}';
    origin.listen((req) async {
      req.response.write(req.uri.path == '/root.m3u8'
          ? '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=100\nsub/video.m3u8\n'
          : '#EXTM3U\n#EXTINF:5,\n01.ts\n#EXT-X-ENDLIST\n');
      await req.response.close();
    });
    final session = PlaylistSession();
    try {
      final local = await session.start(Uri.parse('$host/root.m3u8'));
      final child = Uri.parse((await fetch(local)).trim().split('\n').last);
      expect(await fetch(child), contains('$host/sub/01.ts'));
      await expectLater(fetch(local.resolve('/not-registered')),
          throwsA(isA<HttpException>()));
    } finally {
      session.close();
      await origin.close(force: true);
    }
  });
}
