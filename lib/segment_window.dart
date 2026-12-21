import 'dart:async';
import 'dart:io';
import 'dart:typed_data';
import 'catalog.dart';

// 只保存播放器即将读取的两个分片，不落盘也不改动离线缓存。
class SegmentWindow {
  SegmentWindow(this.urls, this.allowed);
  final List<Uri> urls;
  final bool Function() allowed;
  final _client = HttpClient()
    ..userAgent = agent
    ..connectionTimeout = const Duration(seconds: 8);
  final _ahead = <int, Future<Uint8List?>>{};
  bool _closed = false;

  Future<HttpClientResponse> _open(int index, {String? range}) async {
    final req = await _client.getUrl(urls[index]);
    if (range != null) req.headers.set(HttpHeaders.rangeHeader, range);
    return req.close().timeout(const Duration(seconds: 10), onTimeout: () {
      req.abort();
      throw TimeoutException('等待视频分片超时');
    });
  }

  Future<Uint8List?> _readAhead(int index) async {
    try {
      final res = await _open(index);
      const cap = 6 * 1024 * 1024;
      if (res.statusCode != 200 ||
          res.contentLength > cap ||
          res.headers.contentType?.mimeType == 'text/html') {
        await res.listen(null).cancel();
        return null;
      }
      final bytes = BytesBuilder(copy: false);
      await for (final chunk in res.timeout(const Duration(seconds: 8))) {
        if (!allowed() ||
            !_ahead.containsKey(index) ||
            bytes.length + chunk.length > cap) return null;
        bytes.add(chunk);
      }
      if (bytes.length == 0 ||
          res.contentLength >= 0 && res.contentLength != bytes.length) {
        return null;
      }
      return bytes.takeBytes();
    } on Exception {
      return null;
    }
  }

  Future<void> serve(HttpRequest request) async {
    final out = request.response;
    final match =
        RegExp(r'^(\d+)\.ts$').firstMatch(request.uri.pathSegments.last);
    final index = match == null ? null : int.tryParse(match[1]!);
    if (index == null ||
        index >= urls.length ||
        !{'GET', 'HEAD'}.contains(request.method)) {
      out.statusCode = 404;
      return;
    }
    final range = request.headers.value(HttpHeaders.rangeHeader);
    final normal = range == null || range == 'bytes=0-';
    if (!allowed()) _ahead.clear();
    final cached = normal ? _ahead[index] : null;
    _ahead.removeWhere((n, _) => n < index || n > index + 2);
    final direct = cached == null ? _open(index, range: range) : null;
    if (!_closed && allowed() && request.method == 'GET') {
      for (int n = index + 1; n <= index + 2 && n < urls.length; n++) {
        _ahead.putIfAbsent(n, () => _readAhead(n));
      }
    }
    final bytes = cached == null ? null : await cached;
    _ahead.remove(index);
    if (_closed) return;
    out.headers.contentType = ContentType('video', 'mp2t');
    if (bytes != null) {
      out.contentLength = bytes.length;
      if (request.method == 'GET') out.add(bytes);
      return;
    }
    final response = await (direct ?? _open(index, range: range));
    out.statusCode = response.statusCode;
    if (response.contentLength >= 0) out.contentLength = response.contentLength;
    final contentRange = response.headers.value(HttpHeaders.contentRangeHeader);
    if (contentRange != null) {
      out.headers.set(HttpHeaders.contentRangeHeader, contentRange);
    }
    if (request.method == 'HEAD') {
      await response.listen(null).cancel();
    } else {
      // 起播和跳转直接转发第一段，不等整段读完。
      await out.addStream(response.timeout(const Duration(seconds: 15)));
    }
  }

  void close() {
    _closed = true;
    _ahead.clear();
    _client.close(force: true);
  }
}
