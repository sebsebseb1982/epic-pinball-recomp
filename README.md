# Epic Pinball — RECOMP

A native **C++20/SDL2** reconstruction of *Epic Pinball* (Digital Extremes /
Epic MegaGames, DOS, 1993), intended for Windows, Linux and PortMaster AArch64
handhelds. The original programs are studied statically with REA/Ghidra and
are read as data; they are never executed by the port.

> **Status: alpha, for the curious.** The original menu, its options, high scores and help,
> and the thirteen tables with their rules, sounds and music are reconstructed from the DOS
> programs. **Nobody has compared it with the original running yet**, no complete game by a person
> has been recorded, and the PortMaster package has never been tried on a console. What was
> checked, and how, is in `docs/VALIDATION.md`; the bugs of the original that the port keeps on
> purpose are in `docs/BUGS_ORIGINAUX.md`.

This repository contains **no original game files**. You need your own legal
copy of a supported edition. Original executables, extracted assets, saves and
REA/Ghidra output must never be committed or attached to issues.

## Playing

1. Download the latest version from the
   [Releases](https://github.com/sebsebseb1982/epic-pinball-recomp/releases) page, or
   [build it from source](#building-from-source) while there is none:
   - Windows: `epic-pinball-X.Y.Z-windows-x64.zip`; SDL2 is built into the executable. It
     requires the *Visual C++ Redistributable* 2015-2022 x64;
   - Linux: `epic-pinball-X.Y.Z-linux-x64.tar.gz`; requires SDL2
     (`sudo apt install libsdl2-2.0-0`, or your distribution's equivalent);
   - AArch64 handhelds (PortMaster): `epic-pinball-X.Y.Z-portmaster-aarch64.zip`; see
     [its guide](tools/portmaster/port/README.md), which replaces the next steps.
2. Copy the files of your own copy of the game into `data/`. Name case is ignored.
3. Run `epic-pinball --data data`.

| On a table | Keyboard | Controller |
| --- | --- | --- |
| Flippers | Shift, or Left and Right | L, R |
| Plunger | Ctrl or Space | A |
| Nudge | Z or `,`, `/` | X, Y |
| Look around while the ball waits | Up, Down | D-pad |
| Pause | P | Back |
| Quit | Esc or Q, then Y or N | Start, then A or B |
| Full screen | F11 | |

The menu's keys are [below](#the-original-menu-s18).

### Updates

A released version asks once, in its main menu, whether it may look for a newer one at each
start. If you agree, it asks GitHub for the latest release, and offers to install it and start
again. It sends nothing about you, checks the SHA-256 of the file and never touches `data/` nor
your scores. Press U (Y on a controller) in the main menu to change your answer or to look again;
`--offline` never looks. On Linux this needs libcurl, which most distributions have. Builds from
source never look for updates.

## Supported version

The table executable hashes match the **Complete Collection DOS v2.1 (1995)**
used by the independent format reference. The supplied `HELPME.DOC` says
“Version 2.0”; that document version is not used as the executable version.
Other editions are refused until their layouts and behavior are verified.

| File | SHA-256 |
| --- | --- |
| `PINBALL.EXE` | `e383de9328e0726d4cac7cb022bc6512684802fa70cf2a81b9b26ab10cae3b4c` |
| `EP1.EXE` | `74386323e39a039e2864db852a178a7f0829a33490ced83420179f331837365f` |
| `EP2.EXE` | `e1dda05a10b5486fb5fcb3de7ea239910f8463339d152674dc6ec0c88e8fb5df` |
| `EP3.EXE` | `e361922d1b0dcab6e974bc189cf12ef35600f27213ed605c7205e9047c9a64c2` |
| `EP4.EXE` | `cc7a8a888192ce4e2251266aefbce9c769b9a79493f86c6346506569c19443e3` |
| `EP5.EXE` | `9ca3bc107f71b6680244d83efbbd48cd49f4905d028a598be26183a96224aff5` |
| `EP6.EXE` | `8f4293af29d1bb4d4745a228d186c937a2a7f3af199434fccd1bc9080a2307b5` |
| `EP7.EXE` | `d369f9a34d31580b1db7083cd0d268ac47f8ef0d502a3d7675c78b962d14496a` |
| `EP8.EXE` | `6bf4afd450756c22d9577c496b2cb03593b2d59431e3acc473838fe104aaccf2` |
| `EP9.EXE` | `c429a0415f4e10d90fdfb2ec33feea9513cfe26050e9ddfb87c873a2fc4c208b` |
| `EP10.EXE` | `f59471b61375d720049fbd220d09809085653becb2f04cf322ddbb1f692c9a9c` |
| `EP11.EXE` | `2cf73ea34b276fea0ac867fe5ebc02e3d542f64e02efde368dd59f45ed0e374d` |
| `EP12.EXE` | `f57ef937218233e4953eaaf158bacbbea9c3441891eb3b414b019f794deec20b` |
| `EP13.EXE` | `523b476df68efde7c538c0a1454020d4ed841c129c575917ab9769e89f532dbd` |

The hash check applies to the executable files listed here. Do not infer that
every auxiliary file is authenticated until its own check is implemented and
documented.

## Provide the game data

Copy your files into the ignored `data/` directory. Name case is ignored.

```text
data/
├── PINBALL.EXE
├── EP1.EXE … EP13.EXE       table engine, rules and art, read only
├── EP1.DAT … EP13.DAT       PCX table-select previews
├── ID1.DAT … ID13.DAT       table names
├── SFX0.PIN … SFX13.PIN     signed 8-bit sound banks
└── SONG0.PSM … SONG13.PSM   MASI/ProTracker music modules
```

Check the supported files with:

```sh
epic-data --check-data data
```

The port must never modify this directory. Settings and high scores belong in
a separate user directory selected with `--saves`.

## The original menu (S18)

```powershell
.\build\Release\epic-pinball.exe --data data
```

Without another mode the program starts as the original does: its titles, then its menu, drawn
from your `PINBALL.EXE` and `INTRO.PIN`. From there: one to four players, the table list, each
table's page with its high scores, rules and options, the volumes, the credits, the help pages
(`ORDER.TFP`, `PINnn.TFP`) and the demo, which also starts alone after thirteen seconds. A
finished or abandoned game returns to the menu, which asks for the initials of a new high score.

Arrows and Enter select, Escape goes back; in a table's options, F1 gives six balls. On a
controller: D-pad, A or Start for Enter, B or Back for Escape. For initials, Up and Down choose a
letter, A goes to the next one, B rubs out and Start ends. F11 toggles fullscreen.

High scores and options are kept as `hiscore.pin` and `config.pin`, in the original's own
formats, in the `--saves` directory (default below). The first time they are copied from your
`HISCORE.PIN` and `CONFIG.PIN`; `data` is only read. The high scores of this menu and those of
the custom launcher are separate. `settings.json` still gives the window's scale and fullscreen
and the overall volumes; the menu's window is at least three times 320x240 unless `--scale` is
given.

Port choices: `REG.DAT` is not required, scores are saved after each game and not only on exit,
the picture that dissolves in the help takes half a second (the original's depended on the
machine), and SLOW PC is kept but changes nothing.

## Custom launcher quick start (M5a)

```powershell
.\build\Release\epic-pinball.exe --data data --launcher
```

This is a **custom port launcher**, not a reconstruction of the original
`PINBALL.EXE` menu. It shows the 13 native names/previews and offers Viewer on
all tables, Play on EP1/EP2/EP13 and partial Game on EP1 only. Arrows/D-pad
navigate, Enter/A accepts, Escape/B goes back and Start accepts.

Settings are stored in `settings.json`; high scores use a separate versioned
`highscores.json`. The default directory is `%APPDATA%/epic-pinball` on Windows
and `~/.local/share/epic-pinball` on Unix; `--saves DIR` overrides it. PortMaster
uses `ports/epic-pinball/conf`. Writes use same-directory temporary files and
atomic replacement; malformed files are preserved with a non-overwriting
`.bad` suffix.

The options cover fullscreen, scale 1–4, music/SFX switches, bounded volumes,
SDL/SFX interpolation and presentation. Explicit command-line choices override
stored choices. Only interactive EP1 `--game` can submit a qualifying top-10
score with three ASCII letters; Viewer, Play, headless, scripted and smoke paths
do not submit scores. Equal scores retain their existing order.

This launcher does not read `data/HISCORE.PIN`; the original menu above does.

## Static viewer quick start

After building, open the 13-table selector:

```powershell
.\build\Release\epic-pinball.exe --data data --viewer
```

Arrows select a table, Enter opens it and Escape returns. In table view, Up/Down
moves the camera, Tab or F7 toggles the full 320×400 playfield, O switches
between raw playfield and the explicitly arbitrary static overlay inspector,
and F11 toggles fullscreen. A game controller is also mapped. These overlays
do **not** represent a game state.

Create a headless capture without opening a window:

```powershell
.\build\Release\epic-pinball.exe --data data --viewer --headless --frames 2 --table 1 --snapshot "$env:TEMP\epic-pinball-table1.bmp"
```

Use `--full`, `--camera-y N` and `--scale N` to adjust the capture. The viewer
writes BMP files only outside `--data`. Windowed modes read settings when
launched from the custom launcher or explicitly given `--saves`; Viewer never
submits high scores.

## EP1/EP2/EP13 interactive physics sandboxes

```powershell
.\build\Release\epic-pinball.exe --data data --table 1 --play
.\build\Release\epic-pinball.exe --data data --table 2 --play
.\build\Release\epic-pinball.exe --data data --table 13 --play
```

Left/Right Shift or arrows control the flippers, Ctrl or A (controller) drives
the plunger, Space is plunger/nudge, Z/comma and slash nudge, Up/Down moves the
camera, R resets, Escape returns to the EP1 selector, Tab/F7 toggles the full
table and F11 toggles fullscreen. Controller shoulders flip, X/Y nudge and
Start returns. Focus loss clears input and pauses simulation. In `--game`, P or the
controller's Back pauses, and Escape, Q or Start asks before leaving (see S6b below).

The title explicitly identifies the current collision-buffer WIP renderer.
This is not the complete VGA renderer and not a rules-complete table. EP2 adds
its layer-1 serve/plunger, drain transfer and table-specific kicker path;
`sensors.sprite_mask` and all table rules remain unimplemented.

## EP7 headless flat-wall sandbox (M2f)

EP7 is available only through an explicit headless opt-in in `epic-physics`;
the custom launcher and interactive `--play` continue to refuse it. Run the
bounded scenario with:

```powershell
.\build\Release\epic-physics.exe --data data --table 7 --frames 2 --scenario scenarios/ep7-flat-wall.json --trace "$env:TEMP\ep7-flat-wall.jsonl"
```

The scope is one active layer-0 slot-0 ball, zero inputs/timers/pokes/parameter
overrides, `on_drain="stop"` and `serve_on_empty=false`. Only integration,
gravity and plain `empty`/`wall` probe/push-out/reflection are enabled. Drain,
serve, plunger, other contact classes, ball-ball, nudge/tilt, sensors, rules,
snapshot and WAV are refused. DS `50EE`/`50F0`/`50F6` side effects are not
modeled or reported as zero. Default `ClassicPhysics` construction also refuses
EP7 until `ExecutionScope::flat_wall_only` is explicitly selected.

The two-frame port run emits six records, with first contact at frame 1 step 2,
`k=25`, zero kick and zero flipper contact. Repeated runs are byte-identical.
Drain crossings stop cleanly after 1, 2 or 3 records depending on the step;
starting at or above the unsigned drain boundary stops with zero frames/steps.
These are port invariants and a pre-existing original-checked scenario
invariant, **not** a new original-execution golden or complete EP7 validation.

## EP1 partial game mode

```powershell
.\build\Release\epic-pinball.exe --data data --table 1 --game
```

`--play` remains physics-only. `--game` enables the partial EP1 rules runtime:
210-pixel sensor scan, lockout/cooldown/tilt, F0/F1 ramps, documented scoring
for selected handlers, big score digits and, since S5c, the original three-ball cycle.
M3b adds raw lamp states 0–6, A/B overlays for the implemented handlers and
static AL=1 dot-matrix messages with decoded timeouts. M3c adds the base
F2/F3/F4 drop-target bank: 10,000 per incomplete target, 1,000,000 per completed
bank, exact lamp/reset order and a bank-count-based sweep capped at 33,000 Hz.
The completing hit does not also receive the 10,000-point incomplete award.
It also records the objective bits that the F9 ramps consume. M3d fixes the FA multiplier-cap edge: at multiplier 5, another
completed set keeps its score and lamp writes but emits no additional 1605
message. M3e records F6 entry objective state (`req_database | 4`) and the
`bonus_power_ups` counter, preserved between ordinary balls and cleared only on
the tilted ball-end path; S5c now pays it and clears it at the next launch.

As in the original, each new press of either flipper moves the lit FA top lanes one place
to the left; the skill-lane lamp stays where it is, and both flippers must be released
before the next move. M3f reconstructed this and S5d makes it the default, launcher
included. `--legacy-ball-cycle`, `--legacy-dmd` and `--no-presentation` leave it out, so
their traces remain byte-identical to earlier ones; add `--flipper-lane-rotation` to have
it there too.

EP1 messages use the strict dot-matrix kernel by default, including in the
launcher: one raw dot list shared by effects 1 (hold, fade and scatter), 3 (wave,
never expires), 8 (exit left), 9 (exit right) and 11 (exit upwards), which also enables the F5
test-hole actions. `--no-presentation` leaves it out. The earlier static
approximation remains available with `--game` to reproduce older traces:

```powershell
.\build\Release\epic-pinball.exe --data data --table 1 --game --legacy-dmd
```

M3g pins the FC/FD/FE debounce, direction, reflection, pitch and
lockout/cooldown boundaries without changing their production behavior. M3h/M3i
implement right-sink entries (F6 `x >= 220` or F7): ordinary path for `kicker_lit != 1`
and the gated `L25ae` path for exactly 1: objective
bits/counters, lamps 54/55, an 80-frame hold/eject and non-tilted 50,000-point
awards with diagnostic toggle/gate messages 1537/1561/1583. Third and later
entries write lamp 61 state 2, `gate0.open = 1` and the exact 24 gate collision
pixels to `0x01` before timer 80/lamp 54. Gate state persists across ordinary
balls; `new_game` restores the initial buffer. Exactly `kicker_lit == 1` requires
`number_text` and effect 9; other values take the ordinary path. Missing support is refused
before state, context, collision or presentation mutation. M3j adds the F8 left
kickback (`x <= 50`, `y > 320`): `vx=0`, `vy=-300`, lamps 59/61, five-frame flash,
sound 3, lockout 15 and `gate_timer=120`. A new `frame_timers` hook runs after
extra-gravity decay and before frame counters; at zero it resets the sink count,
writes lamp 61 state 1, closes `gate0` and restores the 24 pixels to `0xEB`.
Layer-1 tilt behavior is preserved. M3k adds FB mode 0 (`kicker_lit`, `req_ai2`,
`bonus_left_lanes`, lamp 7, sweep 13/10 at 16000, message 910 and lockout 15,
without score) and the presentation-gated `kicker_lit == 1` award: +30,000 to
`bumper_value`, full-dword `number_text`, message 2455 and native effect-9
movement from counters 100–180, sound 14 at 105 and expiry at 181, without
direct score. Missing support, nonzero FB mode and no-presentation requests with
`kicker_lit == 1` are refused before mutation. (Later slices below add the other modes.)
S1a introduces game-scoped `Ep1GameState` for power/skill/mode state, timers,
`game_running` and the modulo-4 skill-lane RNG. The RNG advances once per frame
after `frame_timers` and before lockout/cooldown decrements; `new_game` increments
`game_running` with 16-bit wrap and does not invent mode/timer/RNG resets.
S1b added the drain and serve timing that S5c now uses by default. Its decoded five-empty threshold is evaluated every frame, including
an already-empty table. It serves at `(284,336)` with delay 7 (6 after the same-frame
plunger step), emits sound 5 at delay 2, then lamp 20=1, lamp 19=3 and the mode/timer
clears at delay 1, before the ball end described under S5c. One drained slot does not
end the ball while another remains active, a tested right-sink hold survives drain,
and the final ball retires served slots and suppresses later serves.
S2 implements the normal scanned left-hole and middle-F8 diverter paths. Left-hole
timer 55 writes sound 11, lamps 58/53/57/60, state 1 and 15 zero bytes before its
double decrement; timer-75 awards and eject boundaries are covered. Middle F8
(x=51..144) emits rate 22000 then sound 10, toggles state, writes lamps 60 then 57,
sets lockout 20 and writes new state 0→`0xC0`, new state 1→`0x01`. The 14 playfield
writes and independent graphics bit-reverse entry E6 are preflighted as one plan and
committed in order: first 11 pixels, outside byte, final 3 pixels. Raw offset 65263
is not aliased onto valid playfield byte `(303,203)`. Invalid targets/states/counts
or unavailable outside storage are refused before context, timer, pixel or cached
presentation mutation. `audio_rate` is diagnostic; the paired audio event submits
sample 10 at 22000 Hz once. Direct nonzero entry AH and original live graphics
reset/consumer behavior remain outside this boundary; the independent byte starts
at the documented initialization value `0x67` and is deliberately preserved across
port resets without claiming original reset parity. All older CLI hashes remain unchanged.
S3a/S3b add the physical-systems slice, completed by the S5a multiballs below. Right hole implements entry,
counters, hold/eject, level-0 initialization, complete/armed hints and ordinary awards
at levels 2/4/6, with live-DS message-table validation. Armed drop-bank completion clears `phys_armed` before the level test,
updates level/step/lamps and emits the effect-8 hint only below level 7. The 5→6,
6→7 and old-7 boundaries, abnormal target bytes and unsafe-level refusal are covered.
The acceptance sequence reaches 1,020,000 → 6,020,000 → 7,040,000 points, then
12,040,000 with the level-3 multiball. The
kernel displays effects 3/8; with `--legacy-dmd` both stay unsupported and preserve
the previous message/DS controls. Ordinary right-hole
persistence is simplified-port policy; the level>7 armed-drop refusal is an explicit
port safety policy, not claimed original behavior. Bounded F5 entry, countdown,
timer-35 and eject paths are implemented. **Timer-0 entry is allowed, including
with `--no-presentation`.** With `--legacy-dmd` or `--no-presentation`, a dispatch starting at 66 is
refused before decrement or presentation mutation, so a natural entry stops there;
timers 67–70 continue and 65 is the post-action 65→64 path. Earlier entry effects
persist and are not rolled back by the later refusal.

By default, the dispatch starting at 66 first proves the whole action on
copies of the live DS and dot-matrix kernel, then runs it once and ends at 64:
level 0 shows a two-line hint; levels 1 and up patch the step digit, light a lamp,
score the decoded table cell and show the amount; mode 2 scores 60,000,000 and
clears the mode. The
odd-looking level-6/7 step-16 cell (249,722,944) is scored raw, as the original code
does. Invalid steps, texts or pointers, which valid data and game state do not
produce, are refused with nothing changed.
S5a adds the multiballs, in every configuration. The right hole at levels 3 and 5
launches two balls up the plunger lane (mode 1); level 7 puts three in play (mode 2).
Both score the usual 5,000,000. A 30-second clock shows the target and the seconds left.
In mode 1 the left lane scores 15,000,000 and any drained ball ends the mode; in mode 2
the test hole scores 60,000,000 (not with `--legacy-dmd` or `--no-presentation`, which
still refuse that action). A ball of the game is lost only when the table is empty, and
the camera follows the active ball nearest the flippers.
S5b adds the F9 ramps. The right ramp links the computer and sets the I.Q. to 99; it then
scores I.Q. x 10,000, and every bumper hit announces the new I.Q. The left ramp checks one
objective per visit: basic IO (5,000,000), AI (10,000,000), AI2 (20,000,000), database
(35,000,000), then the android activation. A miss only shows the hint. AI and database
also start a 10-second virus (mode 4), flushed by the right ramp for 15,000,000; the
activation starts 30 seconds (mode 3) in which the left ramp scores 100,000,000. With
`--legacy-dmd`, scores are the same but the effect-8/11 messages are not shown.
S5c replaces the simplified loop by the original ball end. A drained ball is served again
at once; six frames later the table darkens and the bonus screen lists test holes
(400,000 each), power-ups (100,000), physical-system holes (200,000), ramps (60,000) and
left lanes (300,000), at most 99 of each. The bonus is added once per multiplier step and
the multiplier returns to 1. A ball that scored nothing is played again (TRY AGAIN); a tilt
loses the bonus and the ball. The next ball gets a random skill lane, and the screen stays
until the launch. After the third ball, PRESS ENTER waits about four seconds, for Enter or a
fresh plunger press (the original reads only Enter); the end screens of S6a follow. The panel
shows the ball and player numbers, and the start, launch and TILT messages appear.
`--legacy-ball-cycle` restores the earlier loop and its hashes, without lane rotation; `--legacy-dmd` and
`--no-presentation` imply it.
S6a adds games for two to four players, with `--players N` or, in the launcher, Left/Right
on the EP1 game line. After each ball the turn passes to the next player; the ball number
goes up once everyone has played. Each player has their own score, lamps and objectives,
and a ball played again stays with the same player. While the next ball waits to be launched, the bonus
screen gives way after a few seconds to SCORES, which names the next player, and the two
then alternate. Every game, one player included, now ends as the original does: GAME OVER for
about seven seconds or until a key, then SCORES until a key. The high-score prompt then asks each
player whose score qualifies. Several players need the original ball cycle, so `--players`
above 1 is refused with `--legacy-ball-cycle`, `--legacy-dmd` and `--no-presentation`.

```powershell
.\build\Release\epic-pinball.exe --data data --table 1 --game --players 2
```

S6b adds the original pause and quit screens. P stops everything, music excepted, and
puts a banner in the panel; any key resumes. Escape or Q shows QUIT? [Y/N]: N goes on
exactly where the game stopped, Y darkens the table and leaves. As in the original, the
scores of an abandoned game still count: the high-score prompt opens if one qualifies.
Also from the original, B in the quit screen adds a ball. On a controller, Back pauses,
Start asks, A means yes and B no. These screens belong to the original ball cycle: with
`--legacy-ball-cycle`, `--legacy-dmd` or `--no-presentation`, Escape still leaves at once,
as it does after game over.
S7a completes the EP1 program around the rules. A windowed game starts like the original:
the table fades in and scrolls down (`--no-intro` skips it), hints alternate until the first
launch, and the window is the original's 320x240, 221 table rows over 19 rows of panel. Up
and Down look around while the ball waits. Enter (left stick on a controller) hides the
panel, M switches the music, S the sounds, and T sets how fast the view follows the ball:
S)low, F)ast or I)nstant. `--balls 1..9` and `--gravity -1..1` are the options of the
original menu. `--demo` lets the table play by itself until a key is pressed; no score is
kept. Scripted runs only show the introduction with `--intro`, and `--window` makes
`--snapshot` save the 320x240 window instead of the full table.
S8 to S14 add the rules of EP2 to EP8 (`--table 2` to `--table 8` with `--game`), with
their messages, sounds, bonus, change of ball and of player, and end screens. They share
`src/game/table_rules.*`; each table has its own `src/game/epN_rules.*`. The bugs found in
the original are kept and listed in `docs/BUGS_ORIGINAUX.md`. The modes `--legacy-*` and
`--no-presentation` exist for EP1 only.
S15 adds EP11 and what the five later tables share: a 30-row dot panel at the bottom of the
screen, with coloured dots and three fonts, which holds the scores as well as the messages
(`src/game/panel_dmd.*`, `src/game/panel_rules.*`). S16 adds EP12 and EP13, which share most
of their rules (`src/game/bumper_value_rules.*`). S17 adds EP9 and EP10: every table now has
its own rules. S18 adds the original menu and its help viewer (`src/ui`), described above.
Raw storage follows a conservative port policy of **1350 total uint16 words including
three guards, with atomic refusal at 1351**; it is not an original capacity limit.
The AL=1/AL=3 runners and the instruction-semantics validator stay test-only: they
serve as independent oracles for the kernel and are absent from binaries and package.

