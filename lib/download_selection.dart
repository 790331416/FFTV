import 'package:flutter/material.dart';
import 'catalog.dart';
import 'common.dart';
import 'library.dart';
import 'offline.dart';

class SelectionHeader extends StatelessWidget {
  final Film film;
  final List<Job> rows;
  final bool mixed, editing;
  const SelectionHeader(this.film, this.rows, this.mixed,
      {super.key, required this.editing});

  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    final done = rows.where((j) => j.done).length;
    final info = [
      film.source,
      if (!mixed) '线路 ${rows.first.line + 1}',
      '共 ${rows.length} 集'
    ];
    return Padding(
        padding: const EdgeInsets.fromLTRB(18, 4, 18, 8),
        child: Column(children: [
          Row(children: [
            Poster(film, width: 52, height: 70),
            const SizedBox(width: 14),
            Expanded(
                child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                  Text(film.title,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: heading),
                  const SizedBox(height: 4),
                  Text(info.join(' · '),
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: small.copyWith(color: colors.onSurfaceVariant)),
                  Text('已缓存 $done 集',
                      style: small.copyWith(
                          color: colors.primary, fontWeight: FontWeight.w600))
                ]))
          ]),
          const SizedBox(height: 12),
          if (editing)
            Row(children: [
              Icon(
                  tvMode
                      ? Icons.gamepad_outlined
                      : Icons.swipe_vertical_rounded,
                  size: 17,
                  color: colors.onSurfaceVariant),
              const SizedBox(width: 6),
              Expanded(
                  child: Text(tvMode ? '方向键移动，确认键选择或取消' : '左侧滑动多选，右侧滚动列表',
                      style: small.copyWith(color: colors.onSurfaceVariant)))
            ])
        ]));
  }
}

class SelectableEpisode extends StatelessWidget {
  final Job job;
  final Downloads queue;
  final Film film;
  final bool selected, mixed;
  final VoidCallback onTap;
  const SelectableEpisode(
      {super.key,
      required this.job,
      required this.queue,
      required this.film,
      required this.selected,
      required this.mixed,
      required this.onTap});

  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    final active = job == queue.active && !queue.paused && !job.paused;
    final statusColor = job.error.isNotEmpty
        ? colors.error
        : active
            ? colors.primary
            : job.done
                ? (colors.brightness == Brightness.dark
                    ? const Color(0xff67e7be)
                    : const Color(0xff007558))
                : colors.onSurfaceVariant;
    final name = episodeName(film, job.line, job.index);
    return Padding(
        padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 3),
        child: Material(
            color: selected ? colors.secondaryContainer : colors.surface,
            shape: selected
                ? RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(12))
                : Border(
                    bottom:
                        BorderSide(color: colors.outlineVariant, width: .7)),
            clipBehavior: Clip.antiAlias,
            child: InkWell(
                onTap: onTap,
                child: Row(children: [
                  Checkbox(
                      shape: RoundedRectangleBorder(
                          borderRadius: BorderRadius.circular(5)),
                      value: selected,
                      onChanged: (_) => onTap()),
                  Expanded(
                      child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          mainAxisAlignment: MainAxisAlignment.center,
                          children: [
                        Text(mixed ? '$name · 线路 ${job.line + 1}' : name,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                                fontSize: 16,
                                fontWeight: FontWeight.w700,
                                color: selected
                                    ? (colors.brightness == Brightness.dark
                                        ? colors.primary
                                        : const Color(0xff004eb8))
                                    : colors.onSurface)),
                        const SizedBox(height: 4),
                        Text(queue.status(job),
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: small.copyWith(color: statusColor))
                      ])),
                  if (active)
                    SizedBox(
                        width: 74,
                        child: LinearProgressIndicator(
                            value: job.progress,
                            borderRadius: BorderRadius.circular(4),
                            minHeight: 5))
                  else if (job.done ||
                      job.error.isNotEmpty ||
                      job.paused ||
                      queue.paused)
                    Icon(
                        job.done
                            ? Icons.check_circle_outline
                            : job.error.isNotEmpty
                                ? Icons.error_outline
                                : job.paused || queue.paused
                                    ? Icons.pause_circle_outline
                                    : Icons.schedule_rounded,
                        size: 18,
                        color: statusColor),
                  const SizedBox(width: 16)
                ]))));
  }
}
