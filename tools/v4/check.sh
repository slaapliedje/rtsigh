#!/bin/bash
# Do the PC and the 68k build play the same game? Plays a few maps with tests/v4bench on the PC and
# in the emulator (tools/v4/emu.sh) and compares the sums of the game's state every ten game seconds.
#   tools/v4/check.sh PC_V4BENCH M68K_V4BENCH WARWIND_DIR
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PC=$1; M68K=$2; WW=$3
R=$ROOT/out/v4emu
GAMES=("NETWORK/LEVEL50.LVL 60 ai" "SCENARIO/LEVELS.DAT:14 40 ai" "SCENARIO/LEVELS.DAT:22 20" "SCENARIO/LEVELS.DAT:1 20 ai" "NETWORK/LEVEL79.LVL 20 ai")
mkdir -p "$R/C" "$R/out"; cp "$M68K" "$R/C/v4bench"; rm -f "$R/out"/c*.log
jobs=(); k=0
for g in "${GAMES[@]}"; do
	k=$((k + 1))
	"$PC" "$WW" $g > "$R/out/pc$k.log"
	jobs+=("C:v4bench >out/c$k.log \"WWD:$(basename "$WW")\" $g")
done
WW_PARENT=$(cd "$(dirname "$WW")" && pwd) TIMEOUT=${TIMEOUT:-900} "$ROOT/tools/v4/emu.sh" "${jobs[@]}" | tail -1
bad=0; k=0
for g in "${GAMES[@]}"; do
	k=$((k + 1))
	a=$(grep -o 'sum [0-9a-f]*' "$R/out/pc$k.log" | tr '\n' ' ')
	b=$(grep -o 'sum [0-9a-f]*' "$R/out/c$k.log" 2>/dev/null | tr '\n' ' ' || true)
	if [ -n "$a" ] && [ "$a" = "$b" ]; then echo "same game on both: $g"; else echo "DIFFERENT: $g"; echo "  pc : $a"; echo "  68k: $b"; bad=1; fi
done
exit $bad
