#!/usr/bin/env bash
# Builds the TVForge Android app (APK) on Linux.
#
#   ./build_android.sh             find Qt, the Android SDK/NDK and the JDK, then build
#   ./build_android.sh --detect    only show what was found
#   options: --abi arm64-v8a|x86_64   (default arm64-v8a: phones; x86_64: emulator)
#            --clean                 rebuild the app from scratch
#
# Everything is found automatically, in this order:
#   Qt for Android  QT_ANDROID / QT_ROOT, the Qt versions registered in Qt
#                   Creator, then ~/Qt, /opt/Qt... (newest version with the
#                   Android kit; the desktop kit of the same version is the host)
#   Android SDK     ANDROID_SDK_ROOT / ANDROID_HOME, Qt Creator's Android
#                   settings, ~/Android/Sdk and the other usual places
#   Android NDK     ANDROID_NDK_ROOT, else the NDK this Qt version was built with
#                   (Qt 6.11: 27.2.12479018), else the one with the same clang
#   JDK             JAVA_HOME, Qt Creator's setting, /usr/lib/jvm, Android
#                   Studio's JBR (JDK 21 for Qt 6.10 and later, 17 before)
#   cmake, ninja    PATH, else the copies of the Qt installer (~/Qt/Tools)
# Set any of these variables to force a choice.
#
# Signing: with QT_ANDROID_KEYSTORE_PATH, QT_ANDROID_KEYSTORE_ALIAS,
# QT_ANDROID_KEYSTORE_STORE_PASS (and QT_ANDROID_KEYSTORE_KEY_PASS) the APK is
# signed with that key; otherwise with the Android debug key
# (~/.android/debug.keystore, created if missing), fine for your own devices.
#
# Output: TVForge-<version>-<abi>.apk in this folder.
set -euo pipefail

cd "$(dirname "$0")"
SRC=$PWD
ABI=arm64-v8a
CLEAN=0
DETECT_ONLY=0
MIN_API=28 # must match QT_ANDROID_MIN_SDK_VERSION in CMakeLists.txt
while [ $# -gt 0 ]; do
    case "$1" in
        --abi) ABI=$2; shift ;;
        --clean) CLEAN=1 ;;
        --detect) DETECT_ONLY=1 ;;
        -h|--help) sed -n '2,31p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
    shift
done
case "$ABI" in
    arm64-v8a) QT_KIT=android_arm64_v8a ;;
    x86_64) QT_KIT=android_x86_64 ;;
    *) echo "Unsupported ABI: $ABI (arm64-v8a or x86_64)" >&2; exit 1 ;;
esac

