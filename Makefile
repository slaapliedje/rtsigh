# Host (PC) build: the engine (SDL2) and the inspection tools. The V4 build has begun: see v4-check.
CC     ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra -std=c99
B = build

TOOLS = $(B)/reslist $(B)/d3grdump $(B)/wwicon $(B)/maprender $(B)/map2render

SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS   := $(shell pkg-config --libs sdl2)
# MIDI out: CoreMIDI on macOS, the ALSA sequencer where it is there (Linux), else none
ifeq ($(shell uname -s),Darwin)
MIDI_SRC   := platform/midi_coremidi.c
SDL_LIBS   += -framework CoreMIDI -framework CoreFoundation
else ifeq ($(shell pkg-config --exists alsa && echo yes),yes)
MIDI_SRC   := platform/midi_alsa.c
SDL_LIBS   += $(shell pkg-config --libs alsa)
else
MIDI_SRC   := platform/midi_none.c
endif
ENGINE_SRC = engine/main.c engine/pointer.c engine/icons.c src/amigaicon.c src/peicon.c engine/editor.c engine/findgame.c src/level.c engine/gfx.c engine/view.c engine/world_ww1.c engine/world_ww2.c engine/sim.c engine/order.c engine/net.c platform/net_posix.c engine/ww1exe.c engine/ww2exe.c engine/fog.c engine/fogdraw.c engine/scene.c engine/minimap.c engine/ui.c engine/ui2.c engine/scenario.c engine/ai.c engine/ai1.c engine/ai2.c engine/victory.c engine/hall.c engine/save.c engine/menu.c engine/options.c engine/optpanel.c engine/sound.c engine/midi.c engine/bot.c engine/script.c engine/movie.c engine/smacker.c engine/cinema.c platform/sdl.c $(MIDI_SRC) \
             src/warmap.c src/warmap2.c src/d3gr.c src/res.c tools/png.c
ENGINE_HDR = engine/pointer.h engine/icons.h src/amigaicon.h src/peicon.h engine/gfx.h engine/audit.h engine/view.h engine/world.h engine/sim.h engine/order.h engine/net.h platform/net.h engine/ww1exe.h engine/fog.h engine/minimap.h engine/ui.h engine/ui2.h engine/scenario.h engine/ai.h engine/victory.h engine/options.h engine/optpanel.h engine/sound.h engine/midi.h engine/bot.h engine/script.h engine/menu.h platform/plat.h src/warmap.h src/d3gr.h src/res.h tools/png.h engine/smacker.h engine/editor.h engine/findgame.h src/level.h

all: $(B)/rtsigh $(TOOLS)

SIM_SRC = engine/script.c engine/sim.c engine/order.c engine/ai.c engine/ai1.c engine/ai2.c engine/victory.c engine/hall.c engine/save.c engine/fog.c engine/scenario.c engine/ww1exe.c engine/ww2exe.c engine/world_ww1.c engine/world_ww2.c src/warmap.c src/warmap2.c src/d3gr.c src/res.c
# Network play without a screen: a host and a machine that joins it, over this computer's own network
$(B)/nettest: tests/nettest.c engine/net.c engine/net.h platform/net_posix.c platform/net.h $(SIM_SRC) engine/sim.h engine/order.h | $(B)
	$(CC) $(CFLAGS) -o $@ tests/nettest.c engine/net.c platform/net_posix.c $(SIM_SRC)
nettest: $(B)/nettest
	$(B)/nettest "$(WW)" NETWORK/LEVEL50.LVL 6000 3
	$(B)/nettest "$(WW2)" NETWORK/KINGMNTN.LVL 6000 2

$(B)/leveltest: tests/leveltest.c src/level.c src/level.h $(SIM_SRC) engine/world.h | $(B)
	$(CC) $(CFLAGS) -o $@ tests/leveltest.c src/level.c $(SIM_SRC)

