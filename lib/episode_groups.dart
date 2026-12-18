import 'catalog.dart';

class EpisodeGroups {
  final pages = <List<int>>[];
  final labels = <String>[];
  final numbers = <int>[];
  int last = 0;
  static final _name = RegExp(r'^(?:第\s*)?(\d{1,5})(?:\s*[集话期])?(?:上|中|下)?$');

  EpisodeGroups(List<Episode> episodes) {
    for (final ep in episodes) {
      final match = _name.firstMatch(ep.name);
      numbers.add(match == null ? 0 : int.parse(match[1]!));
    }
    // 只有剧集编号明确时才按片源集号分组。日期、节目标题等保持来源顺序。
    if (numbers.where((n) => n > 0).length < episodes.length / 2) {
      for (int i = 0; i < numbers.length; i++) {
        numbers[i] = i + 1;
      }
    }
    final buckets = <int, List<int>>{};
    for (int i = 0; i < numbers.length; i++) {
      final n = numbers[i];
      if (n > last) last = n;
      buckets.putIfAbsent(n == 0 ? -1 : (n - 1) ~/ 40, () => []).add(i);
    }
    for (final key in buckets.keys.toList()..sort()) {
      final first = key * 40 + 1;
      final end = (first + 39).clamp(0, last);
      pages.add(buckets[key]!);
      labels.add(key < 0 ? '特别篇' : '$first–$end');
    }
  }

  Iterable<int> inRange(int start, int end) => numbers
      .asMap()
      .keys
      .where((i) => numbers[i] >= start && numbers[i] <= end);
}
