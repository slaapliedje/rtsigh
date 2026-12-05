# War Wind data formats (our notes)

All integers little-endian. Both games share these formats.

## RES archive
- u32 count, then count+1 u32 offsets from the start of the file. The last offset is not
  reliable: treat the file end as the end of the last entry.
- No names or types: an entry's kind is told from its first bytes (`D3GR`, `RIFF`, CR LF = removed).

| file | War Wind | War Wind II |
|---|---|---|
| RES.000 | 1646 small entries (strings, tables) | 2938 |
| RES.001 | sprites + 2 palettes | sprites + palettes (incl. `x002` family) |
| RES.002 | 493 WAV effects | 1041 WAV |
| RES.003 | 17 long WAV (speech/music) | 29 |
| RES.004 | interface pictures + 10 palettes | interface + 5 palettes |
| RES.005/.008 | (editor only) | more sprites |

## D3GR (sprites, tiles, cursors, fonts, pictures, palettes)
**No D3GR frame is compressed.** Every frame in all six archives that hold D3GR (WW1 RES.001/.004,
WW2 RES.001/.004/.005/.008) is exactly 16 + w*h bytes. The flag word says what the entry is, not
how it is packed.

| off | size | field |
|---|---|---|
| 0 | 4 | `D3GR` |
| 4 | 1 | low nibble: format version, 1 or 2 (WW2 uses both). Bit 0x10: glyph set (font) |
| 5 | 1 | kind bits: 0x80, 0x20 palette, 0x10 cursor; 0x00 plain (see below) |
| 6 | 2 | 0 |
| 8 | 4 | start of frame data (offsets in the frame table count from here) |
| 12 | 4 | palette, offset from byte 4 (so the colours start at value + 4); 0 = none |
| 16 | 4 | cursors (kind 0x10): offset of the hotspot table, which follows the frame table; else 0 |
| 20 | 4 | 0 in every file |
| 24 | 2 | frame count |
| 26 | 2 | version 1: 0. Version 2: a width >= the widest frame (often 320 or 640); likely the canvas the frame offsets refer to |
| 28 | 4 x n | frame offsets |
| ... | 2 x n | cursors only: hotspot x, y (one byte each) per frame |

Kind byte (byte 5):
- 0x20: carries a palette. With 0 frames it is a bare palette (800 bytes: 32 header + 768);
  with one 640x480 frame it is a picture with its own palette.
- 0x10: mouse cursor, with the hotspot table.
- 0x80: WW1 terrain tile sets (48x48 tiles, 4 or 64 per set) and creature/unit animation sets.
- 0x00: buildings (a few frames each), single objects, full-screen pictures (RES.004), interface parts.
- What 0x80 means for the engine is still open: both tiles and units have it, and it doesn't
  change the pixel data. Possibly "use the shared world palette" or "has team colours"; check in game.

Version 2 changes nothing in the frame data; it adds the width at +26. Fonts are byte 4 = 0x11 (WW1)
/ 0x12 (WW2): 260 glyphs, many empty.

Frame: u32 size (= 16 + w*h), u32 1 for an empty frame (0x0) or 2 for a frame with pixels, s16 x,
s16 y, u16 height, u16 width, then w*h bytes, rows top to bottom. x,y place the frame: unit and
building frames carry values around (140, 80), terrain tiles and pictures 0,0.

**Colour 0 is transparent** (unit and building frames are framed by 0; terrain tiles don't use it).
The most common opaque index is black (112 in WW1, 144 in WW2), probably outline and shadow.

### Palettes
256 colours x 3 bytes, 6 bits each (0..63). Colours 0-9 and 246-255 are the 20 Windows system
colours in the main game palette.

| where | entries | use (found by rendering) |
|---|---|---|
| WW1 RES.001 | 0, 1 | 0 = the game world: terrain, units, buildings. 1 = muted olive ramps with the same system colours; purpose open (another climate, or an effect) |
| WW1 RES.004 | 15-18 | pictures 19-22, in order |
| WW1 RES.004 | 23-26 | pictures 27-30, in order; also the four colour schemes of the in-game screens (e.g. picture 60), so probably one per race |
| WW1 RES.004 | 90 | pictures 91-92 (ordering information) |
| WW1 RES.004 | 93 | open |
| WW2 RES.001 | 0, 1, 2 | 0 = the game world (also right for version-2 sprites); 1 like WW1's 1; 2 (the only 0x2002) looks like a scrambled order, maybe a remap table |
| WW2 RES.001 | 888-891 | pictures with their own palette (kind 0x20, one frame) |
| WW2 RES.004 | 16-31 | likewise, version 2 |

The archives don't say which palette goes with which picture. Still to do: RES.004 pictures 0-14
and 31-89, and the WW2 interface.

`d3grdump RES PALRES PALENTRY OUTDIR [ENTRY...]` writes PNG sheets (OUTDIR `-` = summary only).

## Levels (.LVL)
Start with `WARMAP`; tile grid, to be decoded.
