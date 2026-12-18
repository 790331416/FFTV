import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';
import 'episode_groups.dart';

class EpisodeGrid extends StatefulWidget {
  final Film film;
  final int line, current;
  final Downloads queue;
  final ValueChanged<int> choose;
  final Set<int>? selected;
  final void Function(List<int>, bool)? onGroup;
  final EpisodeGroups? groups;
  const EpisodeGrid(this.film, this.line, this.current, this.queue, this.choose,
      {this.selected, this.onGroup, this.groups, super.key});
  @override
  State<EpisodeGrid> createState() => _EpisodeGridState();
}

class _EpisodeGridState extends State<EpisodeGrid> {
  final tabs = ScrollController();
  bool reverse = false;
  int page = 0;
  int get count => widget.film.lines[widget.line].length;
  late EpisodeGroups groups;
  int get pages => groups.pages.length;
  void loadGroups() {
    groups = widget.groups ?? EpisodeGroups(widget.film.lines[widget.line]);
    focus();
  }

  @override
  void initState() {
    super.initState();
    loadGroups();
  }

  @override
  void didUpdateWidget(EpisodeGrid old) {
    super.didUpdateWidget(old);
    if (old.film != widget.film || old.line != widget.line) {
      loadGroups();
    } else if (old.current != widget.current) {
      focus();
    }
  }

  void focus() {
    page = groups.pages
        .indexWhere((g) => g.contains(widget.current))
        .clamp(0, pages - 1);
    centerTab();
  }

  void centerTab() {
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
    final indices = groups.pages[page];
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
                          label: FittedBox(child: Text(groups.labels[n])),
                          selected: page == n,
                          onSelected: (_) => setState(() => page = n)));
                })),
      if (widget.onGroup != null && selected != null)
        groupAction(indices, selected),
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
                    itemCount: indices.length,
                    gridDelegate: SliverGridDelegateWithFixedCrossAxisCount(
                        crossAxisCount: columns,
                        mainAxisExtent: tvMode ? 58 : 48,
                        mainAxisSpacing: 7,
                        crossAxisSpacing: 7),
                    itemBuilder: (_, p) {
                      final i = indices[reverse ? indices.length - 1 - p : p];
                      final name = episodeName(widget.film, widget.line, i,
                          compact: true);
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
                                        child: Text(name,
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

  Widget groupAction(List<int> indices, Set<int> selected) {
    final eligible = indices
        .where((i) =>
            widget.film.lines[widget.line][i].url.isNotEmpty &&
            widget.queue.lookup(widget.film, widget.line, i)?.done != true)
        .toList();
    final all = eligible.every(selected.contains);
    return Align(
        alignment: Alignment.centerLeft,
        child: TextButton.icon(
            onPressed:
                eligible.isEmpty ? null : () => widget.onGroup!(eligible, !all),
            icon: Icon(all ? Icons.check_box : Icons.select_all),
            label: Text(eligible.isEmpty
                ? '本组无可缓存剧集'
                : all
                    ? '取消本组选择'
                    : '选中本组 ${groups.labels[page]}')));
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
                  centerTab();
                }),
            icon: const Icon(Icons.swap_vert, size: 18),
            label: Text(reverse ? '正序' : '倒序'))
      ]);
}

Future<void> chooseDownloads(BuildContext context, Downloads queue, Film film,
    int line, int current) async {
  final selected = <int>{};
  final groups = EpisodeGroups(film.lines[line]);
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
            void selectIndices(Iterable<int> indices) =>
                update(() => selected.addAll(indices.where(canSelect)));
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
                                    ? selectIndices(episodes.asMap().keys)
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
                                                  groups.last,
                                                  groups.numbers[current].clamp(
                                                          1, groups.last) -
                                                      1));
                                      if (range != null && ctx.mounted) {
                                        selectIndices(groups.inRange(
                                            range.$1 + 1, range.$2 + 1));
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
                                      groups: groups,
                                      onGroup: (group, add) => update(() {
                                            if (add) {
                                              selected.addAll(group);
                                            } else {
                                              selected.removeAll(group);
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
