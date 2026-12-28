#!/bin/bash
# Builds build/FO48U Flasher.app (simulation only). "app/build.sh test" also runs its self-test.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"; app="$repo/build/FO48U Flasher.app"; bin="$app/Contents/MacOS"
mkdir -p "$bin"
clang -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -arch arm64 -DSIM -o "$bin/fo48u_engine_sim" "$repo/tools/fo48u_write.c" -framework IOKit -framework CoreFoundation
swiftc -O -swift-version 6 -parse-as-library -target arm64-apple-macos15 -o "$bin/FO48UFlasher" "$repo/app/FO48UFlasher.swift"
plist="$app/Contents/Info.plist"; rm -f "$plist"
for kv in "CFBundleExecutable FO48UFlasher" "CFBundleIdentifier local.fo48u.flasher" "CFBundleName FO48U Flasher" "CFBundlePackageType APPL" \
          "CFBundleShortVersionString 0.1" "LSMinimumSystemVersion 15.0" "FO48UFirmware $repo/firmware"; do
  /usr/libexec/PlistBuddy -c "Add :${kv%% *} string ${kv#* }" "$plist" >/dev/null
done
/usr/libexec/PlistBuddy -c "Add :NSHighResolutionCapable bool true" "$plist"
codesign --force --sign - "$bin/fo48u_engine_sim"; codesign --force --sign - "$app"
echo "built $app"
if [ "${1:-}" = test ]; then out="$(mktemp -d)"; echo "pictures in $out"; "$bin/FO48UFlasher" --selftest "$out"; fi
