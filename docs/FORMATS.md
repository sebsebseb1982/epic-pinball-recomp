# Epic Pinball DOS — formats and engine notes

These notes describe the supported Complete Collection DOS v2.1 table files
(1995), identified by SHA-256 in `README.md`. They are format documentation,
not permission to redistribute the original files. Addresses below are file
offsets unless explicitly called `seg:off` or REA/Ghidra linear addresses.

## 1. Container and table identity

`PINBALL.EXE` is the launcher. `EP1.EXE`..`EP13.EXE` each contain one table's
engine, rules and art in a real-mode 16-bit MZ image. They are read as data,
never executed by the port.

For an MZ image:

- header size = `u16le(0x08) * 16`;
- initial CS:IP = the two words at `0x16` and `0x14`;
- relocation entries are `(offset, segment)` word pairs at `u16le(0x18)`;
- file offset for a load-image address = `header_size + segment*16 + offset`.

REA/Ghidra instead reports linear addresses with its `0x1000` load segment:
`linear = 0x10000 + segment*16 + offset`. These coordinates are not file
offsets and a linear address does not identify a unique segment:offset alias.

The data segment is recovered from the entry sequence that loads DS. The
relocation values contain one chain of three segments spaced by `0xFA0`
paragraphs (64,000 bytes): two playfield halves and the following object/data
segment. Any missing or ambiguous chain is an error.

## 2. Playfield, previews and names

- Playfield: two consecutive 64,000-byte halves, together exactly **320×400
  8bpp palette indices**. There is no separate collision bitmap.
- `EPn.DAT`: ZSoft PCX v5, 320×200 8bpp table-select preview. Its final 769
  bytes are the `0x0C` marker and 256 RGB triplets.
- `IDn.DAT`: table name in a 20-byte, space-padded field, terminated by
  `0x1A` where present.
- In-game palette: 768 bytes of 8-bit RGB in the table image. VGA uses the
  top six bits (`component >> 2`); the port expands them back to eight bits
  for its modern framebuffer.

For EP1..8 the palette is found through the fade routine's byte signature.
EP8 needs the fade-code result at file offset `0x5138` in the supported image;
a preview-match fallback selects the wrong purple palette. EP9..13 use a
bounded preview-palette match. Every result records its method and score;
uncertain matches must not silently fall back to EP1.

## 3. Collision and physics

The collision map is the playfield itself. Startup removes baked flipper art
from the mutable copy; runtime flipper outlines are then drawn into it.

Important EP1 facts, checked against REA instructions and pseudocode:

- 59.94 Hz video frames and **3 physics steps per frame**;
- five ball slots; ball box 15×14 pixels;
- position is integer pixels plus a signed 1/128-pixel accumulator;
- velocity unit is 1/128 pixel per physics step;
- EP1 movement cap is 5 pixels/step/axis and accumulator clamp is ±2000;
- gravity is added once per frame, not once per physics step;
- on the ramps of EP1 and EP9 to EP13, an extra gravity word is added too, and loses 1 per frame;
- collision probes are 48 perimeter offsets; normals and push-out vectors are
  signed 16-bit tables read from the table image;
- flippers have ten angle states (0 raised..9 rest), changing one state per
  physics step;
- drain line is `y >= 0x18F`; collision is skipped from `y >= 0x180`.

Palette classes vary by table and by lower/upper ball layer. The supported
lower-layer ranges established by static analysis are:

| Table | Active/kicker | Ordinary wall | Flipper | Upper-layer wall |
| --- | --- | --- | --- | --- |
| 1 | CF..D2 | D3..DE, E0..EF | DF | BC..C7 |
| 2 | CF..D0 | D3..DE, E0..FF | DF | BC..C7 |
| 3 | D0..D2 | D3..DE, E0..EF | DF | BC..C7 |
| 4 | D1..D2 | D3..DE, E0..FD | DF | B0..BB |
| 5 | D0..D2 | D3..DE, E0..EF | DF | C3..C6 |
| 6 | D0..D2 | D3..DE, E0..EF | DF | C3..C6 |
| 7 | E4..E6 | E7..FE | FF | C8..CF |
| 8 | EB..EF | F0..FE | FF | B0..FE (level-dependent) |
| 9 | D0..D2 | D3..DE, E0..FD | DF | B0..BB |
| 10 | D1..D2 | D3..DE, E0..FD | DF | B0..BB |
| 11 | D0..D2 | D3..DE, E0..FD | DF | A8..B7 |
| 12 | D0..D2 | D3..DE, E0..FD | DF | A1..A7 |
| 13 | D0..D2 | D3..DE, E0..FD | DF | B2..B6 |

Only established non-empty ranges are listed above; unlisted values and
conditional variants are resolved by the table data rather than guessed.
Conditional classes and EP8's runtime thresholds need their explicit rules;
they must not be flattened without documenting the approximation. Sensor
palette values dispatch table-specific handlers. Those handlers implement
scoring, lamps, messages, ramps, multiball, timers and table modes; physics
alone is not a complete pinball game.

## 4. Sprites and fonts

The usual Mode X planar record is:

```text
u16 x, y, w4, h
repeat h times:
    plane0[w4], plane1[w4], plane2[w4], plane3[w4]
```

