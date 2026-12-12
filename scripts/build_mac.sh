#!/bin/bash
# Builds GP1k Ninety (VST3 + AU + Standalone, universal arm64/x86_64) and wraps it in
# a macOS installer package: build-mac/GP1kNinety-Installer.pkg
#
# Requirements: Xcode Command Line Tools (xcode-select --install) and CMake 3.22+
# (brew install cmake, or the CMake.app from cmake.org).
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$(pwd)"
BUILD="$ROOT/build-mac"
VERSION="1.0.0"
NAME="GP1k Ninety"
ID="com.sjasmods.gp1kninety"

command -v cmake >/dev/null || { echo "CMake not found. Install with: brew install cmake"; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Xcode Command Line Tools missing. Run: xcode-select --install"; exit 1; }

cmake -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
    -DCOPY_AFTER_BUILD=OFF
cmake --build "$BUILD" --config Release --target GP1kNinety_All --parallel "$(sysctl -n hw.ncpu)"

ART="$BUILD/GP1kNinety_artefacts/Release"
VST3="$ART/VST3/$NAME.vst3"
AU="$ART/AU/$NAME.component"
APP="$ART/Standalone/$NAME.app"

# ad-hoc sign so Apple Silicon hosts will load the bundles
for b in "$VST3" "$AU" "$APP"; do codesign --force --deep --sign - "$b"; done

STAGE="$BUILD/pkgroot"
rm -rf "$STAGE" && mkdir -p "$STAGE/vst3" "$STAGE/au" "$STAGE/app"
cp -R "$VST3" "$STAGE/vst3/"
cp -R "$AU" "$STAGE/au/"
cp -R "$APP" "$STAGE/app/"

PKGS="$BUILD/pkgs" && rm -rf "$PKGS" && mkdir -p "$PKGS"
pkgbuild --root "$STAGE/vst3" --install-location "/Library/Audio/Plug-Ins/VST3" \
         --identifier "$ID.vst3" --version "$VERSION" "$PKGS/vst3.pkg"
pkgbuild --root "$STAGE/au" --install-location "/Library/Audio/Plug-Ins/Components" \
         --scripts "$ROOT/scripts/pkg/au-scripts" \
         --identifier "$ID.au" --version "$VERSION" "$PKGS/au.pkg"
pkgbuild --root "$STAGE/app" --install-location "/Applications" \
         --identifier "$ID.app" --version "$VERSION" "$PKGS/app.pkg"

productbuild --distribution "$ROOT/scripts/pkg/distribution.xml" \
             --resources "$ROOT/scripts/pkg/resources" \
             --package-path "$PKGS" \
             "$BUILD/GP1kNinety-Installer.pkg"

echo
echo "Installer ready: $BUILD/GP1kNinety-Installer.pkg"
