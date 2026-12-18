import 'dart:async';
import 'dart:convert';
import 'dart:io';

typedef Json = Map<String, dynamic>;
const sources = {
  '电影天堂资源': 'https://caiji.dyttzyapi.com/api.php/provide/vod',
  '暴风资源': 'https://bfzyapi.com/api.php/provide/vod',
  '如意资源': 'https://cj.rycjapi.com/api.php/provide/vod',
  '红牛资源': 'https://www.hongniuzy2.com/api.php/provide/vod',
  '金鹰资源': 'https://jyzyapi.com/provide/vod/from/jinyingm3u8',
  '光速资源': 'https://api.guangsuapi.com/api.php/provide/vod/from/gsm3u8',
  '非凡影视': 'https://cj.ffzyapi.com/api.php/provide/vod',
  '360资源': 'https://360zy.com/api.php/provide/vod',
  '豪华资源': 'https://hhzyapi.com/api.php/provide/vod',
  '魔都资源': 'https://caiji.moduapi.cc/api.php/provide/vod',
};
const agent =
    'Mozilla/5.0 (Linux; Android 13) AppleWebKit/537.36 Chrome/120.0 Mobile Safari/537.36';
bool webUrl(String s) {
  final u = Uri.tryParse(s);
  return u != null && ['https', 'http'].contains(u.scheme) && u.host.isNotEmpty;
}

String errorLabel(Object e) {
  if (e is TimeoutException) return '连接超时';
  if (e is SocketException) return '网络连接失败';
  if (e is HandshakeException) return '安全连接失败';
  if (e is FormatException) return '数据格式异常';
  if (e is FileSystemException) return '本地文件读写失败，请检查可用空间';
  if (e is HttpException) return e.message;
  if (e is StateError) return e.message;
  return '暂时无法加载，请重试';
}

Future<String> fetch(Uri url,
    {int limit = 5 * 1024 * 1024,
    Map<String, String>? headers,
    HttpClient? shared}) async {
  final client = shared ?? (HttpClient()..userAgent = agent);
  Future<String> read() async {
    final req = await client.getUrl(url);
    headers?.forEach(req.headers.set);
    final res = await req.close();
    if (res.statusCode != 200) throw HttpException('HTTP ${res.statusCode}');
    final bytes = <int>[];
    await for (final part in res) {
      if (bytes.length + part.length > limit) throw const FormatException();
      bytes.addAll(part);
    }
    return utf8.decode(bytes, allowMalformed: true);
  }

  try {
    return await read().timeout(const Duration(seconds: 9));
  } finally {
    if (shared == null) client.close(force: true);
  }
}

String cleanId(dynamic v) {
  final s = v?.toString().trim() ?? '';
  if (RegExp(r'^\d+$').hasMatch(s)) return s;
  final n = double.tryParse(s);
  return n != null && n.isFinite && n == n.truncate()
      ? n.toInt().toString()
      : s;
}

class Episode {
  final String name, url;
  const Episode(this.name, this.url);
}

List<List<Episode>> parseLines(String raw) {
  final lines = <List<Episode>>[];
  for (final line in raw.split(r'$$$')) {
    final items = <Episode>[];
    for (final pair in line.split('#')) {
      final i = pair.indexOf(r'$');
      final url = pair.substring(i + 1).trim();
      if (!webUrl(url)) continue;
      final label = i > 0 ? pair.substring(0, i).trim() : '';
      items
          .add(Episode(label.isEmpty ? '第 ${items.length + 1} 集' : label, url));
    }
    if (items.isNotEmpty) lines.add(items);
  }
  return lines;
}

class Film {
  final String source;
  final Json data;
  Film(this.source, this.data);
  String field(String k) => data[k]?.toString().trim() ?? '';
  String get id => cleanId(data['vod_id']);
  String get key => '$source|$id';
  String get title => field('vod_name');
  String get cover =>
      field('vod_pic').replaceFirst('vod.dyttimage.com', 'img.dytt-tupian.com');
  // 首页横幅与海报共用同一条推荐，避免为同一部影片重复查询。
  Future<String?>? _coverRequest;
  Future<String?> alternateCover(List<String> enabled) =>
      _coverRequest ??= _findCover(enabled);

  Future<String?> _findCover(List<String> enabled) async {
    for (final name in enabled.take(2)) {
      final base = sources[name];
      if (base == null) continue;
      final url = Uri.parse(base).replace(
          queryParameters: {'ac': 'videolist', 'wd': title, 'pg': '1'});
      try {
        final data = jsonDecode(await fetch(url));
        if (data is! Map) continue;
        final rows = data['list'];
        if (rows is! List) continue;
        for (final row in rows.whereType<Json>()) {
          if (cleanId(row['vod_douban_id']) != id) continue;
          final match = Film(name, row);
          if (match.title == title && webUrl(match.cover)) return match.cover;
        }
      } on Exception {
        continue;
      }
    }
    return null;
  }

