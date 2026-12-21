import 'dart:async';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:video_player/video_player.dart' show VideoPlayerValue, Caption;
import 'catalog.dart';
import 'common.dart';
import 'playlist.dart';
import 'subtitles.dart';

class NativePlayer extends ValueNotifier<VideoPlayerValue> {
  static const channel = MethodChannel('com.ffvideo.fftv/player');
  static int sequence = 0;
  final int id = ++sequence;
  final Uri url;
  final bool sharp, compatible, original, hls, filter;
  final playlist = PlaylistSession();
  final bool Function()? allowReadAhead;
  int bufferedMs = 0;
  NativePlayer(this.url,
      {required this.sharp,
      required this.compatible,
      this.original = false,
      this.hls = false,
      this.allowReadAhead,
      this.filter = false})
      : super(const VideoPlayerValue.uninitialized());
  bool closed = false, polling = false;
  Timer? timer;
  ExternalSubtitles? external;
  bool pip = false;
  Future<T?> call<T>(String method, [Map<String, dynamic> args = const {}]) =>
      channel.invokeMethod<T>(method, {'id': id, ...args});
  Future<void> initialize({int startSeconds = 0}) async {
    final useSession = url.path.toLowerCase().endsWith('.m3u8') &&
        (filter || allowReadAhead != null);
    final playUrl = useSession
        ? await playlist.start(url,
            filter: filter, allowReadAhead: allowReadAhead)
        : url;
    await call('create', {
      'url': playUrl.toString(),
      'original': original,
      'startMs': startSeconds * 1000,
      'online': !original && webUrl(url.toString()) && url.host != '127.0.0.1',
      'hls': hls || url.path.toLowerCase().endsWith('.m3u8'),
      'sharp': sharp,
      'software': compatible,
      'agent': agent
    });
    while (!closed && !value.isInitialized) {
      await status();
      if (value.hasError) throw StateError(value.errorDescription!);
      if (!value.isInitialized) {
        await Future<void>.delayed(const Duration(milliseconds: 100));
      }
    }
    if (!closed) {
      timer =
          Timer.periodic(const Duration(milliseconds: 280), (_) => status());
    }
  }

  Future<void> status() async {
    if (polling || closed) return;
    polling = true;
    try {
      final state = await call<Map>('state');
      if (closed || state == null) return;
      final problem = state['error'] as String?;
      if (problem != null && problem.isNotEmpty) {
        value = value.copyWith(errorDescription: problem);
        return;
      }
      final wasPip = pip;
      final oldBuffer = bufferedMs;
      bufferedMs = (state['bufferedMs'] as num?)?.toInt() ?? 0;
      pip = state['pip'] == true;
      final subtitle =
          external?.at(state['position']) ?? state['subtitle'] ?? '';
      final w = (state['width'] as num).toDouble(),
          h = (state['height'] as num).toDouble();
      final updated = VideoPlayerValue(
          duration: Duration(milliseconds: state['duration']),
          position: Duration(milliseconds: state['position']),
          size: w > 0 && h > 0 ? Size(w, h) : const Size(16, 9),
          isInitialized: state['ready'] == true,
          isPlaying: state['playing'] == true,
          isBuffering: state['buffering'] == true,
          isCompleted: state['ended'] == true,
          caption: Caption(
              text: subtitle,
              number: 0,
              start: Duration.zero,
              end: Duration.zero));
      // 暂停时位置不变，ValueNotifier 会忽略相等的播放状态，但窗口仍需切换布局。
      if ((wasPip != pip || oldBuffer != bufferedMs) && updated == value) {
        notifyListeners();
      } else {
        value = updated;
      }
    } on PlatformException catch (e) {
      if (!closed) {
        value = value.copyWith(errorDescription: e.message ?? '播放失败');
      }
    } finally {
      polling = false;
    }
  }

  Future<void> pause() => call<void>('pause');
  Future<void> play() => call<void>('play');
  Future<void> seekTo(Duration to) =>
      call<void>('seek', {'position': to.inMilliseconds});

  Future<void> setPlaybackSpeed(double rate) =>
      call<void>('speed', {'speed': rate});
  Future<void> close() async {
    if (closed) return;
    closed = true;
    timer?.cancel();
    playlist.close();
    await call('dispose');
    super.dispose();
  }

  Future<void> action(BuildContext ctx, String name,
      {Map<String, dynamic> args = const {}}) async {
    try {
      await call(name, args);
      if (name == 'capture' && ctx.mounted) message(ctx, '截图已保存到相册');
    } on PlatformException catch (e) {
      if (ctx.mounted) message(ctx, e.message ?? '设备不支持此功能');
    }
  }

  Future<void> importSubtitles(BuildContext context) async {
    try {
      final selected = await ExternalSubtitles.pick();
      if (selected == null || closed) return;
      await call('select', {'kind': 'text', 'track': -1});
      external = selected;
      if (context.mounted) message(context, '已加载外挂字幕，仅本集生效');
    } on FormatException {
      if (context.mounted) message(context, '无法解析，请选择 UTF-8 编码的 SRT 或 VTT 字幕');
    } on PlatformException catch (e) {
      if (context.mounted) message(context, e.message ?? '无法读取字幕');
    }
  }

  Future<void> selectTrack(BuildContext context) async {
    final tracks = await call<List>('tracks') ?? [];
    if (!context.mounted) return;
    await showModalBottomSheet<void>(
        context: context,
        showDragHandle: true,
        builder: (ctx) => SafeArea(
                child: ListView(shrinkWrap: true, children: [
              const ListTile(title: Text('字幕与音轨', style: heading)),
              ListTile(
                  leading: const Icon(Icons.attach_file),
                  title: const Text('加载外挂字幕'),
                  subtitle: Text(external == null
                      ? 'SRT / VTT · UTF-8 · 最大 4 MB'
                      : '已启用 · 点击更换'),
                  onTap: () {
                    Navigator.pop(ctx);
                    importSubtitles(context);
                  }),
              for (final kind in ['text', 'audio']) ...[
                ListTile(
                    leading: Icon(kind == 'text'
                        ? Icons.subtitles_outlined
                        : Icons.audiotrack),
                    title: Text(kind == 'text' ? '字幕' : '音轨')),
                if (!tracks.any((item) => item['kind'] == kind))
                  const ListTile(title: Text('当前片源未提供可选轨道', style: small)),
                if (kind == 'text' &&
                    (external != null ||
                        tracks.any((item) => item['kind'] == kind)))
                  ListTile(
                      title: const Text('关闭字幕'),
                      onTap: () {
                        Navigator.pop(ctx);
                        external = null;
                        action(context, 'select',
                            args: {'kind': kind, 'track': -1});
                      }),
                for (final t in tracks.where((item) => item['kind'] == kind))
                  ListTile(
                      title: Text(t['label']),
                      trailing: t['selected'] == true
                          ? const Icon(Icons.check, color: accent)
                          : null,
                      onTap: () {
                        Navigator.pop(ctx);
                        if (kind == 'text') external = null;
                        action(context, 'select',
                            args: {'kind': kind, 'track': t['track']});
                      })
              ]
            ])));
  }

  Widget view() {
    final params = {'id': id};
    if (Platform.isIOS) {
      return UiKitView(
          viewType: 'fftv/video',
          creationParams: params,
          creationParamsCodec: const StandardMessageCodec());
    }
    return AndroidView(
        viewType: 'fftv/video',
        creationParams: params,
        creationParamsCodec: const StandardMessageCodec());
  }
}
