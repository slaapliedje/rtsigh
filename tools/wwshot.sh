#!/bin/sh
# wwshot.sh: run the original War Wind headless under Wine and capture reference screenshots.
# We observe the game running on the player's own data; nothing is disassembled.
#
#   tools/wwshot.sh setup              create the Wine prefix (once)
#   tools/wwshot.sh menu OUT.png       start the game, skip the intro, capture the main menu
#                                      after S more seconds (default 4), then stop the game
#   tools/wwshot.sh campaign OUT.png [RACE]
#                                      start a campaign (tharoon, the default, obblinox, eaggra or
#                                      shamali), capture mission 1's opening view, leave it running
#   tools/wwshot.sh test OUT.png       start "AAA Rules Test" (made by tools/ww1testmap.py in
#                                      WW_DIR, a copy of the game), capture, leave it running
#                                      (TEST_PRESSES=2 "AAB Combat Test", 3 "AAC Creature Test",
#                                      4 "AAD Victory Test")
#   tools/wwshot.sh load NAME OUT.png  start the test as above, then load the game saved as NAME
#                                      (WW_DIR/Saves/NAME.nsv) from the in-game menu, capture
#   tools/wwshot.sh start | stop       leave the game running for xdotool scripts, or stop it
#
# Needs: wine, winetricks, Xorg with the dummy driver (xf86-video-dummy), xdotool, ImageMagick.
# The game runs on its own X server at display :98 (u6e uses :99), so it never touches the
# desktop. Xvfb is not enough: the game switches between 320x240 (intro) and 640x480, and
# Xvfb has one fixed mode. Sound is switched off in the prefix.
#
# Environment: WW_DIR (game folder, default data-gog/War Wind), WW_PREFIX (default
# ~/.local/share/wineprefixes/warwind).
set -e
cd "$(dirname "$0")/.."
WW_DIR="${WW_DIR:-data-gog/War Wind}"
export WINEPREFIX="${WW_PREFIX:-$HOME/.local/share/wineprefixes/warwind}"
export WINEDEBUG=-all
DISP="${WW_DISPLAY:-:98}"                 # another display when :98 is somebody else's
export DISPLAY=$DISP
unset WAYLAND_DISPLAY

xserver_up() { xdpyinfo -display $DISP >/dev/null 2>&1; }

start_x() {
	xserver_up && return 0
	# The real server binary: Xorg.wrap only lets console users start one. The dummy
	# driver needs no hardware and runs as an ordinary user. -config must be relative.
	/usr/lib/Xorg $DISP -config tools/xorg-dummy.conf -noreset -nolisten tcp \
		-logfile "${TMPDIR:-/tmp}/rtsigh-Xorg.98.log" >/dev/null 2>&1 &
	i=0; until xserver_up; do sleep 0.5; i=$((i+1)); [ $i -lt 30 ] || { echo "X server did not start"; exit 1; }; done
}

game_running() { ps -eo args | grep -q 'WW\.EXE$'; }

focus_game() {                      # keys go nowhere if no window has the focus (no window manager)
	w=$(xdotool search --name '^War Wind$' 2>/dev/null | head -1)
	[ -n "$w" ] && xdotool windowfocus "$w" 2>/dev/null
	return 0
}
start_game() {
	start_x
	game_running && return 0
	(cd "$WW_DIR" && wine WW.EXE >/dev/null 2>&1 &)
	i=0; until game_running; do sleep 1; i=$((i+1)); [ $i -lt 30 ] || { echo "game did not start"; exit 1; }; done
}

stop_game() { wineserver -k 2>/dev/null || true; }

# Start the game and skip to the main menu. The intro videos run at 320x240, the menu at
# 640x480; the server starts at 640x480, so wait for the intro mode, then Escape until the menu.
to_menu() {
	start_game
	i=0
	until xdpyinfo | grep -q 'dimensions: *320x240'; do
		sleep 1; i=$((i+1))
		[ $i -lt 60 ] || { echo "the intro never started"; stop_game; exit 1; }
	done
	i=0
	until xdpyinfo | grep -q 'dimensions: *640x480'; do
		sleep 2; focus_game; xdotool key Escape; i=$((i+1))
		[ $i -lt 45 ] || { echo "no 640x480 menu after 90 s"; stop_game; exit 1; }
	done
}

# A click with the button held a moment: the in-game command icons ignore quick clicks.
slow_click() { xdotool mousemove "$1" "$2"; sleep 0.3; xdotool mousedown 1; sleep 0.3; xdotool mouseup 1; sleep 1; }

case "$1" in
setup)
	start_x
	wineboot -i >/dev/null 2>&1; wineserver -w
	winecfg /v win98                       # the game refuses to run on Windows NT
	winetricks -q cinepak >/dev/null       # Wine's own Cinepak decoder fails on the intro videos
	# GOG's ddraw.dll wrapper in the game folder: with Wine's own DirectDraw the game crashes
	# (null write) the moment a mission starts.
	wine reg add 'HKCU\Software\Wine\DllOverrides' /v ddraw /d native,builtin /f >/dev/null 2>&1
	# What GOG's installer sets; no cinematics at full-screen size.
	wine reg add 'HKLM\Software\Strategic Simulations Inc.\War Wind\1.0' /v 'Full Screen Cinematics' \
		/t REG_DWORD /d 0 /f >/dev/null 2>&1
	wine reg add 'HKCU\Software\Wine\Drivers' /v Audio /d "" /f >/dev/null 2>&1   # no sound
	wineserver -w
	echo "prefix ready: $WINEPREFIX"
	;;
