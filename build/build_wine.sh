#!/bin/bash
# Builds an x86_64 Wine for Apple Silicon (runs under Rosetta) from the source
# CodeWeavers publishes for CrossOver 26.3, with no patches applied.
#
# Recipe and pinned inputs follow Recall's build_portable_runtime.py and
# build_portable_dependencies.py (github.com/AsherJN/recall), minus everything
# specific to Overwatch (SDL2, inotify, the game patches).
#
# Needs: Apple Command Line Tools, Rosetta, and from Homebrew: bison, mingw-w64,
# pkgconf. Everything else is downloaded, hash-checked and built inside $WORK.
#
# Usage: build_wine.sh [fetch|deps|wine|all]      (default: all)
#
# RELOCATABLE=1 makes the release build that goes inside the Mac app: Wine is
# configured for a neutral prefix, loads our libraries relative to its own files
# instead of by absolute path, and is installed without the developer files. Use it
# with a neutral ALTIUM_WINE_WORK (packaging/make_release.sh does), so that no
# personal folder name ends up inside the binaries.
set -euo pipefail
RELOCATABLE="${RELOCATABLE:-0}"

WORK="${ALTIUM_WINE_WORK:-$HOME/altium-wine}"
case "$WORK" in *[[:space:]]*) echo "Workspace path must not contain spaces: $WORK" >&2; exit 1 ;; esac
JOBS="${JOBS:-$(/usr/sbin/sysctl -n hw.ncpu 2>/dev/null || echo 8)}"
DL="$WORK/downloads"; SRC="$WORK/src"; DEPS="$WORK/deps"; BUILD="$WORK/build"
LOGS="$WORK/logs"; DIST="$WORK/dist"
mkdir -p "$DL" "$SRC" "$DEPS/lib" "$BUILD" "$LOGS"

BREW="$(brew --prefix)"
HERE="$(cd "$(dirname "$0")/.." && pwd)"   # project root: holds patches/
MONO=wine-mono-10.4.1

# name | url | sha256
INPUTS="
crossover-sources-26.3.0.tar.gz|https://media.codeweavers.com/pub/crossover/source/crossover-sources-26.3.0.tar.gz|ac99c8ca4b3848f3e81784135f023df266b61c2345726ea55a50b3e030dd6872
nettle-3.10.2.tar.gz|https://ftp.gnu.org/gnu/nettle/nettle-3.10.2.tar.gz|fe9ff51cb1f2abb5e65a6b8c10a92da0ab5ab6eaf26e7fc2b675c45f1fb519b5
gnutls-3.8.13.tar.xz|https://www.gnupg.org/ftp/gcrypt/gnutls/v3.8/gnutls-3.8.13.tar.xz|ffed8ec1bf09c2426d4f14aae377de4753b53e537d685e604e99a8b16ca9c97e
freetype-2.13.3.tar.gz|https://download.savannah.gnu.org/releases/freetype/freetype-2.13.3.tar.gz|5c3a8e78f7b24c20b25b54ee575d6daa40007a5f4eea2845861c3409b3021747
MoltenVK-macos.tar|https://github.com/KhronosGroup/MoltenVK/releases/download/v1.2.9/MoltenVK-macos.tar|93369586b116bc027ef7121fd713ff32fcd856febcb4622b6ba527edcadd68ea
$MONO-x86.tar.xz|https://github.com/wine-mono/wine-mono/releases/download/$MONO/$MONO-x86.tar.xz|a16606ef0724202e6a6848ece6e0cbba64d11e2f11aefe744af1d93c6d9f99bb
"

sha() { /usr/bin/shasum -a 256 "$1" | cut -d' ' -f1; }

fetch() {
  echo "$INPUTS" | while IFS='|' read -r name url want; do
    [ -n "$name" ] || continue
    if [ ! -f "$DL/$name" ]; then
      echo "Downloading $name"
      /usr/bin/curl --fail --location --retry 2 --proto '=https' --proto-redir '=https' \
        --silent --show-error -o "$DL/$name.part" "$url"
      mv "$DL/$name.part" "$DL/$name"
    fi
    got="$(sha "$DL/$name")"
    if [ "$got" != "$want" ]; then
      echo "Hash mismatch for $name: got $got, want $want" >&2; exit 1
    fi
    echo "ok  $name"
  done
}

extract() {  # archive, marker name, [members...]
  local archive="$1" marker="$SRC/.$2.extracted"; shift 2
  [ -f "$marker" ] && return 0
  /usr/bin/tar -xf "$DL/$archive" -C "$SRC" "$@"
  touch "$marker"
}

unpack() {
  extract crossover-sources-26.3.0.tar.gz crossover sources/wine sources/gnutls/gmp
  extract nettle-3.10.2.tar.gz nettle
  extract gnutls-3.8.13.tar.xz gnutls
  extract freetype-2.13.3.tar.gz freetype
  extract MoltenVK-macos.tar moltenvk
  extract "$MONO-x86.tar.xz" mono
}

