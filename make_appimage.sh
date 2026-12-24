#!/usr/bin/env bash
# Build TVForge-<version>-x86_64.AppImage: a single file that runs on Ubuntu
# 22.04 and later (and other distributions with glibc 2.35 or later) without
# installing anything.
#
#   ./make_appimage.sh                  build on this machine: run it on Ubuntu
#                                       22.04, the oldest system it must run on
#   ./make_appimage.sh --docker         build inside an ubuntu:22.04 container
#                                       (any Linux machine with Docker)
#   ./make_appimage.sh --install-deps   install the build packages with apt first
#   ./make_appimage.sh --qt 6.8.3       Qt version to download (default 6.8.3 LTS)
#   ./make_appimage.sh --system-qt      use the Qt 6 packages of the system instead
#                                       (Qt 6.4 or later: Ubuntu 24.04, Debian 12)
#   ./make_appimage.sh --clean          start again from scratch
#
# What goes into the AppImage:
#   - Qt, downloaded with aqtinstall from download.qt.io (Ubuntu 22.04 only has
#     Qt 6.2, too old) unless --system-qt
#   - FFmpeg 7.1 built from source with x264, x265, SRT, dav1d, PulseAudio,
#     ALSA and V4L2 (Ubuntu 22.04 has FFmpeg 4.4, too old)
#   - libhackrf, libusb, FFTW from the system
# Work files are kept in appimage-work/ (delete it, or use --clean, to redo).
set -euo pipefail

cd "$(dirname "$0")"
SRC=$PWD
WORK=$SRC/appimage-work
QT_VERSION=6.8.3
FFMPEG_TAG=n7.1.1
SYSTEM_QT=0
DOCKER=0
INSTALL_DEPS=0
CLEAN=0
IN_CONTAINER=0
JOBS=$(nproc)

usage() { sed -n '2,24p' "$0"; }

while [ $# -gt 0 ]; do
    case "$1" in
        --docker) DOCKER=1 ;;
        --install-deps) INSTALL_DEPS=1 ;;
        --system-qt) SYSTEM_QT=1 ;;
        --qt) QT_VERSION=$2; shift ;;
        --clean) CLEAN=1 ;;
        --in-container) IN_CONTAINER=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage; exit 1 ;;
    esac
    shift
done

ARCH=$(uname -m)
if [ "$ARCH" != x86_64 ]; then
    echo "This script builds x86_64 AppImages (this machine: $ARCH)" >&2
    exit 1
