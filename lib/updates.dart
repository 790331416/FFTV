import 'dart:convert';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'catalog.dart';
import 'library.dart';

const _channel = MethodChannel('com.ffvideo.fftv/updates');
const _repo = '790331416/FFTV';
const _assets = {
  'com.ffvideo.fftv.stable': 'Android.apk',
  'com.ffvideo.fftv.preview': 'Android-Preview.apk',
  'com.ffvideo.fftv.tv.stable': 'Android-TV.apk',
  'ios': 'iOS-unsigned.ipa',
};

String? updateLink(Map release, String installed, String package) {
  if (release['draft'] != false || release['prerelease'] != false) return null;
  final tag = release['tag_name'] as String;
  final asset = _assets[package];
  if (asset == null || !RegExp(r'^v\d+\.\d+\.\d+$').hasMatch(tag)) return null;
  final version = tag.substring(1);
  final local = installed.split('.').map(int.parse).toList();
  final remote = version.split('.').map(int.parse).toList();
  for (var i = 0; i < 3; i++) {
    if (remote[i] < local[i]) return null;
    if (remote[i] == local[i]) continue;
    final file = 'FFTV-$version-$asset';
    if (!(release['assets'] as List)
        .any((a) => a['name'] == file && a['state'] == 'uploaded')) {
      throw const FormatException();
    }
    return 'https://github.com/$_repo/releases/download/$tag/$file';
  }
  return null;
}

bool _checking = false;

Future<void> checkUpdate(BuildContext context, Library lib,
    {bool automatic = false}) async {
  if (_checking || !(Platform.isAndroid || Platform.isIOS)) return;
  final now = DateTime.now().millisecondsSinceEpoch;
  if (automatic &&
      (lib.data['autoUpdate'] == false ||
          now - (lib.data['updateChecked'] as int? ?? 0) <
              const Duration(days: 1).inMilliseconds)) return;
  _checking = true;
  try {
    final info = await _channel.invokeMapMethod<String, String>('info');
    if (info == null || !_assets.containsKey(info['package'])) return;
    final raw = await fetch(
        Uri.https('api.github.com', '/repos/$_repo/releases/latest'),
        limit: 262144,
        headers: {'User-Agent': 'FFTV'});
    final release = jsonDecode(raw) as Map;
    final link = updateLink(release, info['version']!, info['package']!);
    if (!context.mounted ||
        (automatic &&
            (ModalRoute.of(context)?.isCurrent != true ||
                lib.data['autoUpdate'] == false))) return;
    lib.data['updateChecked'] = now;
    lib.commit();
    if (link == null) {
      if (!automatic) {
        ScaffoldMessenger.of(context)
            .showSnackBar(const SnackBar(content: Text('已是最新正式版')));
      }
      return;
    }
    final open = await showDialog<bool>(
        context: context,
        builder: (ctx) => AlertDialog(
                title: Text("发现新版本 ${release['tag_name']}"),
                content: Text(Platform.isIOS
                    ? 'iPhone 和 iPad 安装前需要签名。是否下载未签名 IPA？'
                    : '将通过浏览器下载对应版本，安装时请按系统提示确认。请保留原应用和缓存。'),
                actions: [
                  TextButton(
                      onPressed: () => Navigator.pop(ctx, false),
                      child: const Text('稍后')),
                  FilledButton(
                      onPressed: () => Navigator.pop(ctx, true),
                      child: const Text('下载更新')),
                ]));
    if (open != true) return;
    final opened = await _channel.invokeMethod<bool>('open', link);
    if (opened != true && context.mounted) {
      await showDialog<void>(
          context: context,
          builder: (ctx) => AlertDialog(
                  title: const Text('请在其他设备下载'),
                  content: SelectableText(link),
                  actions: [
                    TextButton(
                        onPressed: () => Navigator.pop(ctx),
                        child: const Text('知道了'))
                  ]));
    }
  } on Exception {
    if (!automatic && context.mounted) {
      ScaffoldMessenger.of(context)
          .showSnackBar(const SnackBar(content: Text('暂时无法检查更新，请稍后再试')));
    }
  } finally {
    _checking = false;
  }
}

class UpdateSettings extends StatelessWidget {
  final Library lib;
  const UpdateSettings(this.lib, {super.key});
  @override
  Widget build(BuildContext context) => Column(children: [
        SwitchListTile.adaptive(
            title: const Text('自动检查更新'),
            subtitle: const Text('每天启动时检查一次，下载前会询问'),
            value: lib.data['autoUpdate'] != false,
            onChanged: (value) {
              lib.data['autoUpdate'] = value;
              lib.commit();
            }),
        ListTile(
            leading: const Icon(Icons.system_update_alt_rounded),
            title: const Text('检查更新'),
            subtitle: const Text('FFTV 1.1.1  ·  数据保存在本机'),
            trailing: const Icon(Icons.chevron_right),
            onTap: () => checkUpdate(context, lib))
      ]);
}
