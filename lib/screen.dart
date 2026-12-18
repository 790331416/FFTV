import 'dart:async';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:video_player/video_player.dart';
import 'library.dart';
import 'native_player.dart';

class VideoSurface extends StatefulWidget {
  final NativePlayer? controller;
  final String title, episode, error;
  final bool fullscreen, expand, loading;
  final VoidCallback toggleFull, retry, options;
  final VoidCallback? previous, next, cast;
  const VideoSurface(
      {super.key,
      required this.controller,
      required this.title,
      required this.episode,
      required this.error,
      required this.loading,
      required this.fullscreen,
      required this.expand,
      required this.toggleFull,
      required this.retry,
      required this.options,
      required this.previous,
      required this.next,
      this.cast});
  @override
  State<VideoSurface> createState() => _VideoSurfaceState();
}

class _VideoSurfaceState extends State<VideoSurface> {
  bool visible = true;
  Timer? hide;
  double? target;
  @override
  void initState() {
    super.initState();
    reveal();
  }

  @override
  void didUpdateWidget(VideoSurface old) {
    super.didUpdateWidget(old);
    if (widget.controller != old.controller) {
      target = null;
      reveal();
    }
  }

  @override
  void dispose() {
    hide?.cancel();
    super.dispose();
  }

  void reveal() {
    hide?.cancel();
    visible = true;
    hide = Timer(const Duration(seconds: 3), () {
      if (mounted &&
          widget.controller?.value.isPlaying == true &&
          target == null) setState(() => visible = false);
    });
  }

  void toggle() {
    final c = widget.controller;
    if (c == null) return;
    if (c.value.isPlaying) {
      c.pause();
    } else {
      c.play();
    }
    setState(reveal);
  }

  void seek(int delta) {
    final c = widget.controller!;
    c.seekTo(Duration(
        seconds: (c.value.position.inSeconds + delta)
            .clamp(0, c.value.duration.inSeconds)));
    setState(reveal);
  }

  @override
  Widget build(BuildContext context) {
    final c = widget.controller;
    return Focus(
        autofocus: tvMode,
        onKeyEvent: remote,
        child: LayoutBuilder(builder: (_, bounds) {
          final compact = bounds.maxHeight < 192;
          final controls = (visible || c == null || widget.error.isNotEmpty) &&
              c?.pip != true;
          return Stack(fit: StackFit.expand, children: [
            if (c != null) ...picture(c, controls),
            if (c != null)
              GestureDetector(
                  behavior: HitTestBehavior.opaque,
                  onTapUp: (tap) {
                    final p = tap.localPosition;
                    if ((p.dx - bounds.maxWidth / 2).abs() <= 34 &&
                        (p.dy - bounds.maxHeight / 2).abs() <= 34) {
                      toggle();
                      return;
                    }
                    setState(() {
                      if (visible) {
                        visible = false;
                      } else {
                        reveal();
                      }
                    });
                  },
                  onDoubleTapDown: (e) =>
                      seek(e.localPosition.dx < bounds.maxWidth / 2 ? -10 : 10),
                  onDoubleTap: () {}),
            if (controls)
              const IgnorePointer(
                  child: DecoratedBox(
                      decoration: BoxDecoration(
                          gradient: LinearGradient(
                              begin: Alignment.topCenter,
                              end: Alignment.bottomCenter,
                              colors: [
                    Colors.black87,
                    Colors.transparent,
                    Colors.transparent,
                    Colors.black87
                  ],
                              stops: [
                    0,
                    .36,
                    .58,
                    1
                  ])))),
            if (controls)
              Positioned(
                  left: 0,
                  right: 0,
                  top: 0,
                  child: Row(children: [
                    IconButton(
                        tooltip: '返回',
                        onPressed: widget.fullscreen
                            ? widget.toggleFull
                            : () => Navigator.maybePop(context),
                        icon: const Icon(Icons.arrow_back_ios_new, size: 19)),
                    Expanded(
                        child: Row(children: [
                      Flexible(
                          child: Text(widget.title,
                              overflow: TextOverflow.ellipsis,
                              maxLines: 1,
                              style: const TextStyle(
                                  fontSize: 14, fontWeight: FontWeight.w600))),
                      if (widget.episode.isNotEmpty)
                        ConstrainedBox(
                            constraints:
                                BoxConstraints(maxWidth: bounds.maxWidth * .25),
                            child: Text(' · ${widget.episode}',
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: const TextStyle(
                                    color: Color(0xff4bd9f4), fontSize: 13)))
                    ])),
                    if (Platform.isIOS && c != null)
                      const SizedBox.square(
                          dimension: 44,
                          child: UiKitView(viewType: 'fftv/airplay'))
                    else if (widget.cast != null)
                      IconButton(
                          onPressed: widget.cast,
                          icon: const Icon(Icons.cast),
                          tooltip: '投屏'),
                    IconButton(
                        onPressed: widget.options,
                        icon: const Icon(Icons.more_horiz),
                        tooltip: '播放设置')
                  ])),
            if (widget.error.isNotEmpty)
              Center(
                  child: TextButton.icon(
                      onPressed: widget.retry,
                      icon: const Icon(Icons.refresh),
                      label: Text('${widget.error} · 重试',
                          textAlign: TextAlign.center)))
            else if (widget.loading)
              const Center(child: CircularProgressIndicator())
            else if (c != null)
              playbackControls(c, controls, compact, bounds)
          ]);
        }));
  }

