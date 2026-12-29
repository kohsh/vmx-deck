#!/usr/bin/env bash
# Assembles and signs "VMX Deck.app" from a SwiftPM build. CMake runs this
# as part of the vmxdeck_macos_app target (apps/macos/CMakeLists.txt), after
# `swift build`; it is not meant to be run by hand.
#
# Usage: bundle_app.sh <swift bin dir> <app sdk dir> <app path> <version>
#
# Signs with $VMXDECK_SIGN_IDENTITY if set ("-" for ad hoc), else with
# "VMX Deck Local Signing" if that identity exists (see make_signing_cert.sh),
# else ad hoc. With $VMXDECK_SIGN_HARDENED=1 (the Release workflow, with a
# Developer ID) it signs for notarization: hardened runtime, a secure
# timestamp, and apps/macos/Resources/VmxDeck.entitlements.
#
# With $VMXDECK_FIRMWARE_DIR (a directory of board *.embr packages), the app
# bundles them under Contents/Resources/firmware/ and populates
# Contents/Resources/Licenses/ (before signing) from the host, Emscripten, and
# firmware *-licenses.zip archives. Without those, as in a local build, there is
# no Licenses folder, and the release tools refuse the app. With
# $VMXDECK_FIRMWARE_PACKAGE (a single client.embr from a local single-board
# build), the app also bundles it as Contents/Resources/client.embr.
set -euo pipefail

bin_dir="$1"
sdk_dir="$2"
app="$3"
version="$4"
repo="$(cd "$(dirname "$0")/../.." && pwd)"

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks" "$app/Contents/Resources"
sed "s/@VERSION@/${version:-0.0.0}/g" "$repo/apps/macos/Resources/Info.plist" >"$app/Contents/Info.plist"
cp "$bin_dir/VmxDeckMenuBar" "$app/Contents/MacOS/VmxDeckMenuBar"
cp "$repo/apps/macos/Resources/AppIcon.icns" "$app/Contents/Resources/AppIcon.icns"
rm -rf "$app/Contents/Resources/client.embr" "$app/Contents/Resources/firmware" "$app/Contents/Resources/Licenses"
if [[ -n "${VMXDECK_FIRMWARE_DIR:-}" && -d "$VMXDECK_FIRMWARE_DIR" ]]; then
  mkdir -p "$app/Contents/Resources/firmware"
  shopt -s nullglob
  embr_files=("$VMXDECK_FIRMWARE_DIR"/*.embr)
  shopt -u nullglob
  if (( ${#embr_files[@]} > 0 )); then
    cp "${embr_files[@]}" "$app/Contents/Resources/firmware/"
  fi
  # The firmware's licenses come with a release's assets. An app with local builds has none, and
  # package.py refuses to package it.
  if compgen -G "$VMXDECK_FIRMWARE_DIR/*-licenses.zip" >/dev/null; then
    python3 -B "$repo/tools/release/package.py" macos-licenses --out "$app/Contents/Resources/Licenses"
  else
    echo "bundle_app.sh: no *-licenses.zip beside the firmware: a local app, not one to give away." >&2
  fi
fi
if [[ -n "${VMXDECK_FIRMWARE_PACKAGE:-}" ]]; then
  cp "$VMXDECK_FIRMWARE_PACKAGE" "$app/Contents/Resources/client.embr"
fi
cp "$sdk_dir/lib/libvmxdeck_app_core.dylib" "$app/Contents/Frameworks/"

# Load the dylib from the bundle, not from the build tree.
exe="$app/Contents/MacOS/VmxDeckMenuBar"
install_name_tool -delete_rpath "$sdk_dir/lib" "$exe" 2>/dev/null || true
install_name_tool -add_rpath "@executable_path/../Frameworks" "$exe"

identity="${VMXDECK_SIGN_IDENTITY:-}"
if [[ -z "$identity" ]]; then
  if security find-certificate -c "VMX Deck Local Signing" >/dev/null 2>&1; then
    identity="VMX Deck Local Signing"
  else
    identity="-"
    echo "bundle_app.sh: signing ad hoc; run tools/macos/make_signing_cert.sh so the" >&2
    echo "  audio permission survives rebuilds." >&2
  fi
fi
hardened=()
if [[ "${VMXDECK_SIGN_HARDENED:-}" == 1 ]]; then
  hardened=(--options runtime --timestamp)
fi
codesign --force ${hardened[@]+"${hardened[@]}"} --sign "$identity" "$app/Contents/Frameworks/libvmxdeck_app_core.dylib"
if [[ "${VMXDECK_SIGN_HARDENED:-}" == 1 ]]; then
  hardened+=(--entitlements "$repo/apps/macos/Resources/VmxDeck.entitlements")
fi
codesign --force ${hardened[@]+"${hardened[@]}"} --sign "$identity" "$app"
codesign --verify --deep --strict "$app"
echo "Built $app (signed: $identity)"