$(B)/simtest: tests/simtest.c tests/check.h $(SIM_SRC) engine/sim.h engine/world.h engine/ai.h engine/scenario.h engine/victory.h | $(B)
	$(CC) $(CFLAGS) -o $@ tests/simtest.c $(SIM_SRC)

# The V4 build so far: the simulation for 68k AmigaOS (bebbo's m68k-amigaos-gcc 6.5; never -m68080,
# always -fbbb=-), with two checks on what the compiler made: no soft float, and none of its
# wrong bit tests on a stacked argument. make v4-check plays the same games on the PC and in the
# emulator (tools/v4/emu.sh) and compares them.
V4CC     ?= m68k-amigaos-gcc
V4CFLAGS ?= -O2 -m68060 -mhard-float -noixemul -fbbb=- -Wall -std=gnu99
$(B)/v4bench: tests/v4bench.c $(SIM_SRC) engine/sim.h engine/world.h engine/ai.h | $(B)
	$(CC) $(CFLAGS) -o $@ tests/v4bench.c $(SIM_SRC)
$(B)/v4/v4bench: tests/v4bench.c $(SIM_SRC) engine/sim.h engine/world.h engine/ai.h | $(B)
	mkdir -p $(B)/v4
	$(V4CC) $(V4CFLAGS) -o $@ tests/v4bench.c $(SIM_SRC) -Wl,-Map,$@.map
	@if grep -q '__mulsf3\|__divsf3\|__addsf3\|__muldf3\|__adddf3' $@.map; then echo "soft float linked in"; exit 1; fi
	@if $(V4CC:gcc=objdump) -d $@ | grep -E 'btst #-[0-9]+,-?[0-9]+\((a5|a7|sp)\)'; then echo "miscompiled btst found"; exit 1; fi
	@if $(V4CC:gcc=objdump) -d $@ | awk '/\trox[rl]\.l/ { r = $$0; next } r && /\t(beq|bne|jeq|jne)/ { print r; print; bad = 1 } { r = "" } END { exit !bad }'; then echo "64-bit zero test by a shift's flags found (bebbo gcc: tests the low half only)"; exit 1; fi
# The engine itself for the V4 (platform/amiga.c): no SDL, no zlib (pictures for tests are written unpacked)
V4_SRC = $(filter-out platform/sdl.c platform/net_posix.c $(MIDI_SRC),$(ENGINE_SRC)) platform/amiga.c platform/midi_none.c platform/net_amiga.c
$(B)/v4/rtsigh: $(V4_SRC) $(ENGINE_HDR) | $(B)
	mkdir -p $(B)/v4
	$(V4CC) $(V4CFLAGS) -DRTSIGH_SHOT -DPNG_STORED -Dmain=rtsighMain -c -o $(B)/v4/main.o engine/main.c
	$(V4CC) $(V4CFLAGS) -DRTSIGH_SHOT -DPNG_STORED -o $@ $(B)/v4/main.o $(filter-out engine/main.c,$(V4_SRC)) -Wl,-Map,$@.map
	@if grep -q '__mulsf3\|__divsf3\|__addsf3\|__muldf3\|__adddf3' $@.map; then echo "soft float linked in"; exit 1; fi
	@if $(V4CC:gcc=objdump) -d $@ | grep -E 'btst #-[0-9]+,-?[0-9]+\((a5|a7|sp)\)'; then echo "miscompiled btst found"; exit 1; fi
	@if $(V4CC:gcc=objdump) -d $@ | awk '/\trox[rl]\.l/ { r = $$0; next } r && /\t(beq|bne|jeq|jne)/ { print r; print; bad = 1 } { r = "" } END { exit !bad }'; then echo "64-bit zero test by a shift's flags found (bebbo gcc: tests the low half only)"; exit 1; fi
v4-check: $(B)/v4bench $(B)/v4/v4bench
	tools/v4/check.sh $(B)/v4bench $(B)/v4/v4bench "$(WW)"