VERSION=$(sed -n 's/^project(TVForge VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
QTC_DIR=${XDG_CONFIG_HOME:-$HOME/.config}/QtProject/qtcreator

die() { echo "ERROR: $*" >&2; exit 1; }
# true when version $1 is newer than $2
version_gt() { [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$1" ]; }
# version of a Qt kit, e.g. 6.11.2 (Qt6ConfigVersion.cmake includes
# Qt6ConfigVersionImpl.cmake, which holds the number; qconfig.pri as fallback)
qt_version_of() {
    local f v
    for f in "$1/lib/cmake/Qt6/Qt6ConfigVersionImpl.cmake" "$1/lib/cmake/Qt6/Qt6ConfigVersion.cmake"; do
        v=$(sed -n 's/^set(PACKAGE_VERSION "*\([0-9][0-9.]*\)"*).*/\1/p' "$f" 2>/dev/null | head -1)
        if [ -n "$v" ]; then echo "$v"; return; fi
    done
    sed -n 's/^QT_VERSION *= *\([0-9][0-9.]*\).*/\1/p' "$1/mkspecs/qconfig.pri" 2>/dev/null | head -1
}
# value of a key in a Qt Creator settings file
qtc_value() { # file key
    [ -f "$1" ] && sed -n "s|.*key=\"$2\">\([^<]*\)<.*|\1|p" "$1" | head -1 || true
}
# major version of a JDK folder (17, 21...), empty if not a JDK
jdk_major() {
    [ -x "$1/bin/java" ] && [ -x "$1/bin/javac" ] || return 0
    "$1/bin/java" -version 2>&1 | sed -n 's/.*version "\([0-9]*\).*/\1/p' | head -1
}

# --- Qt for Android ------------------------------------------------------------------
find_qt_android() {
    if [ -n "${QT_ANDROID:-}" ]; then echo "$QT_ANDROID"; return; fi
    local cands=()
    if [ -n "${QT_ROOT:-}" ]; then
        cands+=("$QT_ROOT/$QT_KIT" "$QT_ROOT"/*/"$QT_KIT")
    fi
    # Qt versions registered in Qt Creator (path of their qmake)
    local q
    while IFS= read -r q; do
        cands+=("$(dirname "$(dirname "$q")")")
    done < <(sed -n 's|.*key="QMakePath">\([^<]*\)<.*|\1|p' "$QTC_DIR/qtversion.xml" 2>/dev/null)
    local base
    for base in "$HOME/Qt" "$HOME/qt" "$HOME/Qt6" "/opt/Qt" "/opt/qt" "/opt/Qt6" "/usr/local/Qt"; do
        cands+=("$base"/*/"$QT_KIT")
    done
    local best="" bestv="" c v
    pick() {
        for c in "${cands[@]}"; do
            [ -x "$c/bin/qt-cmake" ] || continue
            [ "$(basename "$c")" = "$QT_KIT" ] || continue
            v=$(qt_version_of "$c")
            if [ -z "$v" ]; then
                echo "  skipped $c: Qt version not readable" >&2
                continue
            fi
            if [ -z "$bestv" ] || version_gt "$v" "$bestv"; then
                best=$c; bestv=$v
            fi
        done
    }
    pick
    if [ -z "$best" ]; then
        # anywhere else in the home folder, /opt or /usr/local (not in hidden folders)
        echo "Searching for Qt for Android ($QT_KIT) in $HOME, /opt and /usr/local..." >&2
        cands=()
        while IFS= read -r c; do
            cands+=("$(dirname "$(dirname "$c")")")
        done < <(timeout 60 find "$HOME" /opt /usr/local -maxdepth 8 \( -name '.*' -prune \) -o \
                 -path "*/$QT_KIT/bin/qt-cmake" -print 2>/dev/null || true)
        pick
    fi
    echo "$best"
}
QT_ANDROID=$(find_qt_android)
[ -n "$QT_ANDROID" ] && [ -x "$QT_ANDROID/bin/qt-cmake" ] ||
    die "Qt for Android ($QT_KIT) not found in Qt Creator's Qt versions, $HOME, /opt or /usr/local.
       Add the \"Android\" kit (and Qt Multimedia) with the Qt maintenance tool, or point to it:
       QT_ROOT=/path/to/Qt/6.11.2 ./build_android.sh"
QT_ANDROID=$(cd "$QT_ANDROID" && pwd)
QT_VER=$(qt_version_of "$QT_ANDROID")
QT_MINOR=$(echo "$QT_VER" | cut -d. -f2)
[ "${QT_VER%%.*}" = 6 ] && [ "$QT_MINOR" -ge 8 ] || die "Qt $QT_VER found in $QT_ANDROID: TVForge needs Qt 6.8 or later"

# host (desktop) Qt of the same version: from target_qt.conf, else a sibling kit
find_qt_host() {
    if [ -n "${QT_HOST_PATH:-}" ]; then echo "$QT_HOST_PATH"; return; fi
    local rel c
    rel=$(sed -n 's/^HostPrefix=//p' "$QT_ANDROID/bin/target_qt.conf" 2>/dev/null | head -1)
    for c in ${rel:+"$QT_ANDROID/bin/$rel"} "$QT_ANDROID/../gcc_64" "$QT_ANDROID/../linux_gcc_64"; do
        if [ -d "$c/lib/cmake/Qt6Core" ]; then (cd "$c" && pwd); return; fi
    done
}
QT_HOST=$(find_qt_host)
[ -n "$QT_HOST" ] || die "Desktop Qt $QT_VER (gcc_64) not found next to $QT_ANDROID: install the \"Desktop\" kit of the same Qt version"
QT_HOST_VER=$(qt_version_of "$QT_HOST")
[ "$QT_HOST_VER" = "$QT_VER" ] || die "Desktop Qt $QT_HOST_VER and Android Qt $QT_VER differ: install the same version of both"
[ -d "$QT_ANDROID/lib/cmake/Qt6Multimedia" ] ||
    die "Qt Multimedia is missing in $QT_ANDROID: add it with the Qt maintenance tool (Additional Libraries)"

# Android requirements of each Qt version (Qt documentation, "Qt for Android")
case "$QT_MINOR" in
    8) NDK_WANT=26.1.10909125; JDK_MIN=17; PLATFORM_WANT=34 ;;
    9) NDK_WANT=27.2.12479018; JDK_MIN=17; PLATFORM_WANT=35 ;;
    *) NDK_WANT=27.2.12479018; JDK_MIN=21; PLATFORM_WANT=36 ;;
