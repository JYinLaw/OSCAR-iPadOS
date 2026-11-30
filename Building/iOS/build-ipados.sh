#!/bin/bash
#
# Build OSCAR for iPadOS on a Mac, in one command, and package an unsigned .ipa
# for Sideloadly. See BUILD-MAC.md next to this script.
#
#   ./build-ipados.sh                  # build into ./build-ipados, IPA on the Desktop
#
# Settings (environment variables, all optional):
#   QT_VERSION=6.10.3       Qt version to use / install
#   QT_ROOT=~/Qt-oscar      where aqtinstall puts Qt if it is not already installed
#   QT_IOS_QMAKE=/path      use this Qt for iOS qmake (e.g. ~/Qt/6.10.3/ios/bin/qmake
#                           from the Qt online installer) instead of looking/installing
#   OSCAR_SRC=/path         an OSCAR source tree that already has the iPadOS patch
#   OUT_DIR=~/Desktop       where the .ipa goes
#
# Works whether it is run from inside the patched source tree (Building/iOS) or from
# the unpacked "oscar-ipados-kit" folder, in which case it clones OSCAR v2.1.1 from
# GitLab and applies oscar-ipados.patch. If OSCAR-code already exists next to the
# script, it is reset to v2.1.1 and the (possibly updated) patch is applied again,
# so you can replace oscar-ipados.patch and re-run this script to rebuild.

set -euo pipefail

QT_VERSION="${QT_VERSION:-6.10.3}"
QT_ROOT="${QT_ROOT:-$HOME/Qt-oscar}"
OUT_DIR="${OUT_DIR:-$HOME/Desktop}"
UPSTREAM_URL="https://gitlab.com/Seeker4/OSCAR-code.git"
UPSTREAM_TAG="v2.1.1"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

step() { printf '\n\033[1;34m==> %s\033[0m\n' "$*"; }
die()  { printf '\n\033[1;31mERROR: %s\033[0m\n' "$*" >&2; exit 1; }

[ "$(uname -s)" = "Darwin" ] || die "This script must run on macOS (it needs Xcode)."

#-----------------------------------------------------------------------------
step "Checking Xcode"
#-----------------------------------------------------------------------------
DEV_DIR="$(xcode-select -p 2>/dev/null || true)"
if [ -z "$DEV_DIR" ] || [[ "$DEV_DIR" == *CommandLineTools* ]]; then
    die "Full Xcode is needed, not just the Command Line Tools.
Install Xcode from the App Store, open it once, then run:
    sudo xcode-select -s /Applications/Xcode.app/Contents/Developer"
fi
xcodebuild -version || die "xcodebuild does not run. Open Xcode once and accept the licence (or: sudo xcodebuild -license accept)."
if ! xcrun --sdk iphoneos --show-sdk-path >/dev/null 2>&1; then
    die "The iOS SDK is missing. In Xcode: Settings > Components > iOS (Get), or run:
    xcodebuild -downloadPlatform iOS"
fi
echo "iOS SDK $(xcrun --sdk iphoneos --show-sdk-version) at $(xcrun --sdk iphoneos --show-sdk-path)"

#-----------------------------------------------------------------------------
step "Locating the OSCAR source"
#-----------------------------------------------------------------------------
is_patched_tree() { [ -f "$1/oscar/oscar.pro" ] && [ -f "$1/oscar/mobile/oscarmobile.h" ]; }