# make v4-tour: the same short tour of the menus and one game on the PC engine and on the 68k one
# in the emulator, every report and picture compared
v4-tour: $(B)/rtsigh $(B)/v4/rtsigh
	tools/v4/tour.sh $(B)/rtsigh $(B)/v4/rtsigh "$(WW)"
# The same on a real V4 (V4_HOST=its address; V4_WW=the War Wind folder there, Games:WarWind), with timings
# Icons from the games' own pictures (no game art is kept here): rtsigh's is the one rtsigh makes
# on the V4 when it is missing (engine/icons.c); the drawers' are spares (rtsigh gives the game
# drawers the Workbench's drawer icon).
v4-icons: $(B)/wwicon | $(B)
	mkdir -p $(B)/v4
	$(B)/wwicon --art program "$(WW)" 1 $(B)/v4/rtsigh.info
	$(B)/wwicon --art drawer1 "$(WW)" 1 $(B)/v4/WarWind.info
	if [ -f "$(WW2)/WARWIND2.EXE" ]; then $(B)/wwicon --art drawer2 "$(WW2)" 2 $(B)/v4/WarWind2.info; fi
v4-hw: $(B)/v4bench $(B)/v4/v4bench
	tools/v4/hw.sh $(B)/v4bench $(B)/v4/v4bench "$(WW)"
	tools/v4/hw.sh $(B)/v4bench $(B)/v4/v4bench "$(WW)" "NETWORK/LEVEL50.LVL 60 orders" "NETWORK/LEVEL82.LVL 60 orders"
# Windows, cross-built with MinGW-w64 and SDL2's MinGW development package (WIN_SDL: its
# x86_64-w64-mingw32 folder). No zlib there: pictures are written unpacked, as on the V4. MIDI out through winmm.
WINCC   ?= x86_64-w64-mingw32-gcc
WIN_SDL ?= $(HOME)/dev/toolchains/sdl2-mingw/SDL2-2.32.10/x86_64-w64-mingw32
WIN_SRC = $(filter-out platform/net_posix.c $(MIDI_SRC),$(ENGINE_SRC)) platform/net_win.c platform/midi_win.c
# the Windows version as numbers: v0.2.2-3-gabc -> 0.2.2 (the .msi and the program's version information want them)
WIN_VER := $(shell git describe --tags --always 2>/dev/null | sed -n 's/^v\([0-9][0-9.]*\).*/\1/p')
ifeq ($(WIN_VER),)
WIN_VER := 0.0.0
endif
WIN_VER4 := $(shell echo $(WIN_VER).0.0 | cut -d. -f1-4 | tr . ,)
WINDRES ?= x86_64-w64-mingw32-windres
$(B)/win/rtsigh.res.o: tools/win/rtsigh.rc tools/win/rtsigh.manifest
	@mkdir -p $(B)/win
	$(WINDRES) -I tools/win -DVER_NUM=$(WIN_VER4) -DVER_STR='\"$(WIN_VER)\"' -o $@ $<
$(B)/win/rtsigh.exe: $(WIN_SRC) $(ENGINE_HDR) $(B)/win/rtsigh.res.o
	@mkdir -p $(B)/win
	$(WINCC) -O2 -Wall -Wextra -std=c99 -DRTSIGH_SHOT -DPNG_STORED -I$(WIN_SDL)/include/SDL2 -o $@ $(WIN_SRC) $(B)/win/rtsigh.res.o -L$(WIN_SDL)/lib -mwindows -lmingw32 -lSDL2main -lSDL2 -lws2_32 -ladvapi32 -lwinmm -lshell32 -lole32 -lm
	cp $(WIN_SDL)/bin/SDL2.dll $(B)/win/
win: $(B)/win/rtsigh.exe
# macOS: an app for each game with SDL2 inside (tools/macapp.sh; needs dylibbundler from Homebrew)
mac: $(B)/rtsigh
	tools/macapp.sh $(B)/rtsigh "$(B)/War Wind.app" "War Wind" warwind
	tools/macapp.sh $(B)/rtsigh "$(B)/War Wind II.app" "War Wind II" warwind2
