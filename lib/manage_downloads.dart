import 'package:flutter/material.dart';
import 'common.dart';
import 'download_actions.dart';
import 'offline.dart';

class ManageDownloads extends StatefulWidget {
  final Downloads queue;
  const ManageDownloads(this.queue, {super.key});
  @override
  State<ManageDownloads> createState() => _ManageDownloadsState();
}

class _ManageDownloadsState extends State<ManageDownloads> {
  final selected = <String>{};
  bool removing = false;

  void toggle(String key) => setState(() {
        if (!selected.add(key)) selected.remove(key);
      });

  @override
  Widget build(BuildContext context) => ListenableBuilder(
      listenable: widget.queue,
      builder: (_, __) {
        final groups = <String, List<Job>>{};
        for (final j in widget.queue.jobs.values) {
          groups.putIfAbsent(j.film, () => []).add(j);
        }
        final chosen =
            groups.entries.where((g) => selected.contains(g.key)).toList();
        final count = chosen.fold<int>(0, (n, g) => n + g.value.length);
        return Scaffold(
            appBar: AppBar(title: const Text('管理下载'), actions: [
              TextButton(
                  onPressed: () => Navigator.pop(context),
                  child: const Text('完成'))
            ]),
            bottomNavigationBar: removing
                ? const SafeArea(child: LinearProgressIndicator())
                : DownloadActions(
                    count: chosen.length,
                    total: groups.length,
                    unit: '部',
                    selectAll: () => setState(() {
                          if (chosen.length == groups.length) {
                            selected.clear();
                          } else {
                            selected.addAll(groups.keys);
                          }
                        }),
                    remove: () => removeShows(chosen, count)),
            body: SafeArea(
                child: Center(
                    child: ConstrainedBox(
                        constraints: const BoxConstraints(maxWidth: 760),
                        child: ListView(
                            padding: const EdgeInsets.fromLTRB(16, 14, 16, 24),
                            children: [
                              Text(
                                  chosen.isEmpty
                                      ? '选择要删除的影片'
                                      : '已选 ${chosen.length} 部 · $count 集',
                                  style: heading),
                              const SizedBox(height: 6),
                              Text('按整部选择。只删部分剧集，请返回点「选集删除」。',
                                  style: small.copyWith(
                                      color: Theme.of(context)
                                          .colorScheme
                                          .onSurfaceVariant)),
                              const SizedBox(height: 12),
                              if (groups.isEmpty) const Blank('没有下载任务'),
                              for (final g in groups.entries)
                                showRow(g.key, g.value)
                            ])))));
      });

  Widget showRow(String key, List<Job> jobs) {
    final film = widget.queue.film(jobs.first);
    final colors = Theme.of(context).colorScheme;
    final checked = selected.contains(key);
    return Padding(
        padding: const EdgeInsets.only(bottom: 10),
        child: Material(
            color:
                checked ? colors.secondaryContainer : colors.surfaceContainer,
            borderRadius: BorderRadius.circular(14),
            clipBehavior: Clip.antiAlias,
            child: Padding(
                padding: const EdgeInsets.only(left: 10),
                child: FilmRow(
                    film,
                    '共 ${jobs.length} 集  ·  已缓存 ${jobs.where((j) => j.done).length} 集',
                    () => toggle(key),
                    trailing: Checkbox(
                        value: checked,
                        shape: const CircleBorder(),
                        onChanged: (_) => toggle(key))))));
  }

  Future<void> removeShows(
      List<MapEntry<String, List<Job>>> chosen, int count) async {
    final q = widget.queue;
    final jobs = chosen.expand((g) => g.value).toList();
    final films = chosen.map((g) => q.film(g.value.first)).toList();
    final names = chosen.map((g) {
      final f = q.film(g.value.first);
      return '《${f.title}》 · ${f.source} · ${g.value.length} 集';
    }).join('\n');
    final hasAuto = films.any((film) => q.lib.prefs[film.key]?['auto'] == true);
    final notice = [
      '选中的下载任务和本机缓存将被移除。收藏和观看历史保留。',
      if (hasAuto) '同时关闭所选影片的自动缓存。',
      if (jobs.any((j) => j.original)) '旧版只读缓存仅移除记录，原文件保留。'
    ];
    final agreed = await showDialog<bool>(
        context: context,
        builder: (ctx) => AlertDialog(
                scrollable: true,
                title: Text('删除 ${films.length} 部 · $count 集？'),
                content: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(names,
                          style: const TextStyle(
                              fontWeight: FontWeight.w600, height: 1.6)),
                      const SizedBox(height: 14),
                      Text(notice.join(), style: small.copyWith(height: 1.6))
                    ]),
                actions: [
                  TextButton(
                      onPressed: () => Navigator.pop(ctx, false),
                      child: const Text('取消')),
                  FilledButton(
                      style: FilledButton.styleFrom(
                          backgroundColor: const Color(0xffca3150),
                          foregroundColor: Colors.white),
                      onPressed: () => Navigator.pop(ctx, true),
                      child: const Text('确认删除'))
                ]));
    if (agreed != true || !mounted) return;
    setState(() => removing = true);
    try {
      for (final film in films) {
        if (q.lib.prefs[film.key]?['auto'] == true) {
          q.lib.config(film)['auto'] = false;
        }
      }
      await q.remove(jobs);
      if (mounted) Navigator.pop(context);
    } catch (e) {
      if (mounted) {
        setState(() => removing = false);
        message(context, '部分下载未能删除，请检查后重试');
      }
    }
  }
}