Width is `4*w4`; pixel `(4*i + p)` comes from plane `p`, byte `i`, on each
row. These overlays are opaque rectangles with their background baked in.
Reads must validate the complete `8 + 4*w4*h` record size.

Other records:

- ball: `u16 w, h`, then `w*h` linear indices; index 0 is transparent;
- pause banner: chunky `u16 x, y, w, h`, then `w*h` indices;
- font8: 8 bytes per glyph, MSB leftmost;
- font5: 5 bytes per glyph, bits 7..3 used.

The flipper table holds four pictures per flipper, raised to rest; the four can differ in
position and width (right flipper of EP9 and EP13).

Code signatures locate the ball, lamp pointer table, flipper frames, score
digits, plunger and fonts. EP4 has four flippers, EP12 three, and EP8 five
ball variants plus layered toy/robot overlays. EP9..13 use dot-matrix display
variants rather than the earlier big-digit path.

## 5. Sound and music

`SFXn.PIN` starts with entries of `(u16 length, u16 offset_paragraphs)`. The
first offset determines the header size. Sample data is signed 8-bit mono PCM.
The launcher documentation recovered from `PINBALL.EXE` uses:

```text
sample offset = (paragraphs + 1) * 16
played bytes  = length - 0x28
natural rate  = 11000 Hz, with live per-effect pitch changes
```

The port must bounds-check both calculations and keep the header/playback
rule distinct from the simpler raw paragraph offset. Four voices are allocated
round-robin in the original table engine, in the order 1, 2, 3, 0; a fifth
concurrent effect replaces the oldest channel. The sample rate is a live global
variable (natural rate 11000 Hz), and the driver's 16.16 resampling step is
`floor(rate * 65536 / output_rate)`. Original mixing is nearest-neighbour.
Pan comes from `ah >> 4` when nonzero, otherwise `ball_x / 20`, clamped to 15
and sent as `pan * 16 - 128`. Original sweep effects are trains of retriggered
samples at stepped rates, not continuous glides of one voice.

`SONGn.PSM` begins with `PSM ` and contains MASI/ProTracker Studio module
chunks. Table N uses `SFXN.PIN` and `SONGN.PSM`; launcher menus use bank/song
0. Modules have one subsong, with four channels except SONG0 and SONG13, which
have eight. Music and launcher/table bank mapping are separate from SFX playback.
`MDRVnnnR.MUS` files are original sound-card drivers; they are not needed by
a native mixer and must not be lifted into the distributable port.

## 6. The menu's files

Recovered from `PINBALL.EXE` and `ORDER.EXE`. Numbers are little-endian.

**`INTRO.PIN`** starts with a directory of `{u16 offset, u16 paragraph}` places. Each entry gives
a picture, then its palette of 256 colours on eight bits. A picture is 320x200 bytes, where
`FF n v` repeats `v` `n + 1` times. One entry is the menu's background and another only lends its
palette to the shareware text. Entry 21 is a block of fonts with its own directory, 0x200 bytes
later: capitals of 7x7 and 5x5 dots, one byte per row with bit 7 on the left; the dots of the
title's logo, as screen positions; and 41 coloured letters of 20x26 pixels.

**`HISCORE.PIN`** is 1000 bytes: 25 tables of five entries, best first. An entry is three
initials, a filler byte and a `u32` score. A new score waits with the initials `???`.

**`CONFIG.PIN`** is 110 bytes. Byte 4 is the music volume (0 to 6), byte 6 the sound volume,
byte 7 the PC's speed (1 is slow), byte 9 the music switch. Four bytes per table follow from
byte 10: sounds, balls, angle (0 low, 1 normal, 2 high) and music. The menu does not use the
other bytes.

**`END.PIN`** is a PC text screen: 80x25 pairs of a character and its colours.

**`IDn.DAT`** gives the table's name and `EPn.DAT`, `REG.DAT` are PCX pictures of which the menu
shows the first 200 rows.

**`*.TFP`**, the help pages, start with a directory. The number of pages is at 0x05, followed by
a `u32` offset for each page; the pictures' offsets start at 0x197, the number of fonts is at 0x25F
and the first font's offset at 0x260; names of PCX files, 17 bytes each, start at 0x26D. A page
is a `u16` size, then operations of one byte and their arguments:

| Code | Arguments | Effect |
| --- | --- | --- |
| 02 | image, `u16` x, y | Draws a picture of the file and takes its palette |
| 15 | number | Shows a PCX file |
| 03, 07 | number | Font; text colour |
| 05 | length, text | Writes a line; `\p` is the page's number, `\n` the number of pages less one |
| 06 | `u16` x, y | Place of the next text |
| 11, 12 | number | Space between characters; between lines |
| 0B | key, two colours, page | A line of a menu, with the colours that pulse |
| 09, 0A | page, transition | Previous page; next page |
| 0E, 0F | — | No previous page; no next page |
| 10 | page, transition | Page shown by Escape |
| 13 | — | Leaves the viewer |

Transitions are 0 none, 1 scroll, 2 fade, 3 wipe and 4 dissolve. Operations 04, 08, 0C and 0D
exist in the program but in no file. Other bytes do nothing.

## 7. Status

The implementation status and remaining gaps are tracked in `README.md` and
`docs/VALIDATION.md`.