Current validation is **58/58 CTest Release**, **37/37 CTest without SDL**, and
**32/32 Python**, plus **147/147 physics**, **125/125 play**, **14/14 audio**,
**17/17 semantic**, **28/28 AL=1**, **24/24 AL=3** and **20/20 kernel** tests. The
physics, play and kernel suites also pass in Debug. The real-data semantic, AL=1,
AL=3 and kernel tests pass and return skip **77** when legal data is absent.
Headless presentation is 320×420 with a 20-row strip; interactive camera is
320×260.

For legacy scenarios outside the bounded F5 path, `--no-presentation` restores
the exact M3a path and hashes. Bounded F5 timer-0 entry also works without
presentation; timer-65 awards/hints are refused there. Other handlers, complex DMD
effects remain unimplemented. At game over, a
qualifying score opens the custom three-letter prompt and then shows its saved
rank; this additive M5a UI does not alter headless traces or snapshots.

Score a top-lane skill shot headlessly:

```powershell
.\build\Release\epic-physics.exe --data data --table 1 --game --frames 1 --scenario scenarios/ep1-fa-top-lanes.json --trace "$env:TEMP\ep1-fa.jsonl" --snapshot "$env:TEMP\ep1-fa.bmp"
```

This awards **2,050,000** points (2,000,000 skill shot + 50,000 rollover) with
two score refreshes. `scenarios/ep1-f0-ramp-enter.json` and
`scenarios/ep1-f1-ramp-exit.json` test layer and extra-gravity transitions.

