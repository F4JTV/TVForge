#!/usr/bin/env bash
# Build TVForge on Linux: Ubuntu 24.04 or later, Debian 12 or later, and
# derivatives (Qt 6.4+, FFmpeg 5.1+). Ubuntu 22.04: use ./make_appimage.sh.
#   ./build.sh                 configure + build (Release) into ./build
#   ./build.sh --install-deps  install the build dependencies with apt first
#   ./build.sh --clean         remove ./build before building
set -euo pipefail

cd "$(dirname "$0")"

DEPS=(
    build-essential cmake ninja-build pkg-config
    qt6-base-dev qt6-declarative-dev
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts
    qml6-module-qtquick-window qml6-module-qtquick-templates qml6-module-qtquick-dialogs
    qml6-module-qtqml-workerscript qml6-module-qt-labs-folderlistmodel
    libavformat-dev libavcodec-dev libavdevice-dev libavutil-dev
    libswscale-dev libswresample-dev
    libhackrf-dev libfftw3-dev
)

CLEAN=0
for arg in "$@"; do
    case "$arg" in
        --install-deps)
            sudo apt-get update
            sudo apt-get install -y "${DEPS[@]}"
            ;;
        --clean) CLEAN=1 ;;
        -h|--help)
            sed -n '2,7p' "$0"
            exit 0
            ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

missing=()
for p in "${DEPS[@]}"; do
    dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
done
if [ ${#missing[@]} -gt 0 ]; then
    echo "Missing packages: ${missing[*]}" >&2
    echo "Run: ./build.sh --install-deps   (or: sudo apt install ${missing[*]})" >&2
    exit 1
fi

if ! pkg-config --atleast-version=59.37 libavcodec; then
    echo "FFmpeg 5.1 or later is needed (this system has $(pkg-config --modversion libavcodec))." >&2
    echo "On Ubuntu 22.04 build the AppImage instead: ./make_appimage.sh" >&2
    exit 1
fi

[ "$CLEAN" = 1 ] && rm -rf build

GENERATOR=()
command -v ninja >/dev/null && GENERATOR=(-G Ninja)

cmake -S . -B build "${GENERATOR[@]}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build --parallel "$(nproc)"

echo
echo "Build done:"
echo "  ./build/tvforge          (application)"
echo "  ./build/tvforge-tsmod    (offline TS -> IQ modulator)"
echo "Create the Debian package with ./make_deb.sh"