shot|campaign)
	[ -n "$2" ] || { echo "usage: $0 $1 OUT.png [SECONDS | RACE]"; exit 1; }
	race=tharoon
	if [ "$1" = campaign ]; then race="${3:-tharoon}"; set -- "$1" "$2"; fi
	case "$race" in                        # the race icons on the main menu
	tharoon) rx=117 ry=100 ;; obblinox) rx=514 ry=90 ;; eaggra) rx=117 ry=380 ;; shamali) rx=514 ry=395 ;;
	*) echo "unknown race $race"; exit 1 ;;
	esac
	to_menu
	sleep "${3:-4}"
	if [ "$1" = campaign ]; then
		xdotool mousemove $rx $ry click 1; sleep 6   # the race
		xdotool mousemove 378 432 click 1; sleep 6   # begin new campaign
		xdotool mousemove 532 424 click 1; sleep 6   # accept the map screen
		xdotool mousemove 532 424 click 1; sleep 5   # begin the scenario: a 320x240 video
		i=0
		until xdpyinfo | grep -q 'dimensions: *640x480'; do
			sleep 2; i=$((i+1)); [ $i -lt 120 ] || { echo "mission did not start"; exit 1; }
		done
		sleep 10
		xdotool mousemove 350 253 click 1; sleep 2   # close the tip of the day, if shown
		xdotool mousemove 630 470; sleep 1           # cursor out of the view
		import -window root "$2"
		echo "wrote $2 (game left running)"
		exit 0
	fi
	import -window root "$2"
	stop_game
	echo "wrote $2"
	;;
load)
	[ -n "$3" ] || { echo "usage: $0 load NAME OUT.png"; exit 1; }
	[ -f "$WW_DIR/Saves/$2.nsv" ] || { echo "no $WW_DIR/Saves/$2.nsv"; exit 1; }
	"$0" test "$3" >/dev/null || exit 1
	xdotool key Escape; sleep 1
	xdotool mousemove 305 163 click 1; sleep 2      # Load a saved game: a Windows file dialog
	xdotool mousemove 210 219 click 1; sleep 0.3; xdotool type "$2"; sleep 0.3
	xdotool mousemove 376 220 click 1; sleep 12     # Open
	xdotool mousemove 580 283; sleep 0.3
	import -window root "$3"
	echo "wrote $3 (game left running)"
	;;
test)
	[ -n "$2" ] || { echo "usage: $0 test OUT.png"; exit 1; }
	[ -f "$WW_DIR/Data/NETWORK/LEVEL99.LVL" ] || { echo "no test map in $WW_DIR: run tools/ww1testmap.py on a copy"; exit 1; }
	to_menu; sleep 4
	# The multiplayer wizard: Next, Single Player, Next, a leader name, Finish.
	xdotool mousemove 320 250 click 1; sleep 4
	xdotool mousemove 288 302 click 1; sleep 2
	xdotool mousemove 175 217 click 1; sleep 0.5
	xdotool mousemove 288 302 click 1; sleep 2
	xdotool mousemove 265 110 click 1; xdotool type Tester
	xdotool mousemove 287 302 click 1; sleep 3
	# The scenario list: "AAA Rules Test" is the fourth title starting with A.
	xdotool mousemove 166 47 click 1; sleep 1
	# The list opens on "A Gentleman's Rumble"; each A moves to the next entry starting with A:
	# "AAA Rules Test", "AAB Combat Test", "AAC Creature Test", "AAD Victory Test", "Archipelago", ...
	for k in $(seq 1 "${TEST_PRESSES:-1}"); do xdotool key a; sleep 0.5; done
	xdotool key Return; sleep 2
	# Slot 1 the player (third item), slots 2-7 Closed (first item), Computer = Computer.
	xdotool mousemove 165 197 click 1; sleep 0.8; xdotool mousemove 125 241 click 1; sleep 0.8
	for y in 221 245 270 294 319 343; do
		xdotool mousemove 165 $y click 1; sleep 0.8; xdotool mousemove 125 $((y+17)) click 1; sleep 0.8
	done
	xdotool mousemove 165 367 click 1; sleep 0.8; xdotool mousemove 118 412 click 1; sleep 1
	# TEST_RACE=obblinox: slot 1's race list, so engine units (Biker) stay what the map says
	[ "$TEST_RACE" = obblinox ] && { xdotool mousemove 258 197 click 1; sleep 0.8; xdotool mousemove 205 228 click 1; sleep 0.8; }
	xdotool mousemove 424 136 click 1; sleep 25                 # Play
	xdotool mousemove 358 285 click 1; sleep 15                 # "no leader for player 8": No
	xdotool mousemove 350 253 click 1; sleep 2                  # the tip of the day
	xdotool mousemove 630 470; sleep 1
	import -window root "$2"
	echo "wrote $2 (game left running)"
	;;
menu)
	[ -n "$2" ] || { echo "usage: $0 menu OUT.png"; exit 1; }
	to_menu; sleep 3; xdotool mousemove 630 470; sleep 0.5
	import -window root "$2"; echo "wrote $2 (game left running at the main menu)" ;;
start) start_game; echo "War Wind running on $DISP" ;;
stop) stop_game ;;
*) sed -n '2,12p' "$0"; exit 1 ;;
esac
