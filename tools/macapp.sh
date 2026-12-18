#!/bin/sh
# macapp.sh BINARY OUT.app [NAME EXE]: wraps the macOS build as an application, with SDL2 copied inside
# (NAME: the name shown, "War Wind II"; EXE: the program's name in it, warwind2: rtsigh takes the
# game to play from its own name, so "War Wind.app" and "War Wind II.app" each start theirs)
# (dylibbundler, from Homebrew, rewrites the library paths). Not signed: the first start is by
# right-click, Open. The game data is not included: put the War Wind folders beside the app,
# or the game finds them in Steam, GOG, CrossOver or Whisky.
set -e
bin=$1; app=$2; name=${3:-RTSigh}; exe=${4:-rtsigh}
[ -n "$bin" ] && [ -n "$app" ] || { echo "usage: macapp.sh BINARY OUT.app [NAME EXE]" >&2; exit 2; }
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$app/Contents/libs"
cp "$bin" "$app/Contents/MacOS/$exe"
ver=$(git describe --tags --always 2>/dev/null || echo 0)
cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleName</key><string>$name</string>
	<key>CFBundleDisplayName</key><string>$name</string>
	<key>CFBundleIdentifier</key><string>org.rtsigh.$exe</string>
	<key>CFBundleExecutable</key><string>$exe</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>$ver</string>
	<key>CFBundleVersion</key><string>$ver</string>
	<key>LSMinimumSystemVersion</key><string>10.13</string>
	<key>NSHighResolutionCapable</key><true/>
	<key>LSApplicationCategoryType</key><string>public.app-category.strategy-games</string>
</dict>
</plist>
EOF
dylibbundler -od -b -x "$app/Contents/MacOS/$exe" -d "$app/Contents/libs" -p @executable_path/../libs/
# Homebrew's sdl2 is sdl2-compat: SDL 2 calls passed to SDL 3, which it loads when the program
# starts (not a link dylibbundler sees). Without it there the program stops at an error box.
if strings "$app/Contents/libs/libSDL2-2.0.0.dylib" 2>/dev/null | grep -q 'libSDL3'; then
	sdl3=$(pkg-config --variable=libdir sdl3 2>/dev/null)/libSDL3.0.dylib
	[ -f "$sdl3" ] || { echo "macapp.sh: SDL2 here is sdl2-compat but libSDL3.0.dylib was not found (brew install sdl3)" >&2; exit 1; }
	cp "$sdl3" "$app/Contents/libs/libSDL3.dylib"   # the name sdl2-compat looks for beside itself
	chmod +w "$app/Contents/libs/libSDL3.dylib"
	install_name_tool -id @executable_path/../libs/libSDL3.dylib "$app/Contents/libs/libSDL3.dylib" 2>/dev/null
fi
# Ad-hoc signatures, required to run on Apple silicon: each library first (a changed one's old
# signature no longer matches, and the app's --deep does not reach Contents/libs), then the app.
for l in "$app"/Contents/libs/*.dylib; do codesign --force -s - "$l"; done
codesign --force --deep -s - "$app"
echo "made $app"
