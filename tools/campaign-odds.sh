#!/bin/sh
# campaign-odds.sh SWEEP WARWIND_DIR [MINUTES] [SEEDS]: every campaign mission played SEEDS times with
# other rolls of the dice (SWEEP_SEED), the computer on every side; how often each was won, lost
# or left open. A plan that wins only now and then wins by luck.
sweep=$1; ww=$2; minutes=${3:-60}; seeds=${4:-8}
tmp=$(mktemp -d) || exit 1
for slot in $(seq 0 27); do for seed in $(seq 0 $((seeds - 1))); do echo "$slot $seed"; done; done |
	xargs -P "$(nproc 2>/dev/null || echo 4)" -n 2 sh -c '
		SWEEP_SEED=$5 "$1" "$2" "$3" "SCENARIO/LEVELS.DAT:$4" 2>&1 | grep -o "mission [0-9.]*: [A-Za-z]*" > "$0/$4.$5"' "$tmp" "$sweep" "$ww" "$minutes"
total=0
for slot in $(seq 0 27); do
	cat "$tmp/$slot".* | awk -v n="$seeds" '{ name = $2; c[$3]++ } END { printf "mission %s won %d of %d, lost %d, open %d\n", name, c["WON"], n, c["lost"], c["open"] }'
done | tee "$tmp/all"
awk -v n="$seeds" '{ w += $4; if ($4 * 2 > n) m++ } END { printf "%d wins in %d games; %d missions won more often than not\n", w, NR * n, m }' "$tmp/all"
rm -rf "$tmp"
