import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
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
    if (film.source != '豆瓣') {
      if (!webUrl(film.cover)) return placeholder;
      return Image.network(film.cover,
          fit: BoxFit.cover,
          cacheWidth: cacheWidth,
          alignment: alignment,
          headers: const {'User-Agent': agent},
          errorBuilder: (_, __, ___) => placeholder);
    }
    return FutureBuilder<Uint8List?>(
        future: film.recommendationImage ??= loadPoster(film, sources),
        builder: (_, snapshot) {
          final bytes = snapshot.data;
          if (bytes == null) return placeholder;
          return Image.memory(bytes,
              fit: BoxFit.cover,
              cacheWidth: cacheWidth,
              alignment: alignment, errorBuilder: (_, e, ___) {
            debugPrint('FFTV poster ${film.id} decode ${e.runtimeType}');
            return placeholder;
          });
        });
  }
}

Future<Uint8List?> loadPoster(Film film, List<String> enabled) async {
  final client = HttpClient()
    ..userAgent = 'Mozilla/5.0'
    ..connectionTimeout = const Duration(seconds: 4);
  final seen = <String>{};
  Future<Uint8List?> tryImage(String url) async {
    if (!webUrl(url) || !seen.add(url)) return null;
    final uri = Uri.parse(url);
    try {
      return await readPoster(client, uri).timeout(const Duration(seconds: 6));
    } on Exception catch (e) {
      debugPrint(
          'FFTV poster ${film.id} ${uri.host} ${e is HttpException ? e.message : e.runtimeType}');
      return null;
    }
  }

  try {
    final primary = await tryImage(film.cover);
    if (primary != null) return primary;
    for (final name in enabled.take(3)) {
      final base = sources[name];
      if (base == null) continue;
      final url = Uri.parse(base).replace(
          queryParameters: {'ac': 'videolist', 'wd': film.title, 'pg': '1'});
      try {
        final data = jsonDecode(await fetch(url));
        if (data is! Map || data['list'] is! List) continue;
        for (final row in (data['list'] as List).whereType<Json>()) {
          final match = Film(name, row);
          if (cleanId(row['vod_douban_id']) != film.id ||
              match.title != film.title) continue;
          final alternate = await tryImage(match.cover);
          if (alternate != null) return alternate;
        }
      } on Exception catch (e) {
        debugPrint(
            'FFTV poster ${film.id} lookup ${url.host} ${e.runtimeType}');
      }
    }
    debugPrint('FFTV poster ${film.id} no image');
    return null;
  } finally {
    client.close(force: true);
  }
}

Future<Uint8List> readPoster(HttpClient client, Uri uri) async {
  final request = await client.getUrl(uri);
  request.headers
      .set(HttpHeaders.acceptHeader, 'image/webp,image/jpeg,image/png,image/*');
  if (uri.host.endsWith('.doubanio.com')) {
    request.headers.set(HttpHeaders.refererHeader, 'https://movie.douban.com/');
  }
  final response = await request.close();
  final type = response.headers.contentType?.mimeType;
  if (response.statusCode != 200 || type == 'text/html') {
    throw HttpException('HTTP ${response.statusCode} $type');
  }
  final buffer = BytesBuilder(copy: false);
  await for (final part in response) {
    buffer.add(part);
    if (buffer.length > 5 * 1024 * 1024) throw const FormatException('图片过大');
  }
  final bytes = buffer.takeBytes();
  if (bytes.length < 12 || bytes[0] == 60) throw const FormatException('无效图片');
  return bytes;
}
