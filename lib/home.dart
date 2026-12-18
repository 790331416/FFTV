import 'dart:async';
import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';

class Home extends StatefulWidget {
  final Downloads q;
  final ValueChanged<int>? onTab;
  const Home(this.q, {super.key, this.onTab});
  @override
  State<Home> createState() => _HomeState();
}

class _HomeState extends State<Home> {
  bool movie = true, loading = true;
  String tag = '热门', error = '', provider = '';
  int generation = 0, page = 0;
  List<Film> items = [];
  Library get lib => widget.q.lib;
  @override
  void initState() {
    super.initState();
    load();
  }

  Future<void> load({bool more = false}) async {
    final gen = ++generation;
    final offset = more ? page + 1 : 0;
    setState(() {
      loading = true;
      error = '';
      if (!more) items = [];
    });
    var label = '豆瓣';
    try {
      List<Film> list;
      try {
        list = await lib.api
            .recommend(movie, tag, offset)
            .timeout(const Duration(seconds: 5));
        if (list.isEmpty) throw StateError('暂无内容');
      } catch (_) {
        if (!mounted || gen != generation) return;
        label = '最近更新';
        final batches = await Future.wait(lib.enabled.take(3).map((name) =>
            lib.api.query(name, page: offset + 1).catchError((_) => <Film>[])));
        final seen = <String>{};
        list =
            batches.expand((l) => l).where((f) => seen.add(f.title)).toList();
      }
      if (!mounted || gen != generation) return;
      if (list.isEmpty) throw StateError('暂时无法获取推荐，可直接搜索或查看下载');
      setState(() {
        items = list;
        page = offset;
        provider = label;
      });
    } catch (e) {
      if (mounted && gen == generation) setState(() => error = errorLabel(e));
    } finally {
      if (mounted && gen == generation) setState(() => loading = false);
    }
  }

