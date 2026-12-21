import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'catalog.dart';
import 'playlist.dart';
import 'download_task.dart';

Future<HttpClientResponse> _get(HttpClient client, Uri url) async {
  final req = await client.getUrl(url).timeout(const Duration(seconds: 18));
  final res =
      await req.close().timeout(const Duration(seconds: 25), onTimeout: () {
    req.abort();
    throw TimeoutException('等待响应超时');
  });
  if (res.statusCode != 200) {
    await res.listen(null).cancel();
    throw HttpException('HTTP ${res.statusCode}');
  }
  return res;
}

Future<void> _saveFile(HttpClientResponse res, File out,
    {ValueChanged<double>? progress, DownloadTask? task}) async {
  if (res.headers.contentType?.mimeType == 'text/html') {
    await res.listen(null).cancel();
    throw StateError('来源返回网页，无法缓存此分段');
  }
  final tmp = File('${out.path}.part');
  final file = await tmp.open(mode: FileMode.write);
  final chunkBuffer = BytesBuilder(copy: false);
  int size = 0;
  try {
    // 合并小网络包，避免每次收包都暂停网络流并调度一次磁盘写入。
    await for (final chunk in res.timeout(const Duration(seconds: 30))) {
      task?.addBytes(chunk.length);
      size += chunk.length;
      chunkBuffer.add(chunk);
      if (chunkBuffer.length >= 256 * 1024) {
        await file.writeFrom(chunkBuffer.takeBytes());
      }
      if (res.contentLength > 0) progress?.call(size / res.contentLength);
    }
    if (size == 0 || (res.contentLength > 0 && size != res.contentLength)) {
      throw const HttpException('文件不完整');
    }
    if (chunkBuffer.isNotEmpty) await file.writeFrom(chunkBuffer.takeBytes());
  } finally {
    await file.close();
  }
  await tmp.rename(out.path);
}

Future<String> saveMedia(
    HttpClient client, Uri url, Directory dir, ValueChanged<double> update,
    {bool filter = true, DownloadTask? task}) async {
  for (int depth = 0; depth < 4; depth++) {
    task?.checkRunning();
    final res = await _get(client, url);
    for (final redirect in res.redirects) {
      url = url.resolveUri(redirect.location);
    }
    final type = res.headers.contentType?.mimeType ?? '';
    if (!url.path.toLowerCase().endsWith('m3u8') && !type.contains('mpegurl')) {
      if (type.contains('html') || type.contains('json')) {
        throw StateError('来源未返回视频');
      }
      final ext =
          ['mkv', 'mov', 'm4v', 'webm'].contains(url.path.split('.').last)
              ? url.path.split('.').last
              : 'mp4';
      await _saveFile(res, File('${dir.path}/video.$ext'),
          progress: update, task: task);
      return 'video.$ext';
    }
    if (task != null) task.segmented = true;
    final raw = await utf8.decoder
        .bind(res.timeout(const Duration(seconds: 30)))
        .join();
    final body = filter ? filterPlaylist(raw, url) : raw;
    final lines =
        const LineSplitter().convert(body).map((s) => s.trim()).toList();
    if (!body.trimLeft().startsWith('#EXTM3U')) throw const FormatException();
    final variants = <int, Uri>{};
    for (int i = 0; i < lines.length - 1; i++) {
      if (lines[i].startsWith('#EXT-X-STREAM-INF:')) {
        final bw = RegExp(r'BANDWIDTH=(\d+)').firstMatch(lines[i])?[1];
        variants[int.tryParse(bw ?? '') ?? 0] = url.resolve(lines[i + 1]);
      }
    }
    if (variants.isNotEmpty) {
      if (lines.any((s) =>
          s.startsWith('#EXT-X-MEDIA:') &&
          s.contains('TYPE=AUDIO') &&
          s.contains('URI='))) throw StateError('暂不支持分离音轨缓存');
      url = variants[(variants.keys.toList()..sort()).last]!;
      continue;
    }
    if (!body.contains('#EXT-X-ENDLIST') ||
        body.contains('#EXT-X-BYTERANGE') ||
        body.contains('BYTERANGE=') ||
        body.contains('SAMPLE-AES')) throw StateError('此直播或分段格式暂不支持离线');
    final files = <String, Uri>{};
    String register(String value, {bool key = false}) {
      final src = url.resolve(value);
      if (!webUrl(src.toString())) throw StateError('不支持的分段链接');
      final ext = src.path.split('.').last;
      final name = '${files.length}.${key ? "key" : [
          "m4s",
          "mp4",
          "aac"
        ].contains(ext) ? ext : "ts"}';
      files[name] = src;
      return name;
    }

    final manifest = lines.map((line) {
      if (line.isEmpty) return '';
      if (!line.startsWith('#')) return register(line);
      return line.replaceAllMapped(
          RegExp(r'URI="([^"]+)"'),
          (m) =>
              'URI="${register(m[1]!, key: line.startsWith("#EXT-X-KEY"))}"');
    }).join('\n');
    if (files.isEmpty) throw StateError('未找到视频分段');
    final fingerprint = sha256.convert(utf8.encode('$url\n$body')).toString();
    final stamp = File('${dir.path}/playlist.id');
    task?.checkRunning();
    final resume =
        await stamp.exists() && await stamp.readAsString() == fingerprint;
    if (!resume) {
      for (final old in dir.listSync().whereType<File>()) {
        task?.checkRunning();
        await old.delete();
      }
      await stamp.writeAsString(fingerprint);
    }
    await _segments(client, dir, files, update, task);
    task?.checkRunning();
    await File('${dir.path}/index.m3u8').writeAsString(manifest);
    return 'index.m3u8';
  }
  throw StateError('播放列表嵌套过多');
}

// 分片编号由播放清单决定，下载完成顺序不改变本地播放顺序。
Future<void> _segments(HttpClient client, Directory dir, Map<String, Uri> files,
    ValueChanged<double> update, DownloadTask? task) async {
  final pending = <MapEntry<String, Uri>>[];
  final saved = await dir
      .list()
      .where((f) => f is File)
      .map((f) => f.uri.pathSegments.last)
      .toSet();
  for (final entry in files.entries) {
    if (!saved.contains(entry.key)) pending.add(entry);
  }
  int done = files.length - pending.length;
  update(done / files.length);
  var next = 0;
  bool failed = false;
  Future<void> worker(int slot) async {
    while (!failed && next < pending.length) {
      while (slot >= (task?.segmentLimit ?? 3) &&
          !failed &&
          next < pending.length) {
        task?.checkRunning();
        await Future<void>.delayed(const Duration(milliseconds: 250));
      }
      if (failed || next >= pending.length) return;
      task?.checkRunning();
      final entry = pending[next++];
      final file = File('${dir.path}/${entry.key}');
      try {
        for (int attempt = 0;; attempt++) {
          task?.checkRunning();
          try {
            final response = await _get(client, entry.value);
            await _saveFile(response, file, task: task);
            break;
          } on Exception catch (e) {
            if (failed ||
                task == null ||
                attempt >= 2 ||
                !retryableDownload(e)) {
              rethrow;
            }
            await task.retrySegment(e);
          }
        }
        update(++done / files.length);
      } catch (_) {
        failed = true;
        rethrow;
      }
    }
  }

  await Future.wait(List.generate(3, worker));
}