## SFX audio

Interactive `--game` submits the documented diagnostic sound events to the
four-voice SFX mixer. Use `--mute` (or `--no-audio`) to disable audio completely.
`--play` remains silent unless explicit events are produced.

Render deterministic offline WAV instead of opening an audio device:

```powershell
.\build\Release\epic-physics.exe --data data --table 1 --game --frames 1 --scenario scenarios/ep1-fa-top-lanes.json --trace "$env:TEMP\ep1-fa.jsonl" --snapshot "$env:TEMP\ep1-fa.bmp" --wav "$env:TEMP\ep1-fa.wav"
.\build\Release\epic-physics.exe --data data --table 1 --game --frames 20 --scenario scenarios/ep1-multiple-sfx-events.json --trace "$env:TEMP\ep1-multi.jsonl" --snapshot "$env:TEMP\ep1-multi.bmp" --wav "$env:TEMP\ep1-multi.wav"
```

The first writes 801 stereo PCM16 frames at 48 kHz: music only, since a sound
requested in its single frame would be heard in the next one. The second writes
16,017 frames with two sounds. EP1 follows the original's one-sound queue, live rate
and rate sweeps, reconstructed from static analysis; trace `audio*` records are the
handlers' requests, not the sounds played. Pan and master/SFX balance are estimates.

