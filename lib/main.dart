import 'package:flutter/material.dart';
import 'package:path_provider/path_provider.dart';
import 'library.dart';
import 'appearance.dart';
import 'offline.dart';
import 'home.dart';
import 'collection.dart';
import 'common.dart';
import 'notice.dart';
import 'migration.dart';
import 'updates.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  if (tvMode) {
    FocusManager.instance.highlightStrategy =
        FocusHighlightStrategy.alwaysTraditional;
  }
  try {
    final library = Library(await getApplicationSupportDirectory())..load();
    final queue = Downloads(library);
    await queue.start();
    await importOriginal(queue);
    runApp(FFTV(queue));
  } catch (e) {
    runApp(const MaterialApp(
        home: Scaffold(body: Center(child: Text('无法读取本机资料，请检查存储空间后重新打开。')))));
  }
}

class FFTV extends StatelessWidget {
  final Downloads queue;
  const FFTV(this.queue, {super.key});
  @override
  Widget build(BuildContext context) {
    final light = fftvTheme(false), dark = fftvTheme(true);
    return ListenableBuilder(
        listenable: queue.lib,
        child: Shell(queue),
        builder: (_, child) => MaterialApp(
            debugShowCheckedModeBanner: false,
            title: 'FFTV',
            theme: light,
            darkTheme: dark,
            themeMode: (queue.lib.data['dark'] ?? tvMode)
                ? ThemeMode.dark
                : ThemeMode.light,
            home: child));
  }
}

class Shell extends StatefulWidget {
  final Downloads q;
  const Shell(this.q, {super.key});
  @override
  State<Shell> createState() => _ShellState();
}

class _ShellState extends State<Shell> {
  int tab = 0;
  late final DownloadNotice notice;
  @override
  void initState() {
    super.initState();
    notice = DownloadNotice(widget.q, (key) {
      if (!mounted || !widget.q.lib.programs.containsKey(key)) return;
      setState(() => tab = 3);
      push(context, DownloadGroup(widget.q, key));
    }, (text) {
      if (mounted) message(context, text);
    });
    notice.start();
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) checkUpdate(context, widget.q.lib, automatic: true);
    });
  }

  @override
  void dispose() {
    notice.dispose();
    super.dispose();
  }

  static const items = [
    (Icons.explore_outlined, Icons.explore, '发现'),
    (Icons.favorite_border, Icons.favorite, '收藏'),
    (Icons.history, Icons.history, '历史'),
    (Icons.download_outlined, Icons.download, '下载'),
    (Icons.settings_outlined, Icons.settings, '设置')
  ];
  @override
  Widget build(BuildContext context) {
    final q = widget.q;
    final size = MediaQuery.sizeOf(context);
    final wide = size.width >= 720 && size.height >= 540;
    final sidebar = wide &&
        size.width >= 1024 &&
        (tvMode || Theme.of(context).platform == TargetPlatform.iOS);
    final primary = Theme.of(context).colorScheme.primary;
    void select(int i) => setState(() => tab = i);
    final pages = IndexedStack(index: tab, children: [
      Home(q, onTab: select),
      Shelf(q, true),
      Shelf(q, false),
      DownloadList(q),
      Settings(q)
    ]);
    return Scaffold(
        bottomNavigationBar: wide
            ? null
            : NavigationBar(
                selectedIndex: tab,
                onDestinationSelected: select,
                destinations: [
                    for (final item in items)
                      NavigationDestination(
                          icon: Icon(item.$1),
                          selectedIcon: Icon(item.$2, color: primary),
                          label: item.$3)
                  ]),
        body: SafeArea(
            minimum: tvMode && size.width >= 600
                ? const EdgeInsets.symmetric(horizontal: 24, vertical: 14)
                : EdgeInsets.zero,
            bottom: wide,
            child: Row(children: [
              if (wide)
                NavigationRail(
                    leading: const Padding(
                        padding: EdgeInsets.symmetric(vertical: 20),
                        child: Brand()),
                    selectedIndex: tab,
                    extended: sidebar,
                    minExtendedWidth: 182,
                    labelType: sidebar
                        ? NavigationRailLabelType.none
                        : NavigationRailLabelType.all,
                    onDestinationSelected: select,
                    destinations: [
                      for (final item in items)
                        NavigationRailDestination(
                            icon: Icon(item.$1),
                            selectedIcon: Icon(item.$2, color: primary),
                            label: Text(item.$3))
                    ]),
              Expanded(
                  child: Column(children: [
                ListenableBuilder(
                    listenable: q.lib,
                    builder: (_, __) => q.lib.saveError == null
                        ? const SizedBox.shrink()
                        : Text(q.lib.saveError!,
                            style: const TextStyle(color: Colors.orange))),
                Expanded(child: pages)
              ]))
            ])));
  }
}
