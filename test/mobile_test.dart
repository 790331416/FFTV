import 'dart:io';
import 'package:connectivity_plus/connectivity_plus.dart';
import 'package:flutter/material.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:fftv/catalog.dart';
import 'package:fftv/library.dart';
import 'package:fftv/offline.dart';
import 'package:fftv/episodes.dart';
import 'package:fftv/collection.dart';
import 'package:fftv/main.dart';
import 'package:fftv/appearance.dart';
import 'package:fftv/screen.dart';
import 'package:fftv/film_details.dart';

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
  test('episode names strip numeric padding without moving specials', () {
    final film = Film('测试', {
      'vod_play_url':
          r'特别篇$https://a.invalid/sp#0001$https://a.invalid/1#第0002集$https://a.invalid/2#1000$https://a.invalid/1000'
    });
    expect([for (int i = 0; i < 4; i++) episodeName(film, 0, i, compact: true)],
        ['特别篇', '1', '2', '1000']);
    expect(episodeName(film, 0, 1), '第 1 集');
    expect(film.lines[0][1].name, '0001');
    expect(film.lines[0][1].url, 'https://a.invalid/1');
  });

  testWidgets('category and episode ranges use readable chip colors',
      (t) async {
    for (final dark in [true, false]) {
      final theme = fftvTheme(dark);
      await t.pumpWidget(MaterialApp(
          theme: theme,
          home: Scaffold(
              body: Row(children: [
            ChoiceChip(
                label: const Text('热门'), selected: true, onSelected: (_) {}),
            ChoiceChip(
                label: const Text('41–80'),
                selected: false,
                onSelected: (_) {}),
          ]))));
      await t.pumpAndSettle();
      for (final text in ['热门', '41–80']) {
        final color =
            DefaultTextStyle.of(t.element(find.text(text))).style.color!;
        final bg = text == '热门'
            ? theme.colorScheme.secondaryContainer
            : theme.colorScheme.surfaceContainer;
        final a = color.computeLuminance() + .05,
            b = bg.computeLuminance() + .05;
        expect(a > b ? a / b : b / a, greaterThanOrEqualTo(4.5));
      }
    }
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
  for (final size in [const Size(393, 852), const Size(1194, 834)]) {
    testWidgets('iOS layout and cellular download confirmation $size',
        (t) async {
      debugDefaultTargetPlatformOverride = TargetPlatform.iOS;
      t.view.devicePixelRatio = 1;
      t.view.physicalSize = size;
      addTearDown(t.view.resetDevicePixelRatio);
      addTearDown(t.view.resetPhysicalSize);
      final q = Downloads(Library(Directory.systemTemp));
      try {
        await t.pumpWidget(FFTV(q));
        await t.pump(const Duration(seconds: 6));
        if (size.width > 1000) {
          expect(t.widget<NavigationRail>(find.byType(NavigationRail)).extended,
              isTrue);
        }
        await t.tap(find.text('下载').last);
        await t.pumpAndSettle();
        await t.tap(find.text(tvMode ? '仅 Wi-Fi 或有线网络下载' : '仅 Wi-Fi 下载').first);
        await t.pumpAndSettle();
        expect(find.text('允许使用移动流量下载？'), findsOneWidget);
        await t.tap(find.text('取消'));
        await t.pumpAndSettle();
        expect(q.lib.wifi, isTrue);
        await t.pumpWidget(const SizedBox.shrink());
      } finally {
        debugDefaultTargetPlatformOverride = null;
        q.dispose();
      }
    });
  }
  testWidgets('cached detail opens at the right range and needs no network',
      (t) async {
    final q = Downloads(Library(Directory.systemTemp));
    final f = series(120);
    q.lib.programs[f.key] = f.toJson();
    q.lib.history[f.key] = {'index': 85, 'line': 0};
    await t.pumpWidget(MaterialApp(
        home: Scaffold(
            body: Builder(
                builder: (context) => TextButton(
                    onPressed: () => showFilmDetails(context, q, f),
                    child: const Text('详情'))))));
    await t.tap(find.text('详情'));
    await t.pumpAndSettle();
    expect(find.text('继续播放 · 第 86 集'), findsOneWidget);
    expect(find.text('86'), findsOneWidget);
    await t.tap(find.byTooltip('关闭'));
    await t.pumpAndSettle();
    expect(find.text('详情'), findsOneWidget);
    q.dispose();
  });
  testWidgets(
      '41–80 group picks real numbers across specials and split episodes',
      (t) async {
    final temp = Directory.systemTemp.createTempSync('fftv-group-');
    final q = Downloads(Library(temp));
    final film = Film('测试', {
      'vod_name': '海贼王',
      'vod_id': 3,
      'vod_play_url': [
        r'特别篇$https://media.invalid/sp',
        for (int i = 1; i <= 90; i++)
          '第${i.toString().padLeft(4, "0")}集\$https://media.invalid/$i',
        r'第0090集$https://media.invalid/repeat',
        r'第0091集上$https://media.invalid/91a',
        r'第0091集下$https://media.invalid/91b'
      ].join('#')
    });
    await t.pumpWidget(MaterialApp(
        home: Scaffold(
            body: Builder(
                builder: (context) => TextButton(
                    onPressed: () => chooseDownloads(context, q, film, 0, 0),
                    child: const Text('选择'))))));
    await t.tap(find.text('选择'));
    await t.pumpAndSettle();
    await t.tap(find.text('41–80'));
    await t.pumpAndSettle();
    expect(find.text('41'), findsOneWidget);
    expect(find.text('40'), findsNothing);
    await t.tap(find.text('选中本组 41–80'));
    await t.pumpAndSettle();
    expect(find.text('缓存选中 40 集'), findsOneWidget);
    await t.tap(find.text('取消本组选择'));
    await t.pumpAndSettle();
    expect(find.text('缓存选中 0 集'), findsOneWidget);
    await t.tap(find.text('选中本组 41–80'));
    await t.pumpAndSettle();
    await t.runAsync(() async {
      await t.tap(find.text('缓存选中 40 集'));
      for (int i = 0; i < 100 && !q.lib.index.existsSync(); i++) {
        await Future<void>.delayed(const Duration(milliseconds: 10));
      }
    });
    await t.pumpAndSettle();
    expect(q.jobs.length, 40);
    final restored = Library(temp)..load();
    final entries = restored.data['downloads'] as List;
    expect(entries.map((j) => film.lines[0][j['index']].url),
        [for (int i = 41; i <= 80; i++) 'https://media.invalid/$i']);
    await t.pumpWidget(const SizedBox.shrink());
    q.dispose();
    temp.deleteSync(recursive: true);
  });
  testWidgets('range picker validates bounds and excludes completed episodes',
      (t) async {
    final q = Downloads(Library(Directory.systemTemp));
    final f = series(124);
    final cached = Job(f.key, 0, 40, cacheId(f, 0, 40), true)
      ..file = 'local.mp4';
    q.jobs[cached.id] = cached;
    await t.pumpWidget(MaterialApp(
        home: Scaffold(
            body: Builder(
                builder: (context) => TextButton(
                    onPressed: () => chooseDownloads(context, q, f, 0, 39),
                    child: const Text('选择'))))));
    await t.tap(find.text('选择'));
    await t.pumpAndSettle();
    await t.tap(find.text('按范围选择'));
    await t.pumpAndSettle();
    await t.enterText(find.byType(TextFormField).last, '125');
    await t.tap(find.text('选中'));
    await t.pumpAndSettle();
    expect(find.textContaining('结束集不能'), findsOneWidget);
    await t.enterText(find.byType(TextFormField).last, '42');
    await t.tap(find.text('选中'));
    await t.pumpAndSettle();
    expect(find.text('缓存选中 2 集'), findsOneWidget);
    await t.pumpWidget(const SizedBox.shrink());
    q.dispose();
  });
  testWidgets('delete one series keeps other shows, files and watch history',
      (t) async {
    final root = Directory.systemTemp.createTempSync('fftv-show-');
    final q = Downloads(Library(root));
    final shows = [
      Film('金鹰资源', {'vod_name': '海贼王', 'vod_id': '1'}),
      Film('金鹰资源', {'vod_name': '斗破苍穹', 'vod_id': '2'}),
      Film('暴风资源', {'vod_name': '海贼王', 'vod_id': '1'})
    ];
    for (final film in shows) {
      q.lib.programs[film.key] = film.toJson();
      q.lib.config(film)['auto'] = true;
      q.lib.history[film.key] = {'position': 91};
      q.lib.saved[film.key] = true;
      for (int i = 0; i < 2; i++) {
        final id = cacheId(film, 0, i);
        final j = Job(film.key, 0, i, id, true);
        q.jobs[id] = j;
        if (i == 0) {
          j.file = 'local.mp4';
          q.dir(j).createSync(recursive: true);
          File('${q.dir(j).path}/local.mp4').writeAsStringSync(film.title);
        }
      }
    }
    final original = q.jobs.values.toList();
    await t.pumpWidget(MaterialApp(home: DownloadList(q)));
    await t.tap(find.text('管理'));
    await t.pumpAndSettle();
    await t.tap(find.text('全选'));
    await t.pumpAndSettle();
    expect(find.text('删除已选 3 部'), findsOneWidget);
    await t.tap(find.text('取消全选'));
    await t.pumpAndSettle();
    await t.tap(find.text('海贼王').first);
    await t.pumpAndSettle();
    await t.tap(find.text('删除已选 1 部'));
    await t.pumpAndSettle();
    expect(find.text('删除 1 部 · 2 集？'), findsOneWidget);
    expect(find.text('《海贼王》 · 金鹰资源 · 2 集'), findsOneWidget);
    await t.tap(find.text('取消'));
    await t.pumpAndSettle();
    expect(q.jobs.length, 6);
    await t.tap(find.text('删除已选 1 部'));
    await t.pumpAndSettle();
    await t.tap(find.text('确认删除'));
    for (int turn = 0; turn < 50 && !q.lib.index.existsSync(); turn++) {
      await t.pump(const Duration(milliseconds: 50));
      await t.runAsync(
          () => Future<void>.delayed(const Duration(milliseconds: 12)));
    }
    expect(q.lib.index.existsSync(), isTrue);
    await t.pumpAndSettle();
    expect(q.jobs.length, 4);
    expect(q.dir(original.first).existsSync(), isFalse);
    expect(q.lib.saved.length, 3);
    expect(q.lib.history.length, 3);
    expect(q.lib.config(shows.first)['auto'], isFalse);
    for (final f in shows.skip(1)) {
      final job = q.lookup(f, 0, 0)!;
      expect(File('${q.dir(job).path}/local.mp4').readAsStringSync(), f.title);
      expect(q.lib.config(f)['auto'], isTrue);
    }
    final restored = Library(root)..load();
    expect(restored.data['downloads'], hasLength(4));
    await t.pumpWidget(const SizedBox.shrink());
    q.dispose();
    root.deleteSync(recursive: true);
  });

  testWidgets('download management keeps deletion off play row', (t) async {
    final q = Downloads(Library(Directory.systemTemp));
    final f = series(6);
    q.lib.programs[f.key] = f.toJson();
    for (int i = 0; i < 6; i++) {
      final id = cacheId(f, 0, i);
      q.jobs[id] = Job(f.key, 0, i, id, true);
    }
    await t.pumpWidget(MaterialApp(home: DownloadList(q)));
    expect(find.byIcon(Icons.delete_outline), findsNothing);
    await t.tap(find.text('选集删除'));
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
    await t.tap(find.byIcon(Icons.delete_outline));
    await t.pumpAndSettle();
    expect(find.text('确认删除'), findsOneWidget);
    await t.tap(find.text('取消'));
    await t.pumpAndSettle();
    expect(q.jobs.length, 6);
    await t.tap(find.text('完成'));
    await t.pumpAndSettle();
    expect(find.byIcon(Icons.delete_outline), findsNothing);
    await t.tap(find.text('选集删除'));
    await t.pumpAndSettle();
    expect(find.text('删除所选'), findsOneWidget);
    expect(t.takeException(), isNull);
  });
}
