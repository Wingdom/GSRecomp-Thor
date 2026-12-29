#!/usr/bin/env python3
"""Build the Android launcher app (APK) that builds both games on the phone.

    python scripts/android/build_apk.py [--check-games] [--package-only] [--mali-test]

The same end result as the PC player release, for Android: the APK carries
only our own code (the launcher, both engines, the player builders, the
translator), a Clang that runs on the phone, and the configuration data.
The player picks their ROM on the phone; the launcher translates and
compiles the game there, as the PC launcher does. Nothing from a ROM is in
the APK, so it can be shared like the PC release.

  --check-games   also compile both games' already-generated code (from this
                  PC's ROM) for the phone, as the phone will, and check every
                  guest jump became a host jump. Nothing of it is packed.
  --package-only  repack without compiling.

Tools (BUILDING.md "Android"): NDK r29, build-tools, platform, JDK 21, the
SDL 2.32.10 and LLVM 21.1.8 sources in the configured Android tools directory.
"""

from __future__ import annotations

import argparse
import csv
import os
import re
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

def fail(message: str) -> None:
    print(f"\nAndroid build stopped: {message}", file=sys.stderr)
    sys.exit(1)


# ---------------------------------------------------------------------------
# Host platform. Upstream builds this on Windows; the Thor fork builds it on
# Linux. Everything host-specific goes through these three helpers so the
# Windows path keeps working unchanged.
WINDOWS = os.name == "nt"


def exe(name: str) -> str:
    """A host executable's filename. Windows wants .exe; Linux does not."""
    return name + ".exe" if WINDOWS else name


def bat(name: str) -> str:
    """An SDK tool shipped as a .bat wrapper on Windows and a shell script
    elsewhere (d8, apksigner)."""
    return name + ".bat" if WINDOWS else name


HOST_TAG = "windows-x86_64" if WINDOWS else "linux-x86_64"


def installed(parent: Path, pinned: str, glob: str) -> Path:
    """The pinned SDK component when present, else the newest installed.

    Upstream pins exact versions deliberately, so a fallback says so rather
    than silently building against something else.
    """
    if (parent / pinned).is_dir():
        return parent / pinned
    found = sorted((d for d in parent.glob(glob) if d.is_dir()),
                   key=lambda d: [int(n) for n in re.findall(r"\d+", d.name)])
    if not found:
        fail(f"{parent} has no {glob} (wanted {pinned})")
    print(f"note: {pinned} is not installed; using {found[-1].name}")
    return found[-1]


ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "scripts"))
from release_builder_data import tbs_data, tla_data

TOOLCHAIN_LOCATION = ROOT / "local" / "android" / "toolchain.txt"
configured_location = (
    TOOLCHAIN_LOCATION.read_text(encoding="utf-8-sig").strip() if TOOLCHAIN_LOCATION.is_file() else ""
)
if configured_location:
    ANDROID_DIR = Path(configured_location)
elif WINDOWS:
    ANDROID_DIR = Path(os.environ.get("LOCALAPPDATA", "")) / "Android"
else:
    # Linux has no LOCALAPPDATA. GSR_ANDROID_DIR, else ~/android, which is
    # where the SDK, the JDK and the SDL2/LLVM sources are expected to sit.
    ANDROID_DIR = Path(os.environ.get("GSR_ANDROID_DIR") or Path.home() / "android")
SDK = ANDROID_DIR / "Sdk" if configured_location else Path(os.environ.get("ANDROID_HOME") or ANDROID_DIR / "Sdk")
NDK = SDK / "ndk" / "29.0.14206865"
ANDROID_TOOLCHAIN = NDK / "build" / "cmake" / "android.toolchain.cmake"
NDK_LLVM = NDK / "toolchains" / "llvm" / "prebuilt" / HOST_TAG
BUILD_TOOLS = installed(SDK / "build-tools", "36.1.0", "*")
ANDROID_JAR = installed(SDK / "platforms", "android-36", "android-*") / "android.jar"
# A bundled JDK on Windows; on Linux the system one is normal and fine.
JDK = ANDROID_DIR / "jdk-21"
if not WINDOWS and not (JDK / "bin" / "javac").exists():
    # GSR_JDK names a JDK home explicitly, which a container build needs when
    # the host's JDK is not on the container's PATH. Otherwise take whatever
    # javac is on PATH. javac 21+ still accepts -source 8 when it is given a
    # -bootclasspath, which this script does, so a newer JDK is fine.
    _home = os.environ.get("GSR_JDK")
    if _home and (Path(_home) / "bin" / "javac").exists():
        JDK = Path(_home)
    else:
        _javac = shutil.which("javac")
        if not _javac:
            fail("set GSR_JDK to a JDK home, or put javac on PATH")
        JDK = Path(_javac).resolve().parent.parent