# Network play between this computer's build and the Windows build under Wine, each way round
win-net: $(B)/rtsigh $(B)/win/rtsigh.exe
	NETV4_GUEST_PREFIX=wine WINEDEBUG=-all python3 -I tools/bot/netv4.py --local --exe $(B)/rtsigh --guest-exe $(B)/win/rtsigh.exe --ww "$(WW)" --steps 1500 --v4-frames 8000 --out out/netwin
	NETBOT_HOST_PREFIX=wine WINEDEBUG=-all python3 -I tools/bot/netv4.py --local --exe $(B)/win/rtsigh.exe --guest-exe $(B)/rtsigh --ww "$(WW)" --steps 1500 --v4-frames 8000 --out out/netwin2
# A network game between this computer and the V4 (V4_HOST: the V4's address, V4_ME: this one's as the V4 reaches it)
v4-net: $(B)/rtsigh $(B)/v4/rtsigh
	python3 -I tools/bot/netv4.py --v4 "$(V4_HOST)" --me "$(V4_ME)" --exe $(B)/rtsigh --v4-exe $(B)/v4/rtsigh --ww "$(WW)" --out out/netv4

# make movie-test WW=...: decode every cinematic to its last picture
movie-test: $(B)/movietest
	find "$(WW)/Data/VIDS" -iname '*.avi' -print0 | sort -z | xargs -0 $(B)/movietest

$(B)/smktest: tests/smktest.c engine/smacker.c engine/smacker.h | $(B)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o $@ tests/smktest.c engine/smacker.c
$(B)/movietest: tests/movietest.c engine/movie.c engine/movie.h | $(B)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o $@ tests/movietest.c engine/movie.c

$(B)/sweep: tests/sweep.c tests/check.h tests/plan.h tests/plans.h $(SIM_SRC) engine/sim.h engine/world.h engine/ai.h engine/scenario.h engine/victory.h | $(B)
	$(CC) $(CFLAGS) -o $@ tests/sweep.c $(SIM_SRC)

$(B)/sweep2: tests/sweep2.c tests/plan2.h tests/check.h $(SIM_SRC) engine/sim.h engine/world.h engine/ww2exe.h | $(B)
	$(CC) $(CFLAGS) -o $@ tests/sweep2.c $(SIM_SRC)

# make sweep2 WW2="..." [MINUTES=3]: every War Wind II map, every side's fighters at the nearest enemy
sweep2: $(B)/sweep2
	$(B)/sweep2 "$(WW2)" $(or $(MINUTES),3)
# make sweep2-ai WW2="..." [MINUTES=20]: the same maps with the computer playing every side (engine/ai2.c), the bots'
# rule checks (engine/audit.h) run every step; SWEEP_WATCH=a,b [SWEEP_WATCH_FROM=step] prints those units twice a second
sweep2-ai: $(B)/sweep2
	SWEEP_AI=1 SWEEP_AUDIT=1 $(B)/sweep2 "$(WW2)" $(or $(MINUTES),20)

# make sweep2-gameai WW2="...": the computer players' set-up and rules as the game has them, both ways (the slips kept, put right)
# make campaign2-check: every War Wind II campaign map played to its goals by tests/plan2.h, the game's computer player
# running the person's economy, up to MINUTES (QUICK=1: building, training and research done at once); won, lost or open
campaign2-check: $(B)/sweep2
	SWEEP_PLAY=1 $(if $(QUICK),SWEEP_QUICK=1) $(B)/sweep2 "$(or $(WW2),data-gog/War Wind II - Human Onslaught)" $(or $(MINUTES),40) $(foreach i,$(shell seq 0 47),SCENARIO/LEVELS/LEVELS.DAT:$(i)) | grep -E 'level|broken|stuck|failed'

