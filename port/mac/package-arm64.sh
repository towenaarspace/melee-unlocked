#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build-mac-arm64
stage="$(mktemp -d build-mac-arm64/package.XXXXXX)"
trap 'rm -rf -- "$stage"' EXIT
app="$stage/Play Melee.app"
mkdir -p "$app/Contents/"{MacOS,Resources}
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Play Melee</string>
<key>CFBundleExecutable</key><string>PlayMelee</string>
<key>CFBundleIdentifier</key><string>space.towenaar.melee-arm-launcher</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>0.2.0</string>
<key>CFBundleVersion</key><string>2</string>
<key>LSMinimumSystemVersion</key><string>15.0</string>
<key>NSDocumentsFolderUsageDescription</key><string>Play Melee reads your local GameCube ISO to validate and launch it.</string>
</dict></plist>
PLIST
cp LICENSE NOTICE "$app/Contents/Resources/"
cp port/mac/PlayMelee.mm "$app/Contents/Resources/"
cp port/mac/orca_bridge.h "$app/Contents/Resources/"
usb=port/third_party/libusb
cp "$usb/COPYING" "$app/Contents/Resources/libusb-LICENSE"
echo 'Sources at https://github.com/towenaarspace/melee-unlocked-macos-native/tree/mac-arm64 including port/third_party/libusb. Build with bash port/mac/package-arm64.sh.' > "$app/Contents/Resources/Source.txt"
mkdir -p "$app/Contents/Frameworks"
lib="$app/Contents/Frameworks/libusb.dylib"
/usr/bin/clang -arch arm64 -mmacosx-version-min=15.0 -O2 -I"$usb/Xcode" -I"$usb/libusb" -I"$usb/libusb/os" \
  "$usb"/libusb/*.c "$usb"/libusb/os/{darwin_usb,events_posix,threads_posix}.c \
  -framework IOKit -framework CoreFoundation -framework Security -dynamiclib \
  -install_name @executable_path/../Frameworks/libusb.dylib -o "$lib"
codesign --force --sign - "$lib"
/usr/bin/clang++ -I"$usb/libusb" "$lib" -arch arm64 -mmacosx-version-min=15.0 -std=c++17 -O2 -fno-strict-aliasing -ffp-contract=on -DMELEE_NO_SLIPPI -Iport/mac -Iport/linux -Iport/runtime/abi -Iport/runtime/hle -Iport/runtime/host -Iport/runtime/ppc -Iport/runtime/gx -Inative -fobjc-arc -framework AppKit -framework Metal -framework Foundation port/mac/PlayMelee.mm port/linux/host_services.cpp port/linux/input_script.cpp port/runtime/hle/ax_ucode.cpp -o "$app/Contents/MacOS/PlayMelee"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
ditto -c -k --keepParent "$app" "build-mac-arm64/Play-Melee-arm64.zip"
