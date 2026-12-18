import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';

class EpisodeGrid extends StatefulWidget {
  final Film film;
  final int line, current;
  final Downloads queue;
  final ValueChanged<int> choose;
  final Set<int>? selected;
  const EpisodeGrid(this.film, this.line, this.current, this.queue, this.choose,
      {this.selected, super.key});
  @override
  State<EpisodeGrid> createState() => _EpisodeGridState();
}

class _EpisodeGridState extends State<EpisodeGrid> {
  final tabs = ScrollController();
  bool reverse = false;
  int page = 0;
  int get count => widget.film.lines[widget.line].length;
  int get pages => (count + 39) ~/ 40;
  @override
  void initState() {
    super.initState();
    focus();
  }

  @override
  void didUpdateWidget(EpisodeGrid old) {
    super.didUpdateWidget(old);
    if (old.current != widget.current ||
        old.line != widget.line ||
        page >= pages) focus();
  }

  void focus() {
    page = (widget.current ~/ 40).clamp(0, pages - 1);
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || !tabs.hasClients) return;
      final p = reverse ? pages - 1 - page : page;
      tabs.jumpTo((p * 102.0 - tabs.position.viewportDimension / 2 + 50)
          .clamp(0, tabs.position.maxScrollExtent));
    });
  }

  @override
  void dispose() {
    tabs.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final start = 40 * page, end = (start + 40).clamp(0, count);
    final selected = widget.selected;
    final colors = Theme.of(context).colorScheme;
    return Column(children: [
      episodeHeader(),
      if (pages > 1)
        SizedBox(
            height: 46,
            child: ListView.builder(
                controller: tabs,
                scrollDirection: Axis.horizontal,
                itemExtent: 102,
                itemCount: pages,
                itemBuilder: (_, j) {
                  final n = reverse ? pages - 1 - j : j;
                  return Padding(
                      padding: const EdgeInsets.only(right: 6),
                      child: ChoiceChip(
                          showCheckmark: false,
                          labelPadding: EdgeInsets.zero,
                          label: FittedBox(
                              child: Text(
                                  '${n * 40 + 1}–${((n + 1) * 40).clamp(0, count)}')),
                          selected: page == n,
                          onSelected: (_) => setState(() => page = n)));
                })),
      const SizedBox(height: 8),
      ListenableBuilder(
          listenable: widget.queue,
          builder: (_, __) => LayoutBuilder(builder: (_, c) {
                final columns =
                    (c.maxWidth / (tvMode ? 82 : 68)).round().clamp(3, 10);
                return GridView.builder(
                    shrinkWrap: true,
                    physics: const NeverScrollableScrollPhysics(),
                    padding: EdgeInsets.zero,
                    itemCount: end - start,
                    gridDelegate: SliverGridDelegateWithFixedCrossAxisCount(
                        crossAxisCount: columns,
                        mainAxisExtent: tvMode ? 58 : 48,
                        mainAxisSpacing: 7,
                        crossAxisSpacing: 7),
                    itemBuilder: (_, p) {
                      final i = reverse ? end - 1 - p : start + p;
                      final name = episodeName(widget.film, widget.line, i);
                      final active =
                          selected?.contains(i) ?? (i == widget.current);
                      final job =
                          widget.queue.lookup(widget.film, widget.line, i);
                      final downloaded = job?.done == true;
                      return Material(
                          color:
                              active ? colors.primary : colors.surfaceContainer,
                          borderRadius: BorderRadius.circular(10),
                          clipBehavior: Clip.antiAlias,
                          child: InkWell(
                              focusColor:
                                  tvMode ? const Color(0xff3577c6) : null,
                              onTap: widget.film.lines[widget.line][i].url
                                          .isEmpty ||
                                      selected != null && downloaded
                                  ? null
                                  : () => widget.choose(i),
                              child: Stack(children: [
                                Center(
                                    child: Padding(
                                        padding: const EdgeInsets.symmetric(
                                            horizontal: 6),
                                        child: Text(
                                            name.replaceFirstMapped(
                                                RegExp(r'^第\s*(\d+)\s*集$'),
                                                (m) => m[1]!),
                                            maxLines: 1,
                                            overflow: TextOverflow.ellipsis,
                                            style: TextStyle(
                                                fontWeight: FontWeight.w600,
                                                color: active
                                                    ? colors.onPrimary
                                                    : colors.onSurface)))),
                                if (job != null)
                                  Positioned(
                                      right: 2,
                                      bottom: 1,
                                      child: Icon(
                                          downloaded
                                              ? Icons.check_circle
                                              : job.error.isEmpty
                                                  ? Icons.download
                                                  : Icons.error_outline,
                                          size: 12,
                                          color: active
                                              ? colors.onPrimary
                                              : downloaded
                                                  ? const Color(0xff00855b)
                                                  : Colors.orange)),
                              ])));
                    });
              })),
    ]);
  }

  Widget episodeHeader() => Row(children: [
        Flexible(
            flex: 4,
            child: FittedBox(
                fit: BoxFit.scaleDown,
                child: Text('选集  ·  $count', style: heading))),
        const Spacer(),
        if (widget.selected == null) ...[
          const Text('连播', style: small),
          ListenableBuilder(
              listenable: widget.queue.lib,
              builder: (_, __) => Switch.adaptive(
                  value: widget.queue.lib.autoplay,
                  onChanged: (value) {
                    widget.queue.lib.data['autoplay'] = value;
                    widget.queue.lib.commit();
                  })),
        ],
        TextButton.icon(
            onPressed: () => setState(() {
                  reverse = !reverse;
                  focus();
                }),
            icon: const Icon(Icons.swap_vert, size: 18),
            label: Text(reverse ? '正序' : '倒序'))
      ]);
}

