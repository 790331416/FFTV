import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';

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
                          SwitchListTile(
                              title: const Text(
                                  tvMode ? '仅 Wi-Fi 或有线网络下载' : '仅 Wi-Fi 下载'),
                              subtitle: const Text('切到移动网络时暂停下载，在线播放仍可使用流量。'),
                              value: lib.wifi,
                              onChanged: q.wifiOnly),
                          SwitchListTile(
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
        appBar: AppBar(title: Text(favorites ? '我的收藏' : '观看历史')),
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
                                    : '第 ${r["index"] + 1} 集  ·  ${timeText(r["position"])} / ${timeText(r["duration"])}',
                                () => play(context, q, f),
                                trailing: IconButton(
                                    tooltip: '移除',
                                    icon: Icon(
                                        favorites
                                            ? Icons.bookmark_remove_outlined
                                            : Icons.close,
                                        color: subtle),
                                    onPressed: () async {
                                      if (await confirm(
                                          context,
                                          '移除《${f.title}》？',
                                          '只移除此条${favorites ? "收藏" : "观看记录"}，保留下载文件。')) {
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
  @override
  Widget build(BuildContext context) => ListenableBuilder(
      listenable: q,
      builder: (_, __) {
        final groups = <String, List<Job>>{};
        for (final j in q.jobs.values) {
          groups.putIfAbsent(j.film, () => []).add(j);
        }
        return Scaffold(
            appBar: AppBar(title: const Text('我的下载'), actions: [
              TextButton.icon(
                  onPressed: () => q.pauseAll(!q.paused),
                  icon: Icon(q.paused ? Icons.play_arrow : Icons.pause),
                  label: Text(q.paused ? '全部继续' : '全部暂停'))
            ]),
            body: Center(
                child: ConstrainedBox(
                    constraints: const BoxConstraints(maxWidth: 840),
                    child:
                        ListView(padding: const EdgeInsets.all(16), children: [
                      SwitchListTile(
                          contentPadding: EdgeInsets.zero,
                          title: const Text(
                              tvMode ? '仅 Wi-Fi 或有线网络下载' : '仅 Wi-Fi 下载'),
                          value: q.lib.wifi,
                          onChanged: q.wifiOnly),
                      if (groups.isEmpty)
                        const Blank('在播放页选择「缓存选集」即可下载',
                            icon: Icons.download_for_offline_outlined),
                      if (q.active case final j?)
                        ListTile(
                            contentPadding: EdgeInsets.zero,
                            title:
                                Text('${q.film(j).title} · 第 ${j.index + 1} 集'),
                            subtitle:
                                LinearProgressIndicator(value: j.progress),
                            trailing: Text(q.status(j), style: small),
                            onTap: () =>
                                push(context, DownloadGroup(q, j.film))),
                      for (final g in groups.values)
                        Card(
                            color: panel,
                            margin: const EdgeInsets.only(top: 12),
                            child: Padding(
                                padding:
                                    const EdgeInsets.symmetric(horizontal: 10),
                                child: FilmRow(
                                    q.film(g.first),
                                    '已完成 ${g.where((j) => j.done).length} / ${g.length} 集    失败 ${g.where((j) => j.error.isNotEmpty).length}',
                                    () => push(context,
                                        DownloadGroup(q, g.first.film)))))
                    ]))));
      });
}

class DownloadGroup extends StatefulWidget {
  final Downloads q;
  final String keyName;
  const DownloadGroup(this.q, this.keyName, {super.key});
  @override
  State<DownloadGroup> createState() => _DownloadGroupState();
}

class _DownloadGroupState extends State<DownloadGroup> {
  final selection = <Job>{};
  bool editing = false;
  int? anchor;
  Set<Job> initial = {};
  final scroll = ScrollController();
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
          return Scaffold(
              appBar: AppBar(title: Text(film.title), actions: [
                TextButton(
                    onPressed: () => setState(() {
                          editing = !editing;
                          selection.clear();
                        }),
                    child: Text(editing ? '完成' : '管理'))
              ]),
              bottomNavigationBar: editing ? management(rows) : null,
              body: rows.isEmpty
                  ? const Blank('本剧已无下载任务')
                  : SafeArea(
                      child: Column(children: [
                      if (editing)
                        const Padding(
                            padding: EdgeInsets.all(10),
                            child: Text('上下滑动可连续选中，轻点可单独切换', style: small)),
                      Expanded(
                          child: GestureDetector(
                              onVerticalDragStart: !editing
                                  ? null
                                  : (e) {
                                      initial = Set.of(selection);
                                      anchor = ((e.localPosition.dy +
                                                  scroll.offset) /
                                              78)
                                          .floor()
                                          .clamp(0, rows.length - 1);
                                      toggle(rows[anchor!]);
                                    },
                              onVerticalDragUpdate: !editing
                                  ? null
                                  : (e) {
                                      final start = anchor!;
                                      final y = e.localPosition.dy;
                                      if (y < 36 ||
                                          y >
                                              scroll.position
                                                      .viewportDimension -
                                                  36) {
                                        scroll.jumpTo((scroll.offset +
                                                (y < 36 ? -15 : 15))
                                            .clamp(
                                                0,
                                                scroll
                                                    .position.maxScrollExtent));
                                      }
                                      final end = ((y + scroll.offset) / 78)
                                          .floor()
                                          .clamp(0, rows.length - 1);
                                      final range = rows.sublist(
                                          start < end ? start : end,
                                          (start > end ? start : end) + 1);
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
                                    },
                              child: ListView.builder(
                                  controller: scroll,
                                  physics: editing
                                      ? const NeverScrollableScrollPhysics()
                                      : null,
                                  itemExtent: 78,
                                  itemCount: rows.length,
                                  itemBuilder: (_, i) =>
                                      episodeTile(rows[i], film))))
                    ])));
        });
  }

  Widget management(List<Job> rows) {
    final q = widget.q;
    return SafeArea(
        child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
            child: Row(children: [
              TextButton(
                  onPressed: () => setState(() {
                        if (selection.length == rows.length) {
                          selection.clear();
                        } else {
                          selection.addAll(rows);
                        }
                      }),
                  child: Text(selection.length == rows.length ? '取消全选' : '全选')),
              const Spacer(),
              FilledButton.icon(
                  style: FilledButton.styleFrom(
                      backgroundColor: Colors.red.shade800,
                      foregroundColor: Colors.white),
                  onPressed: selection.isEmpty
                      ? null
                      : () async {
                          if (!await confirm(
                              context,
                              '删除 ${selection.length} 集？',
                              '新版离线文件会删除，旧版缓存只移除列表记录并保留原文件。')) return;
                          await q.remove(selection);
                          if (mounted) {
                            setState(() {
                              editing = false;
                              selection.clear();
                            });
                          }
                        },
                  icon: const Icon(Icons.delete_outline),
                  label: Text('删除 (${selection.length})'))
            ])));
  }

  Widget episodeTile(Job j, Film film) {
    final q = widget.q;
    return ListTile(
        selected: selection.contains(j),
        leading: editing
            ? Checkbox(
                value: selection.contains(j), onChanged: (_) => toggle(j))
            : Icon(j.done ? Icons.play_circle_outline : Icons.downloading,
                color: accent),
        title: Text(
            '${episodeName(film, j.line, j.index)}  ·  线路 ${j.line + 1}',
            maxLines: 1,
            overflow: TextOverflow.ellipsis),
        subtitle: Text(q.status(j),
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: TextStyle(color: j.error.isEmpty ? subtle : Colors.orange)),
        trailing: editing || j.done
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
        onTap: editing
            ? () => toggle(j)
            : j.done
                ? () => play(context, q, film, line: j.line, index: j.index)
                : null);
  }
}
