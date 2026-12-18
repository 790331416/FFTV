import 'package:flutter/material.dart';
import 'package:flutter/gestures.dart' show DragStartBehavior;
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';
import 'download_selection.dart';
import 'download_actions.dart';
import 'manage_downloads.dart';

Future<void> changeDownloadNetwork(
    BuildContext context, Downloads q, bool wifi) async {
  if (!wifi) {
    final agreed = await showDialog<bool>(
        context: context,
        builder: (ctx) => AlertDialog(
                title: const Text('允许使用移动流量下载？'),
                content: const Text('当前排队和自动缓存的剧集都可能使用流量。在线播放不受此开关影响。'),
                actions: [
                  TextButton(
                      onPressed: () => Navigator.pop(ctx, false),
                      child: const Text('取消')),
                  FilledButton(
                      onPressed: () => Navigator.pop(ctx, true),
                      child: const Text('允许下载'))
                ]));
    if (agreed != true) return;
  }
  q.wifiOnly(wifi);
}

class Settings extends StatelessWidget {
  final Downloads q;
  const Settings(this.q, {super.key});
  @override
  Widget build(BuildContext context) {
    final lib = q.lib;
    return Scaffold(
        appBar: AppBar(title: const Text('设置')),
        body: ListenableBuilder(
            listenable: lib,
            builder: (_, __) => Center(
                child: ConstrainedBox(
                    constraints: const BoxConstraints(maxWidth: 750),
                    child: ListView(
                        padding: const EdgeInsets.symmetric(horizontal: 12),
                        children: [
                          const ListTile(title: Text('外观与播放', style: heading)),
                          SwitchListTile.adaptive(
                              secondary: const Icon(Icons.dark_mode_outlined),
                              title: const Text('深色外观'),
                              value: lib.data['dark'] ?? tvMode,
                              onChanged: (v) {
                                lib.data['dark'] = v;
                                lib.commit();
                              }),
                          SwitchListTile.adaptive(
                              title: const Text(
                                  tvMode ? '仅 Wi-Fi 或有线网络下载' : '仅 Wi-Fi 下载'),
                              subtitle: const Text('切到移动网络时暂停下载，在线播放仍可使用流量。'),
                              value: lib.wifi,
                              onChanged: (v) =>
                                  changeDownloadNetwork(context, q, v)),
                          SwitchListTile.adaptive(
                              title: const Text('自动连播'),
                              value: lib.autoplay,
                              onChanged: (v) {
                                lib.data['autoplay'] = v;
                                lib.commit();
                              }),
                          const Divider(),
                          const ListTile(
                              title: Text('搜索来源', style: heading),
                              subtitle: Text('只搜索勾选的来源，历史和缓存仍按原来源打开。')),
                          for (final s in sources.keys)
                            CheckboxListTile(
                                title: Text(s),
                                subtitle: Text(Uri.parse(sources[s]!).host,
                                    style: small),
                                value: lib.enabled.contains(s),
                                onChanged: (v) {
                                  final names = lib.enabled;
                                  if (v == true) {
                                    names.add(s);
                                  } else {
                                    names.remove(s);
                                  }
                                  if (names.isEmpty) {
                                    message(context, '请保留至少一个来源');
                                    return;
                                  }
                                  lib.data['enabled'] = names;
                                  lib.commit();
                                }),
                          const Divider(),
                          const ListTile(
                              title: Text('FFTV Mobile'),
                              subtitle: Text('1.1.0  ·  数据保存在本机')),
                        ])))));
  }
}