Offline and real-time PSM music use libopenmpt 0.8.11. `--wav` includes table
music by default; add `--no-music` for SFX-only WAVs.
All 14 modules pass metadata, nonzero render, infinite repeat and pause/resume
checks. Real-time dummy callbacks also pass, but no listening test, physical
console trial, glitch-free guarantee or original-MASI fidelity claim is made.

## EP1 headless physics sandbox

Run the versioned 120-frame input scenario (60 frames of plunger, release,
then flipper sequences):

```powershell
.\build\Release\epic-physics.exe --data data --table 1 --frames 120 --scenario scenarios/ep1-plunger-flippers.json --trace "$env:TEMP\ep1-physics.jsonl" --snapshot "$env:TEMP\ep1-physics.bmp"
```

The scenario contains synthetic inputs only. The command writes 360 JSONL
step records and a WIP 320×400 BMP outside `data/`. Repeating it must produce
byte-identical traces. This is **PHYSICS SANDBOX/WIP**, not a playable table:
EP1 only, no sensors, scoring, table rules or complete VGA presentation.

For EP2's layer-1 serve and plunger:

```powershell
.\build\Release\epic-physics.exe --data data --table 2 --frames 240 --scenario scenarios/ep2-serve-layer1-plunge.json --trace "$env:TEMP\ep2-physics.jsonl" --snapshot "$env:TEMP\ep2-physics.bmp"
```

