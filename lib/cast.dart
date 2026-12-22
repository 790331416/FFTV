import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:flutter/material.dart';
import 'native_player.dart';
import 'package:xml/xml.dart';
import 'common.dart';
import 'catalog.dart';

class Renderer {
  final String name, service;
  final Uri url;
  Renderer(this.name, this.service, this.url);

  Future<void> command(String verb,
      [Map<String, String> args = const {}]) async {
    final body = XmlBuilder();
    body.element('s:Envelope', attributes: {
      'xmlns:s': 'http://schemas.xmlsoap.org/soap/envelope/',
      's:encodingStyle': 'http://schemas.xmlsoap.org/soap/encoding/'
    }, nest: () {
      body.element('s:Body', nest: () {
        body.element('u:$verb', attributes: {'xmlns:u': service}, nest: () {
          body.element('InstanceID', nest: 0);
          args.forEach((k, v) => body.element(k, nest: v));
        });
      });
    });
    final client = HttpClient()..connectionTimeout = const Duration(seconds: 4);
    try {
      final req = await client.postUrl(url);
      req.followRedirects = false;
      req.headers.set('Content-Type', 'text/xml; charset="utf-8"');
      req.headers.set('SOAPACTION', '"$service#$verb"');
      req.add(utf8.encode(body.buildDocument().toXmlString()));
      final res = await req.close().timeout(const Duration(seconds: 7));
      if (res.statusCode != 200) {
        throw HttpException('电视未接受操作（${res.statusCode}）');
      }
    } finally {
      client.close(force: true);
    }
  }
}

Future<List<Renderer>> discover() async {
  final socket = await RawDatagramSocket.bind(InternetAddress.anyIPv4, 0);
  final found = <String, Future<Renderer?>>{};
  socket.listen((e) {
    if (e != RawSocketEvent.read) return;
    final p = socket.receive();
    if (p == null) return;
    final text = utf8.decode(p.data, allowMalformed: true);
    final address = RegExp(r'location:\s*([^\r\n]+)', caseSensitive: false)
        .firstMatch(text)?[1]
        ?.trim();
    if (address == null || !webUrl(address)) return;
    final uri = Uri.parse(address);
    if (uri.host != p.address.address || found.containsKey(address)) return;
    found[address] = () async {
      try {
        final xml = XmlDocument.parse(await fetch(uri, limit: 300000)
            .timeout(const Duration(seconds: 4)));
        final name = xml.findAllElements('friendlyName').first.innerText;
        for (final svc in xml.findAllElements('service')) {
          final type = svc.getElement('serviceType')?.innerText ?? '';
          if (!type.startsWith('urn:schemas-upnp-org:service:AVTransport:')) {
            continue;
          }
          final dest =
              uri.resolve(svc.getElement('controlURL')!.innerText.trim());
          if (dest.host == uri.host && webUrl(dest.toString())) {
            return Renderer(name, type, dest);
          }
        }
      } catch (_) {
        return null;
      }
      return null;
    }();
  });
  try {
    const msg =
        'M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: "ssdp:discover"\r\nMX: 2\r\nST: urn:schemas-upnp-org:device:MediaRenderer:1\r\n\r\n';
    socket.send(ascii.encode(msg), InternetAddress('239.255.255.250'), 1900);
    await Future<void>.delayed(const Duration(seconds: 3));
  } finally {
    socket.close();
  }
  return (await Future.wait(found.values)).whereType<Renderer>().toList();
}

// 缓存只用于本机。选中电视后才解析同一集的在线地址，避免向电视发送本机文件路径。
Future<Uri> castStream(Episode episode, Uri? online) async {
  final url = online ?? await mediaUrl(episode.url);
  if (!webUrl(url.toString()) ||
      url.host == 'localhost' ||
      InternetAddress.tryParse(url.host)?.isLoopback == true) {
    throw StateError('这集暂无可投屏的在线地址');
  }
  return url;
}

Future<void> castSheet(BuildContext context, NativePlayer player, String title,
    Episode episode, Uri? online) async {
  var search = discover();
  Renderer? connected;
  bool busy = false;
  String failure = '';
  await showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      builder: (ctx) => StatefulBuilder(builder: (ctx, refresh) {
            Future<void> act(Future<void> Function() action) async {
              if (busy) return;
              refresh(() {
                busy = true;
                failure = '';
              });
              try {
                await action();
              } catch (e) {
                failure = online == null && connected == null
                    ? '投屏失败，手机可继续播放缓存。${errorLabel(e)}'
                    : errorLabel(e);
              } finally {
                if (ctx.mounted) refresh(() => busy = false);
              }
            }

            return SafeArea(
                child: ListView(
                    shrinkWrap: true,
                    padding: const EdgeInsets.all(16),
                    children: [
                  Text(connected?.name ?? '选择投屏设备', style: heading),
                  Text(title, style: small),
                  if (online == null)
                    const Text('电视将在线播放本集，手机保留本地缓存。', style: small),
                  if (busy) const LinearProgressIndicator(),
                  if (failure.isNotEmpty)
                    Text(failure, style: const TextStyle(color: Colors.orange)),
                  if (connected == null)
                    FutureBuilder(
                        future: search,
                        builder: (_, snapshot) {
                          if (snapshot.connectionState !=
                              ConnectionState.done) {
                            return const Blank('正在查找局域网中的电视…',
                                icon: Icons.cast);
                          }
                          if (snapshot.data?.isNotEmpty != true) {
                            return Blank('未发现电视，请检查设备是否连接同一 Wi-Fi',
                                icon: Icons.cast,
                                retry: () =>
                                    refresh(() => search = discover()));
                          }
                          return Column(children: [
                            for (final tv in snapshot.data!)
                              ListTile(
                                  leading: const Icon(Icons.tv),
                                  title: Text(tv.name),
                                  onTap: () => act(() async {
                                        final url =
                                            await castStream(episode, online);
                                        if (!ctx.mounted || player.closed) {
                                          return;
                                        }
                                        await tv.command('SetAVTransportURI', {
                                          'CurrentURI': url.toString(),
                                          'CurrentURIMetaData': ''
                                        });
                                        await tv
                                            .command('Play', {'Speed': '1'});
                                        connected = tv;
                                        if (!player.closed) {
                                          await player.pause();
                                        }
                                      }))
                          ]);
                        })
                  else
                    Row(
                        mainAxisAlignment: MainAxisAlignment.spaceEvenly,
                        children: [
                          IconButton(
                              icon: const Icon(Icons.play_arrow),
                              onPressed: () => act(() =>
                                  connected!.command('Play', {'Speed': '1'}))),
                          IconButton(
                              icon: const Icon(Icons.pause),
                              onPressed: () =>
                                  act(() => connected!.command('Pause'))),
                          IconButton(
                              icon: const Icon(Icons.stop),
                              onPressed: () => act(() async {
                                    await connected!.command('Stop');
                                    connected = null;
                                  }))
                        ])
                ]));
          }));
}
