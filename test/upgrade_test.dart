import 'dart:convert';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:fftv/catalog.dart';
import 'package:fftv/library.dart';
import 'package:fftv/migration.dart';
import 'package:fftv/native_player.dart';
import 'package:fftv/offline.dart';
import 'package:fftv/playlist.dart';
import 'package:fftv/screen.dart';
import 'package:fftv/subtitles.dart';

void main() {
  test('external SRT and WebVTT follow playback after seeking', () {
    for (final file in [
      '1\n00:00:01,000 --> 00:00:02,000\n第一句\n\n2\n00:00:03,000 --> 00:00:04,000\n第二句\n',
      'WEBVTT\n\n00:00:01.000 --> 00:00:02.000\n第一句\n\n00:00:03.000 --> 00:00:04.000\n第二句\n'
    ]) {
      final subtitles = ExternalSubtitles.parse(utf8.encode(file));
      expect(subtitles.at(0), '');
      expect(subtitles.at(3100), '第二句');
      expect(subtitles.at(1000), '第一句');
      expect(subtitles.at(2000), '');
    }
    expect(() => ExternalSubtitles.parse(utf8.encode('no captions')),
        throwsFormatException);
  });

  test(
      'signed upgrade preserves sparse episodes by exact source, line and index',
      () async {
    final root = Directory.systemTemp.createTempSync('fftv-migration-');
    final library = Library(root);
    final q = Downloads(library);
    final common = {
      'source': '电影天堂资源',
      'id': '8718',
      'title': '测试剧',
      'cover': '',
      'line': 1,
      'index': 28
    };
    final rows = [
      {...common, 'kind': 'history', 'position': 320, 'duration': 920},
      {...common, 'kind': 'favorite'},
      {
        ...common,
        'kind': 'cache',
        'url': 'https://media.invalid/29.m3u8',
        'hls': true
      },
      {
        ...common,
        'kind': 'cache',
        'index': 30,
        'url': 'https://media.invalid/31.m3u8',
        'hls': true
      },
      {
        ...common,
        'kind': 'cache',
        'source': '金鹰资源',
        'url': 'https://media.invalid/another.mp4',
        'hls': false
      },
    ];
    mergeOriginal(q, rows);
    await library.commit();
    final reopened = Downloads(Library(root)..load())..restore();
    expect(reopened.jobs.length, 3);
    final f = reopened.lib.recent.single;
    expect(reopened.lib.favorites.single.key, f.key);
    expect(reopened.lib.history[f.key]['position'], 320);
    expect(f.lines[1][29].url, isEmpty);
    expect(reopened.lookup(f, 1, 29), isNull);
    expect((await reopened.local(reopened.lookup(f, 1, 28)))!.path, '/29.m3u8');
    expect(reopened.lookup(f, 1, 30)!.originalHls, true);
    expect(reopened.lookup(f, 0, 28), isNull);
    expect(reopened.lookup(Film('金鹰资源', f.data), 1, 28)!.originalHls, false);
    await root.delete(recursive: true);
  });
  test(
      'HLS filter keeps normal discontinuities, ignores unfinished cues and live manifests',
      () {
    final base = Uri.parse('https://media.invalid/main/index.m3u8');
    const start = '#EXTM3U\n#EXTINF:10,\nmovie0.ts\n';
    const end = '#EXTINF:10,\nmovie1.ts\n#EXT-X-ENDLIST\n';
    const block =
        '#EXT-X-DISCONTINUITY\n#EXTINF:3,\nadjump/1.ts\n#EXT-X-DISCONTINUITY\n';
    const input = start + block + end;
    final result = filterPlaylist(input, base);
    expect(result, isNot(contains('adjump')));
    expect(result, contains('movie0.ts'));
    expect(result, contains('movie1.ts'));
    final clean = input.replaceAll('adjump', 'shadow');
    expect(filterPlaylist(clean, base), clean);
    final live = input.replaceAll('#EXT-X-ENDLIST', '');
    expect(filterPlaylist(live, base), live);
    const cue = '#EXT-X-CUE-OUT:4\n#EXTINF:4,\nspot.ts\n';
    expect(filterPlaylist('$start$cue$end', base), '$start$cue$end');
    expect(filterPlaylist('$start$cue#EXT-X-CUE-IN\n$end', base),
        isNot(contains('spot.ts')));
  });
  testWidgets('paused video notifies when Android PiP changes without seeking',
      (t) async {
    final messenger =
        TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
    bool pip = false;
    messenger.setMockMethodCallHandler(
        NativePlayer.channel,
        (call) async => call.method == 'state'
            ? {
                'ready': true,
                'position': 30000,
                'duration': 360000,
                'playing': false,
                'width': 1280,
                'height': 720,
                'pip': pip
              }
            : null);
    final player = _SurfacePlayer();
    await player.initialize();
    final events = <bool>[];
    player.addListener(() => events.add(player.pip));
    pip = true;
    await player.status();
    pip = false;
    await player.status();
    expect(events, [true, false]);
    expect(player.value.isPlaying, isFalse);
    await player.close();
    messenger.setMockMethodCallHandler(NativePlayer.channel, null);
  });
  testWidgets(
      'Android TV remote and center click forward native transport commands',
      (t) async {
    final calls = <MethodCall>[];
    final messenger =
        TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
    messenger.setMockMethodCallHandler(NativePlayer.channel, (c) async {
      calls.add(c);
      if (c.method == 'state') {
        return {
          'ready': true,
          'duration': 360000,
          'position': 30000,
          'playing': true,
          'width': 1280,
          'height': 720
        };
      }
      return null;
    });
    final player = _SurfacePlayer();
    await player.initialize();
    await t.pumpWidget(MaterialApp(
        home: Scaffold(
            body: VideoSurface(
                controller: player,
                title: 'FFTV',
                episode: '第 29 集',
                error: '',
                fullscreen: true,
                expand: false,
                loading: false,
                toggleFull: () {},
                retry: () {},
                options: () {},
                onPip: () => player.call('pip'),
                previous: null,
                next: null))));
    await t.pump();
    await t.tap(find.byTooltip('画中画'));
    await t.pump();
    expect(calls.last.method, 'pip');
    await t.tap(find.byTooltip('锁定画面'));
    await t.pump();
    expect(find.byTooltip('暂停'), findsNothing);
    expect(find.byTooltip('画中画'), findsNothing);
    final n = calls.where((c) => c.method == 'pause').length;
    await t.tapAt(t.getCenter(find.byType(VideoSurface)));
    await t.pump();
    expect(calls.where((c) => c.method == 'pause').length, n);
    await t.tap(find.byTooltip('解锁画面'));
    await t.pump();
    await t.tap(find.byTooltip('暂停'));
    await t.pump();
    expect(calls.last.method, 'pause');
    if (tvMode) {
      await t.sendKeyEvent(LogicalKeyboardKey.mediaFastForward);
      expect(calls.last.arguments['position'], 40000);
      await t.sendKeyEvent(LogicalKeyboardKey.mediaRewind);
      expect(calls.last.arguments['position'], 20000);
      await t.sendKeyEvent(LogicalKeyboardKey.mediaPlayPause);
      expect(calls.last.method, 'pause');
    }
    await t.pumpWidget(const SizedBox.shrink());
    await player.close();
    messenger.setMockMethodCallHandler(NativePlayer.channel, null);
  });
}

class _SurfacePlayer extends NativePlayer {
  _SurfacePlayer()
      : super(Uri.parse('https://media.invalid/demo.mp4'),
            sharp: true, compatible: false);
  @override
  Widget view() => const ColoredBox(color: Colors.black);
}