class Shelf extends StatelessWidget {
  final Downloads q;
  final bool favorites;
  const Shelf(this.q, this.favorites, {super.key});
  @override
  Widget build(BuildContext context) {
    final lib = q.lib;
    return Scaffold(
        appBar: AppBar(title: Text(favorites ? '我的收藏' : '观看历史'), actions: [
          if (!favorites)
            ListenableBuilder(
                listenable: lib,
                builder: (_, __) => TextButton.icon(
                    icon: const Icon(Icons.delete_sweep_outlined),
                    label: const Text('清空'),
                    onPressed: lib.history.isEmpty
                        ? null
                        : () async {
                            if (await confirm(
                                context, '清空全部观看历史？', '会移除所有播放进度，保留收藏和下载文件。',
                                action: '清空')) {
                              lib.history.clear();
                              lib.commit();
                            }
                          }))
        ]),
        body: ListenableBuilder(
            listenable: lib,
            builder: (_, __) {
              final films = favorites ? lib.favorites : lib.recent;
              if (films.isEmpty) {
                return Blank(favorites ? '播放时点击收藏，影片会显示在这里' : '看过的影片会记录在这里',
                    icon: favorites ? Icons.bookmark_border : Icons.history);
              }
              return Center(
                  child: ConstrainedBox(
                      constraints: const BoxConstraints(maxWidth: 840),
                      child: ListView.builder(
                          padding: const EdgeInsets.symmetric(horizontal: 16),
                          itemCount: films.length,
                          itemBuilder: (_, i) {
                            final f = films[i];
                            final r = lib.history[f.key];
                            return FilmRow(
                                f,
                                r == null
                                    ? f.info
                                    : '${episodeName(f, r["line"] ?? 0, r["index"])}  ·  ${timeText(r["position"])} / ${timeText(r["duration"])}',
                                () => play(context, q, f),
                                trailing: IconButton(
                                    tooltip: '移除',
                                    icon: Icon(
                                        favorites
                                            ? Icons.bookmark_remove_outlined
                                            : Icons.close,
                                        color: Theme.of(context)
                                            .colorScheme
                                            .onSurfaceVariant),
                                    onPressed: () async {
                                      if (await confirm(
                                          context,
                                          '移除《${f.title}》？',
                                          '只移除此条${favorites ? "收藏" : "观看记录"}，保留下载文件。',
                                          action: '移除')) {
                                        (favorites ? lib.saved : lib.history)
                                            .remove(f.key);
                                        lib.commit();
                                      }
                                    }));
                          })));
            }));
  }
}

class DownloadList extends StatelessWidget {
  final Downloads q;
  const DownloadList(this.q, {super.key});

  String groupStatus(List<Job> jobs) {
    final completed = jobs.where((j) => j.done).length;
    final failed = jobs.where((j) => j.error.isNotEmpty).length;
    if (completed == jobs.length) return '全部完成  ·  共 $completed 集';
    final pending = jobs.where((j) => !j.done && j.error.isEmpty);
    return [
      '已完成 $completed / ${jobs.length} 集',
      if (failed > 0) '失败 $failed',
      if (pending.isNotEmpty)
        q.status(pending.contains(q.active) ? q.active! : pending.first),
    ].join('  ·  ');
  }

  @override
  Widget build(BuildContext context) => ListenableBuilder(
      listenable: q,
      builder: (_, __) {
        final groups = <String, List<Job>>{};
        for (final j in q.jobs.values) {
          groups.putIfAbsent(j.film, () => []).add(j);
        }
        return Scaffold(
            appBar: AppBar(
                title:
                    const FittedBox(fit: BoxFit.scaleDown, child: Text('我的下载')),
                actions: [
                  TextButton.icon(
                      onPressed: () => q.pauseAll(!q.paused),
                      icon: Icon(q.paused ? Icons.play_arrow : Icons.pause),
                      label: Text(q.paused ? '全部继续' : '全部暂停')),
                  if (groups.isNotEmpty)
                    TextButton(
                        onPressed: () => push(context, ManageDownloads(q)),
                        child: const Text('管理')),
                ]),
            body: Center(
                child: ConstrainedBox(
                    constraints: const BoxConstraints(maxWidth: 840),
                    child:
                        ListView(padding: const EdgeInsets.all(16), children: [
                      SwitchListTile.adaptive(
                          contentPadding: EdgeInsets.zero,
                          title: const Text(
                              tvMode ? '仅 Wi-Fi 或有线网络下载' : '仅 Wi-Fi 下载'),
                          value: q.lib.wifi,
                          onChanged: (v) =>
                              changeDownloadNetwork(context, q, v)),
                      if (groups.isNotEmpty)
                        Padding(
                            padding: const EdgeInsets.symmetric(vertical: 12),
                            child: Text(
                                '共 ${groups.length} 部  ·  已完成 ${q.jobs.values.where((j) => j.done).length} / ${q.jobs.length} 集',
                                style: heading)),
                      if (groups.isEmpty)
                        const Blank('在播放页选择「缓存选集」即可下载',
                            icon: Icons.download_for_offline_outlined),
                      if (q.active case final j?)
                        ListTile(
                            contentPadding: EdgeInsets.zero,
                            title: Text(
                                '${q.film(j).title} · ${episodeName(q.film(j), j.line, j.index)}'),
                            subtitle:
                                LinearProgressIndicator(value: j.progress),
                            trailing: Text(q.status(j), style: small),
                            onTap: () =>
                                push(context, DownloadGroup(q, j.film))),
                      for (final g in groups.values) downloadCard(context, g)
                    ]))));
      });