esac

# --- Android SDK ---------------------------------------------------------------------
find_sdk() {
    local c
    for c in "${ANDROID_SDK_ROOT:-}" "${ANDROID_HOME:-}" \
             "$(qtc_value "$QTC_DIR/android.xml" SDKLocation)" \
             "$HOME/Android/Sdk" "$HOME/Android/sdk" "$HOME/android-sdk" "$HOME/Android" \
             "$HOME/.android/sdk" "/opt/android-sdk" "/opt/android/sdk" "/usr/lib/android-sdk" \
             "/usr/local/android-sdk"; do
        if [ -n "$c" ] && [ -d "$c/platforms" ] && [ -d "$c/build-tools" ]; then
            (cd "$c" && pwd); return
        fi
    done
}
SDK=$(find_sdk)
[ -n "$SDK" ] || die "Android SDK not found (needs platforms/ and build-tools/): set ANDROID_SDK_ROOT, or run Qt Creator's Android setup (Preferences > Devices > Android)"
SDKMANAGER=$(ls "$SDK"/cmdline-tools/*/bin/sdkmanager 2>/dev/null | sort -V | tail -1 || true)
sdk_hint() { # packages
    if [ -n "$SDKMANAGER" ]; then
        echo "  $SDKMANAGER $*" >&2
    else
        echo "  install with Android Studio's SDK manager or Qt Creator: $*" >&2
    fi
}

# --- Android NDK ---------------------------------------------------------------------
ndk_ok() { [ -n "$1" ] && [ -f "$1/build/cmake/android.toolchain.cmake" ]; }
ndk_rev() { sed -n 's/^Pkg.Revision *= *//p' "$1/source.properties" 2>/dev/null; }
find_ndk() {
    local c
    for c in "${ANDROID_NDK_ROOT:-}" "${ANDROID_NDK_HOME:-}"; do
        if ndk_ok "$c"; then echo "${c%/}"; return; fi
    done
    if ndk_ok "$SDK/ndk/$NDK_WANT"; then echo "$SDK/ndk/$NDK_WANT"; return; fi
    # an NDK with the clang major version Qt was built with (qconfig.pri)
    local clang
    clang=$(sed -n 's/^QT_CLANG_MAJOR_VERSION *= *//p' "$QT_ANDROID/mkspecs/qconfig.pri" 2>/dev/null)
    if [ -n "$clang" ]; then
        for c in $(ls -d "$SDK"/ndk/*/ 2>/dev/null | sort -rV); do
            c=${c%/}
            if ndk_ok "$c" && grep -q "^$clang\." "$c/toolchains/llvm/prebuilt/linux-x86_64/AndroidVersion.txt" 2>/dev/null; then
                echo "$c"; return
            fi
        done
    fi
}
NDK=$(find_ndk)
if [ -z "$NDK" ]; then
    echo "ERROR: Android NDK $NDK_WANT (the one Qt $QT_VER uses) not found in $SDK/ndk" >&2
    sdk_hint "\"ndk;$NDK_WANT\""
    exit 1
fi
NDK_REV=$(ndk_rev "$NDK")
NDK_NOTE=""
[ "$NDK_REV" = "$NDK_WANT" ] || NDK_NOTE=" (Qt $QT_VER is built with $NDK_WANT)"

# --- JDK -----------------------------------------------------------------------------
find_jdk() {
    local c v best="" bestv=0 preferred javac_home=""
    preferred=$(qtc_value "$QTC_DIR/android.xml" OpenJDKLocation)
    if command -v javac >/dev/null; then
        javac_home=$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")
    fi
    for c in "${JAVA_HOME:-}" "$preferred" \
             /usr/lib/jvm/* "$HOME/.jdks"/* \
             "$HOME/android-studio/jbr" "/opt/android-studio/jbr" "/usr/local/android-studio/jbr" \
             "/snap/android-studio/current/jbr" \
             "$HOME/.local/share/JetBrains/Toolbox/apps/android-studio/jbr" "$javac_home"; do
        [ -n "$c" ] && [ "$c" != / ] && [ -d "$c" ] || continue
        v=$(jdk_major "$c")
        [ -n "$v" ] || continue
        # JAVA_HOME, then Qt Creator's JDK, win when recent enough; otherwise
        # the newest JDK found
        if { [ "$c" = "${JAVA_HOME:-}" ] || [ "$c" = "$preferred" ]; } && [ "$v" -ge "$JDK_MIN" ]; then
            echo "$c"; return
        fi
        if [ "$v" -gt "$bestv" ]; then best=$c; bestv=$v; fi
    done
    echo "$best"
}
JDK=$(find_jdk)
JDK_VER=$([ -n "$JDK" ] && jdk_major "$JDK" || true)
if [ -z "$JDK" ] || [ "${JDK_VER:-0}" -lt "$JDK_MIN" ]; then
    die "JDK $JDK_MIN or later not found${JDK:+ (best: $JDK, JDK $JDK_VER)}: sudo apt install openjdk-$JDK_MIN-jdk"
fi

# --- cmake and ninja (the Qt installer has its own copies) --------------------------------------
QT_BASE=$(cd "$QT_ANDROID/../.." && pwd)
for t in cmake ninja; do
    if ! command -v $t >/dev/null; then
        for d in "$QT_BASE/Tools/CMake/bin" "$QT_BASE/Tools/Ninja"; do
            if [ -x "$d/$t" ]; then PATH="$d:$PATH"; break; fi
        done
    fi
    command -v $t >/dev/null || die "$t not found: sudo apt install $t (ninja-build), or add CMake/Ninja with the Qt maintenance tool"
done
for t in git make pkg-config curl; do
    command -v $t >/dev/null || die "$t not found (needed to build FFmpeg and the other libraries)"
done

PLATFORMS=$(ls -d "$SDK"/platforms/android-* 2>/dev/null | sed 's|.*/android-||' | sort -V | tr '\n' ' ' || true)
BUILD_TOOLS=$(ls -d "$SDK"/build-tools/*/ 2>/dev/null | sort -V | tail -1 || true)
BUILD_TOOLS=${BUILD_TOOLS%/}

echo "Qt for Android  $QT_VER   $QT_ANDROID"
echo "Qt host         $QT_HOST_VER   $QT_HOST"
echo "Android SDK     $SDK   (platforms: ${PLATFORMS:-none}; build-tools $(basename "${BUILD_TOOLS:-none}"))"
echo "Android NDK     $NDK_REV   $NDK$NDK_NOTE"
echo "JDK             $JDK_VER   $JDK"
echo "cmake           $(cmake --version | head -1 | awk '{print $3}')   $(command -v cmake)"
echo "ninja           $(ninja --version)   $(command -v ninja)"
echo "ABI             $ABI (minimum Android API $MIN_API)"

missing_pkgs=()
[ -d "$SDK/platforms/android-$PLATFORM_WANT" ] || missing_pkgs+=("\"platforms;android-$PLATFORM_WANT\"")
[ -n "$BUILD_TOOLS" ] || missing_pkgs+=("\"build-tools;$PLATFORM_WANT.0.0\"")
if [ ${#missing_pkgs[@]} -gt 0 ]; then
    echo "WARNING: Qt $QT_VER builds against Android API $PLATFORM_WANT, missing from the SDK:" >&2
    sdk_hint "${missing_pkgs[@]}"
    [ "$DETECT_ONLY" = 1 ] || exit 1
fi
[ "$DETECT_ONLY" = 1 ] && exit 0

export ANDROID_SDK_ROOT=$SDK ANDROID_HOME=$SDK ANDROID_NDK_ROOT=$NDK JAVA_HOME=$JDK
export PATH="$JDK/bin:$PATH"

# --- native libraries (FFmpeg, x264, x265, libusb, FFTW), built with the same NDK ---------------
DEPS=$SRC/packaging/android/deps/$ABI
if [ -f "$DEPS/ndk-version.txt" ] && [ "$(cat "$DEPS/ndk-version.txt")" != "$NDK_REV" ]; then
    echo "The libraries in $DEPS were built with NDK $(cat "$DEPS/ndk-version.txt"): rebuilding with $NDK_REV"
    packaging/android/build_deps.sh --abi "$ABI" --api "$MIN_API" --clean
elif [ ! -f "$DEPS/lib/libavcodec_tvf.so" ] || [ ! -f "$DEPS/lib/libusb-1.0.so" ]; then
    packaging/android/build_deps.sh --abi "$ABI" --api "$MIN_API"
fi

# --- app ----------------------------------------------------------------------------
BUILD=$SRC/build-android-$ABI
[ "$CLEAN" = 1 ] && rm -rf "$BUILD"
SIGN=OFF
[ -n "${QT_ANDROID_KEYSTORE_PATH:-}" ] && SIGN=ON # androiddeployqt signs with the QT_ANDROID_KEYSTORE_* variables
"$QT_ANDROID/bin/qt-cmake" -S "$SRC" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -U 'TVFORGE_LIB_*' -DQT_HOST_PATH="$QT_HOST" -DANDROID_SDK_ROOT="$SDK" -DANDROID_NDK_ROOT="$NDK" \
    -DTVFORGE_DEPS_DIR="$DEPS" -DQT_ANDROID_SIGN_APK=$SIGN
cmake --build "$BUILD" --parallel
cmake --build "$BUILD" --target apk

APK=$(find "$BUILD/android-build" -name "*.apk" -newer "$BUILD/CMakeCache.txt" | { grep -v intermediates || true; } | sort | tail -1)
[ -n "$APK" ] || die "No APK produced"
OUT=$SRC/TVForge-$VERSION-$ABI.apk

# The file name does not tell whether an APK is signed (Qt copies the unsigned
# release APK to android-build/tvforge.apk), so the signature itself is checked.
apk_signed() { "$BUILD_TOOLS/apksigner" verify --min-sdk-version "$MIN_API" "$1" >/dev/null 2>&1; }
# Done in a temporary folder: depending on the locale, the Java tools cannot
# open paths with accents.
SIGNDIR=$(mktemp -d /tmp/tvforge-sign-XXXXXX)
cp "$APK" "$SIGNDIR/in.apk"
if apk_signed "$SIGNDIR/in.apk"; then
    cp "$SIGNDIR/in.apk" "$OUT"
elif [ "$SIGN" = ON ]; then
    die "$APK is not signed: check the QT_ANDROID_KEYSTORE_* variables"
else
    # sign with the Android debug key
    KS=$HOME/.android/debug.keystore
    if [ ! -f "$KS" ]; then
        mkdir -p "$HOME/.android"
        "$JDK/bin/keytool" -genkeypair -keystore "$KS" -storepass android -alias androiddebugkey \
            -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
            -dname "CN=Android Debug,O=Android,C=US"
    fi
    # 16 KB alignment of the libraries (build-tools 35 and later), else 4 KB
    "$BUILD_TOOLS/zipalign" -f -P 16 4 "$SIGNDIR/in.apk" "$SIGNDIR/aligned.apk" 2>/dev/null ||
        "$BUILD_TOOLS/zipalign" -f -p 4 "$SIGNDIR/in.apk" "$SIGNDIR/aligned.apk"
    "$BUILD_TOOLS/apksigner" sign --ks "$KS" --ks-pass pass:android --ks-key-alias androiddebugkey \
        --key-pass pass:android --min-sdk-version "$MIN_API" --out "$SIGNDIR/out.apk" "$SIGNDIR/aligned.apk"
    apk_signed "$SIGNDIR/out.apk" || die "Signing $APK failed"
    cp "$SIGNDIR/out.apk" "$OUT"
    echo "Signed with the Android debug key ($KS)"
fi
rm -f "$SIGNDIR/in.apk" "$SIGNDIR/aligned.apk" "$SIGNDIR/out.apk" "$SIGNDIR/out.apk.idsig"
rmdir "$SIGNDIR"

echo
echo "APK: $OUT"
echo "Install: adb install -r $(basename "$OUT")   (or copy it to the phone and open it)"
