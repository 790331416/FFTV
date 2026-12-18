import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'episodes.dart';
import 'offline.dart';
import 'library.dart';

Future<void> showFilmDetails(
    BuildContext context, Downloads queue, Film film) async {
  final library = queue.lib;
  final saved = library.programs[film.key];
  final initial = saved == null ? film : Film.read(saved);
  final detail = initial.lines.isNotEmpty
      ? Future.value(initial)
      : library.api.detail(film);
  await showModalBottomSheet<void>(
      context: context,
      useSafeArea: true,
      isScrollControlled: true,
      builder: (ctx) => FractionallySizedBox(
          heightFactor: .84,
          child: SafeArea(
              child: FutureBuilder<Film>(
                  future: detail,
                  initialData: initial,
                  builder: (_, snapshot) {
                    final data = snapshot.data ?? initial;
                    final history = library.history[data.key];
                    final line = history?['line'] ?? 0;
                    final current = history?['index'] ?? 0;
                    final available =
                        line < data.lines.length && data.lines[line].isNotEmpty;
                    void start([int? index]) {
                      Navigator.pop(ctx);
                      play(context, queue, data, line: line, index: index);
                    }

                    return ListView(
                        padding: const EdgeInsets.fromLTRB(20, 0, 20, 24),
                        children: [
                          Row(children: [
                            const Expanded(child: Text('影片详情', style: heading)),
                            IconButton(
                                tooltip: '关闭',
                                onPressed: () => Navigator.pop(ctx),
                                icon: const Icon(Icons.close))
                          ]),
                          Row(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Poster(data, width: 88, height: 126),
                                const SizedBox(width: 16),
                                Expanded(
                                    child: Column(
                                        crossAxisAlignment:
                                            CrossAxisAlignment.start,
                                        children: [
                                      Text(data.title, style: heading),
                                      const SizedBox(height: 8),
                                      Text(
                                          [data.info, data.note, data.source]
                                              .where((s) => s.isNotEmpty)
                                              .join(' · '),
                                          style: small),
                                      ListenableBuilder(
                                          listenable: library,
                                          builder: (_, __) {
                                            final isSaved = library.saved
                                                .containsKey(data.key);
                                            return TextButton.icon(
                                                onPressed: () =>
                                                    library.favorite(data),
                                                icon: Icon(isSaved
                                                    ? Icons.favorite
                                                    : Icons.favorite_outline),
                                                label: Text(
                                                    isSaved ? '已收藏' : '收藏'));
                                          })
                                    ]))
                              ]),
                          const SizedBox(height: 18),
                          FilledButton.icon(
                              onPressed: () => start(),
                              icon: const Icon(Icons.play_arrow_rounded),
                              label: Text(history == null
                                  ? '立即播放'
                                  : '继续播放 · ${episodeName(data, line, current, spaced: true)}')),
                          if (data.intro.isNotEmpty)
                            Padding(
                                padding:
                                    const EdgeInsets.symmetric(vertical: 18),
                                child: Text(data.intro,
                                    style: const TextStyle(height: 1.65))),
                          if (snapshot.connectionState ==
                              ConnectionState.waiting)
                            const LinearProgressIndicator(),
                          if (snapshot.hasError)
                            Padding(
                                padding: const EdgeInsets.all(12),
                                child: Text(errorLabel(snapshot.error!))),
                          if (available)
                            EpisodeGrid(
                                data, line, current, queue, (i) => start(i))
                        ]);
                  }))));
}
