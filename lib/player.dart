import 'dart:async';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'native_player.dart';
import 'catalog.dart';
import 'common.dart';
import 'episodes.dart';
import 'library.dart';
import 'offline.dart';
import 'screen.dart';
import 'cast.dart';

class Watch extends StatefulWidget {
  final Downloads queue;
  final Film initial;
  final int? line, index;
  const Watch(this.queue, this.initial, {super.key, this.line, this.index});
  @override
  State<Watch> createState() => _WatchState();
}

class _WatchState extends State<Watch> with WidgetsBindingObserver {
  Downloads get q => widget.queue;
  Library get lib => q.lib;
  late Film film;
  NativePlayer? controller;
  // 切换横屏和小窗时保留原生视频视图，暂停状态下换 TextureView 会丢失最后一帧。
  final videoKey = GlobalKey();
  Timer? sleep;
  bool fullscreen = tvMode,
      offline = false,
      loading = true,
      playingNext = false;
  bool pip = false;
  String error = '', warning = '';
  int line = 0, index = 0, epoch = 0, lastSaved = -1, lastAnchor = -1;
  int resume = 0;
  Uri? online;
  Json get prefs => lib.config(film);
  List<Episode> get episodes =>
      line >= film.lines.length ? [] : film.lines[line];
  bool get hasCurrent =>
      index < episodes.length && episodes[index].url.isNotEmpty;
  String get label => episodes.isEmpty
      ? film.title
      : '${film.title} · ${episodeName(film, line, index)}';
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    if (Platform.isAndroid) {
      NativePlayer.channel.setMethodCallHandler(onPipCommand);
    }
    final seed = widget.initial;
    final saved = lib.programs[seed.key];
    film = saved != null ? Film.read(saved) : seed;
    final rec = lib.history[film.key];
    line = widget.line ?? rec?['line'] ?? 0;
    index = widget.index ?? rec?['index'] ?? 0;
    if (line == rec?['line'] && index == rec?['index']) {
      resume = rec['position'];
    }
    if (hasCurrent) {
      open(line, index, from: resume);
    }
    refresh();
  }

  Future<void> refresh() async {
    try {
      final detail = await lib.api.detail(film);
      if (!mounted) return;
      final needOpen = !hasCurrent;
      final importing = film.data.containsKey('originalLines');
      final unavailable = q.jobs.values.where((j) => j.film == film.key).any(
          (j) =>
              j.line >= detail.lines.length ||
              j.index >= detail.lines[j.line].length ||
              !importing &&
                  detail.lines[j.line][j.index].name !=
                      film.lines[j.line][j.index].name);
      if (unavailable ||
          !needOpen &&
              (line >= detail.lines.length ||
                  index >= detail.lines[line].length ||
                  !importing &&
                      detail.lines[line][index].name != episodes[index].name)) {
        throw StateError('来源的剧集顺序有变化，已保留本地选集');
      }
      final changed =
          !needOpen && detail.lines[line][index].url != episodes[index].url;
      setState(() {
        film = detail;
        warning = '';
      });
      if (needOpen || changed && error.isNotEmpty) {
        final l = line.clamp(0, film.lines.length - 1);
        open(l, index.clamp(0, film.lines[l].length - 1), from: resume);
      }
    } catch (e) {
      if (!mounted) return;
      setState(() {
        if (!hasCurrent) {
          error = errorLabel(e);
          loading = false;
          if (film.lines.isNotEmpty) {
            line = line.clamp(0, film.lines.length - 1);
            index = index.clamp(0, episodes.length - 1);
          }
        } else {
          warning = '选集刷新失败，保留本地列表';
        }
      });
    }
  }

  Future<void> open(int l, int i,
      {int from = 0, bool forceOnline = false}) async {
    final token = ++epoch;
    final old = controller;
    if (old != null) {
      save();
      old.removeListener(tick);
      controller = null;
    }
    setState(() {
      line = l;
      index = i;
      resume = from;
      loading = true;
      error = '';
      online = null;
      offline = false;
      lastSaved = -1;
      lastAnchor = -1;
      playingNext = false;
    });
    await old?.close();
    if (!mounted || token != epoch) return;
    final job = q.lookup(film, l, i);
    final url = episodes[i].url;
    final hlsUrl = url.toLowerCase().contains('.m3u8');
    final filtering = lib.data['filter'] != false && hlsUrl;
    final accelerate = Platform.isAndroid && q.unmetered && hlsUrl;
    for (final (cached, session) in [
      if (!forceOnline && job?.done == true) (true, false),
      if (filtering || accelerate) (false, true),
      (false, false)
    ]) {
      NativePlayer? next;
      try {
        q.setStreaming(!cached, buffering: !cached);
        final uri = cached ? await q.local(job) : await mediaUrl(url);
        if (!mounted || token != epoch) return;
        if (uri == null) continue;
        next = NativePlayer(uri,
            original: cached && job?.original == true,
            hls: cached && job?.originalHls == true,
            filter: session && filtering,
            allowReadAhead: session && accelerate ? () => q.unmetered : null,
            sharp: lib.data['sharp'] != false && q.unmetered,
            compatible: lib.data['software'] == true);
        await next
            .initialize(startSeconds: from)
            .timeout(const Duration(seconds: 20));
        if (!mounted || token != epoch) {
          await next.close();
          return;
        }
        if (from > 0) {
          if (from >= next.value.duration.inSeconds &&
              next.value.duration > Duration.zero) {
            await next.seekTo(Duration.zero);
          } else if (!Platform.isAndroid) {
            await next.seekTo(Duration(seconds: from));
          }
        }
        await next.setPlaybackSpeed((prefs['speed'] as num? ?? 1).toDouble());
        if (!mounted || token != epoch) {
          await next.close();
          return;
        }
        await next.play();
        if (!mounted || token != epoch) {
          await next.close();
          return;
        }
        controller = next;
        next.addListener(tick);
        if (Platform.isAndroid && next.pip) pictureInPicture(updateOnly: true);
        setState(() {
          loading = false;
          offline = cached;
          online = cached ? null : uri;
        });
        tick();
        return;
      } catch (e) {
        await next?.close();
        if (!mounted || token != epoch) return;
        if (session) continue;
        if (cached) {
          setState(() => warning = '缓存无法打开，正在尝试在线播放');
          continue;
        }
        if (episodes[i].url != url) {
          await open(l, i, from: from, forceOnline: true);
          return;
        }
        q.setStreaming(false);
        setState(() {
          loading = false;
          error = e is PlatformException ? '无法播放，请重试或切换线路' : errorLabel(e);
        });
      }
    }
  }

  void save() {
    final v = controller?.value;
    if (v == null || !v.isInitialized) return;
    lib.remember(film, line, index, v.position.inSeconds, v.duration.inSeconds);
  }

  void tick() {
    final c = controller;
    if (c == null || playingNext) return;
    final v = c.value;
    final speed = (prefs['speed'] as num?) ?? 1;
    q.setStreaming(
        !offline &&
            !v.hasError &&
            !v.isCompleted &&
            (v.isPlaying || v.isBuffering),
        bufferedMs: (c.bufferedMs / speed).floor(),
        buffering: v.isBuffering,
        bufferedToEnd: v.duration > Duration.zero &&
            v.position.inMilliseconds + c.bufferedMs >=
                v.duration.inMilliseconds - 250);
    if (Platform.isAndroid && pip != c.pip) setState(() => pip = c.pip);
    if (v.hasError) {
      if (error.isEmpty) {
        setState(() {
          resume = v.position.inSeconds;
          error = '播放中断，请重试或切换线路';
        });
      }
      return;
    }
    final pos = v.position.inSeconds, duration = v.duration.inSeconds;
    if (duration <= 0) return;
    final intro = prefs['intro'] ?? 0, outro = prefs['outro'] ?? 0;
    if (lastSaved == -1 && pos < intro && intro < duration) {
      c.seekTo(Duration(seconds: intro));
    }
    if (lastSaved < 0 ||
        (pos - lastSaved).abs() >= 8 ||
        !v.isPlaying && lastSaved != pos) {
      lastSaved = pos;
      save();
    }
    final anchor = index + (pos * 2 >= duration ? 1 : 0);
    if (prefs['auto'] == true && lastAnchor != anchor) {
      lastAnchor = anchor;
      q.enqueue(film, line, autoWindow(index, episodes.length, pos, duration),
          auto: true);
    }
    if ((v.isCompleted ||
            (outro > 0 && outro < duration && pos >= duration - outro)) &&
        lib.autoplay &&
        index + 1 < episodes.length) {
      playingNext = true;
      open(line, index + 1);
    }
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.paused ||
        state == AppLifecycleState.inactive) save();
  }

  Future<void> onPipCommand(MethodCall call) async {
    if (call.method != 'pipEpisode' || call.arguments['id'] != controller?.id) {
      return;
    }
    final to = index + (call.arguments['step'] as int);
    if (to >= 0 && to < episodes.length) await open(line, to);
  }

  void pictureInPicture({bool updateOnly = false}) {
    controller?.action(context, updateOnly ? 'pipUpdate' : 'pip',
        args: {'previous': index > 0, 'next': index + 1 < episodes.length});
  }

  void full() {
    setState(() => fullscreen = !fullscreen);
    applyVideoLayout(fullscreen);
  }

  void applyVideoLayout(bool expanded) {
    if (!tvMode) {
      SystemChrome.setPreferredOrientations(expanded
          ? const [
              DeviceOrientation.landscapeLeft,
              DeviceOrientation.landscapeRight
            ]
          : const []);
    }
    SystemChrome.setEnabledSystemUIMode(
        expanded ? SystemUiMode.immersiveSticky : SystemUiMode.edgeToEdge);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    if (Platform.isAndroid) NativePlayer.channel.setMethodCallHandler(null);
    epoch++;
    sleep?.cancel();
    save();
    controller?.removeListener(tick);
    controller?.close();
    final downloads = q;
    if (downloads.streaming) {
      scheduleMicrotask(() => downloads.setStreaming(false));
    }
    if (fullscreen) applyVideoLayout(false);
    super.dispose();
  }

  Future<void> options() async {
    await showModalBottomSheet<void>(
        context: context,
        useSafeArea: true,
        showDragHandle: true,
        builder: (ctx) => StatefulBuilder(builder: (ctx, change) {
              Widget step(String title, String key) => ListTile(
                  title: Text(title),
                  trailing: Row(mainAxisSize: MainAxisSize.min, children: [
                    IconButton(
                        onPressed: () => change(() =>
                            prefs[key] = ((prefs[key] ?? 0) - 5).clamp(0, 600)),
                        icon: const Icon(Icons.remove_circle_outline)),
                    Text('${prefs[key] ?? 0} 秒'),
                    IconButton(
                        onPressed: () => change(() =>
                            prefs[key] = ((prefs[key] ?? 0) + 5).clamp(0, 600)),
                        icon: const Icon(Icons.add_circle_outline))
                  ]));
              return SafeArea(
                  child: ListView(
                      shrinkWrap: true,
                      padding: const EdgeInsets.symmetric(horizontal: 16),
                      children: [
                    const Text('播放设置', style: heading),
                    if (controller case final active?) ...[
                      Wrap(spacing: 8, children: [
                        ActionChip(
                            label: const Text('字幕与音轨'),
                            avatar: const Icon(Icons.subtitles_outlined),
                            onPressed: () {
                              Navigator.pop(ctx);
                              active.selectTrack(context);
                            }),
                        ActionChip(
                            label: const Text('截图'),
                            avatar: const Icon(Icons.camera_alt_outlined),
                            onPressed: () {
                              Navigator.pop(ctx);
                              active.action(context, 'capture');
                            }),
                        ActionChip(
                            label: const Text('画中画'),
                            avatar: const Icon(Icons.picture_in_picture_alt),
                            onPressed: () {
                              Navigator.pop(ctx);
                              pictureInPicture();
                            }),
                      ]),
                    ],
                    for (final option in [
                      ('sharp', 'Wi-Fi 优先高清'),
                      ('filter', '广告过滤'),
                      if (Platform.isAndroid) ('software', '兼容解码（花屏时尝试）')
                    ])
                      SwitchListTile(
                          title: Text(option.$2),
                          value: lib.data[option.$1] ?? option.$1 != 'software',
                          onChanged: (v) {
                            lib.data[option.$1] = v;
                            Navigator.pop(ctx);
                            if (episodes.isNotEmpty) {
                              open(line, index,
                                  from: controller?.value.position.inSeconds ??
                                      resume);
                            }
                          }),
                    const SizedBox(height: 8),
                    Wrap(spacing: 6, children: [
                      for (final speed in speeds)
                        ChoiceChip(
                            label: Text('$speed×'),
                            selected: (prefs['speed'] ?? 1) == speed,
                            onSelected: (_) {
                              change(() => prefs['speed'] = speed);
                              controller?.setPlaybackSpeed(speed);
                            })
                    ]),
                    SwitchListTile(
                        title: const Text('铺满画面'),
                        value: prefs['fill'] == true,
                        onChanged: (v) {
                          change(() => prefs['fill'] = v);
                          setState(() {});
                        }),
                    SwitchListTile(
                        title: const Text('自动连播'),
                        value: lib.autoplay,
                        onChanged: (v) =>
                            change(() => lib.data['autoplay'] = v)),
                    step('跳过片头', 'intro'),
                    step('跳过片尾', 'outro'),
                    const ListTile(title: Text('定时暂停')),
                    Wrap(spacing: 7, children: [
                      for (final t in [0, 15, 30, 60, 90])
                        ActionChip(
                            label: Text(t == 0 ? '取消' : '$t 分钟'),
                            onPressed: () {
                              sleep?.cancel();
                              if (t > 0) {
                                sleep = Timer(Duration(minutes: t),
                                    () => controller?.pause());
                              }
                              Navigator.pop(ctx);
                              message(context, t == 0 ? '已取消定时' : '$t 分钟后暂停');
                            })
                    ]),
                    const SizedBox(height: 14)
                  ]));
            }));
    lib.commit();
  }

  void retry() {
    if (!hasCurrent) {
      setState(() {
        loading = true;
        error = '';
      });
      refresh();
    } else {
      open(line, index, from: resume, forceOnline: offline);
    }
  }

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final landscape = size.aspectRatio > 1.18;
    final wide = size.width >= 760 && size.height >= 500;
    final screen = VideoSurface(
        key: videoKey,
        onPip: pictureInPicture,
        controller: controller,
        title: film.title,
        episode:
            !hasCurrent ? '第 ${index + 1} 集' : episodeName(film, line, index),
        fullscreen: fullscreen,
        expand: prefs['fill'] == true,
        loading: loading,
        error: error,
        retry: retry,
        toggleFull: full,
        options: options,
        cast: controller == null || !hasCurrent
            ? null
            : () =>
                castSheet(context, controller!, label, episodes[index], online),
        previous: index > 0 ? () => open(line, index - 1) : null,
        next: index + 1 < episodes.length ? () => open(line, index + 1) : null);
    return PopScope(
        canPop: !fullscreen,
        onPopInvokedWithResult: (popped, _) {
          if (!popped && fullscreen) full();
        },
        child: Scaffold(
            backgroundColor: Colors.black,
            body: SafeArea(child: LayoutBuilder(builder: (_, c) {
              if (fullscreen || pip) return screen;
              if (landscape && wide) {
                return Row(children: [
                  Expanded(child: screen),
                  SizedBox(
                      width: (c.maxWidth * .34).clamp(308, 450),
                      child: details())
                ]);
              }
              if (landscape && c.maxHeight < 500) return screen;
              return Column(children: [
                SizedBox(
                    height: (c.maxWidth * 9 / 16).clamp(0, c.maxHeight * .55),
                    child: screen),
                Expanded(child: details())
              ]);
            }))));
  }

  Widget tool(IconData icon, String label, VoidCallback action) => Expanded(
      child: InkWell(
          borderRadius: BorderRadius.circular(12),
          onTap: action,
          child: Padding(
              padding: const EdgeInsets.symmetric(vertical: 9),
              child: Column(children: [
                Icon(icon, size: 23),
                const SizedBox(height: 5),
                FittedBox(child: Text(label, style: small))
              ]))));

  static const speeds = [0.75, 1.0, 1.25, 1.5, 2.0];

  Future<void> speedPicker() async {
    final speed = await showModalBottomSheet<double>(
        context: context,
        useSafeArea: true,
        builder: (ctx) => SafeArea(
                child: ListView(shrinkWrap: true, children: [
              const ListTile(title: Text('播放倍速', style: heading)),
              for (final speed in speeds)
                ListTile(
                    title: Text('$speed×'),
                    selected: (prefs['speed'] ?? 1) == speed,
                    trailing: (prefs['speed'] ?? 1) == speed
                        ? const Icon(Icons.check)
                        : null,
                    onTap: () => Navigator.pop(ctx, speed))
            ])));
    if (!mounted || speed == null) return;
    prefs['speed'] = speed;
    lib.commit();
    controller?.setPlaybackSpeed(speed);
  }

  Widget details() {
    final config = prefs;
    return ColoredBox(
        color: Theme.of(context).scaffoldBackgroundColor,
        child: ListView(
            padding: const EdgeInsets.fromLTRB(16, 16, 16, 42),
            children: [
              Row(children: [
                Expanded(child: Text(film.title, style: heading)),
                if (film.intro.isNotEmpty)
                  TextButton.icon(
                      onPressed: () => showModalBottomSheet<void>(
                          context: context,
                          useSafeArea: true,
                          builder: (_) => SafeArea(
                                  child: ListView(
                                      shrinkWrap: true,
                                      padding: const EdgeInsets.fromLTRB(
                                          22, 0, 22, 28),
                                      children: [
                                    Text(film.title, style: heading),
                                    const SizedBox(height: 14),
                                    Text(film.intro,
                                        style: const TextStyle(height: 1.7))
                                  ]))),
                      icon: const Icon(Icons.info_outline, size: 18),
                      label: const Text('简介'))
              ]),
              const SizedBox(height: 6),
              Text(
                  [
                    film.source,
                    film.info,
                    if (offline) '本地缓存',
                    if (episodes.isNotEmpty) episodeName(film, line, index)
                  ].where((s) => s.isNotEmpty).join(' · '),
                  style: small),
              if (warning.isNotEmpty)
                TextButton.icon(
                    onPressed: refresh,
                    icon: const Icon(Icons.refresh),
                    label: Text(warning)),
              const SizedBox(height: 12),
              Row(children: [
                tool(
                    lib.saved.containsKey(film.key)
                        ? Icons.favorite
                        : Icons.favorite_border,
                    lib.saved.containsKey(film.key) ? '已收藏' : '收藏',
                    () => setState(() => lib.favorite(film))),
                if (episodes.isNotEmpty)
                  tool(Icons.download_outlined, '缓存',
                      () => chooseDownloads(context, q, film, line, index)),
                tool(Icons.speed, '倍速', speedPicker),
                if (controller case final active?)
                  tool(Icons.subtitles_outlined, '字幕',
                      () => active.selectTrack(context)),
                if (controller != null)
                  tool(Icons.picture_in_picture_alt_outlined, '画中画',
                      pictureInPicture),
                tool(Icons.tune, '设置', options),
              ]),
              const Divider(height: 24),
              if (episodes.isNotEmpty) ...[
                SwitchListTile.adaptive(
                    contentPadding: EdgeInsets.zero,
                    title: Text(config['auto'] == true ? '自动缓存已开启' : '自动缓存已关闭',
                        style: TextStyle(
                            color: config['auto'] == true
                                ? Theme.of(context).colorScheme.primary
                                : Theme.of(context)
                                    .colorScheme
                                    .onSurfaceVariant)),
                    subtitle: const Text('优先下一集，向后最多 100 集', style: small),
                    value: config['auto'] == true,
                    onChanged: (v) {
                      setState(() => config['auto'] = v);
                      lib.commit();
                      lastAnchor = -1;
                      if (v) {
                        tick();
                      } else {
                        q.cancelAuto(film);
                      }
                    }),
                if (film.lines.length > 1)
                  SingleChildScrollView(
                      scrollDirection: Axis.horizontal,
                      child: Row(children: [
                        for (int l = 0; l < film.lines.length; l++)
                          Padding(
                              padding: const EdgeInsets.only(right: 8),
                              child: ChoiceChip(
                                  label: Text('线路 ${l + 1}'),
                                  selected: line == l,
                                  onSelected: (_) {
                                    if (l != line) {
                                      open(
                                          l,
                                          index.clamp(
                                              0, film.lines[l].length - 1),
                                          from: controller
                                                  ?.value.position.inSeconds ??
                                              resume);
                                    }
                                  }))
                      ])),
                EpisodeGrid(film, line, index, q, (i) => open(line, i))
              ],
            ]));
  }
}
