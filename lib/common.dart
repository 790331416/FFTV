import 'package:flutter/material.dart';
import 'catalog.dart';
import 'offline.dart';
import 'player.dart';

const accent = Color(0xff4bd9f4),
    canvas = Color(0xff0b1019),
    panel = Color(0xff161e2b),
    subtle = Color(0xff99a9bf);
const heading = TextStyle(fontSize: 20, fontWeight: FontWeight.w700);
const small = TextStyle(color: subtle, fontSize: 13);

class Brand extends StatelessWidget {
  const Brand({super.key});
  @override
  Widget build(BuildContext context) => const Text.rich(TextSpan(
      text: 'FF',
      style: TextStyle(
          fontSize: 24,
          fontWeight: FontWeight.w900,
          letterSpacing: -1.4,
          color: Colors.white),
      children: [TextSpan(text: 'TV', style: TextStyle(color: accent))]));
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
            Icon(icon, color: subtle, size: 38),
            const SizedBox(height: 12),
            Text(text,
                style: const TextStyle(color: subtle),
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
    const missing = ColoredBox(
        color: panel,
        child: Center(
            child: Icon(Icons.local_movies_outlined, size: 34, color: subtle)));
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
                      style: const TextStyle(color: accent, fontSize: 12)),
                ])),
            trailing ?? const Icon(Icons.chevron_right, color: subtle)
          ])));
}

Future<bool> confirm(BuildContext c, String title, String content) async =>
    await showDialog<bool>(
        context: c,
        builder: (ctx) =>
            AlertDialog(title: Text(title), content: Text(content), actions: [
              TextButton(
                  onPressed: () => Navigator.pop(ctx, false),
                  child: const Text('取消')),
              FilledButton(
                  onPressed: () => Navigator.pop(ctx, true),
                  child: const Text('删除'))
            ])) ??
    false;
