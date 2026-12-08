#!/bin/bash
# The same check as check.sh, on a real V4 over rsh/scp: do the PC and the V4 play the same game,
# and how long does the V4 take? Prints, for each game, the milliseconds every ten game seconds cost.
#   V4_HOST=address tools/v4/hw.sh PC_V4BENCH M68K_V4BENCH WARWIND_DIR ["MAP SECONDS [ai]"...]
# V4_WW (default Games:WarWind) is the War Wind folder on the V4. One program at a time on that
# machine: the script stops if RAM:v4-busy exists, holds it while it runs and deletes it after.
set -eu
V=${V4_HOST:?set V4_HOST to the address of the V4}
PC=$1; M68K=$2; WW=$3; shift 3
V4WW=${V4_WW:-Games:WarWind}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
O=$ROOT/out/v4hw; mkdir -p "$O"; rm -f "$O"/*.log
if [ $# -gt 0 ]; then GAMES=("$@"); else GAMES=("NETWORK/LEVEL50.LVL 60 ai" "SCENARIO/LEVELS.DAT:14 40 ai" "SCENARIO/LEVELS.DAT:22 20" "SCENARIO/LEVELS.DAT:1 20 ai" "NETWORK/LEVEL79.LVL 20 ai"); fi
r() { timeout -s KILL "${T:-30}" rsh -n "$V" "$1" 2>&1 | tr -d '\r'; }
if ! r 'C:List RAM:v4-busy NOHEAD' | grep -q 'object not found'; then echo "the V4 is busy: $(r 'Type RAM:v4-busy')"; exit 3; fi
r 'Echo "rtsigh: v4bench" >RAM:v4-busy' >/dev/null
trap 'r "Delete RAM:v4bench RAM:v4job RAM:v4c#?.log RAM:v4-busy QUIET" >/dev/null' EXIT
timeout -s KILL 60 scp -q "$M68K" "$V:RAM:v4bench" 2>/dev/null
want=$(stat -c %s "$M68K"); got=$(r 'C:List RAM:v4bench NOHEAD' | awk '{print $2; exit}')
[ "$want" = "$got" ] || { echo "upload failed ($got of $want bytes)"; exit 2; }
{ echo "Stack 400000"; k=0; for g in "${GAMES[@]}"; do k=$((k + 1)); echo "RAM:v4bench >RAM:v4c$k.log \"$V4WW\" $g"; done; } > "$O/job"
timeout -s KILL 30 scp -q "$O/job" "$V:RAM:v4job" 2>/dev/null
T=${TIMEOUT:-900} r 'Execute RAM:v4job' | tail -3
bad=0; k=0
for g in "${GAMES[@]}"; do
	k=$((k + 1))
	"$PC" "$WW" $g > "$O/pc$k.log"
	timeout -s KILL 30 scp -q "$V:RAM:v4c$k.log" "$O/v4-$k.log" 2>/dev/null || true
	a=$(grep -o 'sum [0-9a-f]*' "$O/pc$k.log" | tr '\n' ' ')
	b=$(tr -d '\r' < "$O/v4-$k.log" 2>/dev/null | grep -o 'sum [0-9a-f]*' | tr '\n' ' ' || true)
	if [ -n "$a" ] && [ "$a" = "$b" ]; then echo "same game on both: $g"; else echo "DIFFERENT: $g"; echo "  pc: $a"; echo "  v4: $b"; bad=1; fi
	echo "  ms per 10 game seconds: $(grep 'ms for 10' "$O/v4-$k.log" 2>/dev/null | sed 's/.*units, \([0-9]*\) ms.*/\1/' | tr '\n' ' ')"
done
exit $bad