  KeyEventResult remote(FocusNode node, KeyEvent event) {
    final c = widget.controller;

    if (c == null || event is KeyUpEvent) return KeyEventResult.ignored;
    final k = event.logicalKey;
    final direct = node.hasPrimaryFocus || !visible;
    if (k == LogicalKeyboardKey.mediaPlayPause ||
        (direct &&
            (k == LogicalKeyboardKey.select ||
                k == LogicalKeyboardKey.enter ||
                k == LogicalKeyboardKey.space))) {
      if (event is KeyDownEvent) toggle();
    } else if (k == LogicalKeyboardKey.mediaPlay) {
      c.play();
    } else if (k == LogicalKeyboardKey.mediaPause) {
      c.pause();
    } else if (k == LogicalKeyboardKey.mediaFastForward ||
        (direct && k == LogicalKeyboardKey.arrowRight)) {
      seek(10);
    } else if (k == LogicalKeyboardKey.mediaRewind ||
        (direct && k == LogicalKeyboardKey.arrowLeft)) {
      seek(-10);
    } else if (k == LogicalKeyboardKey.mediaTrackNext) {
      widget.next?.call();
    } else if (k == LogicalKeyboardKey.mediaTrackPrevious) {
      widget.previous?.call();
    } else if (!visible &&
        (k == LogicalKeyboardKey.arrowDown ||
            k == LogicalKeyboardKey.arrowUp)) {
      setState(reveal);
    } else {
      return KeyEventResult.ignored;
    }
    return KeyEventResult.handled;
  }

  List<Widget> picture(NativePlayer c, bool controls) => [
        IgnorePointer(child: ClipRect(child: LayoutBuilder(builder: (_, area) {
          final size = c.value.size;
          final sx = area.maxWidth / size.width,
              sy = area.maxHeight / size.height;
          final scale = (sx > sy) == widget.expand ? sx : sy;
          return OverflowBox(
              minWidth: 0,
              minHeight: 0,
              maxWidth: double.infinity,
              maxHeight: double.infinity,
              child: SizedBox.fromSize(size: size * scale, child: c.view()));
        }))),
        Positioned(
            left: 12,
            right: 12,
            bottom: controls ? 50 : 14,
            child: IgnorePointer(
                child: ValueListenableBuilder(
                    valueListenable: c,
                    builder: (_, v, __) => v.caption.text.isEmpty
                        ? const SizedBox.shrink()
                        : Text(v.caption.text,
                            textAlign: TextAlign.center,
                            style: const TextStyle(
                                color: Colors.white,
                                fontSize: 17,
                                backgroundColor: Colors.black54))))),
      ];
  Widget playbackControls(
          NativePlayer c, bool controls, bool compact, BoxConstraints bounds) =>
      ValueListenableBuilder<VideoPlayerValue>(
          valueListenable: c,
          builder: (_, v, __) {
            if (!controls) {
              return v.isBuffering
                  ? const Center(
                      child: IgnorePointer(child: CircularProgressIndicator()))
                  : const SizedBox.shrink();
            }
            final duration = v.duration.inSeconds;
            final pos = target?.round() ?? v.position.inSeconds;
            return Stack(children: [
              Center(
                  child: Row(mainAxisSize: MainAxisSize.min, children: [
                if (bounds.maxWidth >= 315)
                  IconButton(
                      onPressed: widget.previous,
                      tooltip: '上一集',
                      icon: const Icon(Icons.skip_previous_rounded)),
                IconButton(
                    onPressed: () => seek(-10),
                    tooltip: '快退 10 秒',
                    icon: const Icon(Icons.replay_10_rounded)),
                IconButton.filled(
                    onPressed: toggle,
                    tooltip: v.isPlaying ? '暂停' : '播放',
                    iconSize: compact ? 24 : 32,
                    icon: Icon(v.isPlaying
                        ? Icons.pause_rounded
                        : Icons.play_arrow_rounded)),
                IconButton(
                    onPressed: () => seek(10),
                    tooltip: '快进 10 秒',
                    icon: const Icon(Icons.forward_10_rounded)),
                if (bounds.maxWidth >= 315)
                  IconButton(
                      onPressed: widget.next,
                      tooltip: '下一集',
                      icon: const Icon(Icons.skip_next_rounded))
              ])),
              Positioned(
                  bottom: 0,
                  left: 10,
                  right: 0,
                  child: Row(children: [
                    Text(timeText(pos), style: const TextStyle(fontSize: 11)),
                    Expanded(
                        child: Slider(
                            min: 0,
                            max: duration.toDouble(),
                            value: pos.clamp(0, duration).toDouble(),
                            onChanged: (x) => setState(() => target = x),
                            onChangeEnd: (x) {
                              c.seekTo(Duration(seconds: x.round()));
                              setState(() {
                                target = null;
                                reveal();
                              });
                            })),
                    Text(timeText(duration),
                        style: const TextStyle(fontSize: 11)),
                    IconButton(
                        tooltip: widget.fullscreen ? '退出全屏' : '全屏',
                        onPressed: widget.toggleFull,
                        icon: Icon(widget.fullscreen
                            ? Icons.fullscreen_exit
                            : Icons.fullscreen))
                  ])),
              if (v.isBuffering)
                const Positioned(
                    bottom: 0,
                    left: 0,
                    right: 0,
                    child: LinearProgressIndicator(minHeight: 2))
            ]);
          });
}
