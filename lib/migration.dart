import 'dart:io';
import 'package:flutter/services.dart';
import 'catalog.dart';
import 'offline.dart';

Future<void> importOriginal(Downloads q) async {
  if (!Platform.isAndroid || q.lib.data['legacyImported'] == true) return;
  try {
    final rows = await const MethodChannel('com.ffvideo.fftv/player')
        .invokeListMethod<Map>('original');
    if (rows == null || rows.isEmpty) return;
    mergeOriginal(q, rows);
    q.lib.data['legacyImported'] = true;
    await q.lib.commit();
  } on PlatformException catch (e) {
    q.lib.saveError = e.message;
  }
}

void mergeOriginal(Downloads q, List<Map> rows) {
  final lib = q.lib;
  final cached = <String, List<Map>>{};
  for (final r in rows) {
    final source = r['source'] as String, id = r['id'] as String;
    if (source.isEmpty || id.isEmpty) continue;
    final key = '$source|$id';
    final data = lib.programs.putIfAbsent(
        key,
        () => Film(source, {
              'vod_id': id,
              'vod_name': r['title'],
              'vod_pic': r['cover']
            }).toJson())['data'] as Json;
    if (data['vod_name'] == '' && r['title'] != '') {
      data['vod_name'] = r['title'];
    }
    if (r['kind'] == 'history') {
      lib.history.putIfAbsent(
          key,
          () => {
                for (final field in ['index', 'line', 'position', 'duration'])
                  field: r[field]
              });
    } else if (r['kind'] == 'favorite') {
      lib.saved[key] = true;
    } else if (r['kind'] == 'cache' && webUrl(r['url'])) {
      cached.putIfAbsent(key, () => []).add(r);
    }
  }
  for (final group in cached.entries) {
    final film = Film.read(lib.programs[group.key]);
    final byLine = <String, Map<String, String>>{};
    for (final r in group.value) {
      final int line = r['line'], index = r['index'];
      if (line < 0 || index < 0) continue;
      final id = cacheId(film, line, index);
      q.jobs.putIfAbsent(
          id,
          () => Job(group.key, line, index, id, true)
            ..originalUrl = r['url']
            ..originalHls = r['hls'] == true);
      byLine.putIfAbsent('$line', () => {})['$index'] = r['url'];
    }
    if (byLine.isNotEmpty) film.data['originalLines'] = byLine;
  }
  lib.data['downloads'] = q.jobs.values.map((j) => j.toJson()).toList();
}