Future<void> chooseDownloads(BuildContext context, Downloads queue, Film film,
    int line, int current) async {
  final selected = <int>{};
  await showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      useSafeArea: true,
      showDragHandle: true,
      builder: (ctx) => StatefulBuilder(builder: (ctx, update) {
            final episodes = film.lines[line];
            bool canSelect(int i) =>
                episodes[i].url.isNotEmpty &&
                queue.lookup(film, line, i)?.done != true;
            void selectRange(int from, int to) => update(() {
                  for (int i = from; i <= to; i++) {
                    if (canSelect(i)) selected.add(i);
                  }
                });
            return SafeArea(
                child: SizedBox(
                    height: MediaQuery.sizeOf(ctx).height * .72,
                    child: Padding(
                        padding: const EdgeInsets.symmetric(horizontal: 16),
                        child: Column(children: [
                          Row(children: [
                            Expanded(
                                child: Text(film.title,
                                    style: heading,
                                    maxLines: 1,
                                    overflow: TextOverflow.ellipsis)),
                            TextButton(
                                onPressed: () => selected.isEmpty
                                    ? selectRange(0, episodes.length - 1)
                                    : update(selected.clear),
                                child: Text(selected.isEmpty ? '全选' : '清空'))
                          ]),
                          if (episodes.length > 1)
                            Align(
                                alignment: Alignment.centerLeft,
                                child: TextButton.icon(
                                    onPressed: () async {
                                      final range =
                                          await showDialog<(int, int)>(
                                              context: ctx,
                                              builder: (_) => EpisodeRange(
                                                  episodes.length, current));
                                      if (range != null && ctx.mounted) {
                                        selectRange(range.$1, range.$2);
                                      }
                                    },
                                    icon:
                                        const Icon(Icons.format_list_numbered),
                                    label: const Text('按范围选择'))),
                          Expanded(
                              child: SingleChildScrollView(
                                  child: EpisodeGrid(
                                      film,
                                      line,
                                      current,
                                      queue,
                                      (i) => update(() {
                                            if (!selected.add(i)) {
                                              selected.remove(i);
                                            }
                                          }),
                                      selected: selected))),
                          Padding(
                              padding: const EdgeInsets.symmetric(vertical: 10),
                              child: FilledButton.icon(
                                  onPressed: selected.isEmpty
                                      ? null
                                      : () {
                                          queue.enqueue(film, line,
                                              selected.toList()..sort());
                                          Navigator.pop(ctx);
                                          message(context,
                                              '已加入下载队列，共 ${selected.length} 集');
                                        },
                                  icon: const Icon(Icons.download),
                                  label: Text('缓存选中 ${selected.length} 集'))),
                        ]))));
          }));
}

class EpisodeRange extends StatefulWidget {
  final int count, current;
  const EpisodeRange(this.count, this.current, {super.key});
  @override
  State<EpisodeRange> createState() => _EpisodeRangeState();
}

class _EpisodeRangeState extends State<EpisodeRange> {
  late String first = '${widget.current + 1}', last = '${widget.count}';
  String? error;
  void submit() {
    final start = int.tryParse(first), end = int.tryParse(last);
    if (start == null ||
        end == null ||
        start < 1 ||
        end > widget.count ||
        start > end) {
      setState(() => error = '请输入 1 到 ${widget.count} 之间的集数，结束集不能小于起始集');
      return;
    }
    Navigator.pop(context, (start - 1, end - 1));
  }

  @override
  Widget build(BuildContext context) => AlertDialog(
          title: const Text('按范围选择'),
          scrollable: true,
          content: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text('共 ${widget.count} 集，将跳过已缓存和不可用的剧集。'),
                const SizedBox(height: 16),
                Row(children: [
                  Expanded(
                      child: TextFormField(
                          initialValue: first,
                          keyboardType: TextInputType.number,
                          textInputAction: TextInputAction.next,
                          decoration: const InputDecoration(labelText: '起始集'),
                          onChanged: (s) => first = s)),
                  const SizedBox(width: 10),
                  Expanded(
                      child: TextFormField(
                          initialValue: last,
                          keyboardType: TextInputType.number,
                          decoration: const InputDecoration(labelText: '结束集'),
                          onChanged: (s) => last = s,
                          onFieldSubmitted: (_) => submit()))
                ]),
                if (error != null)
                  Text(error!,
                      style:
                          TextStyle(color: Theme.of(context).colorScheme.error))
              ]),
          actions: [
            TextButton(
                onPressed: () => Navigator.pop(context),
                child: const Text('取消')),
            FilledButton(onPressed: submit, child: const Text('选中'))
          ]);
}
