#!/bin/bash
# Does the 68k engine show the same pictures as the PC's? Records a short tour of the menus and
# one game with the bot (tools/bot/rtbot.py tour), plays the same commands on the PC build and on
# the 68k build in the emulator (tools/v4/emu.sh), and compares every report line and every picture.
#   tools/v4/tour.sh PC_RTSIGH M68K_RTSIGH WARWIND_DIR
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PC=$(realpath "$1"); M68K=$(realpath "$2"); WW=$(realpath "$3")
T=$ROOT/out/v4tour; R=$ROOT/out/v4emu
rm -rf "$T"; mkdir -p "$T/pc/home" "$T/68k" "$R/C" "$R/out"
python3 -I "$ROOT/tools/bot/rtbot.py" tour --ww "$WW" --out "$T/rec" | tail -1
(cd "$T/pc" && RTSIGH_HOME="$T/pc/home" SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy "$PC" --bot "$WW" < "$T/rec/tour.cmds" > rep.txt 2> err.txt)
cp "$M68K" "$R/C/rtsigh"; cp "$T/rec/tour.cmds" "$R/tour.cmds"
rm -f "$R"/tour-*.png "$R/out/rep.txt" "$R"/C/*.sav "$R"/C/*.cfg "$R"/C/save* "$R"/C/quick* 2>/dev/null || true
WW_PARENT=$(dirname "$WW") TIMEOUT=${TIMEOUT:-900} "$ROOT/tools/v4/emu.sh" "C:rtsigh <tour.cmds >out/rep.txt --bot \"WWD:$(basename "$WW")\"" | tail -1
tr -d '\r' < "$R/out/rep.txt" | grep '^@S ' > "$T/68k/rep.txt" || true; mv "$R"/tour-*.png "$T/68k/" 2>/dev/null || true
grep '^@S ' "$T/pc/rep.txt" > "$T/pc/reports.txt" || true     # the reports only: other lines name files
bad=0
if cmp -s "$T/pc/reports.txt" "$T/68k/rep.txt"; then echo "reports: the same $(wc -l < "$T/pc/reports.txt") lines"
else echo "reports DIFFER (first difference; $(wc -l < "$T/68k/rep.txt") of $(wc -l < "$T/pc/reports.txt") lines):"; diff "$T/pc/reports.txt" "$T/68k/rep.txt" | head -4 | cut -c1-300; bad=1; fi
for p in "$T"/pc/tour-*.png; do
	n=$(basename "$p")
	if [ ! -f "$T/68k/$n" ]; then echo "$n: missing on the 68k side"; bad=1; continue; fi
	d=$(magick compare -metric AE "$p" "$T/68k/$n" null: 2>&1 | awk '{print $1}' || true)
	if [ "$d" = "0" ]; then echo "$n: the same picture"; else echo "$n: $d pixels DIFFER"; bad=1; fi
done
exit $bad