EXE = ".exe" if WINDOWS else ""
SDL2_SOURCE = ANDROID_DIR / "SDL2-2.32.10"
LLVM_SOURCE = ANDROID_DIR / "llvm"            # llvm-project 21.1.8 (llvm, clang, lld)
LLVM_BUILD = ANDROID_DIR / "llvm-build"
# The phone's Clang and lld, built with ThinLTO and without stack protectors
# or unwind tables in the compiler itself (the NDK adds both by default).
# The plain Release build (llvm-build/android) is kept for comparison.
PHONE_LLVM_BUILD = LLVM_BUILD / "android-lto"
MIN_SDK = 28   # player_builder kAndroidApi; posix_spawn in bionic
TARGET_SDK = 35
ABI = "arm64-v8a"
PACKAGE = "io.github.shmargus.gsrecomp"
# GSRecomp-Thor: the fork's own name on the home screen (the package id is
# still upstream's). The visible folder is "GSRecomp" (GsrActivity.sharedFolder).
LABEL = "GSRecomp Thor"
ICON_BACKGROUND = "#0A1620"
OUTPUT = ROOT / "Releases" / "android" / "GoldenSunRecompiled.apk"
# GSRecomp-Thor: a build without --release is the dev app. It installs beside
# the player's app and never touches it: its own package id, name, icon
# colour, app storage and visible folder ("GSRecomp-Dev", GsrActivity
# .sharedFolder), and its own file here, so an install command cannot pick
# up a release build by mistake. Only --release builds the player's app.
DEV = True
DEV_PACKAGE = PACKAGE + ".dev"
DEV_LABEL = "GSRecomp Thor Dev"
DEV_ICON_BACKGROUND = "#1E6B3C"
DEV_OUTPUT = ROOT / "Releases" / "android" / "GSRecomp-Thor-dev.apk"
# --profiling: the developer launcher (GSR_LINUX_DEV_LAUNCHER), so every game
# session runs the cost probe and present cadence and writes the frame
# timing CSVs beside its log (session_linux.cpp). Debuggable, for simpleperf.
PROFILING_OUTPUT = ROOT / "Releases" / "android" / "GoldenSunRecompiled-profiling.apk"
MALI_TEST_OUTPUT = ROOT / "Releases" / "android" / "GoldenSunRecompiled-mali-test.apk"
# Test builds let adb read the app's own files (run-as) and logs; set False
# for an APK that is shared.
DEBUGGABLE = True
# The release version shown as the app's version in Android's settings
# (--version); without one, the build time.
APP_VERSION = None

KEYSTORE = Path(os.environ.get(
    "GSR_ANDROID_KEYSTORE", ROOT / "local" / "android" / "gsrecomp-sideload.keystore"
)).expanduser()
KEY_ALIAS = os.environ.get("GSR_ANDROID_KEY_ALIAS", "gsrecomp")
# Android only needs the same key every time, so a new APK installs over the
# old one and keeps the player's saves; this is not a secret.
KEY_PASSWORD = "gsrecomp"
# GSRecomp-Thor: a release key of your own. GSR_ANDROID_KEYSTORE names it,
# GSR_ANDROID_KEY_ALIAS its alias and GSR_ANDROID_KEYSTORE_PASS_FILE a file
# holding its password, which apksigner reads itself (key password = store
# password). Without the file: the sideload key above, made on first use.
KEY_PASS_FILE = os.environ.get("GSR_ANDROID_KEYSTORE_PASS_FILE")

TBS = ROOT / "The Broken Seal"
TLA = ROOT / "The Lost Age"
TBS_BUILD = TBS / "build" / "gs011_android"
TLA_BUILD = TLA / "build" / "tla_android"


def missing_tools() -> list[Path]:
    return [
        path for path in (ANDROID_TOOLCHAIN, BUILD_TOOLS / f"aapt2{EXE}",
                          BUILD_TOOLS / ("apksigner.bat" if WINDOWS else "apksigner"),
                          BUILD_TOOLS / ("d8.bat" if WINDOWS else "d8"),
                          BUILD_TOOLS / f"zipalign{EXE}", ANDROID_JAR, JDK / "bin" / f"javac{EXE}",
                          NDK_LLVM / "bin" / f"llvm-strip{EXE}",
                          SDL2_SOURCE / "include" / "SDL.h", LLVM_SOURCE / "llvm" / "CMakeLists.txt")
        if not path.exists()
    ]


def run(cmd: list, **kwargs) -> subprocess.CompletedProcess:
    print("  >", " ".join(str(c) for c in cmd[:3]), "...", flush=True)
    result = subprocess.run([str(c) for c in cmd], **kwargs)
    if result.returncode != 0:
        fail(f"{Path(str(cmd[0])).name} failed (exit {result.returncode})")
    return result


def tool_env() -> dict:
    env = dict(os.environ)
    env["JAVA_HOME"] = str(JDK)
    env["PATH"] = str(JDK / "bin") + os.pathsep + env.get("PATH", "")
    return env


