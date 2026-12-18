import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:connectivity_plus/connectivity_plus.dart';
import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'catalog.dart';
import 'library.dart';
import 'playlist.dart';

String cacheId(Film film, int line, int index) => _jobId(film.key, line, index);

String _jobId(String key, int line, int index) =>
    sha256.convert(utf8.encode('$key:$line:$index')).toString();

class Job {
  final String film;
  final int line, index;
  final String id;
  bool manual, paused = false;
  String file = '', error = '';
  String originalUrl = '';
  bool originalHls = false;
  bool get original => originalUrl.isNotEmpty;
  double progress = 0;
  int attempts = 0;
  Job(this.film, this.line, this.index, this.id, this.manual);
  Job.read(Json j)
      : this(j['film'], j['line'], j['index'], j['id'], j['manual']);
  Json toJson() => {
        'film': film,
        'line': line,
        'index': index,
        'id': id,
        'manual': manual,
        'paused': paused,
        'error': error,
        'originalUrl': originalUrl,
        'originalHls': originalHls,
        'file': file
      };
  bool get done => file.isNotEmpty || original;
}

class Downloads extends ChangeNotifier {
  static const background = MethodChannel('com.ffvideo.fftv/background');
  final Library lib;
  Downloads(this.lib);
  final jobs = <String, Job>{};
  Job? active;
  bool online = false, unmetered = false;
  bool get paused => lib.data['paused'] == true;
  bool get allowed => online && (!lib.wifi || unmetered);
  HttpClient? _client;
  StreamSubscription<List<ConnectivityResult>>? _network;
  HttpServer? _local;
  bool _interrupted = false;
  Directory dir(Job j) => Directory('${lib.root.path}/media/${j.id}');
  Film film(Job j) => Film.read(lib.programs[j.film]);
  Job? lookup(Film f, int l, int i) => jobs[cacheId(f, l, i)];
  Future<void> start() async {
    restore();
    final network = Connectivity();
    _network = network.onConnectivityChanged.listen(updateNetwork);
    updateNetwork(await network.checkConnectivity());
  }

  void restore() {
    for (final Json row in lib.data['downloads'] ?? []) {
      final job = Job.read(row)
        ..originalUrl = row['originalUrl'] ?? ''
        ..originalHls = row['originalHls'] ?? false
        ..paused = row['paused']
        ..file = row['file']
        ..error = row['error'];
      if (job.id != _jobId(job.film, job.line, job.index)) continue;
      if (job.error.endsWith('稍后重试')) job.error = '';
      if (job.done &&
          !job.original &&
          job.file != 'apple' &&
          !File('${dir(job).path}/${job.file}').existsSync()) {
        job.file = '';
        job.error = '文件已丢失';
      }
      jobs[job.id] = job;
    }
  }

  void updateNetwork(List<ConnectivityResult> types) {
    online = types.any((e) => e != ConnectivityResult.none);
    unmetered = (types.contains(ConnectivityResult.wifi) ||
            tvMode && types.contains(ConnectivityResult.ethernet)) &&
        !types.contains(ConnectivityResult.mobile);
    if (!allowed) _stop();
    notifyListeners();
    _run();
  }

  void _save() {
    lib.data['downloads'] = jobs.values.map((j) => j.toJson()).toList();
    lib.commit();
    notifyListeners();
  }

  void _stop() {
    if (active != null) {
      _interrupted = true;
      if (Platform.isIOS) {
        background.invokeMethod<void>('cancel', {'id': active!.id});
      }
      _client?.close(force: true);
    }
  }

  void wifiOnly(bool v) {
    lib.data['wifi'] = v;
    if (!allowed) _stop();
    _save();
    _run();
  }

  void pauseAll(bool v) {
    lib.data['paused'] = v;
    if (v) {
      _stop();
    } else {
      for (final j in jobs.values) {
        j.paused = false;
      }
    }
    _save();
    _run();
  }

  void change(Job j, bool pause) {
    j.paused = pause;
    if (pause && j == active) _stop();
    if (!pause) {
      j.error = '';
      j.attempts = 0;
    }
    _save();
    _run();
  }