# Shared environment: x86_64 output, nothing from Homebrew's arm64 libraries.
#
# On macOS 27 Apple's toolchain is arm64-only, and the /usr/bin shims (clang, ld,
# make...) fail when started from an x86_64 process. So unlike Recall's recipe,
# nothing runs under `arch -x86_64`: configure and make run natively, call the
# real tools in $TOOLBIN, and are told the machine is x86_64 so the x86_64
# programs they build are run directly (through Rosetta).
TOOLBIN="${TOOLBIN:-/Library/Developer/CommandLineTools/usr/bin}"   # CI may point it at Xcode's
TRIPLE=x86_64-apple-darwin
native_env() {
  export SDKROOT="${SDKROOT:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"
  export CC="$TOOLBIN/clang -arch x86_64" CXX="$TOOLBIN/clang++ -arch x86_64"
  export CFLAGS="-O2 -g0" CPPFLAGS="-I$DEPS/include" LDFLAGS="-L$DEPS/lib"
  export PKG_CONFIG="$BREW/bin/pkg-config" PKG_CONFIG_LIBDIR="$DEPS/lib/pkgconfig" PKG_CONFIG_PATH=
  export PATH="$TOOLBIN:/usr/bin:/bin:/usr/sbin:/sbin"
  unset DESTDIR CPATH LIBRARY_PATH || true
  # Without this the binaries only load on the macOS version they were built on.
  # 15.0 is what DXMT's own files require. (Tested on macOS 27 only.)
  [ "$RELOCATABLE" = 1 ] && export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-15.0}"
  return 0
}

build_dep() {  # name, source dir, configure options...
  local name="$1" src="$2"; shift 2
  local dir="$BUILD/$name"
  if [ -f "$dir/.installed" ]; then echo "ok  $name (already built)"; return 0; fi
  mkdir -p "$dir"
  echo "Building $name (log: $LOGS/$name.log)"
  # '&&' chains, not 'set -e': bash ignores set -e inside a '( ... ) ||' group.
  (
    cd "$dir" &&
    "$src/configure" --prefix="$DEPS" --build=$TRIPLE --host=$TRIPLE \
      --enable-shared --disable-static "$@" &&
    make -j"$JOBS" &&
    make install
  ) >"$LOGS/$name.log" 2>&1 || { echo "FAILED: $name — see $LOGS/$name.log" >&2; tail -25 "$LOGS/$name.log" >&2; exit 1; }
  touch "$dir/.installed"
}

deps() {
  unpack
  native_env
  build_dep gmp "$SRC/sources/gnutls/gmp" --disable-cxx
  build_dep nettle "$SRC/nettle-3.10.2" --disable-documentation
  build_dep gnutls "$SRC/gnutls-3.8.13" --disable-doc --disable-tests --disable-tools \
    --disable-cxx --disable-nls --disable-libdane --without-p11-kit --without-idn \
    --without-tpm --without-tpm2 --without-zlib --without-brotli --without-zstd \
    --with-included-libtasn1 --with-included-unistring --with-system-priority-file=
  build_dep freetype "$SRC/freetype-2.13.3" --without-harfbuzz --without-png \
    --without-brotli --without-bzip2
  if [ ! -f "$DEPS/lib/libMoltenVK.dylib" ]; then
    /usr/bin/lipo "$SRC/MoltenVK/MoltenVK/dynamic/dylib/macOS/libMoltenVK.dylib" \
      -thin x86_64 -output "$DEPS/lib/libMoltenVK.dylib"
  fi
  echo "ok  MoltenVK"
}