def ninja() -> str:
    found = shutil.which("ninja")
    if not found:
        fail("ninja is not on PATH")
    return found


def no_other_build() -> None:
    """Only one build may run at a time: overlapping builds corrupt libraries."""
    watched = {
        "cmake.exe", "ninja.exe", "make.exe", "mingw32-make.exe",
        "gcc.exe", "g++.exe", "cc.exe", "c++.exe", "cc1.exe", "cc1plus.exe",
        "clang.exe", "clang++.exe", "lto1.exe", "lto-wrapper.exe",
        "ld.exe", "ld.lld.exe", "collect2.exe", "gsr_builder.exe", "tla_builder.exe",
    }
    if WINDOWS:
        out = subprocess.check_output(["tasklist", "/FO", "CSV", "/NH"], text=True)
        running = {row[0].lower() for row in csv.reader(out.splitlines()) if row}
    else:
        running = {name + ".exe" for name in subprocess.check_output(["ps", "-eo", "comm="], text=True).split()}
    busy = sorted(watched & running)
    if busy:
        fail("another build is running (" + ", ".join(busy) + "). Wait for it to finish.")


def android_cmake(source: Path, build: Path, extra: list) -> None:
    cache = build / "CMakeCache.txt"
    fresh = []
    if cache.is_file():
        entries = dict(re.findall(
            r"^(CMAKE_TOOLCHAIN_FILE|GSR_ANDROID_SDL2_DIR):[^=]+=(.*)$",
            cache.read_text(encoding="utf-8"), re.M,
        ))
        if (Path(entries.get("CMAKE_TOOLCHAIN_FILE", "")) != ANDROID_TOOLCHAIN
                or Path(entries.get("GSR_ANDROID_SDL2_DIR", "")) != SDL2_SOURCE):
            fresh = ["--fresh"]
    print(f"Configuring {build} ...")
    run(["cmake", *fresh, "-S", source, "-B", build, "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={ninja()}",
         f"-DCMAKE_TOOLCHAIN_FILE={ANDROID_TOOLCHAIN}",
         f"-DANDROID_ABI={ABI}", f"-DANDROID_PLATFORM=android-{MIN_SDK}",
         "-DANDROID_STL=c++_shared", "-DCMAKE_BUILD_TYPE=Release",
         f"-DGSR_ANDROID_SDL2_DIR={SDL2_SOURCE}", *extra])


# ---- Clang and lld that run on the phone --------------------------------

def build_phone_llvm() -> Path:
    """One program (LLVM's multi-tool driver) holding Clang and lld, built
    for the phone from the LLVM 21.1.8 source. Tablegen runs on this PC, so
    it is built first with this PC's MinGW GCC."""
    android = PHONE_LLVM_BUILD
    llvm = android / "bin" / "llvm"
    if llvm.exists() and (android / "lib" / "clang").is_dir():
        return llvm
    host = LLVM_BUILD / "host"
    tblgen = host / "bin"
    host_compilers = (["-DCMAKE_C_COMPILER=C:/msys64/mingw64/bin/gcc.exe",
                       "-DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe"] if WINDOWS else [])
    common = ["-DCMAKE_BUILD_TYPE=Release", "-DLLVM_TARGETS_TO_BUILD=AArch64",
              "-DLLVM_INCLUDE_TESTS=OFF", "-DLLVM_INCLUDE_BENCHMARKS=OFF",
              "-DLLVM_INCLUDE_EXAMPLES=OFF", "-DCLANG_INCLUDE_TESTS=OFF",
              "-DLLVM_ENABLE_ZSTD=OFF", "-DLLVM_ENABLE_ZLIB=OFF", "-DLLVM_ENABLE_LIBXML2=OFF"]
    if not (tblgen / f"clang-tblgen{EXE}").exists():
        print("Building LLVM's table generators for this PC ...")
        run(["cmake", "-S", LLVM_SOURCE / "llvm", "-B", host, "-G", "Ninja",
             f"-DCMAKE_MAKE_PROGRAM={ninja()}",
             *host_compilers,
             "-DLLVM_ENABLE_PROJECTS=clang", *common])
        run([ninja(), "-C", host, "llvm-tblgen", "clang-tblgen", "llvm-min-tblgen"])
    if not (android / "build.ninja").exists():
        print("Configuring Clang and lld for the phone ...")
        run(["cmake", "-S", LLVM_SOURCE / "llvm", "-B", android, "-G", "Ninja",
             f"-DCMAKE_MAKE_PROGRAM={ninja()}",
             f"-DCMAKE_TOOLCHAIN_FILE={ANDROID_TOOLCHAIN}",
             f"-DANDROID_ABI={ABI}", f"-DANDROID_PLATFORM=android-{MIN_SDK}",
             "-DANDROID_STL=c++_static", "-DLLVM_ENABLE_PROJECTS=clang;lld",
             "-DLLVM_HOST_TRIPLE=aarch64-linux-android",
             f"-DLLVM_DEFAULT_TARGET_TRIPLE=aarch64-linux-android{MIN_SDK}",
             f"-DLLVM_NATIVE_TOOL_DIR={tblgen}",
             f"-DLLVM_TABLEGEN={tblgen / ('llvm-tblgen' + EXE)}",
             f"-DCLANG_TABLEGEN={tblgen / ('clang-tblgen' + EXE)}",
             "-DLLVM_TOOL_LLVM_DRIVER_BUILD=ON", "-DLLVM_INCLUDE_DOCS=OFF",
             "-DLLVM_INCLUDE_UTILS=OFF", "-DCLANG_INCLUDE_DOCS=OFF",
             "-DCLANG_ENABLE_ARCMT=OFF", "-DCLANG_ENABLE_STATIC_ANALYZER=OFF",
             "-DCLANG_BUILD_TOOLS=OFF", "-DLLVM_BUILD_TOOLS=OFF",
             "-DLLVM_ENABLE_TERMINFO=OFF", "-DLLVM_ENABLE_LIBEDIT=OFF",
             "-DLLVM_ENABLE_LIBPFM=OFF", "-DLLVM_ENABLE_PIC=ON",
             "-DLLVM_ENABLE_LTO=Thin", "-DLLVM_PARALLEL_LINK_JOBS=1",
             "-DCMAKE_C_FLAGS=-fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables",
             "-DCMAKE_CXX_FLAGS=-fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables",
             *common])
    print("Building Clang and lld for the phone (long, the first time) ...")
    run([ninja(), "-C", android, "llvm-driver", "clang-resource-headers"])
    # The driver build "links" every tool name to the program; Windows makes
    # each a full copy (about 1.5 GB each, 65 GB in all). Only llvm is used.
    if WINDOWS:
        for copy in (android / "bin").iterdir():
            if copy.name != "llvm":
                copy.unlink()
    return llvm