# Reset a clone to v2.1.1 and apply (or re-apply) the kit's patch.
apply_kit_patch() {
    local src="$1" patch="$2"
    command -v git >/dev/null || die "git is needed (it comes with the Xcode Command Line Tools)."
    [ -f "$patch" ] || die "Patch not found: $patch"
    git -C "$src" am --abort >/dev/null 2>&1 || true
    if ! git -C "$src" rev-parse --verify "$UPSTREAM_TAG" >/dev/null 2>&1; then
        echo "Fetching $UPSTREAM_TAG"
        git -C "$src" fetch --depth 1 origin "refs/tags/$UPSTREAM_TAG:refs/tags/$UPSTREAM_TAG" \
            || die "Could not fetch $UPSTREAM_TAG from $UPSTREAM_URL."
    fi
    git -C "$src" checkout -q -B ipados-port "$UPSTREAM_TAG"
    git -C "$src" reset --hard "$UPSTREAM_TAG"
    git -C "$src" clean -fd -e build-ipados
    echo "Applying $(basename "$patch") to a clean $UPSTREAM_TAG"
    git -C "$src" -c user.name="OSCAR iPadOS build" -c user.email="build@users.noreply.github.com" am --quiet "$patch" \
        || die "The patch did not apply to $UPSTREAM_TAG. See git am's message above."
}

if [ -n "${OSCAR_SRC:-}" ]; then
    SRC_ROOT="$(cd "$OSCAR_SRC" && pwd)"
elif [ -f "$SCRIPT_DIR/oscar-ipados.patch" ]; then
    # Running from the kit (or any folder that holds the patch): always re-apply
    # the patch so replacing oscar-ipados.patch and re-running this script rebuilds
    # the new version. An existing OSCAR-code checkout is reset, not deleted, so
    # a previous Qt/Xcode build folder can be reused until qmake is run again.
    PATCH="$SCRIPT_DIR/oscar-ipados.patch"
    SRC_ROOT="$SCRIPT_DIR/OSCAR-code"
    if [ ! -d "$SRC_ROOT/.git" ]; then
        echo "Cloning OSCAR $UPSTREAM_TAG from $UPSTREAM_URL"
        rm -rf "$SRC_ROOT"
        git clone --branch "$UPSTREAM_TAG" --depth 1 "$UPSTREAM_URL" "$SRC_ROOT"
    fi
    apply_kit_patch "$SRC_ROOT" "$PATCH"
elif is_patched_tree "$SCRIPT_DIR/../.."; then
    # Running from Building/iOS inside an already patched tree, with no kit patch
    # beside the script: use that tree as-is (developer workflow).
    SRC_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
else
    die "No patched source found and no oscar-ipados.patch next to this script."
fi
is_patched_tree "$SRC_ROOT" || die "$SRC_ROOT is not an OSCAR tree with the iPadOS changes."
OSCAR_VERSION="$(sed -n 's/^#define VERSION "\(.*\)"/\1/p' "$SRC_ROOT/oscar/VERSION")"
echo "OSCAR $OSCAR_VERSION source: $SRC_ROOT"
BUILD_DIR="${BUILD_DIR:-$SRC_ROOT/build-ipados}"

#-----------------------------------------------------------------------------
step "Locating Qt $QT_VERSION for iOS"
#-----------------------------------------------------------------------------
QMAKE="${QT_IOS_QMAKE:-}"
if [ -z "$QMAKE" ]; then
    for candidate in "$QT_ROOT/$QT_VERSION/ios/bin/qmake" "$HOME/Qt/$QT_VERSION/ios/bin/qmake"; do
        if [ -x "$candidate" ]; then QMAKE="$candidate"; break; fi
    done
fi
if [ -z "$QMAKE" ]; then
    echo "Qt $QT_VERSION for iOS not found: installing it into $QT_ROOT with aqtinstall"
    echo "(no Qt account needed; about 3 GB download for the iOS and macOS host parts)"
    command -v python3 >/dev/null || die "python3 is needed (it comes with the Xcode Command Line Tools)."
    mkdir -p "$QT_ROOT"
    if [ ! -x "$QT_ROOT/.venv/bin/aqt" ]; then
        python3 -m venv "$QT_ROOT/.venv"
        "$QT_ROOT/.venv/bin/pip" install --quiet --upgrade pip
        "$QT_ROOT/.venv/bin/pip" install --quiet aqtinstall
    fi
    # --autodesktop also installs the macOS Qt that the iOS build uses for its host tools
    # (moc, uic, rcc, lrelease).
    "$QT_ROOT/.venv/bin/aqt" install-qt mac ios "$QT_VERSION" ios --autodesktop -O "$QT_ROOT"
    QMAKE="$QT_ROOT/$QT_VERSION/ios/bin/qmake"