  String get note => field('vod_remarks');
  String get type => field('type_name');
  String get info => [field('vod_year'), field('vod_area'), type]
      .where((v) => v.isNotEmpty)
      .join(' · ');
  String get intro =>
      field('vod_content').replaceAll(RegExp('<[^>]*>|&nbsp;'), ' ').trim();
  late final lines = _lines();
  List<List<Episode>> _lines() {
    final parsed = parseLines(field('vod_play_url'));
    final original = data['originalLines'] as Map?;
    if (parsed.isNotEmpty || original == null) return parsed;
    final last = original.keys
        .map((key) => int.parse(key))
        .reduce((a, b) => a > b ? a : b);
    return List.generate(last + 1, (line) {
      final episodes = original['$line'] as Map?;
      final count = episodes == null
          ? 1
          : episodes.keys
                  .map((key) => int.parse(key))
                  .reduce((a, b) => a > b ? a : b) +
              1;
      return List.generate(
          count, (i) => Episode('第 ${i + 1} 集', episodes?['$i'] ?? ''));
    });
  }

  bool get allowed =>
      id.isNotEmpty &&
      title.isNotEmpty &&
      !RegExp(r'伦理|情色|色情|18禁|性爱|做爱|肉蒲团|金瓶梅|无码|有码|三级片|成人(影?片|电影|动漫)|福利(片|视频)|\bav\b',
              caseSensitive: false)
          .hasMatch(title) &&
      !RegExp('伦理|福利片|成人|情色').hasMatch(type);
  Json toJson() => {'source': source, 'data': data};
  factory Film.read(Json x) => Film(x['source'], x['data']);
}

class Catalog {
  final _failures = <String, int>{};
  final _cooldown = <String, DateTime>{};
  bool cooling(String name) =>
      _cooldown[name]?.isAfter(DateTime.now()) ?? false;
  void reset(String name) {
    _failures.remove(name);
    _cooldown.remove(name);
  }

  Future<List<Film>> query(String name,
      {String? term, String? id, int page = 1}) async {
    final base = sources[name];
    if (base == null) throw StateError('旧来源已停止服务');
    final hosts = [
      base,
      if (name == '电影天堂资源')
        for (int i = 2; i <= 5; i++) 'https://dyttzy$i.tv/api.php/provide/vod'
    ];
    Object? failure;
    for (final host in hosts) {
      try {
        final uri = Uri.parse(host).replace(queryParameters: {
          'ac': 'videolist',
          if (term != null) 'wd': term,
          if (id != null) 'ids': id,
          'pg': '$page'
        });
        final json = jsonDecode(await fetch(uri));
        if (json is! Map || json['list'] is! List) {
          throw const FormatException();
        }
        final results = (json['list'] as List)
            .whereType<Json>()
            .map((v) => Film(name, v))
            .where((f) => f.allowed && (id == null || f.id == id))
            .toList();
        reset(name);
        return results;
      } catch (e) {
        failure = e;
      }
    }
    if ((_failures[name] = (_failures[name] ?? 0) + 1) >= 2) {
      _cooldown[name] = DateTime.now().add(const Duration(minutes: 5));
    }
    throw failure!;
  }

  Future<Film> detail(Film f) async {
    final list = await query(f.source, id: f.id);
    if (list.isEmpty) throw StateError('该来源已下架此影片');
    if (list.first.lines.isEmpty) throw StateError('该来源没有可播放的剧集');
    return list.first;
  }

  Future<List<Film>> recommend(bool movie, String tag, int page) async {
    final uri = Uri.https('movie.douban.com', '/j/search_subjects', {
      'type': movie ? 'movie' : 'tv',
      'tag': tag,
      'sort': 'recommend',
      'page_limit': '18',
      'page_start': '${page * 18}'
    });
    final json = jsonDecode(
        await fetch(uri, headers: {'Referer': 'https://movie.douban.com/'}));
    return (json['subjects'] as List)
        .whereType<Json>()
        .map((v) => Film('豆瓣', {
              'vod_id': v['id'],
              'vod_name': v['title'],
              'vod_pic': v['cover'],
              'vod_remarks': v['rate']
            }))
        .where((f) => f.allowed)
        .toList();
  }
}

Future<Uri> mediaUrl(String input, {HttpClient? client}) async {
  final original = Uri.parse(input);
  final urls = [
    original,
    if (RegExp(r'^vip\.dytt-(watch|broadcast|cinema|cine|hot)\.com$')
        .hasMatch(original.host))
      original.replace(host: 'vip.dytt-tvs.com')
  ];
  for (final u in urls) {
    if (RegExp(r'\.(m3u8|mp4|mkv|mov|m4v|ts|webm)$', caseSensitive: false)
        .hasMatch(u.path)) return u;
    try {
      final body = (await fetch(u, limit: 524288, shared: client))
          .replaceAll(r'\/', '/');
      if (body.trimLeft().startsWith('#EXTM3U')) return u;
      final found = RegExp(r'''https?://[^\s"'<>]+?\.(?:m3u8|mp4)[^\s"'<>]*''',
              caseSensitive: false)
          .firstMatch(body);
      if (found != null) return Uri.parse(found[0]!.replaceAll('&amp;', '&'));
    } catch (_) {
      if (u == urls.last) rethrow;
    }
  }
  return original;
}
