import 'dart:convert';
import 'package:flutter/services.dart';
import 'package:video_player/video_player.dart'
    show Caption, SubRipCaptionFile, WebVTTCaptionFile;

class ExternalSubtitles {
  final List<Caption> cues;

  ExternalSubtitles._(this.cues);

  factory ExternalSubtitles.parse(List<int> bytes) {
    final text = utf8.decode(bytes).trimLeft();
    final cues = text.startsWith('WEBVTT')
        ? WebVTTCaptionFile(text).captions
        : SubRipCaptionFile(text).captions;
    if (cues.isEmpty) throw const FormatException('没有有效字幕');
    cues.sort((a, b) => a.start.compareTo(b.start));
    return ExternalSubtitles._(cues);
  }

  static Future<ExternalSubtitles?> pick() async {
    const picker = MethodChannel('com.ffvideo.fftv/subtitles');
    final bytes = await picker.invokeMethod<Uint8List>('pick');
    return bytes == null ? null : ExternalSubtitles.parse(bytes);
  }

  String at(int milliseconds) {
    int start = 0, end = cues.length;
    while (start < end) {
      final mid = (start + end) ~/ 2;
      if (cues[mid].start.inMilliseconds <= milliseconds) {
        start = mid + 1;
      } else {
        end = mid;
      }
    }
    if (start == 0) return '';
    final cue = cues[start - 1];
    return milliseconds < cue.end.inMilliseconds ? cue.text : '';
  }
}