  void search([String term = '']) => push(context, Search(widget.q, term));
  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final wide = size.width >= 720 && size.height >= 540;
    final tags = movie
        ? ['热门', '最新', '豆瓣高分', '经典', '华语', '动作', '科幻', '悬疑', '喜剧']
        : ['热门', '国产剧', '美剧', '韩剧', '日剧', '日本动画', '综艺', '纪录片'];
    return RefreshIndicator(
        onRefresh: load,
        child: CustomScrollView(
            physics: const AlwaysScrollableScrollPhysics(),
            slivers: [
              SliverPadding(
                  padding: EdgeInsets.fromLTRB(wide ? 26 : 16, 14, 16, 0),
                  sliver: SliverList.list(children: [
                    if (!wide)
                      Row(
                          mainAxisAlignment: MainAxisAlignment.spaceBetween,
                          children: [
                            IconButton(
                                tooltip: '观看历史',
                                onPressed: () => widget.onTab?.call(2),
                                icon: const Icon(Icons.history)),
                            IconButton(
                                tooltip: '追剧收藏',
                                onPressed: () => widget.onTab?.call(1),
                                icon: const Icon(Icons.favorite_border)),
                            const Flexible(
                                child: FittedBox(
                                    fit: BoxFit.scaleDown, child: Brand())),
                            IconButton(
                                tooltip: '缓存列表',
                                onPressed: () => widget.onTab?.call(3),
                                icon: const Icon(Icons.download_outlined)),
                            IconButton(
                                tooltip: '偏好设置',
                                onPressed: () => widget.onTab?.call(4),
                                icon: const Icon(Icons.settings_outlined)),
                          ]),
                    Row(children: [
                      Expanded(
                          child: InkWell(
                              autofocus: tvMode,
                              onTap: search,
                              borderRadius: BorderRadius.circular(24),
                              child: Container(
                                  padding: const EdgeInsets.symmetric(
                                      horizontal: 15, vertical: 12),
                                  decoration: BoxDecoration(
                                      color: panel,
                                      borderRadius: BorderRadius.circular(24)),
                                  child: const Row(children: [
                                    Icon(Icons.search, color: subtle),
                                    SizedBox(width: 8),
                                    Expanded(
                                        child: Text('搜索影片、剧集或演员',
                                            style: TextStyle(color: subtle),
                                            maxLines: 1,
                                            overflow: TextOverflow.ellipsis))
                                  ]))))
                    ]),
                    continueWatching(),
                    const SizedBox(height: 18),
                    Row(children: [
                      for (final m in [true, false])
                        TextButton(
                            onPressed: () {
                              movie = m;
                              tag = '热门';
                              load();
                            },
                            child: Text(m ? '电影' : '剧集',
                                style: heading.copyWith(
                                    color:
                                        movie == m ? Colors.white : subtle))),
                      const Spacer(),
                      TextButton.icon(
                          onPressed: loading ? null : () => load(more: true),
                          icon: const Icon(Icons.autorenew, size: 17),
                          label: const Text('换一批'))
                    ]),
                    SizedBox(
                        height: 48,
                        child: ListView.separated(
                            scrollDirection: Axis.horizontal,
                            itemCount: tags.length,
                            separatorBuilder: (_, __) =>
                                const SizedBox(width: 8),
                            itemBuilder: (_, i) => ChoiceChip(
                                showCheckmark: false,
                                label: Text(tags[i]),
                                selected: tag == tags[i],
                                onSelected: (_) {
                                  tag = tags[i];
                                  load();
                                }))),
                    if (provider == '最近更新' && !loading)
                      const Padding(
                          padding: EdgeInsets.only(top: 12),
                          child: Text('推荐暂不可用，以下为各来源最近更新', style: small)),
                    if (loading) const LinearProgressIndicator(minHeight: 2),
                    if (error.isNotEmpty) Blank(error, retry: load),
                  ])),
              posters(wide)
            ]));
  }

  Widget continueWatching() => ListenableBuilder(
      listenable: lib,
      builder: (_, __) {
        if (lib.history.isEmpty) {
          return const SizedBox.shrink();
        }
        final f = lib.recent.first;
        final rec = lib.history[f.key];
        final int duration = rec['duration'], pos = rec['position'];
        return Padding(
            padding: const EdgeInsets.only(top: 20),
            child: Material(
                color: panel,
                borderRadius: BorderRadius.circular(18),
                clipBehavior: Clip.antiAlias,
                child: InkWell(
                    onTap: () => play(context, widget.q, f),
                    child: Row(children: [
                      Poster(f, width: 90, height: 122),
                      const SizedBox(width: 16),
                      Expanded(
                          child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                            const Text('继续观看',
                                style: TextStyle(
                                    color: accent,
                                    fontSize: 12,
                                    fontWeight: FontWeight.bold)),
                            const SizedBox(height: 5),
                            Text(f.title,
                                style: heading,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis),
                            Text('第 ${rec["index"] + 1} 集  ·  ${timeText(pos)}',
                                style: small),
                            const SizedBox(height: 12),
                            LinearProgressIndicator(
                                value: duration > 0 ? pos / duration : 0,
                                minHeight: 3,
                                borderRadius: BorderRadius.circular(3))
                          ])),
                      const Padding(
                          padding: EdgeInsets.all(14),
                          child: Icon(Icons.play_circle_fill,
                              size: 38, color: accent))
                    ]))));
      });
  Widget posters(bool wide) => SliverPadding(
      padding: EdgeInsets.fromLTRB(wide ? 26 : 16, 14, 16, 36),
      sliver: SliverLayoutBuilder(builder: (context, c) {
        final cols = (c.crossAxisExtent / (tvMode ? 185 : 145))
            .round()
            .clamp(c.crossAxisExtent < 310 ? 2 : 3, 8);
        final h = (c.crossAxisExtent - 12 * (cols - 1)) / cols * 1.43 + 40;
        return SliverGrid.builder(
            gridDelegate: SliverGridDelegateWithFixedCrossAxisCount(
                crossAxisCount: cols,
                mainAxisExtent: h,
                crossAxisSpacing: 12,
                mainAxisSpacing: 12),
            itemCount: items.length,
            itemBuilder: (tileContext, i) {
              final f = items[i];
              return InkWell(
                  onFocusChange: (focused) {
                    if (focused && tvMode) {
                      Scrollable.ensureVisible(tileContext, alignment: 0.35);
                    }
                  },
                  onTap: () => f.source == '豆瓣'
                      ? search(f.title)
                      : play(context, widget.q, f),
                  child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Expanded(
                            child: Stack(fit: StackFit.expand, children: [
                          Poster(f),
                          if (f.note.isNotEmpty)
                            Positioned(
                                left: 0,
                                right: 0,
                                bottom: 0,
                                child: Container(
                                    padding:
                                        const EdgeInsets.fromLTRB(6, 20, 7, 6),
                                    decoration: const BoxDecoration(
                                        borderRadius: BorderRadius.vertical(
                                            bottom: Radius.circular(12)),
                                        gradient: LinearGradient(
                                            begin: Alignment.topCenter,
                                            end: Alignment.bottomCenter,
                                            colors: [
                                              Colors.transparent,
                                              Colors.black87
                                            ])),
                                    child: Text(f.note,
                                        textAlign: TextAlign.right,
                                        style: TextStyle(
                                            fontSize: 12,
                                            fontWeight: FontWeight.bold,
                                            color: f.source == '豆瓣'
                                                ? Colors.amber
                                                : Colors.white),
                                        maxLines: 1,
                                        overflow: TextOverflow.ellipsis)))
                        ])),
                        const SizedBox(height: 8),
                        Text(f.title,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style:
                                const TextStyle(fontWeight: FontWeight.w600)),
                      ]));
            });
      }));
}

class Search extends StatefulWidget {
  final Downloads q;
  final String initial;
  const Search(this.q, this.initial, {super.key});
  @override
  State<Search> createState() => _SearchState();
}

