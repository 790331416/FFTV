import 'package:flutter/material.dart';
import 'catalog.dart';

class CoverImage extends StatelessWidget {
  final Film film;
  final Widget placeholder;
  final List<String> sources;
  final int? cacheWidth;
  final Alignment alignment;

  const CoverImage(this.film, this.placeholder,
      {super.key,
      required this.sources,
      this.cacheWidth,
      this.alignment = Alignment.center});

  @override
  Widget build(BuildContext context) {
    final douban = film.source == '豆瓣';
    Widget alternate() {
      if (!douban || sources.isEmpty) return placeholder;
      return FutureBuilder<String?>(
          future: film.alternateCover(sources),
          builder: (_, snapshot) {
            final url = snapshot.data;
            if (url == null) return placeholder;
            return Image.network(url,
                fit: BoxFit.cover,
                cacheWidth: cacheWidth,
                alignment: alignment,
                errorBuilder: (_, __, ___) => placeholder);
          });
    }

    if (!webUrl(film.cover)) return alternate();
    return Image.network(film.cover,
        fit: BoxFit.cover,
        cacheWidth: cacheWidth,
        alignment: alignment,
        headers: douban
            ? const {'Referer': 'https://movie.douban.com/'}
            : const {'User-Agent': agent},
        errorBuilder: (_, __, ___) => alternate());
  }
}