  void enqueue(Film f, int line, Iterable<int> indices, {bool auto = false}) {
    lib.programs[f.key] = f.toJson();
    final ids = <String>[];
    for (final i in indices) {
      if (f.lines[line][i].url.isEmpty) continue;
      final id = cacheId(f, line, i);
      final job = jobs.putIfAbsent(id, () => Job(f.key, line, i, id, !auto));
      if (!auto) {
        job.manual = true;
        job.paused = false;
        job.error = '';
      }
      ids.add(id);
    }
    if (auto) {
      final order = <String, Job>{for (final id in ids) id: jobs[id]!};
      jobs.removeWhere((_, j) =>
          j.film == f.key && !j.manual && !j.done && !order.containsKey(j.id));
      if (active != null && !jobs.containsKey(active!.id)) _stop();
      final rest = Map.of(jobs);
      jobs
        ..clear()
        ..addAll(order)
        ..addAll(rest);
    }
    _save();
    _run();
  }

  void cancelAuto(Film f) {
    jobs.removeWhere((_, j) => j.film == f.key && !j.manual && !j.done);
    if (active != null && !jobs.containsKey(active!.id)) _stop();
    _save();
  }

  Future<void> remove(Iterable<Job> selection) async {
    final targets = selection.toList();
    // 整部移除时先从调度队列移出，避免上一项停止时又启动同一批里的下一项。
    for (final job in targets) {
      jobs.remove(job.id);
    }
    if (targets.contains(active)) _stop();
    Object? failure;
    for (final j in targets) {
      try {
        if (Platform.isIOS) {
          await background.invokeMethod<void>('delete', {'id': j.id});
        }
        final d = dir(j);
        if (await d.exists()) await d.delete(recursive: true);
      } on Exception catch (e) {
        jobs[j.id] = j;
        failure = e;
      }
    }
    _save();
    _run();
    if (failure != null) throw failure;
  }

  String status(Job j) {
    if (j.original) return '旧版缓存 · 只读';
    if (j.done) return '已缓存';
    if (j.error.isNotEmpty) return j.error;
    if (j.paused || paused) return '已暂停';
    if (!online) return '等待网络';
    if (!allowed) return '等待 Wi-Fi';
    if (j == active) return '下载中 ${(j.progress * 100).toStringAsFixed(0)}%';
    return '排队中';
  }

  Future<void> _run() async {
    if (active != null || paused || !allowed) return;
    final queue =
        jobs.values.where((j) => !j.paused && !j.done && j.error.isEmpty);
    if (queue.isEmpty) return;
    final j = queue.where((j) => j.manual).firstOrNull ?? queue.first;
    active = j;
    _interrupted = false;
    notifyListeners();
    final client = HttpClient()
      ..connectionTimeout = const Duration(seconds: 10)
      ..userAgent = agent;
    _client = client;
    try {
      final f = film(j);
      final url = await mediaUrl(f.lines[j.line][j.index].url, client: client);
      if (_interrupted) return;
      if (Platform.isIOS) {
        await _appleSave(j, url, f.title);
        return;
      }
      final d = dir(j);
      await d.create(recursive: true);
      if (_interrupted) return;
      final path = await saveMedia(client, url, d, (v) {
        j.progress = v;
        notifyListeners();
      }, filter: lib.data['filter'] != false);
      if (!_interrupted) j.file = path;
    } catch (e) {
      if (!_interrupted) {
        j.error = e is PlatformException ? e.message ?? '下载失败' : errorLabel(e);
        if (++j.attempts <= 2 &&
            (e is TimeoutException ||
                e is SocketException ||
                e is PlatformException ||
                e is HttpException)) {
          final reason = j.error;
          j.error = '$reason · 稍后重试';
          Future.delayed(Duration(seconds: j.attempts * 6), () {
            if (jobs[j.id] == j && j.error == '$reason · 稍后重试' && !j.paused) {
              j.error = '';
              _save();
              _run();
            }
          });
        }
      }
    } finally {
      client.close(force: true);
      _client = null;
      active = null;
      _save();
      scheduleMicrotask(_run);
    }
  }

  Future<void> _appleSave(Job j, Uri url, String title) async {
    final timer = Timer.periodic(const Duration(seconds: 1), (_) async {
      final value =
          await background.invokeMethod<double>('progress', {'id': j.id});
      if (active == j && value != null) {
        j.progress = value;
        notifyListeners();
      }
    });
    try {
      await background.invokeMethod<bool>('save', {
        'id': j.id,
        'url': url.toString(),
        'wifi': lib.wifi,
        'title': '$title · ${episodeName(film(j), j.line, j.index)}'
      });
      if (!_interrupted) j.file = 'apple';
    } finally {
      timer.cancel();
    }
  }