  Widget downloadCard(BuildContext context, List<Job> jobs) {
    final colors = Theme.of(context).colorScheme;
    final film = q.film(jobs.first);
    void open({bool manage = false}) =>
        push(context, DownloadGroup(q, film.key, manage: manage));
    return Card(
        margin: const EdgeInsets.only(top: 14),
        elevation: 0,
        clipBehavior: Clip.antiAlias,
        color: colors.surfaceContainer,
        child: Column(children: [
          Padding(
              padding: const EdgeInsets.fromLTRB(10, 4, 10, 3),
              child: FilmRow(film, groupStatus(jobs), open)),
          Divider(
              height: 1,
              indent: 14,
              endIndent: 14,
              color: colors.outlineVariant),
          Row(children: [
            Expanded(
                child: TextButton.icon(
                    onPressed: open,
                    icon: const Icon(Icons.format_list_bulleted_rounded,
                        size: 19),
                    label: const Text('查看剧集'))),
            SizedBox(
                height: 18,
                child: VerticalDivider(width: 1, color: colors.outlineVariant)),
            Expanded(
                child: TextButton.icon(
                    onPressed: () => open(manage: true),
                    style:
                        TextButton.styleFrom(foregroundColor: colors.onSurface),
                    icon: const Icon(Icons.checklist_rounded, size: 20),
                    label: const Text('选集删除')))
          ])
        ]));
  }
}

class DownloadGroup extends StatefulWidget {
  final Downloads q;
  final String keyName;
  final bool manage;
  const DownloadGroup(this.q, this.keyName, {super.key, this.manage = false});
  @override
  State<DownloadGroup> createState() => _DownloadGroupState();
}

class _DownloadGroupState extends State<DownloadGroup> {
  final selection = <Job>{};
  late bool editing = widget.manage;
  int? anchor;
  Set<Job> initial = {};
  final scroll = ScrollController();
  static const rowHeight = 66.0;
  @override
  void dispose() {
    scroll.dispose();
    super.dispose();
  }

  void toggle(Job j) => setState(() {
        if (!selection.add(j)) selection.remove(j);
      });
  @override
  Widget build(BuildContext context) {
    final q = widget.q;
    return ListenableBuilder(
        listenable: q,
        builder: (_, __) {
          final rows = q.jobs.values
              .where((j) => j.film == widget.keyName)
              .toList()
            ..sort((a, b) => a.index.compareTo(b.index));
          final film = Film.read(q.lib.programs[widget.keyName]);
          final mixed = rows.any((j) => j.line != rows.first.line);
          return PopScope(
              canPop: !editing,
              onPopInvokedWithResult: (popped, _) {
                if (!popped && editing) endSelection();
              },
              child: Scaffold(
                  appBar: AppBar(
                      title: Text(
                          editing
                              ? '管理下载'
                              : MediaQuery.sizeOf(context).height >= 465
                                  ? '缓存剧集'
                                  : film.title,
                          maxLines: 1,
                          overflow: TextOverflow.ellipsis),
                      leading: editing
                          ? IconButton(
                              tooltip: '退出选择',
                              icon: const Icon(Icons.close_rounded),
                              onPressed: endSelection)
                          : null,
                      actions: [
                        if (rows.isNotEmpty)
                          TextButton(
                              onPressed: editing
                                  ? endSelection
                                  : () => setState(() => editing = true),
                              child: Text(editing ? '完成' : '选集删除'))
                      ]),
                  bottomNavigationBar: editing && rows.isNotEmpty
                      ? DownloadActions(
                          count: selection.length,
                          total: rows.length,
                          selectAll: () => setState(() {
                                if (selection.length == rows.length) {
                                  selection.clear();
                                } else {
                                  selection.addAll(rows);
                                }
                              }),
                          remove: () => removeSelected(rows, film))
                      : null,
                  body: rows.isEmpty
                      ? const Blank('本剧已无下载任务')
                      : SafeArea(
                          child: Center(
                              child: ConstrainedBox(
                                  constraints:
                                      const BoxConstraints(maxWidth: 800),
                                  child: Column(children: [
                                    if (MediaQuery.sizeOf(context).height >=
                                        465)
                                      SelectionHeader(film, rows, mixed,
                                          editing: editing),
                                    Expanded(
                                        child: episodeList(rows, film, mixed))
                                  ]))))));
        });
  }

  void endSelection() => setState(() {
        editing = false;
        selection.clear();
      });

  Future<void> removeSelected(List<Job> rows, Film film) async {
    final chosen = rows.where(selection.contains).toList();
    if (chosen.isEmpty) return;
    if (await confirmDownloadRemoval(context, film, chosen, rows.length)) {
      try {
        await widget.q.remove(chosen);
        if (mounted) endSelection();
      } on Exception {
        if (!mounted) return;
        endSelection();
        message(context, '部分下载未能删除，请检查后重试');
      }
    }
  }