This writes 720 step records. EP2 still excludes `sensors.sprite_mask` and all
table rules.

For EP13's limited gravity/plunger/collision/outline scope:

```powershell
.\build\Release\epic-physics.exe --data data --table 13 --frames 46 --scenario scenarios/ep13-limited-parity.json --trace "$env:TEMP\ep13-physics.jsonl" --snapshot "$env:TEMP\ep13-physics.bmp"
```

This writes 138 step records. EP13 still excludes `sensors.lockout_per_ball`,
all table rules and the documented unreachable gate/override branches.

## Inspect all table data and capabilities

```powershell
.\build\Release\epic-physics.exe --data data --check-tables
.\build\Release\epic-physics.exe --data data --inspect-table 13
```

The first command validates the data loaders for all 13 supported executables.
`ep1_validated` marks only EP1's bounded sandbox. `data_only` means that a
table can be inspected but not simulated: its missing capabilities are listed
explicitly instead of substituting EP1 behavior. EP3..EP6 and EP8..EP12 remain
in that category; EP7 has only the separate explicit M2f headless flat-wall
scope described above. Inspection is not a claim of physics or rules fidelity.

## Building from source

Requirements: CMake 3.21+, a C++20 compiler (Visual Studio 2022 or GCC 11+),
and Python 3.12 for repository tests. SDL2 is needed only for graphical
targets; core/data tools can be built without it.

