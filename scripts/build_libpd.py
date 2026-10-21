#!/usr/bin/env python3
"""Builds one libpd prebuilt artifact for hook/build.dart.

Output: libpd/prebuild/<target>/{include/,lib/,[bin/],revision.txt}

Examples:
  # Windows x64 (Visual Studio + PThreads4W from vcpkg)
  python scripts/build_libpd.py --target windows/x64 -- -A x64 \
    -DPTHREADS_LIB=C:/vcpkg/installed/x64-windows/lib/pthreadVC3.lib \
    -DPTHREADS_INCLUDE_DIR=C:/vcpkg/installed/x64-windows/include \
    -DPTHREADS_DLL=C:/vcpkg/installed/x64-windows/bin/pthreadVC3.dll

  # Android (repeat per ABI)
  python scripts/build_libpd.py --target android/arm64-v8a -- -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-21

  # iOS / macOS: see docs in tool/libpd/README.md
"""
import argparse
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[1]
LIBPD = ROOT / "third_party" / "libpd"
PD = LIBPD / "pure-data"

TARGETS = {
    "android/arm64-v8a", "android/armeabi-v7a", "android/x86_64", "android/x86",
    "linux/x64", "linux/arm64",
    "windows/x64", "windows/arm64",
    "macos/universal",
    "ios/device", "ios/simulator",
}


def run(args):
    print("+", " ".join(str(a) for a in args), flush=True)
    subprocess.run([str(a) for a in args], check=True)


def head(directory):
    return subprocess.check_output(
        ["git", "-C", str(directory), "rev-parse", "HEAD"], text=True
    ).strip()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--target", required=True, choices=sorted(TARGETS))
    parser.add_argument("cmake_args", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    extra = args.cmake_args[1:] if args.cmake_args[:1] == ["--"] else args.cmake_args

    revision = f"{head(LIBPD)}/{head(PD)}"
    build = ROOT / ".dart_tool" / "libpd-artifacts" / "build" / args.target
    dest = ROOT / "libpd" / "prebuild" / args.target
    if build.exists():
        shutil.rmtree(build)
    if dest.exists():
        shutil.rmtree(dest)

    run(["cmake", "-S", ROOT / "tool" / "libpd", "-B", build, *extra,
         "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_INSTALL_PREFIX={dest}"])
    run(["cmake", "--build", build, "--config", "Release",
         "--parallel"])
    run(["cmake", "--install", build, "--config", "Release"])

    # Normalise the archive name so the hook can link it as `pd`.
    lib_dir = dest / "lib"
    if args.target.startswith("windows/"):
        archives = [p for p in lib_dir.glob("*.lib") if "pthread" not in p.name]
        want = lib_dir / "pd.lib"
    else:
        archives = list(lib_dir.glob("*.a"))
        want = lib_dir / "libpd.a"
    if len(archives) != 1:
        raise SystemExit(f"Expected one libpd archive in {lib_dir}, got {archives}")
    if archives[0] != want:
        archives[0].rename(want)

    for rel in ["include/m_pd.h", "include/z_libpd.h"]:
        if not (dest / rel).is_file():
            raise SystemExit(f"Missing artifact: {dest / rel}")

    (dest / "revision.txt").write_text(revision + "\n", encoding="utf-8")
    print(f"OK {args.target} -> {dest} ({revision})")


if __name__ == "__main__":
    main()
