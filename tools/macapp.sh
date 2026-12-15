#!/bin/sh
# macapp.sh BINARY OUT.app: wraps the macOS build as an application, with SDL2 copied inside
# (dylibbundler, from Homebrew, rewrites the library paths). Not signed: the first start is by
# right-click, Open. The game data is not included: put the War Wind folders beside the app,
# or the game finds them in Steam, GOG, CrossOver or Whisky.
set -e
bin=$1; app=$2
[ -n "$bin" ] && [ -n "$app" ] || { echo "usage: macapp.sh BINARY OUT.app" >&2; exit 2; }
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$app/Contents/libs"
cp "$bin" "$app/Contents/MacOS/rtsigh"
ver=$(git describe --tags --always 2>/dev/null || echo 0)
cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleName</key><string>RTSigh</string>
	<key>CFBundleDisplayName</key><string>RTSigh</string>
	<key>CFBundleIdentifier</key><string>org.rtsigh.rtsigh</string>
	<key>CFBundleExecutable</key><string>rtsigh</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>$ver</string>
	<key>CFBundleVersion</key><string>$ver</string>
	<key>LSMinimumSystemVersion</key><string>10.13</string>
	<key>NSHighResolutionCapable</key><true/>
	<key>LSApplicationCategoryType</key><string>public.app-category.strategy-games</string>
</dict>
</plist>
EOF
dylibbundler -od -b -x "$app/Contents/MacOS/rtsigh" -d "$app/Contents/libs" -p @executable_path/../libs/
codesign --force --deep -s - "$app" 2>/dev/null || true   # ad-hoc: required to run on Apple silicon
echo "made $app"
