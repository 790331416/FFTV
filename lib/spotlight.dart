import 'package:flutter/material.dart';
import 'catalog.dart';
import 'library.dart';

class Spotlight extends StatelessWidget {
  final Library library;
  final Film? featured;
  final ValueChanged<Film> onResume, onDiscover;
  const Spotlight(this.library, this.featured,
      {required this.onResume, required this.onDiscover, super.key});
  @override
  Widget build(BuildContext context) => ListenableBuilder(
      listenable: library,
      builder: (_, __) {
        final film = library.recent.firstOrNull ?? featured;
        if (film == null) return const SizedBox.shrink();
        final fallback = Image.asset('assets/discovery.png',
            fit: BoxFit.cover,
            alignment: const Alignment(.45, -.32),
            excludeFromSemantics: true);
        final record = library.history[film.key];
        final int duration = record?['duration'] ?? 0,
            position = record?['position'] ?? 0;
        final info = record == null
            ? [film.info, film.note].where((s) => s.isNotEmpty).join('  ·  ')
            : '第 ${record["index"] + 1} 集   ·   ${timeText(position)} / ${timeText(duration)}';
        final wide = MediaQuery.sizeOf(context).width >= 720;
        return Padding(
            padding: const EdgeInsets.only(top: 16),
            child: Material(
                color: const Color(0xff0a2039),
                borderRadius: BorderRadius.circular(18),
                clipBehavior: Clip.antiAlias,
                child: Stack(children: [
                  Positioned.fill(
                      child: webUrl(film.cover)
                          ? Image.network(film.cover,
                              headers: {
                                'User-Agent': agent,
                                if (film.source == '豆瓣')
                                  'Referer': 'https://movie.douban.com/'
                              },
                              alignment: const Alignment(0, -.48),
                              fit: BoxFit.cover,
                              errorBuilder: (_, __, ___) => fallback)
                          : fallback),
                  const Positioned.fill(
                      child: DecoratedBox(
                          decoration: BoxDecoration(
                              gradient: LinearGradient(colors: [
                    Color(0xff07172a),
                    Color(0xb00a1b2e),
                    Color(0x08081724)
                  ], stops: [
                    0,
                    .45,
                    1
                  ])))),
                  Material(
                      color: Colors.transparent,
                      child: InkWell(
                          onTap: () => record == null
                              ? onDiscover(film)
                              : onResume(film),
                          focusColor: Colors.blue.withOpacity(.3),
                          child: Container(
                              width: double.infinity,
                              alignment: Alignment.centerLeft,
                              constraints: BoxConstraints(
                                  minHeight: tvMode && wide
                                      ? 292
                                      : wide
                                          ? 230
                                          : 166),
                              padding: EdgeInsets.all(wide ? 28 : 18),
                              child: Column(
                                  mainAxisSize: MainAxisSize.min,
                                  crossAxisAlignment: CrossAxisAlignment.start,
                                  children: [
                                    Text(record == null ? '今日推荐' : '继续观看',
                                        style: const TextStyle(
                                            color: Color(0xffc6e6ff),
                                            fontWeight: FontWeight.w600,
                                            fontSize: 13)),
                                    const SizedBox(height: 6),
                                    Text(film.title,
                                        maxLines: 1,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                            color: Colors.white,
                                            fontSize: wide ? 34 : 24,
                                            fontWeight: FontWeight.w800)),
                                    if (info.isNotEmpty)
                                      Text(info,
                                          maxLines: 1,
                                          overflow: TextOverflow.ellipsis,
                                          style: const TextStyle(
                                              color: Colors.white,
                                              fontSize: 13)),
                                    const SizedBox(height: 14),
                                    bannerAction(record != null)
                                  ])))),
                  if (duration > 0)
                    Positioned(
                        left: 0,
                        right: 0,
                        bottom: 0,
                        child: LinearProgressIndicator(
                            value: position / duration,
                            minHeight: 3,
                            color: const Color(0xff55ceff),
                            backgroundColor: Colors.white24))
                ])));
      });
  Widget bannerAction(bool resume) => DecoratedBox(
      decoration: BoxDecoration(
          color: const Color(0xff0865ed),
          borderRadius: BorderRadius.circular(11)),
      child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 9),
          child: Row(mainAxisSize: MainAxisSize.min, children: [
            const Icon(Icons.play_arrow_rounded, color: Colors.white, size: 20),
            Text(!resume ? ' 查看影片' : ' 继续播放',
                style: const TextStyle(
                    color: Colors.white, fontWeight: FontWeight.w700))
          ])));
}