```sh
python -m pip install -r tools/requirements-analysis.txt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests -p "test_*.py" -v
```

Windows generator:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
```

Synthetic tests need no game data. Tests using original files run only when
`EPIC_PINBALL_DATA` or the local ignored `data/` directory is present; CI skips
them cleanly. Run them locally before committing when you have a legal copy.

## PortMaster WIP

The package tooling targets AArch64 Linux with Zig 0.16.0, glibc 2.28 maximum
and SDL 2.0.12 headers. The firmware supplies SDL2; the link-only stub is never
packaged.

```sh
python -m pip install -r tools/requirements-portmaster.txt
python tools/portmaster/build.py --version 0.1.0
python tools/portmaster/package.py --allow-wip
python tests/test_portmaster.py
```

The historical M3f cross-build, ELF inspection and reproducible package passed
locally: 1,654,948 bytes, 27 files + 4 directories and all 13 planned license
files, with SHA-256
`6c4d3cf3a46cf690e0dca93e361241701ef76a535e906f2a0a7169ea630c56be`. It predates
M3g/M3h/M3i/M3j/M3k and is not the current source package.

The historical M3h cross-build, ELF inspection and four consecutive reproducible
packages passed locally: **1,656,086 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`0b6974dfd0a03c92e31c06978947efa431ad1a01ca0444144bcde02ae73ce337`. It predates
M3i and is not the current source package.

The historical M3i cross-build, ELF inspection and consecutive reproducible
packages passed locally: **1,656,533 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`65d76b259bad9a2d812057dd9f45ffec1a3fad5b6db27b72bd657155bc25b9e0`. It predates
M3j and is not the current source package.

The historical M3j cross-build, ELF inspection and consecutive reproducible
packages passed locally: **1,657,254 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`60c2e6fcb8c2dd01a832cf1cdeb2954b970c833f073fa828a4ba1931e5464a29`. It predates
M3k and is not the current source package.

The historical M3k cross-build, ELF inspection and consecutive reproducible
packages passed locally: **1,659,878 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`b3046cc9b682c0ce834531fabb89ba8f6e1f21bf81d7122baf1d076e7e2331d6`. It predates
S1a/S1b and is not the current source package.

The historical S1a/S1b cross-build, ELF inspection and two consecutive reproducible
packages passed locally: **1,660,484 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`4bdc05dd3c213129fc910126f6377889ad72c0c22391366867e7261c673ebfba`. It predates
S2 and is not the current source package.

The historical S2 cross-build, ELF inspection and two consecutive reproducible
packages passed locally: **1,661,818 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`12056ec638818c8a45fe3bd2fb8eaf1e3dfad8b10b017bc7da1a755d09685276`. It predates
S3a/S3b and is not the current source package.

The historical S3a/S3b cross-build, ELF inspection and two consecutive reproducible
packages passed locally: **1,664,339 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`bc161ac7f8a18b38516412f4e8eb717ea5074ad054f7008d66d69d726097cc6e`. It predates
the additive DMD data-only decoder and is not the current source package.

The historical DMD data-only cross-build, ELF inspection and two consecutive reproducible
packages passed locally: **1,666,533 bytes**, 27 files + 4 directories and all
13 planned license files, with SHA-256
`87e05328d31a57061c55737963bf71a1b3f54349ed9f707a4db88bfb4b0a7935`. It predates
bounded F5 and the test-only semantic validator.

The historical bounded-F5/test-only-validator cross-build, ELF inspection and two
consecutive reproducible packages passed locally: **1,666,914 bytes**, 27 files +
4 directories and all 13 planned license files, with SHA-256
`5f10b267ca6406b8c38e7f592005c872bba81882b34319137cc91c68f5dabe62`.
It predates the strict AL=1/AL=3 runners and persistent TextRef infrastructure.
This package adds bounded F5 entry/timer-35/eject only; timer-65 awards/hints
remain refused and the semantic decoder is absent.
See `tools/portmaster/port/README.md`. The package is explicitly experimental:
no full console trial has been reported, and no official PortMaster acceptance
is claimed. Its cover and screenshot are captures of the port; see
`THIRD_PARTY_NOTICES.md`.

The historical S4b1 cross-build and ELF inspection passed. `epic-pinball` was
**2,840,632 bytes**, SHA-256
`b9282aa735ae2eea6f0f71d52cb7d4fda91f5ec059e2a35280d54d9072904c87`,
stripped with empty RPATH/RUNPATH and maximum glibc **2.27**. `epic-data` is
**531,304 bytes**, SHA-256
`91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`,
with maximum glibc **2.17**. Two consecutive packages were byte-identical:
**1,667,903 bytes**, 27 files + 4 directories and all 13 planned license files,
SHA-256 `138ee475fbfe99b5c245f2a47045dbef2cdc0252767026c95f02cbc6a0966bac`.
It predates the strict dot-matrix kernel.

The current S7a cross-build and ELF inspection passed. `epic-pinball` is
**2,902,536 bytes**, SHA-256
`aed48f3e83b02c79f46a7e9d36e3d8f58e23a57b9abf42bdc490807016c6f624`,
stripped with empty RPATH/RUNPATH and maximum glibc **2.27**; `epic-data` is
unchanged. Two consecutive packages were byte-identical: **1,698,389 bytes**,
27 files + 4 directories and all 13 planned license files, SHA-256
`7f5d4ad6c67a58c456d62ccead3d537fc00d1fc0c4cee4af3b05108e681a46b6`.
No strict AL=1/AL=3 runner, semantic-validator, commercial-data or stub entries are
present. This remains an experimental WIP package: no QEMU, AArch64 execution,
physical-console trial or official PortMaster acceptance is claimed.

## Documentation

- `CONTEXT_PORTAGE.md`: reusable expectations shared by the maintainer's ports,
  with majority baseline, options, anti-patterns and a next-project prompt template;
- `docs/DEVELOPPEMENT.md`: architecture, build options and implementation order;
- `docs/FORMATS.md`: DOS MZ, PCX, playfield, sprites, collision, physics and audio;
- `docs/AUDIO.md`: SFX/PSM mixer plan, libopenmpt proof and validation requirements;
- `docs/RECONSTRUCTION.md`: REA method, actual evidence and validation policy;
- `docs/REFERENCE.md`: exhaustive audit of all 52 reference-history commits;
- `docs/VALIDATION.md`: actual commands, results and remaining unknowns;
- `docs/BUGS_ORIGINAUX.md`: bugs of the original game that the port keeps (in French);
- `docs/RELEASING.md`: artifact and release contract;
- `tools/analysis/README.md`: reproducible read-only REA inspections.

## Versioning and contribution

Versions are calculated from Conventional Commits: `fix`/`perf`/`revert`
increment the patch version; `feat` and breaking changes increment the minor
version before 1.0. The maintainer works directly on `master` with small green
commits. See `CONTRIBUTING.md`; commit and push only when requested.

## License and rights

New code and documentation are released under **GNU GPL v3 or later**; see
`LICENSE` and `THIRD_PARTY_NOTICES.md`. This license covers the project only.
*Epic Pinball* and its executables, artwork, music, sounds, tables, text and
rules remain the property of their respective rights holders. This unofficial
project is not affiliated with or endorsed by Epic Games, Digital Extremes,
Epic MegaGames or GOG.