# make play2-check: maps the goal player wins, whose wins have to stay: 1 (rescue), 6 (rescue, the leader alone), 13 (no building of
# player 2's left) and 37 with quick building (buildings to have)
play2-check: $(B)/sweep2
	@SWEEP_PLAY=1 $(B)/sweep2 "$(or $(WW2),data-gog/War Wind II - Human Onslaught)" 30 SCENARIO/LEVELS/LEVELS.DAT:0 SCENARIO/LEVELS/LEVELS.DAT:5 SCENARIO/LEVELS/LEVELS.DAT:12 | grep -E 'level' | tee $(B)/play2.txt
	@SWEEP_PLAY=1 SWEEP_QUICK=1 $(B)/sweep2 "$(or $(WW2),data-gog/War Wind II - Human Onslaught)" 30 SCENARIO/LEVELS/LEVELS.DAT:36 | grep -E 'level' | tee -a $(B)/play2.txt
	@n=$$(grep -cE 'level +(1|6|13|37): WON' $(B)/play2.txt); echo "play2-check: $$n of 4 won"; test $$n = 4

sweep2-gameai: $(B)/sweep2
	SWEEP_GAMEAI=1 $(B)/sweep2 "$(WW2)" 1
	SWEEP_GAMEAI=1 SWEEP_AIFIX=1 $(B)/sweep2 "$(WW2)" 1

# make sweep WW="..." [MINUTES=10]: every campaign mission and scenario, the computer on every side
sweep: $(B)/sweep
	$(B)/sweep "$(WW)" $(or $(MINUTES),10)

# make campaign-check: every campaign mission with its goals, the computer on every side (yours too), up to MINUTES
campaign-check: $(B)/sweep
	$(B)/sweep "$(WW)" $(or $(MINUTES),60) $(foreach i,0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27,SCENARIO/LEVELS.DAT:$(i)) | grep -E 'mission|lost:|open:|broken|stuck|failed'

# make campaign-odds: the same played SEEDS times each with other rolls of the dice; how often each mission is won
campaign-odds: $(B)/sweep
	tools/campaign-odds.sh $(B)/sweep "$(WW)" $(or $(MINUTES),60) $(or $(SEEDS),8)

# make test WW="path to your War Wind folder"
WW ?= data-gog/War Wind
WW2 ?= data-gog/War Wind II - Human Onslaught
test: $(B)/simtest $(B)/leveltest
	$(B)/leveltest "$(WW)" "$(WW2)" "$(B)"
	$(B)/simtest "$(WW)"
	$(B)/simtest "$(WW)" SCENARIO/LEVELS.DAT:0
	SIMTEST_ONLY=minebridge $(B)/simtest "$(WW)" SCENARIO/LEVELS.DAT:1
	SIMTEST_ONLY=cross $(B)/simtest "$(WW)"
	SIMTEST_ONLY=wild $(B)/simtest "$(WW)"
	SIMTEST_ONLY=wild $(B)/simtest "$(WW)" SCENARIO/LEVELS.DAT:12
	SIMTEST_ONLY=weed $(B)/simtest "$(WW)" NETWORK/LEVEL92.LVL
	SIMTEST_ONLY=face $(B)/simtest "$(WW)" NETWORK/LEVEL62.LVL
	SIMTEST_ONLY=bag $(B)/simtest "$(WW)"
	SIMTEST_ONLY=mine $(B)/simtest "$(WW)" SCENARIO/LEVELS.DAT:21
	SIMTEST_ONLY=ai1 $(B)/simtest "$(WW)" NETWORK/LEVEL58.LVL
	SIMTEST_ONLY=ai1 $(B)/simtest "$(WW)" NETWORK/LEVEL50.LVL

# War Wind II's films, every picture and the sound, under the memory checker; WW2DIR= the game's folder
smktest: $(B)/smktest
	$(B)/smktest "$(or $(WW2DIR),data-gog/War Wind II - Human Onslaught)/DATA/VIDS/CINE"