  Future<Uri?> local(Job? job) async {
    if (job == null || !job.done) return null;
    if (job.file == 'apple') {
      final path =
          await background.invokeMethod<String>('file', {'id': job.id});
      if (path != null) return Uri.parse(path);
      job.file = '';
      job.error = '系统缓存已失效，请重新下载';
      _save();
      return null;
    }
    if (job.original) return Uri.parse(job.originalUrl);
    final path = File('${dir(job).path}/${job.file}');
    if (!await path.exists()) return null;
    if (job.file != 'index.m3u8') return path.uri;
    if (_local == null) {
      _local = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
      _local!.listen(_serve);
    }
    return Uri.parse('http://127.0.0.1:${_local!.port}/${job.id}/index.m3u8');
  }

  Future<void> _serve(HttpRequest request) async {
    final out = request.response;
    try {
      final parts = request.uri.pathSegments;
      final job = parts.length == 2 ? jobs[parts.first] : null;
      if (job == null ||
          !job.done ||
          !RegExp(r'^(index\.m3u8|\d+\.(ts|m4s|mp4|key|aac))$')
              .hasMatch(parts.last)) {
        out.statusCode = 404;
        return;
      }
      final file = File('${dir(job).path}/${parts.last}');
      if (!await file.exists()) {
        out.statusCode = 404;
        return;
      }
      final type = const {
            'm3u8': 'application/vnd.apple.mpegurl',
            'ts': 'video/mp2t',
            'aac': 'audio/aac',
            'key': 'application/octet-stream'
          }[parts.last.split('.').last] ??
          'video/mp4';
      out.headers.contentType = ContentType.parse(type);
      out.contentLength = await file.length();
      if (request.method != 'HEAD') await out.addStream(file.openRead());
    } on IOException {
      return;
    } finally {
      await out.close();
    }
  }

  @override
  void dispose() {
    _network?.cancel();
    _stop();
    _local?.close(force: true);
    super.dispose();
  }
}

Future<HttpClientResponse> _get(HttpClient client, Uri url) async {
  final req = await client.getUrl(url).timeout(const Duration(seconds: 12));
  final res = await req.close().timeout(const Duration(seconds: 16));
  if (res.statusCode != 200) throw HttpException('HTTP ${res.statusCode}');
  return res;
}

Future<void> _saveFile(HttpClientResponse res, File out,
    [ValueChanged<double>? progress]) async {
  final tmp = File('${out.path}.part');
  final sink = tmp.openWrite();
  int size = 0;
  try {
    await for (final chunk in res.timeout(const Duration(seconds: 18))) {
      sink.add(chunk);
      size += chunk.length;
      if (res.contentLength > 0) progress?.call(size / res.contentLength);
    }
  } finally {
    await sink.close();
  }
  if (size == 0 || (res.contentLength > 0 && size != res.contentLength)) {
    throw const HttpException('文件不完整');
  }
  await tmp.rename(out.path);
}

Future<String> saveMedia(
    HttpClient client, Uri url, Directory dir, ValueChanged<double> update,
    {bool filter = true}) async {
  for (int depth = 0; depth < 4; depth++) {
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
      await _saveFile(res, File('${dir.path}/video.$ext'), update);
      return 'video.$ext';
    }
    final raw = await utf8.decoder
        .bind(res)
        .join()
        .timeout(const Duration(seconds: 18));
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
    final resume =
        await stamp.exists() && await stamp.readAsString() == fingerprint;
    if (!resume) {
      for (final old in dir.listSync().whereType<File>()) {
        await old.delete();
      }
      await stamp.writeAsString(fingerprint);
    }
    int done = 0;
    for (final entry in files.entries) {
      final file = File('${dir.path}/${entry.key}');
      if (!resume || !await file.exists()) {
        await _saveFile(await _get(client, entry.value), file);
      }
      update(++done / files.length);
    }
    await File('${dir.path}/index.m3u8').writeAsString(manifest);
    return 'index.m3u8';
  }
  throw StateError('播放列表嵌套过多');
}