# ---- our programs ----------------------------------------------------------

def corpus(path: Path, check: str) -> Path:
    if not (path / check).exists():
        fail(f"no generated game code in {path}. The Android build configures from this PC's "
             "game code; regenerate both games in Build Studio first.")
    return path


def release_settings(version: str | None) -> list[str]:
    """What makes the launcher an official one:
    the release version (default: the one the last release used, from
    Releases/make_release.log) and the report service's address
    (The Broken Seal/local/report_host.txt, never in git). The report
    service refuses launchers that say "dev"."""
    if not version:
        log = ROOT / "Releases" / "make_release.log"
        found = re.search(r"Version:\s*(\S+)", log.read_text(encoding="utf-8-sig")) if log.exists() else None
        version = found.group(1) if found else "dev"
    host_file = TBS / "local" / "report_host.txt"
    host = host_file.read_text(encoding="utf-8").strip() if host_file.exists() else ""
    print(f"Launcher version {version}; Send report {'on' if host else 'off (no report_host.txt)'}")
    return [f"-DGSR_RELEASE_VERSION={version}", f"-DGSR_REPORT_HOST={host}"]


def build_native(check_games: bool, version: str | None, profiling: bool = False) -> None:
    tbs_corpus = corpus(TBS / "local" / "gs011_block", "main/dispatch_table.cpp")
    tla_corpus = corpus(TLA / "local" / ("tla_block" if WINDOWS else "tla_linux_block"), "main/dispatch_table.cpp")
    android_cmake(TBS, TBS_BUILD, [
        "-DGSR_BUILD_LOCAL_RUNNER=ON", "-DGSR_SPLIT_GAME_CODE=ON", "-DGSR_ENABLE_LTO=OFF",
        "-DGSR_DEBUG_SYMBOLS=OFF", "-DGSR_GAME_CODE_OPT=-Og",
        f"-DGSR_GAME_CODE_ROOT={tbs_corpus}", f"-DGSR_GENERATED_DIR={tbs_corpus / 'main'}",
        f"-DGSR_OVERLAY_ROOT={tbs_corpus}", f"-DGSR_STAMPS_DIR={tbs_corpus / 'stamps'}"])
    # Every build: the release settings may have changed since configuring.
    # The profiling switch too: the build folder keeps it between runs.
    run(["cmake", "-S", TBS, "-B", TBS_BUILD, *release_settings(version),
         f"-DGSR_LINUX_DEV_LAUNCHER={'ON' if profiling else 'OFF'}"],
        stdout=subprocess.DEVNULL)
    android_cmake(TLA, TLA_BUILD, [
        "-DTLA_SPLIT_GAME_CODE=ON", "-DTLA_ENABLE_LTO=OFF",
        "-DTLA_GAME_CODE_OPT=-Og", f"-DTLA_GENERATED_DIR={tla_corpus / 'main'}"])
    print("Compiling the launcher, engines and builders for the phone ...")
    tbs_targets = ["GoldenSunRecomp", "GoldenSunCollection", "gsr_builder", "gba_recompile"]
    tla_targets = ["TLARecomp", "tla_builder"]
    if check_games:
        tbs_targets.append("GoldenSunGame")
        tla_targets.append("TLAGame")
    run([ninja(), "-C", TBS_BUILD, *tbs_targets])
    run([ninja(), "-C", TLA_BUILD, *tla_targets])
    if check_games:
        audit_tail_jumps(TBS_BUILD / "CMakeFiles" / "gsr_game_objects.dir")
        audit_tail_jumps(TLA_BUILD / "CMakeFiles" / "tla_game_objects.dir")