fi
[ -x "$QMAKE" ] || die "qmake not found at $QMAKE"
echo "Using $QMAKE ($("$QMAKE" -query QT_VERSION))"


# Keep the Mac home directory and username out of the binary (__FILE__, debug info).
# Passed to xcodebuild only (with $(inherited) so qmake's own flags stay); the iOS
# qmake wrapper re-splits arguments, so flags with spaces cannot go through qmake.
SRC_ROOT_ABS="$(cd "$SRC_ROOT" && pwd)"
PREFIX_MAP_FLAGS="-ffile-prefix-map=${SRC_ROOT_ABS}=. -fdebug-prefix-map=${SRC_ROOT_ABS}=."
if [ -n "${BUILD_DIR:-}" ]; then
    BUILD_DIR_ABS="$(mkdir -p "$BUILD_DIR" && cd "$BUILD_DIR" && pwd)"
    PREFIX_MAP_FLAGS="$PREFIX_MAP_FLAGS -ffile-prefix-map=${BUILD_DIR_ABS}=./build-ipados -fdebug-prefix-map=${BUILD_DIR_ABS}=./build-ipados"
fi
if [ -n "${HOME:-}" ]; then
    PREFIX_MAP_FLAGS="$PREFIX_MAP_FLAGS -ffile-prefix-map=${HOME}=/src -fdebug-prefix-map=${HOME}=/src"
