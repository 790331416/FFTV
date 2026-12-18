import 'package:flutter/material.dart';
import 'catalog.dart';
import 'offline.dart';
import 'player.dart';

export 'appearance.dart' show accent, sky;

const heading = TextStyle(fontSize: 20, fontWeight: FontWeight.w700);
const small = TextStyle(fontSize: 13, fontWeight: FontWeight.w400);

class Brand extends StatelessWidget {
  const Brand({super.key});
  @override
  Widget build(BuildContext context) => Text('FFTV',
      style: TextStyle(
          fontSize: 26,
          fontWeight: FontWeight.w900,
          fontStyle: FontStyle.italic,
          letterSpacing: -1.2,
          color: Theme.of(context).colorScheme.primary));
}

Future<T?> push<T>(BuildContext context, Widget page) =>
    Navigator.push<T>(context, MaterialPageRoute(builder: (_) => page));
void play(BuildContext ctx, Downloads q, Film f, {int? line, int? index}) {
  push(ctx, Watch(q, f, line: line, index: index));
}

void message(BuildContext c, String text) => ScaffoldMessenger.of(c)
  ..hideCurrentSnackBar()
  ..showSnackBar(
      SnackBar(content: Text(text), duration: const Duration(seconds: 2)));

class Blank extends StatelessWidget {
  final String text;
  final IconData icon;
  final VoidCallback? retry;
  const Blank(this.text,
      {super.key, this.icon = Icons.movie_outlined, this.retry});
  @override
  Widget build(BuildContext context) => Center(
      child: Padding(
          padding: const EdgeInsets.all(22),
          child: Column(mainAxisSize: MainAxisSize.min, children: [
            Icon(icon,
                color: Theme.of(context).colorScheme.onSurfaceVariant,
                size: 38),
            const SizedBox(height: 12),
            Text(text,
                style: TextStyle(
                    color: Theme.of(context).colorScheme.onSurfaceVariant),
                textAlign: TextAlign.center),
            if (retry != null)
              TextButton.icon(
                  onPressed: retry,
                  icon: const Icon(Icons.refresh),
                  label: const Text('重试'))
          ])));
}

class Poster extends StatelessWidget {
  final Film f;
  final double? width, height;
  const Poster(this.f, {super.key, this.width, this.height});
  @override
  Widget build(BuildContext context) {
    final missing = ColoredBox(
        color: Theme.of(context).colorScheme.surfaceContainer,
        child: Center(
            child: Icon(Icons.local_movies_outlined,
                size: 34,
                color: Theme.of(context).colorScheme.onSurfaceVariant)));
    return SizedBox(
        width: width,
        height: height,
        child: ClipRRect(
            borderRadius: BorderRadius.circular(12),
            child: !webUrl(f.cover)
                ? missing
                : Image.network(f.cover,
                    fit: BoxFit.cover,
                    cacheWidth: 480,
                    headers: {
                      'User-Agent': agent,
                      if (f.source == '豆瓣')
                        'Referer': 'https://movie.douban.com/'
                    },
                    errorBuilder: (_, __, ___) => missing)));
  }
}

class FilmRow extends StatelessWidget {
  final Film film;
  final String subtitle;
  final VoidCallback tap;
  final Widget? trailing;
  const FilmRow(this.film, this.subtitle, this.tap, {super.key, this.trailing});
  @override
  Widget build(BuildContext context) => InkWell(
      onTap: tap,
      borderRadius: BorderRadius.circular(12),
      child: Padding(
          padding: const EdgeInsets.symmetric(vertical: 8, horizontal: 4),
          child: Row(children: [
            Poster(film, width: 66, height: 90),
            const SizedBox(width: 14),
            Expanded(
                child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                  Text(film.title,
                      style: const TextStyle(
                          fontSize: 16, fontWeight: FontWeight.w600),
                      maxLines: 2,
                      overflow: TextOverflow.ellipsis),
                  const SizedBox(height: 4),
                  Text(subtitle,
                      style: small,
                      maxLines: 2,
                      overflow: TextOverflow.ellipsis),
                  const SizedBox(height: 4),
                  Text(film.source,
                      style: TextStyle(
                          color: Theme.of(context).colorScheme.primary,
                          fontSize: 12)),
                ])),
            trailing ??
                Icon(Icons.chevron_right,
                    color: Theme.of(context).colorScheme.onSurfaceVariant)
          ])));
}

Future<bool> confirm(BuildContext c, String title, String content,
        {String action = "删除"}) async =>
    await showDialog<bool>(
        context: c,
        builder: (ctx) =>
            AlertDialog(title: Text(title), content: Text(content), actions: [
              TextButton(
                  onPressed: () => Navigator.pop(ctx, false),
                  child: const Text('取消')),
              FilledButton(
                  onPressed: () => Navigator.pop(ctx, true),
                  style: FilledButton.styleFrom(
                      backgroundColor: Theme.of(ctx).colorScheme.error,
                      foregroundColor: Theme.of(ctx).colorScheme.onError),
                  child: Text(action))
            ])) ??
    false;
