import 'package:flutter/material.dart';
import 'library.dart';

const accent = Color(0xff0865ed);
const sky = Color(0xff60ccff);

ThemeData fftvTheme(bool dark) {
  final primary = dark ? sky : accent;
  final ink = dark ? const Color(0xfff3f7ff) : const Color(0xff101f34);
  final page = dark ? const Color(0xff081522) : Colors.white;
  final card = dark ? const Color(0xff12273d) : const Color(0xfff0f5fc);
  final muted = dark ? const Color(0xffafc2d7) : const Color(0xff52647c);
  final selected = dark ? const Color(0xff153963) : const Color(0xffdeecff);
  final line = dark ? const Color(0xff243951) : const Color(0xffe5ebf4);
  final scheme = ColorScheme.fromSeed(
          seedColor: accent,
          brightness: dark ? Brightness.dark : Brightness.light)
      .copyWith(
          primary: primary,
          onPrimary: dark ? page : Colors.white,
          surface: page,
          onSurface: ink,
          onSurfaceVariant: muted,
          surfaceContainer: card,
          surfaceContainerHighest: card,
          secondaryContainer: selected,
          onSecondaryContainer: primary,
          outlineVariant: line,
          surfaceTint: Colors.transparent);
  final round = RoundedRectangleBorder(borderRadius: BorderRadius.circular(13));
  return ThemeData(
      useMaterial3: true,
      colorScheme: scheme,
      scaffoldBackgroundColor: page,
      focusColor: tvMode ? const Color(0xff24639a) : primary.withOpacity(.16),
      visualDensity: tvMode
          ? const VisualDensity(horizontal: 2, vertical: 2)
          : VisualDensity.standard,
      appBarTheme: AppBarTheme(
          backgroundColor: page,
          foregroundColor: ink,
          centerTitle: false,
          scrolledUnderElevation: 0,
          titleTextStyle:
              TextStyle(color: ink, fontSize: 22, fontWeight: FontWeight.w800)),
      navigationBarTheme: NavigationBarThemeData(
          backgroundColor: page,
          height: 68,
          indicatorColor: selected,
          elevation: 0,
          labelTextStyle: WidgetStateProperty.resolveWith((states) => TextStyle(
              color: states.contains(WidgetState.selected) ? primary : muted,
              fontSize: 12,
              fontWeight: FontWeight.w600))),
      navigationRailTheme: NavigationRailThemeData(
          backgroundColor: page,
          indicatorColor: selected,
          selectedIconTheme: IconThemeData(color: primary),
          selectedLabelTextStyle:
              TextStyle(color: primary, fontWeight: FontWeight.w700)),
      filledButtonTheme: FilledButtonThemeData(
          style: FilledButton.styleFrom(
              minimumSize: const Size(64, 46),
              shape: round,
              textStyle:
                  const TextStyle(fontWeight: FontWeight.w700, fontSize: 15))),
      chipTheme: ChipThemeData(
          shape: round,
          side: BorderSide.none,
          backgroundColor: card,
          selectedColor: selected,
          labelStyle: TextStyle(
              color: ink,
              fontWeight: FontWeight.w600,
              fontSize: tvMode ? 16 : 14),
          secondaryLabelStyle: TextStyle(
              color: dark ? sky : const Color(0xff004eb8),
              fontWeight: FontWeight.w700,
              fontSize: tvMode ? 16 : 14),
          secondarySelectedColor: selected),
      switchTheme: SwitchThemeData(
          trackColor: WidgetStateProperty.resolveWith((s) =>
              s.contains(WidgetState.selected)
                  ? accent
                  : muted.withOpacity(.46)),
          thumbColor: const WidgetStatePropertyAll(Colors.white),
          trackOutlineColor: const WidgetStatePropertyAll(Colors.transparent)),
      bottomSheetTheme: BottomSheetThemeData(
          backgroundColor: page,
          modalBackgroundColor: page,
          showDragHandle: true,
          shape: const RoundedRectangleBorder(
              borderRadius: BorderRadius.vertical(top: Radius.circular(24)))),
      listTileTheme: ListTileThemeData(
          shape: round,
          selectedTileColor: selected,
          subtitleTextStyle: TextStyle(fontSize: 13, color: muted)),
      dividerTheme: DividerThemeData(color: line, thickness: 1),
      sliderTheme: const SliderThemeData(trackHeight: 3),
      inputDecorationTheme: InputDecorationTheme(
          filled: true,
          fillColor: card,
          border: OutlineInputBorder(
              borderRadius: BorderRadius.circular(14),
              borderSide: BorderSide.none)));
}