def audit_tail_jumps(objects_dir: Path) -> None:
    """Every guest jump must be a host jump (scripts/tail_jump_audit.py)."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import tail_jump_audit
    objdump = str(NDK_LLVM / "bin" / f"llvm-objdump{EXE}")
    try:
        bad = tail_jump_audit.audit([objects_dir], objdump, "arm64")
    except (RuntimeError, subprocess.CalledProcessError) as error:
        fail(str(error))
    if not tail_jump_audit.report(bad):
        fail("some guest jumps compiled as calls; the game could run out of stack")


# ---- the files the app unpacks on the phone --------------------------------

THOR_NOTICE = """GSRecomp Thor
=============

An unofficial, noncommercial fan project. Not affiliated with, endorsed or
sponsored by Nintendo or Camelot Software Planning. Golden Sun is a trademark
of Nintendo. You need your own legally obtained ROMs; none are included.

Source: https://github.com/Wingdom/GSRecomp-Thor (a fork of
https://github.com/Shmargus/GSRecomp). The engine is under the PolyForm
Noncommercial License 1.0.0 (ENGINE_LICENSE.txt). The MPL-2.0 files derived
from mGBA (engine/src/runtime/bios_hle.h, bios_hle.cpp) are in that source.

Pictures: the RECOMPILED ribbon is cut from GSRecomp's own launcher logo; each
cartridge label is made on your device from your ROM.
"""

def non_usa_languages(revision_list: Path) -> list[str]:
    """Codes of the revisions the APK leaves out: not USA and not a romhack (last field true), and Balance Age."""
    rows = re.findall(r'^GSR_ROM_REVISION\("([a-z]{2,4})".*,\s*(true|false)\)\s*$',
                      revision_list.read_text(encoding="utf-8"), re.M)
    if not rows or rows[0][0] != "en":
        fail(f"{revision_list}: expected USA/Europe (\"en\") as the first row")
    # Balance Age ("ba") is dropped as well (owner, 2026-12-21).
    return [code for code, romhack in rows[1:] if romhack == "false" or code == "ba"]


def payload(path: Path, llvm_build: Path) -> None:
    files: dict[str, Path] = {}

    def add(source: Path, name: str) -> None:
        if not source.is_file():
            fail(f"missing {source}")
        files[name] = source

    def add_tree(source: Path, name: str, skip=()) -> None:
        for f in sorted(source.rglob("*")):
            rel = f.relative_to(source).as_posix()
            if f.is_file() and not any(rel.startswith(s) for s in skip):
                add(f, f"{name}/{rel}")

    # The picker's pictures: the blank cartridge shell (committed, about
    # 17 KB, label cleared) and as the logo only upstream's RECOMPILED ribbon
    # (apk_art.py), no Golden Sun wordmark. Each game's label is made on the
    # phone from the player's ROM (shared_game/cartridge_label.h). No label
    # art is packed. A 2-3 KB stand-in once showed as an empty frame on the
    # picker, so a shell that small is refused.
    import apk_art
    art = path.parent / "art"
    art.mkdir(parents=True, exist_ok=True)
    apk_art.ribbon(ROOT / "assets" / "launcher_logo.png").save(art / "launcher_logo.png")
    add(art / "launcher_logo.png", "assets/launcher_logo.png")
    add(ROOT / "assets" / "cartridge_shell.png", "assets/cartridge_shell.png")
    if (ROOT / "assets" / "cartridge_shell.png").stat().st_size < 10_000:
        fail("assets/cartridge_shell.png is a placeholder: restore it from git")
    # USA only (owner, 2026-12-21): the builder data of the other languages
    # and translation patches stays in the tree, for cheap upstream merges,
    # but not in the APK. Romhacks keep theirs (still open).
    for stage_data, src, game, revisions in ((tbs_data, TBS, "The Broken Seal", "rom_revisions.inc"),
                                             (tla_data, TLA, "The Lost Age", "tla_rom_revisions.inc")):
        dropped = tuple(f"games/{game}/builder/data/{code}/"
                        for code in non_usa_languages(src / "src" / revisions))
        stage_data(src, lambda source, name: None if name.startswith(dropped) else add(source, name))
    scripts_dir = str(ROOT / "scripts")
    if scripts_dir not in sys.path:
        sys.path.insert(0, scripts_dir)
    from stage_release_headers import HEADERS as RELEASE_HEADERS
    android_headers = dict.fromkeys(h for hs in RELEASE_HEADERS.values() for h in hs)
    for game in ("The Broken Seal", "The Lost Age"):
        # The overlay headers are for code the game builds in RAM while
        # playing (engine overlay_compile.cpp, compiled on the phone).
        for header in android_headers:
            add(ROOT / "engine" / header, f"games/{game}/builder/engine/include/{Path(header).name}")
    # The C/C++ library the game code compiles and links against (the NDK's,
    # for 64-bit ARM only) and Clang's own headers from the phone's Clang.
    sysroot = NDK_LLVM / "sysroot" / "usr"
    other_abis = ("arm-linux-androideabi", "i686-linux-android", "riscv64-linux-android",
                  "x86_64-linux-android")
    add_tree(sysroot / "include", "toolchain/sysroot/usr/include", skip=other_abis)
    libs = sysroot / "lib" / "aarch64-linux-android"
    add(libs / "libc++_shared.so", "toolchain/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so")
    for f in sorted((libs / str(MIN_SDK)).iterdir()):
        if f.suffix in (".o", ".so"):
            add(f, f"toolchain/sysroot/usr/lib/aarch64-linux-android/{MIN_SDK}/{f.name}")
    resource = next((llvm_build / "lib" / "clang").iterdir())
    add_tree(resource / "include", f"toolchain/lib/clang/{resource.name}/include")
    ndk_runtime = NDK_LLVM / "lib" / "clang" / "21" / "lib" / "linux"
    add(ndk_runtime / "libclang_rt.builtins-aarch64-android.a",
        f"toolchain/lib/clang/{resource.name}/lib/linux/libclang_rt.builtins-aarch64-android.a")
    add(ndk_runtime / "aarch64" / "libunwind.a",
        f"toolchain/lib/clang/{resource.name}/lib/linux/aarch64/libunwind.a")
    # Licences of what the app carries.
    add(ROOT / "engine" / "LICENSE", "licenses/ENGINE_LICENSE.txt")
    add(ROOT / "engine" / "THIRD_PARTY_ATTRIBUTION.md", "licenses/THIRD_PARTY_ATTRIBUTION.md")
    for font in sorted((ROOT / "licenses").glob("*-OFL.txt")):  # the Chinese and Japanese letters
        add(font, f"licenses/{font.name}")
    add(LLVM_SOURCE / "llvm" / "LICENSE.TXT", "licenses/LLVM_LICENSE.txt")
    add(SDL2_SOURCE / "LICENSE.txt", "licenses/SDL2_LICENSE.txt")
    add(NDK / "NOTICE", "licenses/ANDROID_NDK_NOTICE.txt")
    # Compiled into the launcher and the builder, fetched by CMake (MIT).
    add(TBS_BUILD / "_deps" / "imgui-src" / "LICENSE.txt", "licenses/DEAR_IMGUI_LICENSE.txt")
    add(TBS_BUILD / "_deps" / "tomlplusplus-src" / "LICENSE", "licenses/TOMLPLUSPLUS_LICENSE.txt")
    notice = path.parent / "GSRECOMP_THOR_NOTICE.txt"
    notice.write_text(THOR_NOTICE, encoding="utf-8")
    add(notice, "licenses/GSRECOMP_THOR_NOTICE.txt")
    add(ROOT / "scripts" / "release" / "README.txt", "README.txt")
    add(ROOT / "scripts" / "release" / "MUSIC_README.txt", "Music/README.txt")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, source in sorted(files.items()):
            z.write(source, name)
    print(f"    payload: {len(files)} files")


# ---- the APK -------------------------------------------------------------

def strip_into(source: Path, dest: Path) -> None:
    if not source.exists():
        fail(f"missing {source}")
    run([NDK_LLVM / "bin" / f"llvm-strip{EXE}", "--strip-unneeded", "-o", dest, source])


def ensure_keystore() -> None:
    if KEYSTORE.exists():
        return
    if KEY_PASS_FILE:
        fail(f"no keystore at {KEYSTORE} (GSR_ANDROID_KEYSTORE_PASS_FILE names a key of your own)")
    KEYSTORE.parent.mkdir(parents=True, exist_ok=True)
    run([JDK / "bin" / f"keytool{EXE}", "-genkeypair", "-keystore", KEYSTORE, "-alias", KEY_ALIAS,
         "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
         "-storepass", KEY_PASSWORD, "-keypass", KEY_PASSWORD,
         "-dname", "CN=Golden Sun Recompiled sideload"], env=tool_env())


def app_icon(res: Path, background: str = ICON_BACKGROUND) -> None:
    """The app icon: the RECOMPILED ribbon on the launcher's own dark blue
    (collection_main.cpp), as an Android adaptive icon. The foreground is
    108 dp at xxxhdpi (432 px); launchers show the middle 72 dp."""
    # GSRecomp-Thor: the RECOMPILED ribbon only (apk_art.py), no Golden Sun
    # wordmark.
    import apk_art
    ribbon = apk_art.ribbon(ROOT / "assets" / "launcher_logo.png")
    (res / "drawable-xxxhdpi").mkdir(parents=True)
    apk_art.icon_foreground(ribbon).save(res / "drawable-xxxhdpi" / "ic_launcher_foreground.png")
    # Android TV banner (320x180 xhdpi): the ribbon on dark blue.
    (res / "drawable-xhdpi").mkdir(parents=True)
    apk_art.tv_banner(ribbon).save(res / "drawable-xhdpi" / "tv_banner.png")
    (res / "values").mkdir()
    (res / "values" / "colors.xml").write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n<resources>\n'
        f'    <color name="ic_launcher_background">{background}</color>\n</resources>\n',
        encoding="utf-8")
    (res / "mipmap-anydpi").mkdir()
    (res / "mipmap-anydpi" / "ic_launcher.xml").write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
        '    <background android:drawable="@color/ic_launcher_background" />\n'
        '    <foreground android:drawable="@drawable/ic_launcher_foreground" />\n'
        '</adaptive-icon>\n', encoding="utf-8")


def package(llvm: Path, *, mali_test: bool = False) -> Path:
    stage = TBS_BUILD / ("apk-mali-test" if mali_test else "apk")
    if mali_test:
        package_name, label, background = f"{PACKAGE}.mali", "GSR Mali test", ICON_BACKGROUND
    elif DEV:
        package_name, label, background = DEV_PACKAGE, DEV_LABEL, DEV_ICON_BACKGROUND
    else:
        package_name, label, background = PACKAGE, LABEL, ICON_BACKGROUND
    print(f"Package id: {package_name}")
    output = MALI_TEST_OUTPUT if mali_test else OUTPUT
    if stage.exists():
        shutil.rmtree(stage)
    (stage / "java").mkdir(parents=True)
    env = tool_env()
    print("Packing the APK ...")

    sources = [*sorted((HERE / "java").rglob("*.java")),
               *sorted((SDL2_SOURCE / "android-project" / "app" / "src" / "main" / "java").rglob("*.java"))]
    run([JDK / "bin" / f"javac{EXE}", "-source", "8", "-target", "8", "-nowarn",
         "-Xlint:-options", "-encoding", "UTF-8", "-bootclasspath",
         os.pathsep.join([str(ANDROID_JAR), str(BUILD_TOOLS / "core-lambda-stubs.jar")]),
         "-d", stage / "java", *sources], env=env)
    classes = stage / "classes.jar"
    with zipfile.ZipFile(classes, "w") as jar:  # one jar: d8.bat's command line is short
        for cls in sorted((stage / "java").rglob("*.class")):
            jar.write(cls, cls.relative_to(stage / "java").as_posix())
    run([BUILD_TOOLS / ("d8.bat" if WINDOWS else "d8"), "--release", "--min-api", str(MIN_SDK),
         "--lib", ANDROID_JAR, "--output", stage, classes], env=env)

    manifest = (HERE / "AndroidManifest.xml.in").read_text(encoding="utf-8")
    (stage / "AndroidManifest.xml").write_text(
        manifest.replace("@PACKAGE@", package_name).replace("@LABEL@", label)
        .replace("@DEBUGGABLE@", "true" if DEBUGGABLE else "false"), encoding="utf-8")
    res = stage / "res"
    app_icon(res, background)
    compiled = stage / "res.zip"
    run([BUILD_TOOLS / f"aapt2{EXE}", "compile", "--dir", res, "-o", compiled])
    base = stage / "base.apk"
    run([BUILD_TOOLS / f"aapt2{EXE}", "link", "-o", base, "-I", ANDROID_JAR,
         "--manifest", stage / "AndroidManifest.xml",
         "--min-sdk-version", str(MIN_SDK), "--target-sdk-version", str(TARGET_SDK),
         "--version-code", str(int(time.time() // 60)),  # newer builds install over older
         "--version-name", APP_VERSION or time.strftime("%Y-%m-%d %H:%M"), compiled])

    libs = stage / "lib"
    libs.mkdir()
    recompiler = next((p for p in TBS_BUILD.rglob("gba_recompile") if p.is_file()), None)
    shipped = {
        "libmain.so": TBS_BUILD / "libmain.so",
        "libSDL2.so": TBS_BUILD / "gbarecomp_build" / "sdl2_build" / "libSDL2.so",
        "libc++_shared.so": NDK_LLVM / "sysroot" / "usr" / "lib" / "aarch64-linux-android" / "libc++_shared.so",
        "libgs_engine.so": TBS_BUILD / "libgs_engine.so",
        "libtla_engine.so": TLA_BUILD / "libtla_engine.so",
        # Programs, named lib*.so so Android unpacks them where they may run.
        "libgsr_builder.so": TBS_BUILD / "gsr_builder",
        "libtla_builder.so": TLA_BUILD / "tla_builder",
        "libgba_recompile.so": recompiler or TBS_BUILD / "gba_recompile",
        "libllvm.so": llvm,
    }
    for name, source in shipped.items():
        strip_into(source, libs / name)
    payload(stage / "payload.zip", llvm.parent.parent)

    unsigned = stage / "unsigned.apk"
    shutil.copy(base, unsigned)
    with zipfile.ZipFile(unsigned, "a", zipfile.ZIP_DEFLATED) as apk:
        apk.write(stage / "classes.dex", "classes.dex")
        apk.write(stage / "payload.zip", "assets/payload.zip", zipfile.ZIP_STORED)
        for lib in sorted(libs.iterdir()):
            apk.write(lib, f"lib/{ABI}/{lib.name}")
    aligned = stage / "aligned.apk"
    run([BUILD_TOOLS / f"zipalign{EXE}", "-P", "16", "-f", "4", unsigned, aligned])
    ensure_keystore()
    output.parent.mkdir(parents=True, exist_ok=True)
    # A password file goes to --ks-pass alone: apksigner's file: reader would
    # look for a second line for --key-pass.
    passwords = (["--ks-pass", f"file:{KEY_PASS_FILE}"] if KEY_PASS_FILE else
                 ["--ks-pass", f"pass:{KEY_PASSWORD}", "--key-pass", f"pass:{KEY_PASSWORD}"])
    run([BUILD_TOOLS / ("apksigner.bat" if WINDOWS else "apksigner"), "sign", "--ks", KEYSTORE, "--ks-key-alias", KEY_ALIAS,
         *passwords, "--out", output, aligned], env=env)
    run([BUILD_TOOLS / ("apksigner.bat" if WINDOWS else "apksigner"), "verify", output], env=env)
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check-games", action="store_true")
    parser.add_argument("--package-only", action="store_true")
    parser.add_argument("--check-tools", action="store_true", help="check Android prerequisites without building")
    parser.add_argument("--release-progress", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--output", type=Path, help="write the signed APK to this path")
    parser.add_argument("--version", help="release version the launcher reports (default: the last release's)")
    parser.add_argument("--release", action="store_true",
                        help="an APK to share: not open to adb's debugging; the player's "
                             "package id (without it: the dev app, io.github.shmargus.gsrecomp.dev)")
    parser.add_argument("--profiling", action="store_true",
                        help="developer launcher: cost probe, present cadence and frame timing CSVs in every session")
    parser.add_argument("--mali-test", action="store_true",
                        help="install a separate GSR Mali test app with game GPU diagnostics")
    args = parser.parse_args()
    if args.profiling and (args.release or args.package_only):
        fail("--profiling builds the launcher; it cannot be used with --release or --package-only")
    if args.mali_test and (args.release or args.profiling):
        fail("--mali-test cannot be used with --release or --profiling")
    missing = missing_tools()
    if args.release and not KEYSTORE.is_file():
        missing.append(KEYSTORE)
    if args.check_tools:
        for path in missing:
            print(f"Missing Android tool: {path}")
        if missing:
            sys.exit(1)
        return
    if missing:
        fail(f"missing Android tool: {missing[0]}")
    global DEBUGGABLE, APP_VERSION, OUTPUT, DEV
    if args.release:
        DEBUGGABLE = False
        DEV = False
    if args.profiling:
        OUTPUT = PROFILING_OUTPUT
    elif DEV:
        OUTPUT = DEV_OUTPUT
    if args.output:
        OUTPUT = args.output.resolve()
    if args.version and args.version != "dev":
        APP_VERSION = args.version
    # GSRecomp-Thor: an address or text ID without a romhack row aborts the
    # game on that romhack, and only there.
    if subprocess.run([sys.executable, str(ROOT / "scripts/check_romhack_rows.py")]).returncode:
        fail("a romhack has no value for the addresses or text IDs above")
    if not args.package_only:
        no_other_build()
        llvm = build_phone_llvm()
        if args.release_progress:
            print("@release-stage Android: building the launcher and both games", flush=True)
        build_native(args.check_games, args.version, args.profiling)
    else:
        llvm = PHONE_LLVM_BUILD / "bin" / "llvm"
    if args.release_progress:
        print("@release-stage Android: packing and signing the APK", flush=True)
    apk = package(llvm, mali_test=args.mali_test)
    print(f"\nDone: {apk} ({apk.stat().st_size / (1 << 20):.0f} MB)")
    print("Copy it to the phone and open it to install.")


if __name__ == "__main__":
    main()
