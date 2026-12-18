import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:flutter/foundation.dart';
import 'catalog.dart';

const tvMode = bool.fromEnvironment('TV');

class Library extends ChangeNotifier {
  final Directory root;
  Library(this.root);
  final api = Catalog();
  Json data = {};
  String? saveError;
  File get index => File('${root.path}/library.json');
  Map get history => data.putIfAbsent('history', () => <String, dynamic>{});
  Map get saved => data.putIfAbsent('saved', () => <String, dynamic>{});
  Map get programs => data.putIfAbsent('programs', () => <String, dynamic>{});
  Map get prefs => data.putIfAbsent('prefs', () => <String, dynamic>{});
  List<String> get keywords => List<String>.from(data['keywords'] ?? []);
  List<String> get enabled =>
      List<String>.from(data['enabled'] ?? sources.keys.take(6));
  bool get wifi => data['wifi'] ?? true;
  bool get autoplay => data['autoplay'] ?? true;
  List<Film> get recent => history.keys
      .toList()
      .reversed
      .where(programs.containsKey)
      .map((k) => Film.read(programs[k]))
      .toList();
  List<Film> get favorites => saved.keys
      .toList()
      .reversed
      .where(programs.containsKey)
      .map((k) => Film.read(programs[k]))
      .toList();
  Json config(Film f) => prefs.putIfAbsent(f.key, () => <String, dynamic>{});
  void load() {
    if (index.existsSync()) data = jsonDecode(index.readAsStringSync());
  }

  void remember(Film f, int line, int number, int position, int duration) {
    programs[f.key] = f.toJson();
    history.remove(f.key);
    history[f.key] = {
      'line': line,
      'index': number,
      'position': position,
      'duration': duration,
      'url': f.lines[line][number].url
    };
    if (history.length > 150) history.remove(history.keys.first);
    commit();
  }

  void favorite(Film f) {
    programs[f.key] = f.toJson();
    if (saved.containsKey(f.key)) {
      saved.remove(f.key);
    } else {
      saved[f.key] = true;
    }
    commit();
  }

  void search(String keyword) {
    data['keywords'] = [
      keyword,
      ...keywords.where((x) => x != keyword).take(14)
    ];
    commit();
  }

  bool _saving = false, _pending = false;
  Future<void> commit() async {
    _pending = true;
    scheduleMicrotask(notifyListeners);
    if (_saving) return;
    _saving = true;
    try {
      while (_pending) {
        _pending = false;
        final tmp = File('${index.path}.part');
        await tmp.writeAsString(jsonEncode(data), flush: true);
        await tmp.rename(index.path);
        if (saveError != null) {
          saveError = null;
          notifyListeners();
        }
      }
    } on FileSystemException catch (e) {
      saveError = errorLabel(e);
      notifyListeners();
    } finally {
      _saving = false;
    }
  }
}

String timeText(int seconds) {
  String two(int n) => n.toString().padLeft(2, '0');
  return '${seconds >= 3600 ? "${seconds ~/ 3600}:" : ""}${two(seconds ~/ 60 % 60)}:${two(seconds % 60)}';
}

String episodeName(Film f, int line, int i,
    {bool compact = false, bool spaced = false}) {
  final label = line < f.lines.length && i < f.lines[line].length
      ? f.lines[line][i].name
      : '${i + 1}';
  final match = RegExp(r'^(?:第\s*)?0*(\d+)(?:\s*[集话期])?$').firstMatch(label);
  if (match == null) {
    return label.replaceFirstMapped(
        RegExp(r'^第0+(\d+)集([上中下])$'), (m) => '第${m[1]}集${m[2]}');
  }
  final number = match[1]!;
  if (compact) return number;
  if (spaced && label.endsWith('集')) return '第 $number 集';
  return RegExp(r'^\d+$').hasMatch(label)
      ? '第 $number 集'
      : label.replaceFirst(RegExp(r'\d+'), number);
}

List<int> autoWindow(int current, int total, int position, int duration) {
  final anchor = current + (duration > 0 && position * 2 >= duration ? 1 : 0);
  final end = (anchor + 100).clamp(0, total - 1);
  if (end <= anchor) return [];
  return [
    anchor + 1,
    if (end > anchor + 1) end,
    for (var i = anchor + 2; i < end; i++) i
  ];
}