$(B)/rtsigh: $(ENGINE_SRC) $(ENGINE_HDR) | $(B)
	$(CC) $(CFLAGS) -DRTSIGH_SHOT $(SDL_CFLAGS) -o $@ $(ENGINE_SRC) $(SDL_LIBS) -lz -lm

# The bots (tools/bot/rtbot.py): a scripted walk and random play through --bot, issues in out/bot*
bot-walk: $(B)/rtsigh-asan
	python3 -I tools/bot/rtbot.py walk --asan --ww "$(WW)" --out out/bot-walk
# War Wind II's orders given through the screen on Anchor Lake (tools/bot/ww2orders.py); WW2DIR= the game's folder
bot-ww2: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2orders.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2
bot-ww2-mission: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2mission.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-mission
bot-ww2-campaigns: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2campaigns.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-campaigns
bot-ww2-items: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2items.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-items
bot-ww2-stances: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2stances.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-stances
bot-ww2-sets: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2sets.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-sets
bot-ww2-walls: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2walls.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-walls
bot-ww2-makes: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2makes.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-makes
bot-ww2-spells: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2spells.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-spells
bot-ww2-trader: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2trader.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-trader
bot-ww2-cmds: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2cmds.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-cmds
bot-ww2-fly: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2fly.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-fly
bot-ww2-animals: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2animals.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-animals
bot-ww2-last: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2last.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-last

bot-ww2-spells2: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2spells2.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-spells2

bot-ww2-gameai: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2gameai.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-gameai
bot-ww2-menu: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2menu.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-menu
bot-editor: $(B)/rtsigh-asan
	python3 -I tools/bot/editor.py --asan --ww1 "$(WW)" --ww2 "$(WW2)" --out out/bot-editor
bot-ww2-skirmish: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2skirmish.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-skirmish
# Record and replay (engine/order.h): monkeys play maps of both games with --record, and each
# record must replay as the same game at every sum; WWDIR=, WW2DIR= the games' folders
bot-replay: $(B)/rtsigh-asan
	python3 -I tools/bot/rtbot.py replay --asan --rounds 12 --steps 500 --seed 11 $(if $(WWDIR),--ww "$(WWDIR)") $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-replay
# Network play with two engines on this computer, bots at both (engine/net.h): the lobby, the game, one leaving
bot-net: $(B)/rtsigh-asan
	python3 -I tools/bot/nettwo.py --asan $(if $(WWDIR),--ww "$(WWDIR)") $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-net
bot-ww2-burrow: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2burrow.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-burrow
bot-ww2-use: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2use.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-use
bot-ww2-story: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2story.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-story
bot-ww2-allow: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2allow.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-allow
bot-ww2-carry: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2carry.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-carry
bot-ww2-brief: $(B)/rtsigh-asan
	python3 -I tools/bot/ww2brief.py --asan $(if $(WW2DIR),--ww2 "$(WW2DIR)") --out out/bot-ww2-brief
bot-monkey: $(B)/rtsigh-asan
	python3 -I tools/bot/rtbot.py monkey --asan --ww "$(WW)" --out out/bot-monkey --steps $(or $(STEPS),5000) --seed $(or $(SEED),1)
bot-monkey2: $(B)/rtsigh-asan
	python3 -I tools/bot/rtbot.py monkey2 --asan --ww2 "$(WW2)" --out out/bot-monkey2 --steps $(or $(STEPS),5000) --seed $(or $(SEED),1)
bot-scenarios: $(B)/rtsigh
	python3 -I tools/bot/rtbot.py scenarios --ww "$(WW)" --out out/bot-scenarios --minutes $(or $(MINUTES),5)
