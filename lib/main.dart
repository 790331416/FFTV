import 'package:flutter/material.dart';
import 'package:path_provider/path_provider.dart';
import 'library.dart';
import 'offline.dart';
import 'home.dart';
import 'collection.dart';
import 'common.dart';
import 'notice.dart';
import 'migration.dart';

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
    final scheme =
        ColorScheme.fromSeed(seedColor: accent, brightness: Brightness.dark)
            .copyWith(
                primary: accent,
                onPrimary: const Color(0xff002a34),
                surface: panel,
                secondaryContainer: const Color(0xff143947),
                onSecondaryContainer: accent);
    return MaterialApp(
        debugShowCheckedModeBanner: false,
        title: 'FFTV',
        theme: ThemeData(
            focusColor: tvMode ? const Color(0xff147889) : null,
            visualDensity: tvMode
                ? const VisualDensity(horizontal: 2, vertical: 2)
                : VisualDensity.standard,
            useMaterial3: true,
            colorScheme: scheme,
            scaffoldBackgroundColor: canvas,
            appBarTheme: const AppBarTheme(
                backgroundColor: canvas,
                surfaceTintColor: Colors.transparent,
                centerTitle: false),
            navigationBarTheme: const NavigationBarThemeData(
                backgroundColor: panel, height: 68),
            dividerColor: Colors.white12,
            sliderTheme: const SliderThemeData(trackHeight: 3),
            inputDecorationTheme: InputDecorationTheme(
                filled: true,
                fillColor: panel,
                border: OutlineInputBorder(
                    borderRadius: BorderRadius.circular(17),
                    borderSide: BorderSide.none))),
        home: Shell(queue));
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
  }

  @override
  void dispose() {
    notice.dispose();
    super.dispose();
  }

  static const items = [
    (Icons.explore_outlined, Icons.explore, '发现'),
    (Icons.bookmarks_outlined, Icons.bookmarks, '收藏'),
    (Icons.history, Icons.history, '历史'),
    (Icons.download_outlined, Icons.download, '下载'),
    (Icons.tune, Icons.tune, '设置')
  ];
  @override
  Widget build(BuildContext context) {
    final q = widget.q;
    final size = MediaQuery.sizeOf(context);
    final wide = size.width >= 720 && size.height >= 540;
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
                          selectedIcon: Icon(item.$2, color: accent),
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
                    labelType: NavigationRailLabelType.all,
                    onDestinationSelected: select,
                    backgroundColor: canvas,
                    destinations: [
                      for (final item in items)
                        NavigationRailDestination(
                            icon: Icon(item.$1),
                            selectedIcon: Icon(item.$2, color: accent),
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