  Widget episodeList(List<Job> rows, Film film, bool mixed) {
    return LayoutBuilder(
        builder: (_, bounds) => Stack(children: [
              ListView.builder(
                  controller: scroll,
                  itemExtent: rowHeight,
                  itemCount: rows.length,
                  itemBuilder: (_, i) => editing
                      ? SelectableEpisode(
                          job: rows[i],
                          queue: widget.q,
                          film: film,
                          mixed: mixed,
                          selected: selection.contains(rows[i]),
                          onTap: () => toggle(rows[i]))
                      : episodeTile(rows[i], film, mixed)),
              if (editing)
                Positioned(
                    top: 0,
                    bottom: 0,
                    left: 0,
                    width: bounds.maxWidth * .42,
                    child: ExcludeSemantics(
                        child: GestureDetector(
                            behavior: HitTestBehavior.opaque,
                            dragStartBehavior: DragStartBehavior.down,
                            onTapUp: (e) => toggle(
                                rows[rowAt(e.localPosition.dy, rows.length)]),
                            onVerticalDragStart: (e) {
                              initial = Set.of(selection);
                              anchor = rowAt(e.localPosition.dy, rows.length);
                              toggle(rows[anchor!]);
                            },
                            onVerticalDragUpdate: (e) =>
                                extendSelection(rows, e.localPosition.dy))))
            ]));
  }

  int rowAt(double y, int count) =>
      ((y + scroll.offset) / rowHeight).floor().clamp(0, count - 1);

  void extendSelection(List<Job> rows, double y) {
    final start = anchor!;
    if (y < 36 || y > scroll.position.viewportDimension - 36) {
      scroll.jumpTo((scroll.offset + (y < 36 ? -15 : 15))
          .clamp(0, scroll.position.maxScrollExtent));
    }
    final end = rowAt(y, rows.length);
    final range = rows.getRange(
        start < end ? start : end, (start > end ? start : end) + 1);
    setState(() {
      selection
        ..clear()
        ..addAll(initial);
      if (initial.contains(rows[start])) {
        selection.removeAll(range);
      } else {
        selection.addAll(range);
      }
    });
  }

  Widget episodeTile(Job j, Film film, bool mixed) {
    final q = widget.q;
    final colors = Theme.of(context).colorScheme;
    final name = episodeName(film, j.line, j.index);
    final active = q.active == j && !j.paused && !q.paused;
    return ListTile(
        dense: true,
        shape:
            Border(bottom: BorderSide(color: colors.outlineVariant, width: .7)),
        leading: Icon(
            j.done
                ? Icons.play_circle_fill
                : active
                    ? Icons.downloading
                    : j.error.isNotEmpty
                        ? Icons.error_outline
                        : Icons.schedule_rounded,
            color: j.done || active
                ? colors.primary
                : j.error.isNotEmpty
                    ? colors.error
                    : colors.onSurfaceVariant),
        title: Text(mixed ? '$name  ·  线路 ${j.line + 1}' : name,
            style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600),
            maxLines: 1,
            overflow: TextOverflow.ellipsis),
        subtitle: active
            ? Row(children: [
                Text(q.status(j), style: small.copyWith(color: colors.primary)),
                const SizedBox(width: 12),
                Flexible(
                    child: ConstrainedBox(
                        constraints: const BoxConstraints(maxWidth: 95),
                        child: LinearProgressIndicator(
                            value: j.progress,
                            minHeight: 4,
                            borderRadius: BorderRadius.circular(4))))
              ])
            : Text(q.status(j),
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
                style: TextStyle(
                    color: j.error.isEmpty
                        ? Theme.of(context).colorScheme.onSurfaceVariant
                        : Theme.of(context).colorScheme.error)),
        trailing: j.done
            ? null
            : IconButton(
                tooltip: j.error.isNotEmpty
                    ? '重试'
                    : j.paused
                        ? '继续'
                        : '暂停',
                onPressed: () => q.change(j, j.error.isEmpty && !j.paused),
                icon: Icon(j.error.isNotEmpty
                    ? Icons.refresh
                    : j.paused
                        ? Icons.play_arrow
                        : Icons.pause)),
        onLongPress: () => setState(() {
              editing = true;
              selection.add(j);
            }),
        onTap: j.done
            ? () => play(context, q, film, line: j.line, index: j.index)
            : j.error.isNotEmpty
                ? () => showDialog<void>(
                    context: context,
                    builder: (ctx) => AlertDialog(
                            title: Text(
                                '${episodeName(film, j.line, j.index)}下载失败'),
                            content: Text(q.status(j)),
                            actions: [
                              TextButton(
                                  onPressed: () => Navigator.pop(ctx),
                                  child: const Text('关闭')),
                              FilledButton(
                                  onPressed: () {
                                    Navigator.pop(ctx);
                                    q.change(j, false);
                                  },
                                  child: const Text('重试'))
                            ]))
                : null);
  }
}
