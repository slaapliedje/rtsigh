#!/bin/bash
# Run 68k AmigaOS programs of ours off screen in Amiberry (a 68040 with FPU, Kickstart 3.2): the
# quick check for big-endian and AmigaOS trouble before anything goes to the real V4.
#   tools/v4/emu.sh 'COMMAND LINE' ['COMMAND LINE'...]     each runs from SYS: with a 400 KB stack
# The boot volume is out/v4emu (programs go to its C/), the game data is the volume WWD: (so the
# War Wind folder is "WWD:War Wind"). Output: out/v4emu/out/job.log, printed at the end.
# Needs: amiberry; a Kickstart ROM (V4_ROM, default ~/Amiberry/ROMs/A4000.47.115.rom); the UAEquit
# program in out/v4emu/C (from Amiberry's or WinUAE's Amiga tools); an X display (V4_DISPLAY, :98).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
R=$ROOT/out/v4emu
ROM=${V4_ROM:-$HOME/Amiberry/ROMs/A4000.47.115.rom}
WW=${WW_PARENT:-$ROOT/data-gog}
mkdir -p "$R/C" "$R/S" "$R/Libs" "$R/out" "$R/xdg"; chmod 700 "$R/xdg"
[ -e "$R/C/UAEquit" ] || { echo "put UAEquit into $R/C first"; exit 1; }
[ -e "$ROM" ] || { echo "no Kickstart ROM at $ROM (set V4_ROM)"; exit 1; }
printf 'FailAt 1000\nStack 400000\nCD SYS:\nAssign LIBS: SYS:Libs ADD\nAssign ENV: RAM:\nExecute S:Job\nUAEquit\n' > "$R/S/Startup-Sequence"
: > "$R/S/Job"; rm -f "$R/out/job.log"
for c in "$@"; do printf '%s\n' "$c" >> "$R/S/Job"; done
cat > "$R/rtsigh.uae" <<CFG
config_description=RTSigh off-screen test
use_gui=no
kickstart_rom_file=$ROM
chipset=aga
chipset_compatible=A4000
cpu_model=68040
fpu_model=68040
cpu_compatible=false
cpu_24bit_addressing=false
cpu_speed=max
cachesize=16384
chipmem_size=4
fastmem_size=0
z3mem_size=256
bogomem_size=0
a3000mem_size=0
mbresmem_size=0
filesystem2=rw,SYS:RTSigh:$R,10
filesystem2=ro,WWD:WWD:$WW,0
gfx_framerate=50
gfx_width=320
gfx_height=256
gfx_width_windowed=320
gfx_height_windowed=256
sound_output=none
CFG
t0=$(date +%s)
env -u WAYLAND_DISPLAY DISPLAY=${V4_DISPLAY:-:98} SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_RENDER_VSYNC=0 vblank_mode=0 SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR="$R/xdg" \
  timeout "${TIMEOUT:-600}" amiberry -G -f "$R/rtsigh.uae" > "$R/out/amiberry.log" 2>&1 || true
echo "emulator: $(( $(date +%s) - t0 )) s"
[ -e "$R/out/job.log" ] && cat "$R/out/job.log" || true