fi
#-----------------------------------------------------------------------------
step "Generating the Xcode project in $BUILD_DIR"
#-----------------------------------------------------------------------------
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
"$QMAKE" "$SRC_ROOT/oscar/oscar.pro" CONFIG+=release CONFIG-=debug CONFIG-=debug_and_release
if ! ls -d ./*.xcodeproj >/dev/null 2>&1; then
    "$QMAKE" -spec macx-xcode "$SRC_ROOT/oscar/oscar.pro" CONFIG+=release CONFIG-=debug CONFIG-=debug_and_release
fi
PROJECT="$(ls -d ./*.xcodeproj | head -1)"
[ -n "$PROJECT" ] || die "qmake did not produce an Xcode project."
echo "Project: $PROJECT"

#-----------------------------------------------------------------------------
step "Building (Release, arm64, unsigned) - this takes 5-15 minutes on a 2019 MacBook Pro"
#-----------------------------------------------------------------------------
# Unsigned on purpose: Sideloadly signs the app with your Apple ID, so no Apple developer
# team, certificate or provisioning profile has to be set up in Xcode.
xcodebuild \
    -project "$PROJECT" \
    -target OSCAR \
    -configuration Release \
    -sdk iphoneos \
    -jobs "$(sysctl -n hw.ncpu)" \
    ARCHS=arm64 ONLY_ACTIVE_ARCH=NO \
    CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY="" \
    ENABLE_USER_SCRIPT_SANDBOXING=NO \
    DEBUG_INFORMATION_FORMAT=dwarf-with-dsym \
    STRIP_INSTALLED_PRODUCT=YES \
    DEPLOYMENT_POSTPROCESSING=YES \
    COPY_PHASE_STRIP=YES \
    STRIP_STYLE=all \
    OTHER_CFLAGS='$(inherited) '"$PREFIX_MAP_FLAGS" \
    OTHER_CPLUSPLUSFLAGS='$(inherited) '"$PREFIX_MAP_FLAGS" \
    OTHER_OBJCFLAGS='$(inherited) '"$PREFIX_MAP_FLAGS" \
    OTHER_OBJCPLUSPLUSFLAGS='$(inherited) '"$PREFIX_MAP_FLAGS" \
    SYMROOT="$BUILD_DIR/xcbuild" \
    build 2>&1 | tee "$BUILD_DIR/xcodebuild.log" | grep -E "error:|warning: .*deprecated.*|\*\* BUILD" || true
grep -q "\*\* BUILD SUCCEEDED \*\*" "$BUILD_DIR/xcodebuild.log" \
    || die "Build failed. The full log is $BUILD_DIR/xcodebuild.log (search it for 'error:')."

APP="$(find "$BUILD_DIR" -type d -name "OSCAR.app" -path "*iphoneos*" | head -1)"
[ -n "$APP" ] || die "Build succeeded but OSCAR.app was not found under $BUILD_DIR"
echo "App: $APP"
lipo -info "$APP/OSCAR" || true
[ -d "$APP/Html" ] && [ -d "$APP/Translations" ] || echo "Warning: Html/Translations folders missing from the app bundle."


#-----------------------------------------------------------------------------
step "Stripping debug symbols and checking the binary for local paths"
#-----------------------------------------------------------------------------
BIN="$APP/OSCAR"
if command -v xcrun >/dev/null 2>&1; then
    xcrun strip -S -x "$BIN" 2>/dev/null || true
elif command -v strip >/dev/null 2>&1; then
    strip -S -x "$BIN" 2>/dev/null || true
fi
# Bundled Mach-O dylibs / frameworks, if any
while IFS= read -r f; do
    [ "$f" = "$BIN" ] && continue
    file "$f" 2>/dev/null | grep -q 'Mach-O' || continue
    if command -v xcrun >/dev/null 2>&1; then
        xcrun strip -S -x "$f" 2>/dev/null || true
    elif command -v strip >/dev/null 2>&1; then
        strip -S -x "$f" 2>/dev/null || true
    fi
done < <(find "$APP" -type f \( -name '*.dylib' -o -perm -111 \))

leaked=0
if [ -n "${HOME:-}" ] && strings -a "$BIN" 2>/dev/null | grep -F -q "$HOME"; then
    echo "WARNING: $BIN still contains your home path ($HOME)."
    leaked=1
fi
if [ -n "${USER:-}" ] && strings -a "$BIN" 2>/dev/null | grep -F -q "/Users/$USER"; then
    echo "WARNING: $BIN still contains your username in a path (/Users/$USER)."
    leaked=1
fi
if [ "$leaked" -eq 1 ]; then
    echo "This .ipa is fine to sideload on your own device, but do not publish it:"
    echo "someone could read your Mac username from the binary. Rebuild with this"
    echo "script (it remaps those paths) and check this warning is gone."
else
    echo "Path check: no \$HOME or /Users/\$USER strings found in the app binary."
fi

#-----------------------------------------------------------------------------
step "Packaging the IPA"
#-----------------------------------------------------------------------------
mkdir -p "$OUT_DIR"
IPA="$OUT_DIR/OSCAR-$OSCAR_VERSION-iPadOS.ipa"
STAGE="$(mktemp -d)"
mkdir -p "$STAGE/Payload"
cp -R "$APP" "$STAGE/Payload/"
rm -f "$IPA"
(cd "$STAGE" && zip -qry "$IPA" Payload)
rm -rf "$STAGE"

cat <<DONE

Done: $IPA ($(du -h "$IPA" | cut -f1))

Next (details in BUILD-MAC.md, "Sideload with Sideloadly"):
  1. Connect the iPad with a USB-C cable, unlock it and tap "Trust".
  2. Open Sideloadly, drag in the IPA, enter your Apple ID, Advanced options:
     set Bundle ID to something fixed such as org.oscar-team.oscar (use the same one every time!).
  3. Click Start. On the iPad: Settings > General > VPN & Device Management > trust your Apple ID,
     and (iPadOS 16+) Settings > Privacy & Security > Developer Mode > On.
  4. Free Apple ID apps expire after 7 days: re-run Sideloadly with the same IPA and Bundle ID
     to refresh. Your OSCAR data is kept as long as the Bundle ID stays the same.
DONE