fi
VERSION=$(sed -n 's/^project(TVForge VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
OUT=$SRC/TVForge-$VERSION-x86_64.AppImage

# --- Docker: run this same script inside Ubuntu 22.04 --------------------------
if [ "$DOCKER" = 1 ]; then
    command -v docker >/dev/null || { echo "docker not found" >&2; exit 1; }
    ARGS=(--install-deps --in-container --qt "$QT_VERSION")
    [ "$CLEAN" = 1 ] && ARGS+=(--clean)
    [ "$SYSTEM_QT" = 1 ] && ARGS+=(--system-qt)
    exec docker run --rm -t -v "$SRC":/src -w /src \
        -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -e DEBIAN_FRONTEND=noninteractive \
        ubuntu:22.04 bash -c "./make_appimage.sh ${ARGS[*]}"
fi

SUDO=""
[ "$(id -u)" != 0 ] && SUDO=sudo

# --- build packages ----------------------------------------------------------------
DEPS=(
    build-essential cmake ninja-build pkg-config git wget ca-certificates file nasm
    python3-pip python3-venv desktop-file-utils
    # FFmpeg libraries
    libx264-dev libx265-dev libsrt-gnutls-dev libgnutls28-dev nettle-dev libdav1d-dev libpulse-dev
    libasound2-dev zlib1g-dev
    # TVForge
    libfftw3-dev libhackrf-dev libusb-1.0-0-dev
    # needed by the Qt libraries and plugins (xcb, wayland) that get bundled
    libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev libxkbcommon-x11-0 libfontconfig1
    libfreetype6 libdbus-1-3 libwayland-dev libxcb-cursor0 libxcb-icccm4 libxcb-image0
    libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 libxcb-xkb1
    libxcb-xfixes0 libxcb-sync1 libxcb-shm0 libxcb-util1
)
if [ "$SYSTEM_QT" = 1 ]; then
    DEPS+=(qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls
           qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-templates
           qml6-module-qtquick-dialogs qml6-module-qtqml-workerscript
           qml6-module-qt-labs-folderlistmodel qt6-qpa-plugins qt6-wayland)
fi
if [ "$INSTALL_DEPS" = 1 ]; then
    $SUDO apt-get update
    $SUDO apt-get install -y --no-install-recommends "${DEPS[@]}"
fi
missing=()
for p in "${DEPS[@]}"; do
    dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
done
if [ ${#missing[@]} -gt 0 ]; then
    echo "Missing packages: ${missing[*]}" >&2
    echo "Run: ./make_appimage.sh --install-deps" >&2
    exit 1
fi

[ "$CLEAN" = 1 ] && rm -rf "$WORK"
mkdir -p "$WORK/tools"

# --- Qt ------------------------------------------------------------------------------
if [ "$SYSTEM_QT" = 1 ]; then
    QMAKE=$(command -v qmake6 || echo /usr/lib/qt6/bin/qmake)
    QTDIR=$("$QMAKE" -query QT_INSTALL_PREFIX)
    echo "Qt: system $("$QMAKE" -query QT_VERSION) in $QTDIR"
else
    QTDIR=$WORK/qt/$QT_VERSION/gcc_64
    if [ ! -x "$QTDIR/bin/qmake" ]; then
        echo "Downloading Qt $QT_VERSION with aqtinstall"
        python3 -m venv "$WORK/venv"
        "$WORK/venv/bin/pip" install -q "aqtinstall>=3.1"
        # Qt 6.7 and later name the desktop kit linux_gcc_64, older ones gcc_64
        "$WORK/venv/bin/aqt" install-qt linux desktop "$QT_VERSION" linux_gcc_64 -O "$WORK/qt" ||
            "$WORK/venv/bin/aqt" install-qt linux desktop "$QT_VERSION" gcc_64 -O "$WORK/qt"
    fi
    QMAKE=$QTDIR/bin/qmake
    echo "Qt: $QT_VERSION in $QTDIR"
fi

# --- FFmpeg ---------------------------------------------------------------------------
FFPREFIX=$WORK/ffmpeg
if [ ! -f "$FFPREFIX/lib/pkgconfig/libavcodec.pc" ]; then
    if [ ! -d "$WORK/ffmpeg-src" ]; then
        git clone --depth 1 --branch "$FFMPEG_TAG" https://github.com/FFmpeg/FFmpeg.git "$WORK/ffmpeg-src"
    fi
    echo "Building FFmpeg $FFMPEG_TAG"
    (
        cd "$WORK/ffmpeg-src"
        ./configure --prefix="$FFPREFIX" --enable-shared --disable-static --enable-pic \
            --enable-gpl --enable-libx264 --enable-libx265 --enable-libsrt --enable-libdav1d \
            --enable-libpulse --disable-programs --disable-doc --disable-debug \
            --disable-avfilter --disable-postproc
        make -j"$JOBS"
        make install
    )
fi

# --- TVForge ---------------------------------------------------------------------------
BUILD=$WORK/build
APPDIR=$WORK/AppDir
PKG_CONFIG_PATH="$FFPREFIX/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}" \
    cmake -S "$SRC" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_PREFIX_PATH="$QTDIR" \
    -DCMAKE_BUILD_RPATH="$FFPREFIX/lib"
cmake --build "$BUILD" --parallel "$JOBS"
rm -rf "$APPDIR"
DESTDIR=$APPDIR cmake --install "$BUILD"

# --- AppImage (linuxdeploy + Qt plugin) ----------------------------------------------------
for t in linuxdeploy linuxdeploy-plugin-qt; do
    f=$WORK/tools/$t-x86_64.AppImage
    if [ ! -x "$f" ]; then
        wget -q -O "$f" "https://github.com/linuxdeploy/$t/releases/download/continuous/$t-x86_64.AppImage"
        chmod +x "$f"
    fi
done

export APPIMAGE_EXTRACT_AND_RUN=1 # no FUSE needed (containers)
export QMAKE
export QML_SOURCES_PATHS=$SRC/qml
export LD_LIBRARY_PATH="$FFPREFIX/lib:$QTDIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# X11 (xcb, always deployed), offscreen (headless use), and Wayland when Qt has
# it: libqwayland-egl.so + libqwayland-generic.so, one libqwayland.so in recent
# versions. The "waylandcompositor" module name is what makes linuxdeploy copy
# the wayland-graphics-integration-client plugins: without them there is no
# OpenGL in a Wayland session and the program stops at once.
QT_PLUGINS=$("$QMAKE" -query QT_INSTALL_PLUGINS)
EXTRA=libqoffscreen.so
WAYLAND=0
for f in "$QT_PLUGINS"/platforms/libqwayland*.so; do
    if [ -f "$f" ]; then
        EXTRA="$EXTRA;$(basename "$f")"
        WAYLAND=1
    fi
done
export EXTRA_PLATFORM_PLUGINS=$EXTRA
if [ "$WAYLAND" = 1 ]; then
    export EXTRA_QT_MODULES="waylandcompositor"
fi
export OUTPUT=$OUT LDAI_OUTPUT=$OUT
# appimagetool stops on any appstreamcli warning; the metadata has no homepage
# URL yet (url-homepage-missing), so the check is skipped. Once a <url
# type="homepage"> is in packaging/org.tvforge.TVForge.metainfo.xml, this line
# can go.
export LDAI_NO_APPSTREAM=1
rm -f "$OUT"
"$WORK/tools/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/tvforge" --executable "$APPDIR/usr/bin/tvforge-tsmod" \
    --desktop-file "$APPDIR/usr/share/applications/tvforge.desktop" \
    --plugin qt
if [ "$WAYLAND" = 1 ] && [ ! -f "$APPDIR/usr/plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so" ]; then
    echo "ERROR: the Wayland OpenGL plugin of Qt was not copied (is qt6-wayland installed?)" >&2
    exit 1
fi
# the AppImage icon (.DirIcon) must be a PNG at the top of the AppDir
rm -f "$APPDIR/tvforge.svg" "$APPDIR/.DirIcon"
cp "$APPDIR/usr/share/icons/hicolor/256x256/apps/tvforge.png" "$APPDIR/tvforge.png"
ln -s tvforge.png "$APPDIR/.DirIcon"
"$WORK/tools/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" --output appimage

if [ "$IN_CONTAINER" = 1 ] && [ -n "${HOST_UID:-}" ]; then
    chown -R "$HOST_UID:${HOST_GID:-$HOST_UID}" "$OUT" "$WORK"
fi

echo
echo "AppImage: $OUT"
echo "Run it:   chmod +x $(basename "$OUT") && ./$(basename "$OUT")"
echo "(If it does not start: ./$(basename "$OUT") --appimage-extract-and-run, or install libfuse2)"
