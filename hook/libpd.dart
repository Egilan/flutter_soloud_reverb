// FORK: libpd linkage for hook/build.dart.
// ignore_for_file: avoid_print, lines_longer_than_80_chars
//
// libpd is linked statically from per-target prebuilt archives in
// `libpd/prebuild/<target>/` (produced by `scripts/build_libpd.py` from the
// `third_party/libpd` submodule via `tool/libpd/CMakeLists.txt`):
//
//   include/{m_pd.h,z_libpd.h}
//   lib/libpd.a            (non-Windows)
//   lib/pd.lib, lib/pthreadVC3.lib, bin/pthreadVC3.dll   (Windows)
//   revision.txt           (<libpd sha>/<pure-data sha>)
//
// When no prebuilt exists for the target, the plugin is compiled against the
// header-only stub in `src/synth/libpd_stub/`: PdBridge reports an init error
// and LibPD audio sources render silence. Kept in its own file so upstream
// merges of hook/build.dart only touch a handful of `libpd.` lines.

import 'dart:io';

import 'package:code_assets/code_assets.dart';
import 'package:hooks/hooks.dart';

final class LibpdLink {
  LibpdLink._({
    required this.available,
    required this.includeDirs,
    required this.defines,
    required this.libraryDirectories,
    required this.libraries,
    required this.bundledAssets,
    required this.dependencies,
  });

  /// Whether a real libpd prebuilt is linked (false = stub).
  final bool available;
  final List<String> includeDirs;
  final Map<String, String?> defines;
  final List<String> libraryDirectories;
  final List<String> libraries;
  final List<CodeAsset> bundledAssets;
  final List<Uri> dependencies;

  static LibpdLink forTarget(BuildInput input) {
    final code = input.config.code;
    final os = code.targetOS;
    final target = _target(code);
    final root = target == null
        ? null
        : input.packageRoot.resolve('libpd/prebuild/$target/');
    final isWindows = os == OS.windows;

    final archive = root?.resolve(isWindows ? 'lib/pd.lib' : 'lib/libpd.a');
    if (root == null || !File.fromUri(archive!).existsSync()) {
      print(
        '[flutter_soloud] No libpd prebuilt for ${target ?? '$os/${code.targetArchitecture}'}'
        ' — building with the libpd stub (PdBridge disabled).',
      );
      return LibpdLink._(
        available: false,
        includeDirs: ['src/synth/libpd_stub'],
        defines: const {},
        libraryDirectories: const [],
        libraries: const [],
        bundledAssets: const [],
        dependencies: const [],
      );
    }

    print('[flutter_soloud] Linking libpd prebuilt: $target');
    final pthreadDll = root.resolve('bin/pthreadVC3.dll');
    return LibpdLink._(
      available: true,
      includeDirs: [root.resolve('include/').toFilePath()],
      defines: {
        // m_pd.h/z_libpd.h default EXTERN to __declspec(dllimport) on Windows;
        // PD_INTERNAL makes them plain declarations for the static archive.
        if (isWindows) 'PD_INTERNAL': '1',
      },
      libraryDirectories: [root.resolve('lib/').toFilePath()],
      libraries: [
        'pd',
        if (isWindows) ...['pthreadVC3', 'Ws2_32'],
        if (os == OS.android || os == OS.linux) 'm',
        if (os == OS.linux) ...['pthread', 'dl'],
      ],
      bundledAssets: [
        if (isWindows)
          CodeAsset(
            package: input.packageName,
            name: 'libpd/pthreadVC3.dll',
            linkMode: DynamicLoadingBundled(),
            file: pthreadDll,
          ),
      ],
      dependencies: [
        archive,
        root.resolve('revision.txt'),
        if (isWindows) pthreadDll,
      ],
    );
  }

  /// `libpd/prebuild/` subdirectory for this target, or null if unsupported.
  static String? _target(CodeConfig code) {
    final arch = code.targetArchitecture;
    switch (code.targetOS) {
      case OS.android:
        final abi = switch (arch) {
          Architecture.arm64 => 'arm64-v8a',
          Architecture.arm => 'armeabi-v7a',
          Architecture.x64 => 'x86_64',
          Architecture.ia32 => 'x86',
          _ => null,
        };
        return abi == null ? null : 'android/$abi';
      case OS.iOS:
        // Device archive is arm64; simulator archive is universal.
        return code.iOS.targetSdk == IOSSdk.iPhoneSimulator
            ? 'ios/simulator'
            : 'ios/device';
      case OS.macOS:
        return 'macos/universal';
      case OS.windows:
        return switch (arch) {
          Architecture.x64 => 'windows/x64',
          Architecture.arm64 => 'windows/arm64',
          _ => null,
        };
      case OS.linux:
        return switch (arch) {
          Architecture.x64 => 'linux/x64',
          Architecture.arm64 => 'linux/arm64',
          _ => null,
        };
      default:
        return null;
    }
  }
}