class _SearchState extends State<Search> {
  late final box = TextEditingController(text: widget.initial);
  final results = <String, List<Film>>{};
  final errors = <String, String>{};
  final busy = <String>{};
  String term = '', filter = '';
  int gen = 0;
  Library get lib => widget.q.lib;
  @override
  void initState() {
    super.initState();
    if (widget.initial.isNotEmpty) run(widget.initial);
  }

  @override
  void dispose() {
    box.dispose();
    super.dispose();
  }

  void run(String text) {
    if (text.trim().isEmpty) return;
    term = text.trim();
    box.text = term;
    gen++;
    filter = '';
    results.clear();
    errors.clear();
    busy.clear();
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) lib.search(term);
    });
    final available = lib.enabled.where((s) => !lib.api.cooling(s)).toList();
    for (final s in lib.enabled) {
      if (available.isNotEmpty && lib.api.cooling(s)) {
        errors[s] = '冷却中';
        continue;
      }
      query(s);
    }
  }

  Future<void> query(String name) async {
    final token = gen;
    setState(() {
      busy.add(name);
      errors.remove(name);
    });
    try {
      final list = await lib.api.query(name, term: term);
      if (mounted && gen == token) results[name] = list;
    } catch (e) {
      if (mounted && gen == token) errors[name] = errorLabel(e);
    } finally {
      if (mounted && gen == token) setState(() => busy.remove(name));
    }
  }

  @override
  Widget build(BuildContext context) {
    final all = results.entries
        .where((e) => filter.isEmpty || filter == e.key)
        .expand((e) => e.value)
        .toList();
    return Scaffold(
        appBar: AppBar(
            titleSpacing: 0,
            title: TextField(
                controller: box,
                autofocus: term.isEmpty,
                textInputAction: TextInputAction.search,
                onSubmitted: run,
                decoration: InputDecoration(
                    hintText: '输入片名',
                    isDense: true,
                    suffixIcon: IconButton(
                        icon: const Icon(Icons.clear),
                        onPressed: () {
                          box.clear();
                          setState(() {
                            term = '';
                            gen++;
                          });
                        }))),
            actions: [
              TextButton(
                  onPressed: () => run(box.text), child: const Text('搜索'))
            ]),
        body: SafeArea(
            child: Center(
                child: ConstrainedBox(
                    constraints: const BoxConstraints(maxWidth: 1060),
                    child: term.isEmpty
                        ? ListView(
                            padding: const EdgeInsets.all(20),
                            children: [
                                Row(children: [
                                  const Text('最近搜索', style: heading),
                                  const Spacer(),
                                  TextButton(
                                      onPressed: () {
                                        lib.data.remove('keywords');
                                        lib.commit();
                                        setState(() {});
                                      },
                                      child: const Text('清空'))
                                ]),
                                Wrap(spacing: 8, children: [
                                  for (final word in lib.keywords)
                                    ActionChip(
                                        label: Text(word),
                                        onPressed: () => run(word))
                                ])
                              ])
                        : Column(children: [
                            if (busy.isNotEmpty)
                              const LinearProgressIndicator(minHeight: 2),
                            SizedBox(
                                height: 60,
                                child: ListView(
                                    scrollDirection: Axis.horizontal,
                                    padding: const EdgeInsets.symmetric(
                                        horizontal: 12),
                                    children: [
                                      for (final s in ['', ...lib.enabled])
                                        Padding(
                                            padding:
                                                const EdgeInsets.only(right: 8),
                                            child: ChoiceChip(
                                                showCheckmark: false,
                                                selected: s == filter,
                                                label: Text(s.isEmpty
                                                    ? '全部'
                                                    : errors[s] != null
                                                        ? '$s · ${errors[s]} ↻'
                                                        : '$s ${busy.contains(s) ? "…" : results[s]?.length ?? 0}'),
                                                onSelected: (_) {
                                                  if (errors.containsKey(s)) {
                                                    lib.api.reset(s);
                                                    query(s);
                                                  } else {
                                                    setState(() => filter = s);
                                                  }
                                                }))
                                    ])),
                            Expanded(
                                child: all.isEmpty
                                    ? Blank(
                                        busy.isNotEmpty
                                            ? '正在搜索…'
                                            : '没有匹配结果，试试其他片名或来源',
                                        icon: Icons.search,
                                        retry: busy.isEmpty
                                            ? () => run(term)
                                            : null)
                                    : ListView.builder(
                                        padding: const EdgeInsets.symmetric(
                                            horizontal: 16),
                                        itemCount: all.length,
                                        itemBuilder: (_, i) {
                                          final f = all[i];
                                          return FilmRow(
                                              f,
                                              [f.info, f.note]
                                                  .where((s) => s.isNotEmpty)
                                                  .join('  '),
                                              () => play(context, widget.q, f));
                                        }))
                          ])))));
  }
}