# The fleet (tools/bot/fleet.py): every scenario with every race and every campaign mission, each bot using
# every command it can reach; out/fleet/report.md. ASAN=1 for the build with the checkers, GAMES=scen:8:0,camp:2:2 for some, SIZE=1024x768 for a larger screen
bot-fleet: $(if $(ASAN),$(B)/rtsigh-asan,$(B)/rtsigh)
	python3 -I tools/bot/fleet.py $(if $(ASAN),--asan) --ww "$(WW)" --out out/fleet --minutes $(or $(MINUTES),20) $(if $(JOBS),--jobs $(JOBS)) $(if $(GAMES),--only $(GAMES)) $(if $(SIZE),--size $(SIZE))

# The engine with the address and undefined-behaviour checkers, for the bots (tools/bot)
$(B)/rtsigh-asan: $(ENGINE_SRC) $(ENGINE_HDR) | $(B)
	$(CC) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Wall -Wextra -std=c99 -DRTSIGH_SHOT $(SDL_CFLAGS) -o $@ $(ENGINE_SRC) $(SDL_LIBS) -lz -lm

$(B):
	mkdir -p $(B)

$(B)/reslist: tools/reslist.c src/res.c src/res.h | $(B)
	$(CC) $(CFLAGS) -o $@ tools/reslist.c src/res.c

$(B)/wwicon: tools/wwicon.c src/peicon.c src/amigaicon.c engine/icons.c engine/findgame.c src/res.c src/d3gr.c tools/png.c src/peicon.h src/amigaicon.h engine/icons.h | $(B)
	$(CC) $(CFLAGS) -o $@ tools/wwicon.c src/peicon.c src/amigaicon.c engine/icons.c engine/findgame.c src/res.c src/d3gr.c tools/png.c -lz
$(B)/d3grdump: tools/d3grdump.c tools/png.c src/d3gr.c src/res.c src/d3gr.h src/res.h tools/png.h | $(B)
	$(CC) $(CFLAGS) -o $@ tools/d3grdump.c tools/png.c src/d3gr.c src/res.c -lz

$(B)/maprender: tools/maprender.c tools/png.c src/warmap.c src/d3gr.c src/res.c src/warmap.h src/d3gr.h src/res.h tools/png.h | $(B)
	$(CC) $(CFLAGS) -o $@ tools/maprender.c tools/png.c src/warmap.c src/d3gr.c src/res.c -lz

# Release archives (no game data in any): build/dist/rtsigh-VERSION-PLATFORM.*; VERSION from git
VERSION ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo dev)
DIST = $(B)/dist
$(B)/mkicon: tools/mkicon.c src/amigaicon.c src/amigaicon.h | $(B)
	$(CC) -O2 -Wall -Wextra -std=c99 -o $@ tools/mkicon.c src/amigaicon.c -lm
dist-linux: $(B)/rtsigh
	rm -rf $(DIST)/linux && mkdir -p $(DIST)/linux/rtsigh
	cp $(B)/rtsigh README.md COPYING $(DIST)/linux/rtsigh/ && cp -r manifests $(DIST)/linux/rtsigh/
	ln -s rtsigh $(DIST)/linux/rtsigh/warwind && ln -s rtsigh $(DIST)/linux/rtsigh/warwind2   # a name for each game (rtsigh --launchers: menu entries)
	tar -C $(DIST)/linux -czf $(DIST)/rtsigh-$(VERSION)-linux-x86_64.tar.gz rtsigh
dist-win: $(B)/win/rtsigh.exe
	rm -rf $(DIST)/win && mkdir -p $(DIST)/win/RTSigh
	cp $(B)/win/rtsigh.exe $(B)/win/SDL2.dll $(DIST)/win/RTSigh/ && cp -r manifests $(DIST)/win/RTSigh/
	cp $(B)/win/rtsigh.exe "$(DIST)/win/RTSigh/War Wind.exe" && cp $(B)/win/rtsigh.exe "$(DIST)/win/RTSigh/War Wind II.exe"   # the same program under each game's name starts that game
	sed 's/$$/\r/' README.md > $(DIST)/win/RTSigh/README.txt; sed 's/$$/\r/' COPYING > $(DIST)/win/RTSigh/COPYING.txt
	cd $(DIST)/win && rm -f ../rtsigh-$(VERSION)-windows-x86_64.zip && zip -qr ../rtsigh-$(VERSION)-windows-x86_64.zip RTSigh
