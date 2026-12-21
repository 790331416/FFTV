import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:connectivity_plus/connectivity_plus.dart';
import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'catalog.dart';
import 'library.dart';
import 'media_download.dart';
import 'download_task.dart';
export 'media_download.dart' show saveMedia;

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
  final _tasks = <Job, DownloadTask>{};
  final _retryTimers = <Job, Timer>{};
  final _removing = <String>{};
  bool _closed = false, _streaming = false;
  bool _protectPlayback = false;
  final backgroundLoad = BackgroundLoad();
  String? _lastFilm;
  Timer? _meter;
  bool get streaming => _streaming;
  Job? get waitingRetry =>
      allowed && !paused ? _retryTimers.keys.firstOrNull : null;
  int get concurrency => lib.data['downloadConcurrency'] ?? 3;
  int get limit => _protectPlayback ? 1 : concurrency;
  bool get protectingPlayback => _protectPlayback;
  bool isActive(Job job) => _tasks[job]?.stopped == false;
  Iterable<Job> get running => _tasks.keys.where(isActive);
  Job? get active => running.firstOrNull;
  double speed(Job j) => _tasks[j]?.bytesPerSecond ?? 0;
  int? remaining(Job j) => _tasks[j]?.remaining;
  double get totalSpeed => running.fold<double>(0, (n, j) => n + speed(j));
  bool retrying(Job j) => _retryTimers.containsKey(j);
  String retryStatus(Job j) => _tasks[j]?.retry ?? '';
  void setConcurrency(int value) {
    if (value < 1 || value > 5) throw RangeError.range(value, 1, 5);
    lib.data['downloadConcurrency'] = value;
    lib.commit();
    _adjust();
  }

  void setStreaming(bool value,
      {int bufferedMs = 0,
      bool buffering = false,
      bool bufferedToEnd = false}) {
    if (_closed) return;
    // 进入与退出阈值分开，避免缓冲在一个分片附近波动时反复取消下载。
    final protect = value &&
        (buffering ||
            !bufferedToEnd &&
                (bufferedMs < 6000 ||
                    (_protectPlayback && bufferedMs < 18000)));
    if (value == _streaming && protect == _protectPlayback) return;
    _streaming = value;
    _protectPlayback = protect;
    debugPrint(
        'FFTV playback: streaming=$value bufferMs=$bufferedMs buffering=$buffering downloadLimit=$limit');
    _adjust();
  }

  void _adjust() {
    for (final j in running.toList().skip(limit)) {
      // 直链和系统下载不能确保按字节续传，允许在途文件结束后再收缩。
      if (_tasks[j]!.segmented) _stop(j);
    }
    _run();
    notifyListeners();
  }

  bool online = false, unmetered = false;
  bool get paused => lib.data['paused'] == true;
  bool get allowed => online && (!lib.wifi || unmetered);
  StreamSubscription<List<ConnectivityResult>>? _network;
  HttpServer? _local;
  Directory dir(Job j) => Directory('${lib.root.path}/media/${j.id}');
  // 下载进度每秒刷新，避免为每个活动任务反复解析整部剧的选集。
  final _films = <String, Film>{};
  Film film(Job j) {
    final stored = lib.programs[j.film] as Json;
    final known = _films[j.film];
    if (known != null && identical(known.data, stored['data'])) return known;
    return _films[j.film] = Film.read(stored);
  }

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
    if (_closed) return;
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

  void _stop([Job? only]) {
    for (final entry in _tasks.entries) {
      if (only != null && entry.key != only || entry.value.stopped) continue;
      entry.value.cancel();
      if (Platform.isIOS) {
        background.invokeMethod<void>('cancel', {'id': entry.key.id});
      }
    }
  }

  void _forget(Job job) {
    _retryTimers.remove(job)?.cancel();
    _stop(job);
  }

  void _removeAutomatic(String key, Set<String> keep) {
    jobs.removeWhere((id, j) {
      if (j.film != key || j.manual || j.done || keep.contains(id)) {
        return false;
      }
      _forget(j);
      return true;
    });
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
    if (pause) _stop(j);
    final retry = _retryTimers.remove(j);
    retry?.cancel();
    if (retry != null) j.error = '';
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
      if (_removing.contains(id)) continue;
      final job = jobs.putIfAbsent(id, () => Job(f.key, line, i, id, !auto));
      if (!auto) {
        _retryTimers.remove(job)?.cancel();
        job.attempts = 0;
        job.manual = true;
        job.paused = false;
        job.error = '';
      }
      ids.add(id);
    }
    if (auto) {
      final order = <String, Job>{for (final id in ids) id: jobs[id]!};
      _removeAutomatic(f.key, order.keys.toSet());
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
    _removeAutomatic(f.key, {});
    _save();
    _run();
  }

  Future<void> remove(Iterable<Job> selection) async {
    final targets = selection.toList();
    // 整部移除时先从调度队列移出，避免上一项停止时又启动同一批里的下一项。
    for (final job in targets) {
      _removing.add(job.id);
      _forget(job);
      jobs.remove(job.id);
    }
    await Future.wait([
      for (final j in targets)
        if (_tasks[j] case final task?) task.finished.future
    ]);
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
      } finally {
        _removing.remove(j.id);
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
    if (isActive(j)) {
      return '下载中 ${(j.progress * 100).floor()}%';
    }
    return '排队中';
  }

  Job? _pick() {
    final candidates = <String, Job>{};
    final busy = {for (final job in running) job.film};
    final busyIds = {for (final j in _tasks.keys) j.id};
    for (final job in jobs.values) {
      if (job.done ||
          job.paused ||
          job.error.isNotEmpty ||
          busyIds.contains(job.id)) continue;
      final first = candidates[job.film];
      if (first == null || (!first.manual && job.manual)) {
        candidates[job.film] = job;
      }
    }
    if (candidates.isEmpty) return null;
    // 同等优先级时，轮流给不同剧集分配空位。
    final list = candidates.values.toList();
    final start =
        (list.indexWhere((j) => j.film == _lastFilm) + 1) % list.length;
    Job? best;
    var score = -1;
    for (int i = 0; i < list.length; i++) {
      final job = list[(i + start) % list.length];
      final rank = (busy.contains(job.film) ? 0 : 2) + (job.manual ? 1 : 0);
      if (rank > score) {
        best = job;
        score = rank;
      }
    }
    return best;
  }

  void _run() {
    if (_closed || paused || !allowed) return;
    var started = false;
    while (_tasks.length < limit) {
      final j = _pick();
      if (j == null) break;
      final task = DownloadTask(
          () => _protectPlayback ? 1 : backgroundLoad.segments, j.attempts);
      _tasks[j] = task;
      _lastFilm = j.film;
      started = true;
      unawaited(_download(j, task));
    }
    if (started) {
      _meter ??= Timer.periodic(const Duration(seconds: 1), (_) {
        for (final j in running) {
          _tasks[j]!.sample(j.progress);
        }
        notifyListeners();
      });
      notifyListeners();
    }
  }

  Future<void> _download(Job j, DownloadTask task) async {
    final client = task.client;
    try {
      final f = film(j);
      final url = await mediaUrl(f.lines[j.line][j.index].url, client: client);
      task.checkRunning();
      if (Platform.isIOS) {
        await _appleSave(j, url, f.title);
        return;
      }
      final d = dir(j);
      await d.create(recursive: true);
      task.checkRunning();
      final path = await saveMedia(client, url, d, (v) {
        if (!task.stopped) j.progress = v.clamp(0.0, 1.0);
      }, task: task, filter: lib.data['filter'] != false);
      if (!task.stopped) {
        j.file = path;
        j.progress = 1;
        j.attempts = 0;
      }
    } catch (e) {
      if (!task.stopped) {
        j.attempts = task.attempts;
        j.error = downloadCause(e);
        if (retryableDownload(e) && j.attempts < maxRetries) _retryLater(j);
      }
    } finally {
      client.close(force: true);
      _tasks.remove(j);
      task.finished.complete();
      if (_tasks.isEmpty) {
        _meter?.cancel();
        _meter = null;
      }
      if (!_closed) {
        _save();
        scheduleMicrotask(_run);
      }
    }
  }

  void _retryLater(Job j) {
    final n = ++j.attempts;
    j.error = '${j.error} · $n/$maxRetries 稍后重试';
    _retryTimers[j] = Timer(Duration(seconds: (2 << n).clamp(4, 60)), () {
      _retryTimers.remove(j);
      j.error = '';
      _save();
      _run();
    });
  }

  Future<void> _appleSave(Job j, Uri url, String title) async {
    final timer = Timer.periodic(const Duration(seconds: 1), (_) async {
      final value =
          await background.invokeMethod<double>('progress', {'id': j.id});
      if (isActive(j) && value != null) {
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
      if (isActive(j)) j.file = 'apple';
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
    _closed = true;
    _meter?.cancel();
    for (final timer in _retryTimers.values) {
      timer.cancel();
    }
    _network?.cancel();
    _stop();
    _local?.close(force: true);
    super.dispose();
  }
}
