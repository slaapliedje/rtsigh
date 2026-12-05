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

## D3GR (sprites, pictures, palettes)
| off | size | field |
|---|---|---|
| 0 | 4 | `D3GR` |
| 4 | 4 | flags: 0x2001/0x2002 palette; 0x0001, 0x1001, 0x8001, 0x0011 (WW1); WW2 adds 0x0002, 0x1002, 0x2002, 0x8002, 0x0012 |
| 8 | 4 | start of frame data |
| 12 | 4 | palette: offset from byte 4 of the 256 x RGB (6-bit) colours |
| 16 | 8 | unknown |
| 24 | 2 | frame count |
| 26 | 2 | unknown |
| 28 | 4 x n | frame offsets, relative to the frame data start |

Frame: u32 size, u32 unknown (2 in terrain tiles), s16 x, s16 y (origin?), u16 height,
u16 width, then pixels. Checked for flags 0x8001: frames are raw width x height bytes (size =
16 + w*h). Other flag values still to decode (probably run-length for sprites with transparency).

## Levels (.LVL)
Start with `WARMAP`; tile grid, to be decoded.
