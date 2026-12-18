import 'dart:io';
import 'package:connectivity_plus/connectivity_plus.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:fftv/catalog.dart';
import 'package:fftv/library.dart';
import 'package:fftv/offline.dart';
import 'package:fftv/episodes.dart';
import 'package:fftv/collection.dart';
import 'package:fftv/main.dart';
import 'package:fftv/screen.dart';

Film series([int count = 1240]) => Film('金鹰资源', {
      'vod_name': '测试剧',
      'vod_id': 7,
      'vod_play_url': List.generate(
              count, (i) => '第${i + 1}集\$https://media.invalid/${i + 1}.mp4')
          .join('#')
    });

void main() {
  test('source identity and line/episode parsing', () {
    final data = parseLines(
        r'第01集$https://a.invalid/1.m3u8?sig=A$B#2$https://a.invalid/2.mp4$$$正片$https://b.invalid/1.mp4');
    expect(data.length, 2);
    expect(data.first.first.url, endsWith(r'A$B'));
    expect(cleanId(8718.0), '8718');
    expect(cleanId('1.234567E7'), '12345670');
    final f = series();
    expect(cacheId(f, 0, 0), isNot(cacheId(Film('电影天堂资源', f.data), 0, 0)));
    expect(cacheId(f, 0, 0), isNot(cacheId(f, 1, 0)));
  });
  test('auto window rolls at halfway and prioritizes next, then newest', () {
    final before = autoWindow(99, 1200, 499, 1000);
    expect(before.take(3), [100, 199, 101]);
    expect(before.toSet().length, 100);
    expect(before.contains(200), false);
    expect(autoWindow(99, 1200, 500, 1000).take(2), [101, 200]);
    expect(autoWindow(99, 101, 0, 0), [100]);
    expect(autoWindow(99, 100, 70, 100), isEmpty);
  });
  test('Wi-Fi default, per-item and global pause, reload history', () async {
    final root = Directory.systemTemp.createTempSync('fftv-lib-');
    final lib = Library(root);
    final q = Downloads(lib);
    q.updateNetwork([ConnectivityResult.mobile]);
    expect(q.allowed, false);
    q.updateNetwork([ConnectivityResult.wifi, ConnectivityResult.mobile]);
    expect(q.allowed, false);
    final f = series(4);
    q.enqueue(f, 0, [0, 1]);
    final j = q.lookup(f, 0, 0)!;
    expect(q.status(j), '等待 Wi-Fi');
    q.change(j, true);
    expect(q.status(j), '已暂停');
    q.pauseAll(true);
    q.updateNetwork([ConnectivityResult.wifi]);
    expect(q.active, isNull);
    lib.remember(f, 0, 2, 77, 1800);
    lib.favorite(f);
    await Future<void>.delayed(const Duration(milliseconds: 200));
    final loaded = Library(root)..load();
    final restored = Downloads(loaded)..restore();
    expect(loaded.recent.single.title, '测试剧');
    expect(loaded.favorites.single.key, f.key);
    expect(loaded.history[f.key]['position'], 77);
    expect(restored.paused, true);
    expect(restored.lookup(f, 0, 0)!.paused, true);
    q.dispose();
    restored.dispose();
    root.deleteSync(recursive: true);
  });
  for (final size in [
    const Size(320, 568),
    const Size(390, 844),
    const Size(844, 390),
    const Size(768, 1024),
    const Size(1194, 834)
  ]) {
    testWidgets('phone/tablet navigation and episode selection $size',
        (t) async {
      t.view.devicePixelRatio = 1;
      t.view.physicalSize = size;
      addTearDown(t.view.resetDevicePixelRatio);
      addTearDown(t.view.resetPhysicalSize);
      final q = Downloads(Library(Directory.systemTemp));
      final f = series();
      q.lib.programs[f.key] = f.toJson();
      q.lib.history[f.key] = {'duration': 1240, 'position': 122, 'index': 110};
      await t.pumpWidget(FFTV(q));
      await t.pump(const Duration(seconds: 6));
      expect(
          find.byType(size.width >= 720 && size.height >= 540
              ? NavigationRail
              : NavigationBar),
          findsOneWidget);
      expect(t.takeException(), isNull);
      for (final tab in ['历史', '收藏', '下载', '设置']) {
        await t.tap(find.text(tab).last);
        await t.pump(const Duration(milliseconds: 550));
        expect(t.takeException(), isNull);
      }
      int? index;
      await t.pumpWidget(MaterialApp(
          home: Scaffold(
              body: SingleChildScrollView(
                  child: EpisodeGrid(f, 0, 1000, q, (v) => index = v)))));
      await t.pump();
      expect(find.text('1001–1040'), findsOneWidget);
      await t.tap(find.text('1002'));
      expect(index, 1001);
      expect(t.takeException(), isNull);
      await t.pumpWidget(MaterialApp(
          home: Scaffold(
              body: SizedBox(
                  width: size.width,
                  height: size.width * 9 / 16,
                  child: VideoSurface(
                      controller: null,
                      title: '测试剧很长的片名也要给集数留出位置',
                      episode: '第 12 集',
                      error: '',
                      loading: true,
                      fullscreen: false,
                      expand: false,
                      toggleFull: () {},
                      options: () {},
                      previous: null,
                      next: null,
                      retry: () {})))));
      expect(find.text(' · 第 12 集'), findsOneWidget);
      expect(t.getRect(find.text(' · 第 12 集')).right, lessThan(size.width));
      await t.pumpWidget(const SizedBox.shrink());
      await t.pump(const Duration(seconds: 50));
      expect(t.takeException(), isNull);
    });
  }
  testWidgets('download management keeps deletion off play row', (t) async {
    final q = Downloads(Library(Directory.systemTemp));
    final f = series(6);
    q.lib.programs[f.key] = f.toJson();
    for (int i = 0; i < 6; i++) {
      final id = cacheId(f, 0, i);
      q.jobs[id] = Job(f.key, 0, i, id, true);
    }
    await t.pumpWidget(MaterialApp(home: DownloadGroup(q, f.key)));
    expect(find.byIcon(Icons.delete_outline), findsNothing);
    await t.tap(find.text('管理'));
    await t.pumpAndSettle();
    await t.dragFrom(
        t.getCenter(find.textContaining('第1集')), const Offset(0, 180));
    await t.pumpAndSettle();
    expect(
        t
            .widgetList<Checkbox>(find.byType(Checkbox))
            .where((e) => e.value == true)
            .length,
        greaterThan(1));
    expect(t.takeException(), isNull);
  });
}