# Our own fixes to Wine, applied once each in name order.
apply_patches() {
  local p name
  for p in "$HERE"/patches/*.patch; do
    [ -f "$p" ] || continue
    name="$(basename "$p")"
    [ -f "$SRC/.patch-$name.applied" ] && continue
    /usr/bin/patch -N -F0 -p1 -d "$SRC/sources/wine" -i "$p" || { echo "Patch failed: $name" >&2; exit 1; }
    touch "$SRC/.patch-$name.applied"
    echo "ok  applied $name"
  done
}

configure_wine() {  # runs inside $BUILD/wine
  [ -f .configured ] && return 0
  local prefix="$DIST"
  [ "$RELOCATABLE" = 1 ] && prefix="$NEUTRAL_PREFIX"
  # The macOS 27 SDK declares pipe2(), which macOS 15 and 26 do not have. The linker makes it
  # a weak import, so there Wine called address 0 as it started. Wine has its own fallback.
  export ac_cv_func_pipe2=no
  "$1/configure" --prefix="$prefix" --build=$TRIPLE --host=$TRIPLE \
    --enable-archs=i386,x86_64 --without-x --disable-tests --without-gstreamer \
    --without-sdl --without-inotify --with-vulkan \
    FREETYPE_CFLAGS="-I$DEPS/include/freetype2" FREETYPE_LIBS="-L$DEPS/lib -lfreetype" \
    GNUTLS_CFLAGS="-I$DEPS/include" GNUTLS_LIBS="-L$DEPS/lib -lgnutls" \
    LDFLAGS="$2" CFLAGS="$CFLAGS" CROSSCFLAGS="$CFLAGS" || return 1
  # Load the libraries we built by absolute path, so no DYLD_* variables are
  # needed at run time. In a relocatable build the path is relative to the Wine
  # library that opens them (lib/wine/x86_64-unix), i.e. they sit in lib/.
  local pair libdir="$DEPS/lib"
  [ "$RELOCATABLE" = 1 ] && libdir="@loader_path/../.."
  for pair in FREETYPE:libfreetype.6.dylib GNUTLS:libgnutls.30.dylib \
              VULKAN:libMoltenVK.dylib MOLTENVK:libMoltenVK.dylib; do
    /usr/bin/sed -i '' -E \
      "s|^#define SONAME_LIB${pair%%:*} .*|#define SONAME_LIB${pair%%:*} \"$libdir/${pair##*:}\"|" \
      include/config.h || return 1
  done
  local need
  for need in SONAME_LIBFREETYPE SONAME_LIBGNUTLS; do
    grep -q "^#define $need " include/config.h || { echo "Wine configure did not find $need"; return 1; }
  done
  touch .configured
}

wine() {
  unpack
  apply_patches
  native_env
  local src="$SRC/sources/wine" dir="$BUILD/wine" log="$LOGS/wine.log"
  export PATH="$BREW/opt/bison/bin:$TOOLBIN:$BREW/bin:/usr/bin:/bin:/usr/sbin:/sbin"
  local ld="-Wl,-headerpad,0x1000 -L$DEPS/lib"
  mkdir -p "$dir"
  echo "Building Wine (log: $log)"
  (
    cd "$dir" &&
    configure_wine "$src" "$ld" &&
    make -j"$JOBS" LDFLAGS="$ld" &&
    if [ "$RELOCATABLE" = 1 ]; then
      # Runtime files only (no headers, import libraries or build tools), staged and
      # then moved: the configured prefix is only a name, nothing is installed there.
      { ! /usr/bin/pgrep -f "^$DIST/" >/dev/null || { echo "Wine is running from $DIST; not replacing it"; false; }; } &&
      rm -rf "$WORK/stage" "$DIST" &&
      make install-lib DESTDIR="$WORK/stage" &&
      mv "$WORK/stage$NEUTRAL_PREFIX" "$DIST" && rm -rf "$WORK/stage"
    else
      make install
    fi
  ) >"$log" 2>&1 || { echo "FAILED: wine — see $log" >&2; tail -40 "$log" >&2; exit 1; }
  mkdir -p "$DIST/share/wine/mono"
  [ -d "$DIST/share/wine/mono/$MONO" ] || cp -R "$SRC/$MONO" "$DIST/share/wine/mono/$MONO"
  [ "$RELOCATABLE" = 1 ] && bundle_libs
  echo "ok  wine installed in $DIST"
  echo "note: 'make install' restores Wine's own d3d11/dxgi; run env/dxmt.sh on <dir> again if DXMT was installed"
  "$DIST/bin/wine" --version
}

# Relocatable build: copy the libraries we built into dist/lib and make them refer to
# each other by position (@loader_path) instead of by the build folder's path.
NEUTRAL_PREFIX=/opt/altium-launcher
bundle_libs() {
  local lib dep name
  for lib in libfreetype.6.dylib libgnutls.30.dylib libnettle.8.dylib libhogweed.6.dylib \
             libgmp.10.dylib libMoltenVK.dylib; do
    cp -L "$DEPS/lib/$lib" "$DIST/lib/$lib"; chmod 644 "$DIST/lib/$lib"
    "$TOOLBIN/install_name_tool" -id "@loader_path/$lib" "$DIST/lib/$lib" 2>/dev/null
    "$TOOLBIN/otool" -L "$DIST/lib/$lib" | awk 'NR>1 {print $1}' | { grep "^$DEPS/lib/" || true; } | while read -r dep; do
      name="$(basename "$dep")"
      "$TOOLBIN/install_name_tool" -change "$dep" "@loader_path/$name" "$DIST/lib/$lib" 2>/dev/null
    done
    /usr/bin/codesign --force --sign - "$DIST/lib/$lib" 2>/dev/null || true
    if "$TOOLBIN/otool" -L "$DIST/lib/$lib" | grep -q "$DEPS"; then
      echo "still refers to the build folder: $lib" >&2; exit 1
    fi
  done
  echo "ok  libraries bundled in $DIST/lib"
}

case "${1:-all}" in
  fetch) fetch ;;
  deps)  fetch; deps ;;
  wine)  fetch; deps; wine ;;
  all)   fetch; deps; wine ;;
  *) echo "Usage: $0 [fetch|deps|wine|all]" >&2; exit 1 ;;
esac