# Windows' setup program (NSIS's makensis): the same files as the zip, Start menu and desktop shortcuts, an uninstaller.
# the installer: an .msi (Windows' own installer runs it; there is no setup program), made with wixl (msitools)
dist-win-msi: dist-win
	wixl --ext ui -a x64 -D Version=$(WIN_VER) -D Src=$(DIST)/win/RTSigh -o $(DIST)/rtsigh-$(VERSION)-windows-x86_64.msi tools/win/rtsigh.wxs
# The V4: a drawer RTSigh with its own icon, zipped (ApolloOS has UnZip; this computer's lha only unpacks); rtsigh makes its program icon from the game, and plain drawer icons for the game drawers, on first start
# The V4 archive: an RTSigh-Install drawer with the Installer script, the program and v4recv (from
# the v4send repo, next to this one: V4SEND=...), to get the games' files from a PC.
V4SEND ?= ../v4send
dist-v4: $(B)/v4/rtsigh $(B)/mkicon
	$(MAKE) -C $(V4SEND) build/amiga/v4recv build/mkicon
	rm -rf $(DIST)/v4 && mkdir -p $(DIST)/v4/RTSigh-Install
	cp $(B)/v4/rtsigh $(DIST)/v4/RTSigh-Install/   # no icon: the games and editors get theirs (rtsigh --icons)
	cp $(V4SEND)/build/amiga/v4recv $(DIST)/v4/RTSigh-Install/ && $(V4SEND)/build/mkicon $(DIST)/v4/RTSigh-Install/v4recv.info
	cp tools/v4/Install-RTSigh $(DIST)/v4/RTSigh-Install/ && $(B)/mkicon $(DIST)/v4/RTSigh-Install/Install-RTSigh.info install
	cp README.md $(DIST)/v4/RTSigh-Install/README.txt && cp COPYING $(DIST)/v4/RTSigh-Install/COPYING
	$(B)/mkicon $(DIST)/v4/RTSigh-Install.info drawer
	cd $(DIST)/v4 && rm -f ../rtsigh-$(VERSION)-vampire-v4.zip && zip -qr ../rtsigh-$(VERSION)-vampire-v4.zip RTSigh-Install RTSigh-Install.info
dist: dist-linux dist-win dist-v4

clean:
	rm -rf $(B)

.PHONY: dist dist-linux dist-win dist-v4 mac v4-icons nettest bot-net bot-replay sweep2 sweep2-ai sweep2-gameai campaign2-check play2-check v4-check v4-hw v4-net win win-net v4-tour movie-test campaign-check campaign-odds bot-walk bot-ww2 bot-ww2-mission bot-ww2-campaigns bot-ww2-items bot-ww2-stances bot-ww2-use bot-ww2-sets bot-ww2-walls bot-ww2-makes bot-ww2-spells bot-ww2-trader bot-ww2-cmds bot-ww2-fly bot-ww2-animals bot-ww2-burrow bot-ww2-last bot-ww2-spells2 bot-ww2-gameai bot-ww2-menu bot-ww2-skirmish bot-editor bot-ww2-story bot-ww2-allow bot-ww2-carry bot-ww2-brief bot-monkey bot-monkey2 bot-scenarios smktest bot-fleet test sweep all clean

$(B)/map2render: tools/map2render.c tools/png.c src/warmap2.c src/d3gr.c src/res.c src/warmap2.h src/d3gr.h src/res.h tools/png.h | $(B)
	$(CC) $(CFLAGS) -o $@ tools/map2render.c tools/png.c src/warmap2.c src/d3gr.c src/res.c -lz
