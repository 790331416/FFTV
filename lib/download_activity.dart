import 'dart:io';
import 'package:flutter/material.dart';
import 'download_task.dart';
import 'offline.dart';
import 'library.dart';

class ParallelDownloads extends StatelessWidget {
  final Downloads queue;
  const ParallelDownloads(this.queue, {super.key});
  @override
  Widget build(BuildContext context) => ListTile(
      contentPadding: const EdgeInsets.symmetric(horizontal: 12),
      title: const Text('同时下载'),
      subtitle: Text(queue.protectingPlayback
          ? '正在缓冲，优先保障播放'
          : queue.streaming
              ? '播放流畅，已恢复并发'
              : '不同影片轮流下载'),
      trailing: DropdownButton<int>(
          value: queue.concurrency,
          borderRadius: BorderRadius.circular(14),
          underline: const SizedBox.shrink(),
          items: [
            for (int n = 1; n <= 5; n++)
              DropdownMenuItem(value: n, child: Text('$n 集'))
          ],
          onChanged: (value) {
            if (value != null) queue.setConcurrency(value);
          }));
}

class DownloadActivity extends StatelessWidget {
  final Downloads q;
  final ValueChanged<String> onOpen;
  const DownloadActivity(this.q, {super.key, required this.onOpen});

  @override
  Widget build(BuildContext context) {
    final colors = Theme.of(context).colorScheme;
    final jobs = q.running.toList();
    return Material(
        color: colors.surfaceContainer,
        borderRadius: BorderRadius.circular(16),
        clipBehavior: Clip.antiAlias,
        child: Column(children: [
          Padding(
              padding: const EdgeInsets.fromLTRB(14, 12, 14, 6),
              child: Row(children: [
                Icon(Icons.downloading_rounded,
                    color: colors.primary, size: 21),
                const SizedBox(width: 8),
                Expanded(
                    child: Text('正在下载 ${jobs.length} 集',
                        style: const TextStyle(fontWeight: FontWeight.w700))),
                if (!Platform.isIOS)
                  Text(formatRate(q.totalSpeed),
                      style: TextStyle(
                          color: colors.primary, fontWeight: FontWeight.bold))
              ])),
          for (final job in jobs) _entry(job, colors)
        ]));
  }

  Widget _entry(Job job, ColorScheme colors) {
    final film = q.film(job);
    final name = episodeName(film, job.line, job.index);
    final retry = q.retryStatus(job);
    final eta = formatEta(q.remaining(job));
    final detail = [
      '${(job.progress * 100).floor()}%',
      if (retry.isNotEmpty)
        retry
      else ...[
        if (!Platform.isIOS) formatRate(q.speed(job)),
        if (eta.isNotEmpty) eta,
      ]
    ].join('  ·  ');
    return InkWell(
        onTap: () => onOpen(job.film),
        child: Padding(
            padding: const EdgeInsets.fromLTRB(14, 8, 2, 12),
            child: Row(children: [
              Expanded(
                  child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                    Row(children: [
                      Flexible(
                          child: Text(film.title,
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: const TextStyle(
                                  fontSize: 15, fontWeight: FontWeight.w600))),
                      const SizedBox(width: 6),
                      Flexible(
                          child: Text(name,
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
                                  fontSize: 13, color: colors.primary)))
                    ]),
                    const SizedBox(height: 7),
                    LinearProgressIndicator(
                        value: job.progress,
                        minHeight: 4,
                        borderRadius: BorderRadius.circular(4)),
                    const SizedBox(height: 6),
                    Text(detail,
                        style: TextStyle(
                            fontSize: 12,
                            color: retry.isEmpty
                                ? colors.onSurfaceVariant
                                : colors.error))
                  ])),
              IconButton(
                  tooltip: '暂停 $name',
                  onPressed: () => q.change(job, true),
                  icon: const Icon(Icons.pause_rounded))
            ])));
  }
}
