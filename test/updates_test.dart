import 'package:fftv/updates.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  Map release(String tag, String asset) => {
        'tag_name': 'v$tag',
        'draft': false,
        'prerelease': false,
        'assets': [
          {'name': 'FFTV-$tag-$asset', 'state': 'uploaded'}
        ]
      };
  test(
      'new stable releases select the exact package and compare numeric versions',
      () {
    for (final entry in {
      'com.ffvideo.fftv.stable': 'Android.apk',
      'com.ffvideo.fftv.tv.stable': 'Android-TV.apk',
      'com.ffvideo.fftv.preview': 'Android-Preview.apk',
      'ios': 'iOS-unsigned.ipa',
    }.entries) {
      final data = release('1.10.0', entry.value);
      expect(updateLink(data, '1.9.9', entry.key),
          'https://github.com/790331416/FFTV/releases/download/v1.10.0/FFTV-1.10.0-${entry.value}');
      expect(updateLink(data, '1.10.0', entry.key), isNull);
      expect(updateLink(data, '2.0.0', entry.key), isNull);
    }
  });
  test('never offer a preview or a mismatched installer', () {
    const id = 'com.ffvideo.fftv.stable';
    final data = release('1.1.2', 'Android-TV.apk');
    expect(() => updateLink(data, '1.1.1', id), throwsFormatException);
    expect(updateLink({...data, 'prerelease': true}, '1.1.1', id), isNull);
    expect(updateLink({...data, 'draft': true}, '1.1.1', id), isNull);
    expect(updateLink(data, '1.1.1', 'com.ffvideo.app'), isNull);
  });
}
