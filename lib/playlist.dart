import 'dart:convert';
import 'dart:io';
import 'dart:math';
import 'catalog.dart';

// DISCONTINUITY also marks normal encoder changes. Never remove a group on that signal alone.
String filterPlaylist(String body, Uri base) {
  if (!body.contains('#EXT-X-ENDLIST') ||
      body.contains('#EXT-X-STREAM-INF') ||
      body.contains('#EXT-X-KEY:') ||
      body.contains('#EXT-X-BYTERANGE') ||
      body.contains('#EXT-X-MAP:')) return body;
  final lines = const LineSplitter().convert(body);
  final groups = <_Group>[];
  final paths = <String, int>{}, decimals = <int, int>{};
  final marker = RegExp(
      r'^#(?:EXT-X-CUE-(?:OUT|IN)(?::|$)|EXT-X-SCTE35-(?:OUT|IN))',
      caseSensitive: false);
  final ad = RegExp(
      r'(?:^|/)(?:ad|ads|advert\w*|adv|adjump|guanggao|gg)(?=[/\-_.\d])',
      caseSensitive: false);
  int start = -1, count = 0;
  bool cue = false;
  double total = 0;
  String? time;
  for (int i = 0; i < lines.length; i++) {
    final s = lines[i].trim();
    if (s == '#EXT-X-DISCONTINUITY' ||
        marker.hasMatch(s) ||
        s == '#EXT-X-ENDLIST') {
      if (groups.isNotEmpty && groups.last.end == 0) groups.last.end = i;
      if (marker.hasMatch(s)) cue = s.toUpperCase().contains('-OUT');
      if (start < 0) start = i;
      continue;
    }
    if (s.startsWith('#EXTINF:')) {
      time = s.substring(8).split(',').first.trim();
      continue;
    }
    if (s.isEmpty || s.startsWith('#')) continue;
    final duration = double.tryParse(time ?? '');
    if (duration == null || duration <= 0 || !duration.isFinite) return body;
    final path = base.resolve(s);
    final parent = path.resolve('.').toString();
    final precision = time!.contains('.') ? time.split('.').last.length : 0;
    if (groups.isEmpty || start >= 0) {
      groups.add(_Group(start, cue));
      start = -1;
    }
    final g = groups.last;
    g.paths.add(parent);
    g.precisions.add(precision);
    g.duration += duration;
    g.count++;
    if (ad.hasMatch(path.path)) g.hits++;
    paths[parent] = (paths[parent] ?? 0) + 1;
    decimals[precision] = (decimals[precision] ?? 0) + 1;
    count++;
    total += duration;
    time = null;
  }
  if (groups.length < 2 || cue || total <= 0) return body;
  final main = paths.entries.reduce((a, b) => a.value > b.value ? a : b);
  final precision =
      decimals.entries.reduce((a, b) => a.value > b.value ? a : b);
  final skip = <int>{};
  double removed = 0;
  for (final g in groups) {
    if (g.start < 0 || g.end <= g.start) continue;
    final foreign =
        count >= 20 && main.value >= count * .8 && !g.paths.contains(main.key);
    final different = count >= 20 &&
        precision.value >= count * .8 &&
        !g.precisions.contains(precision.key) &&
        g.precisions.contains(6);
    if (g.hits * 2 > g.count ||
        g.cue && g.duration <= 300 ||
        g.duration <= 90 && (foreign || different)) {
      removed += g.duration;
      for (int i = g.start; i < g.end; i++) {
        skip.add(i);
      }
    }
  }
  if (skip.isEmpty || removed > total * .5) return body;
  return '${[
    for (int i = 0; i < lines.length; i++)
      if (!skip.contains(i) && !marker.hasMatch(lines[i])) lines[i]
  ].join('\n')}\n';
}

class _Group {
  final int start;
  final bool cue;
  _Group(this.start, this.cue);
  int end = 0, count = 0, hits = 0;
  double duration = 0;
  final paths = <String>{};
  final precisions = <int>{};
}

// Only registered playlists can be fetched via this loopback listener. Media stays on its original CDN.
class PlaylistSession {
  HttpServer? server;
  final urls = <String, Uri>{};
  final token = List.generate(16,
          (_) => Random.secure().nextInt(256).toRadixString(16).padLeft(2, '0'))
      .join();
  Uri register(Uri url) {
    for (final entry in urls.entries) {
      if (entry.value == url) {
        return Uri.parse('http://127.0.0.1:${server!.port}${entry.key}');
      }
    }
    final name = '/$token/${urls.length}.m3u8';
    urls[name] = url;
    return Uri.parse('http://127.0.0.1:${server!.port}$name');
  }

  Future<Uri> start(Uri url) async {
    server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    server!.listen(serve);
    return register(url);
  }

  Future<void> serve(HttpRequest req) async {
    final out = req.response;
    try {
      final source = urls[req.uri.path];
      if (source == null) {
        out.statusCode = 404;
        return;
      }
      final raw = await fetch(source);
      final text = filterPlaylist(raw, source);
      final master = text.contains('#EXT-X-STREAM-INF');
      String rewrite(String value, {bool playlist = false}) {
        final uri = source.resolve(value);
        if (!webUrl(uri.toString())) return value;
        if (playlist || uri.path.endsWith('.m3u8')) {
          return register(uri).toString();
        }
        return uri.toString();
      }

      final lines = const LineSplitter().convert(text).map((s) {
        if (s.startsWith('#')) {
          return s.replaceAllMapped(
              RegExp(r'URI="([^"]+)"'),
              (m) =>
                  'URI="${rewrite(m[1]!, playlist: s.startsWith("#EXT-X-MEDIA:"))}"');
        }
        return s.trim().isEmpty ? s : rewrite(s.trim(), playlist: master);
      });
      out.headers.contentType =
          ContentType.parse('application/vnd.apple.mpegurl');
      final bytes = utf8.encode('${lines.join("\n")}\n');
      out.contentLength = bytes.length;
      if (req.method != 'HEAD') out.add(bytes);
    } catch (_) {
      out.statusCode = 502;
    } finally {
      await out.close();
    }
  }

  void close() {
    server?.close(force: true);
    urls.clear();
  }
}
