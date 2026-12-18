import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';

class DownloadActions extends StatelessWidget {
  final int count, total;
  final String unit;
  final VoidCallback selectAll, remove;
  const DownloadActions(
      {super.key,
      this.unit = '集',
      required this.count,
      required this.total,
      required this.selectAll,
      required this.remove});
  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    return DecoratedBox(
        decoration: BoxDecoration(
            color: colors.surface,
            border: Border(top: BorderSide(color: colors.outlineVariant))),
        child: SafeArea(
            top: false,
            child: Padding(
                padding:
                    const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
                child: Row(children: [
                  TextButton.icon(
                      onPressed: selectAll,
                      icon: Icon(count == total
                          ? Icons.check_circle
                          : Icons.radio_button_unchecked),
                      label: Text(count == total ? '取消全选' : '全选')),
                  const Spacer(),
                  Expanded(
                      flex: 3,
                      child: FilledButton.icon(
                          style: FilledButton.styleFrom(
                              backgroundColor: const Color(0xffca3150),
                              foregroundColor: Colors.white,
                              disabledBackgroundColor: colors.surfaceContainer,
                              disabledForegroundColor: colors.onSurfaceVariant),
                          onPressed: count == 0 ? null : remove,
                          icon: const Icon(Icons.delete_outline),
                          label: FittedBox(
                              child: Text(
                                  count == 0 ? '删除所选' : '删除已选 $count $unit'))))
                ]))));
  }
}

Future<bool> confirmDownloadRemoval(
    BuildContext context, Film film, List<Job> chosen, int total) {
  final summary = [
    if (chosen.any((j) => !j.done)) '选中的未完成任务会停止并移除。',
    if (chosen.any((j) => j.done && !j.original)) '选中的离线文件会从本机删除。',
    if (chosen.any((j) => j.original)) '旧版缓存只移除记录，原文件保留。'
  ];
  final names =
      chosen.take(3).map((j) => episodeName(film, j.line, j.index)).join('、');
  return showModalBottomSheet<bool>(
      context: context,
      useSafeArea: true,
      showDragHandle: true,
      builder: (ctx) {
        final colors = Theme.of(ctx).colorScheme;
        return SafeArea(
            top: false,
            child: SingleChildScrollView(
                padding: const EdgeInsets.fromLTRB(24, 0, 24, 20),
                child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                          chosen.length == total
                              ? '删除本剧全部 $total 集？'
                              : '删除已选 ${chosen.length} 集？',
                          style: heading),
                      const SizedBox(height: 18),
                      Row(children: [
                        Poster(film, width: 46, height: 64),
                        const SizedBox(width: 14),
                        Expanded(
                            child: Column(
                                crossAxisAlignment: CrossAxisAlignment.start,
                                children: [
                              Text(film.title,
                                  maxLines: 1,
                                  overflow: TextOverflow.ellipsis,
                                  style: const TextStyle(
                                      fontSize: 16,
                                      fontWeight: FontWeight.w700)),
                              const SizedBox(height: 5),
                              Text(
                                  '$names${chosen.length > 3 ? ' 等 ${chosen.length} 集' : ''}',
                                  style: small.copyWith(
                                      color: colors.onSurfaceVariant))
                            ]))
                      ]),
                      const SizedBox(height: 16),
                      Text(summary.join(),
                          style: TextStyle(
                              color: colors.onSurfaceVariant, height: 1.5)),
                      const SizedBox(height: 22),
                      Row(children: [
                        Expanded(
                            child: FilledButton.tonal(
                                onPressed: () => Navigator.pop(ctx, false),
                                child: const Text('取消'))),
                        const SizedBox(width: 12),
                        Expanded(
                            child: FilledButton(
                                style: FilledButton.styleFrom(
                                    backgroundColor: const Color(0xffca3150),
                                    foregroundColor: Colors.white),
                                onPressed: () => Navigator.pop(ctx, true),
                                child: const Text('确认删除')))
                      ])
                    ])));
      }).then((v) => v ?? false);
}
