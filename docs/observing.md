# Observing the original games

Behaviour and pictures are checked against the originals running under Wine on the player's own
copy. Nothing is disassembled; we only look at the screen and control mouse and keyboard.

## Rig: `tools/wwshot.sh`
- `tools/wwshot.sh setup` once: creates a Wine prefix (default `~/.local/share/wineprefixes/warwind`).
- `tools/wwshot.sh shot OUT.png [SECONDS]`: starts the game, skips the intro, captures the main menu.
- `tools/wwshot.sh campaign OUT.png`: starts the Tha'Roon campaign and captures mission 1 (campaign
  map 0, view origin at map pixel 312,1128), leaving the game running.
- `tools/wwshot.sh start` / `stop`: leave it running for scripted input (`DISPLAY=:98 xdotool ...`).

The game gets its own headless X server on display `:98`: Xorg with the dummy video driver and
`tools/xorg-dummy.conf`. Started through `/usr/lib/Xorg` directly as an ordinary user (the
`Xorg.wrap` front end refuses non-console users).

## What War Wind needs under Wine (found 2026-12-05)
- **Windows 98 version.** On NT versions it stops with "Operation under Windows NT is not
  supported".
- **Real display mode changes.** It sets 320x240x8 for the intro videos and 640x480x8 for the game
  through DirectDraw. Wayland desktops and Xvfb refuse these mode changes (Xvfb has one fixed mode),
  and the screen stays black while sound plays. The dummy X server has both modes.
- **Native Cinepak codec** (`winetricks cinepak`). Wine's own decoder reports corruption on the
  intro videos and the game never shows anything.
- **GOG's `ddraw.dll` wrapper** (in the game folder, override ddraw=native,builtin). With Wine's own
  DirectDraw the menus work but the game crashes the moment a mission starts ("memory could not be
  written" at address 0). The wrapper draws through Direct3D 9, which runs on the server's software
  OpenGL (llvmpipe); it needs the 320x240 mode too.
- The registry value GOG's installer sets: `HKLM\Software\Strategic Simulations Inc.\War Wind\1.0`,
  `Full Screen Cinematics` = 0.
- The multiplayer wizard's single-player game with both other slots closed crashed the same way;
  not retried with the wrapper.
- Sound off in the prefix (Audio driver = empty) for scripted runs.

## Checks so far
- Campaign map 0, opening view: terrain, roads, plants and four unit types match our render in
  every pixel; 96.5% of all visible pixels are equal, the rest being unit facings and animation,
  selection marks and units that had moved. Fog of war blacks out every other pixel; comparisons
  skip black pixels.
- Main menu = RES.004 picture 5 with RES.001 palette 1: no differing pixel outside the cursor and
  the hint text line.
