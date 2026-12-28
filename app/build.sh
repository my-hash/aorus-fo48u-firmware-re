#!/bin/bash
# app/build.sh                                  builds build/FO48U Fixer.app, signed for this Mac only
# app/build.sh test FIRMWARE.zip UNIT.bin DIR   self-test on a simulated monitor; pictures go to DIR
# app/build.sh release PROFILE                  Developer ID build, notarized, as a DMG. PROFILE is made once with:
#                                               xcrun notarytool store-credentials PROFILE
set -euo pipefail
cd "$(dirname "$0")/.."
mode="${1:-dev}"; version="$(cat app/VERSION)"; out=build; name="FO48U Fixer"; defs=(); swiftdefs=(); archs=(arm64)
[ "$mode" = test ] && { out=build/test; defs=(-DSIM); swiftdefs=(-D SELFTEST); }
app="$out/$name.app"; bin="$app/Contents/MacOS"; res="$app/Contents/Resources"; tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
rm -rf "$app"; mkdir -p "$bin" "$res"
python3 -I tools/build_patch.py --list > "$res/f06_patches.txt"
cp LICENSE "$res/"
iconutil -c icns -o "$res/AppIcon.icns" app/AppIcon.iconset
for a in "${archs[@]}"; do
  clang -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter ${defs[@]+"${defs[@]}"} -target "$a-apple-macos14" -o "$tmp/e-$a" tools/fo48u_engine.c -framework IOKit -framework CoreFoundation &
  swiftc -O -swift-version 6 -parse-as-library ${swiftdefs[@]+"${swiftdefs[@]}"} -target "$a-apple-macos14" -module-name FO48UFixer -o "$tmp/a-$a" app/*.swift &
done
for j in $(jobs -p); do wait "$j"; done
lipo -create "$tmp"/e-* -output "$bin/fo48u_engine"; lipo -create "$tmp"/a-* -output "$bin/FO48UFixer"
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>FO48UFixer</string>
<key>CFBundleIdentifier</key><string>io.github.my-hash.fo48u-fixer</string>
<key>CFBundleName</key><string>$name</string>
<key>CFBundleIconFile</key><string>AppIcon</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
if [ "$mode" != release ]; then
  codesign --force --sign - "$bin/fo48u_engine"; codesign --force --sign - "$app"; echo "built $app"
  if [ "$mode" = test ]; then mkdir -p "$4"; "$bin/FO48UFixer" "$2" "$3" "$4"; fi
  exit
fi
profile="${2:?name the notarytool profile}"; id="Developer ID Application"; dmg="$out/FO48U-Fixer-$version.dmg"
codesign --force --options runtime --timestamp --sign "$id" "$bin/fo48u_engine"
codesign --force --options runtime --timestamp --sign "$id" "$app"
codesign --verify --deep --strict "$app"
mkdir "$tmp/dmg"; cp -R "$app" "$tmp/dmg/"; ln -s /Applications "$tmp/dmg/Applications"; rm -f "$dmg"
hdiutil create -quiet -volname "$name" -srcfolder "$tmp/dmg" -format UDZO "$dmg"
codesign --force --timestamp --sign "$id" "$dmg"
[ "$profile" = none ] && { echo "signed, NOT notarized: $dmg"; exit; }
xcrun notarytool submit "$dmg" --keychain-profile "$profile" --wait
xcrun stapler staple "$dmg"; spctl --assess --type open --context context:primary-signature -v "$dmg"
shasum -a 256 "$dmg"
