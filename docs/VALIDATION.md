# Validation report

This file records evidence, not aspirations. “Passed” below refers only to the
named command on the development machine (Windows x64, December 28–29, 2026).
It does not imply that the game is playable.

## REA / Ghidra

- `rea doctor --provider ghidra --json`: provider healthy with REA 7.1.0,
  Node 24.22.1, Ghidra 12.2 and Temurin JDK 25.0.5.1.
- `tools/rea.py doctor` with the same environment: architecture, Node,
  Ghidra, Java and full JDK checks all passed.
- REA `inspect` on the supplied EP1.EXE: DOS MZ/x86 recognized; expected
  SHA-256; 8 segments, 56 procedures and 133 strings.
- REA entry search: `entry` at linear `0x42230`.
- REA instructions and decompile at `0x43954`: both completed; the physics
  facts retained in `docs/RECONSTRUCTION.md` were checked against the
  instruction listing.

Complete reports remain outside Git. No DOS executable was run.

## Independent static extraction cross-check

The GPL reference extractors were run against all thirteen supplied tables in
a temporary workspace. They located every playfield and palette, decoded the
collision data and sprites, exported the physics parameter blocks and lifted
rule graphs. EP1..7 and EP9..13 reported no engine-data fallbacks; EP8 kept
its documented plunger/serve/nudge overrides. Some rule graphs still contain
unsupported operations, detailed in the local reports.

These are reference-tool results used as oracles, not tests of the new C++
implementation and not assets committed to this repository.

## Native format foundation

Configured and built with Visual Studio 17 2022, x64, Release, without build
warnings. `ctest --test-dir build -C Release --output-on-failure` passed **2/2
CTest entries**:

- `epic.unit`: **17/17 synthetic tests**;
- `epic.real_data`: **28/28 real-data checks** — one launcher, 13 tables and
  14 SFX/PSM pairs. The optional local oracle comparison also passed 2/2.

`build/Release/epic-data.exe --check-data data` returned **0** and recognized
PINBALL.EXE plus all 13 supported table hashes. It decoded every 128,000-byte
playfield and 768-byte palette exactly against the local oracle, all 13 PCX
previews, the sprite/font structures and all 14 SFX/PSM containers. EP8 used
palette offset `0x5138`, exposed five ball variants and reported its missing
plunger signature as expected. `--table 1 --info data` identified `ANDROID`.

These results cover formats only. They do not demonstrate rendering, physics,
rules, audio playback or gameplay.

## M1 static SDL viewer — integrated result

The integrated Release build was replayed successfully. CTest now passes
**5/5 entries**: `epic.unit`, `epic.real_data`, `epic.viewer_real_data`,
`epic.sdl_pixel` and `epic.sdl_smoke`. The detailed synthetic suite reports
27/27 tests; all 13 real playfields, palettes, PCX previews and ID names pass,
as do 13/13 two-frame SDL-dummy smoke runs.

`epic-pinball --version` reports `epic-pinball VIEWER/WIP 0.1.0`. Headless
captures were produced outside the repository for EP1 (320×240 and 640×800),
the 640×480 selector and EP13 at the bottom camera (640×480). BMP signatures,
sizes and visual content were checked; the EP1 preview matches the original
PCX, including its red information panel. Invalid table/argument values and a
capture inside `data/` return 2; `--saves` creates nothing.

This validates the static viewer and software rendering with SDL's dummy
driver. It does not validate an interactive human window session, a physical
controller, physics, rules, scoring, launcher or audio playback.

### Missing-data regression

A separate `build-skip` configured with `EPIC_TEST_DATA_DIR` pointing to a
placeholder-only directory produced one passing synthetic test and **two
real-data skips** (exit 77), with CTest returning success. Pointing
`EPIC_PINBALL_DATA` explicitly at that incomplete directory still returns 1
for both real-data executables, as intended. The full local data suite still
passes after the change.

## M2a EP1 headless physics sandbox

The integrated Release build passes **7/7 CTest entries**: the five M1 tests,
`epic.physics_unit` (20/20 synthetic tests) and `epic.physics_real_data`.
With `EPIC_PINBALL_ORACLE_DIR` pointed at the local analysis oracle, all four
physics-oracle groups pass: loader/constants, `engine.json`, `collision.json`
and `collision_idx.npy`, the documented `flat_wall_hit` contact (`k=25`), and
scenario repeatability. The complete 128,000-byte EP1 collision buffer,
probe/normal/push-out tables, flipper outlines, ball pixels and initial slots
match the oracle. No oracle file was copied into the repository.

The versioned `scenarios/ep1-plunger-flippers.json` scenario was run twice via
`epic-physics`. Both runs produced **120 frames / 360 steps**, 338,885-byte
JSONL traces with identical SHA-256
`2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66`.
Observed maximum plunger charge was 708; there were 38 colliding steps, zero
divide faults and zero loop-guard trips. The 320×400 WIP BMP was validated.
A placeholder build skips the real physics test with 77; an explicitly
incomplete path returns 1.

Scope is strictly **EP1 PHYSICS SANDBOX/WIP**: no sensors, scoring, lamps,
messages, table modes or sensor-driven ramps/gates. Ball-ball is limited to
reference pairs (0,1), (0,2), (1,2). The 10,000-iteration guard and divide
fault handling are port protections, not original CPU behavior. Gravity phase
is fixed before step 0. No complete static JSONL trace was available, so this
is not a claim of trace equality with the original executable. No original
EXE, Unicorn, DOSBox or MiniX86 backend was run.

## M2b EP1 interactive sandbox integration

The integrated build passes **10/10 CTest entries**, adding `epic.play_unit`,
`epic.play_parity` and `epic.play_sdl_smoke` to the seven earlier tests. The
SDL dummy play smoke presents two frames with the software renderer. Headless
parity also passes with intentionally invalid SDL drivers, confirming that no
window or SDL device is initialized.

Using `scenarios/ep1-plunger-flippers.json`, `epic-pinball --play --headless`
and `epic-physics` produce byte-identical 338,885-byte traces with SHA-256
`2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66`, and
byte-identical BMP snapshots. The interactive loop uses exact 2997/50 Hz
(59.94 Hz), at most 100 ms/5 frames of catch-up, one held `FrameInput` for all
three steps, and ball-follow camera clamped to 0..160 with quarter-distance
easing and a one-pixel minimum step.

Keyboard/controller mappings, focus-loss input clearing and pause, reset and
selector transitions are covered by automated tests. The renderer explicitly
uses the current collision buffer plus flipper sprites and occluded ball; it is
not the complete VGA renderer. No prolonged human visual session or physical
controller test has been performed, and no table rules were added.

## M2c data loaders and capability matrix for all 13 tables

The integrated build retains **10/10 passing CTest entries**. The physics
synthetic suite now has 23/23 cases, and the real-data suite validates all
13 loaders against local oracles, including exact 128,000-byte collision
buffers, common tables, parameters, LUTs, flippers, ball pixels and provenance.
`epic-physics --data data --check-tables` reports **`checked=13 failures=0`**.
`--inspect-table N` reports metadata without constructing a simulation.

Only EP1 remains `ep1_validated`; EP2–EP13 are explicitly `data_only`.
Scenario construction on those tables refuses to run and names the missing
capabilities. EP8 additionally reports unavailable plunger/serve/nudge-lane
data instead of inheriting EP1 values. This validates data extraction, not
dynamic behavior. EP1's 120-frame trace remains byte-identical with SHA-256
`2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66`.

The new bounded 16-bit decoder and symbolic classifier also cross-compiled for
AArch64. ELF inspection passed (`epic-pinball` 782,024 bytes, SDL/system
libraries only, empty RPATH, stripped, maximum glibc 2.17). A missing-field
initializer warning in `SymState` was made explicit afterward and requires a
final rebuild.

## M2d EP2 bounded sandbox

The integrated build passes **14/14 CTest entries**, including EP2 static
scenarios, play parity, SDL smoke and refusal tests. Direct physics checks pass
38/38 cases. Six external static scenarios pass: `serve_layer1_plunge` (720
records), `plunger_launch_layer1` (510), `multiball_drain_transfer` (360),
`slingshot_kick_const` (534), `bumper_hit_cooling` (300) and
`bumper_hit_tilted` (567).

Validated behavior includes layer-1 serve and plunger without EP1's layer
guard; all documented drain-transfer branches and the real DS `0x0171` clear;
`active_max=208`, unsigned x/y windows, cooling versus contact-on-fire,
layer-0/tilt behavior, and kick constant 6 at unsigned `y>=200` even with
`params.kicker=3`. Auxiliary rule storage is bounded and included in traces.

For the versioned `scenarios/ep2-serve-layer1-plunge.json` scenario (adapted
from the GPL static reference), both CLIs produce identical 744,487-byte traces with
SHA-256 `1c9d1b4eb5583cd1f52ae0dbd21125682860707d5a8a8e8289f85bd05e8366b9`
and identical 384,054-byte snapshots with SHA-256
`0bf42807522deaf62970e05eb79879d3e7797f314e41278e0051b0ffd153057c`.
Each run has 240 frames/720 steps, zero divide faults and zero loop guards.
EP1's trace and snapshot remain strictly at their pre-M2d hashes.

EP2 is `sandbox_validated` with `validated_table=2`, not complete or faithful as
a whole. `sensors.sprite_mask`, every table rule, scoring, lamps, messages,
audio and multiball rules remain unimplemented. Ball-ball remains limited to
(0,1), (0,2), (1,2), and the renderer is not complete VGA.

## M2e EP13 limited sandbox

The integrated build passes **19/19 CTest entries**, including EP13 real-data,
static scenarios, play parity, SDL smoke and refusal tests. Validated behavior
includes gravity only on slots 0..2 while all five slots retain
integration/collision, auxiliary add/sub terms with 16-bit wrap and documented
decay, exact plunger saturation at 800 (EP1/EP2 remain 708), collision boundary
381 versus drain 399, and two-row flipper outline write/erase with duplicate
offsets deduplicated.

Static range proofs show the kick override is unreachable (maximum active pixel
`y=344 < 360`) and lower flipper contacts (`y>=339`) are above the side/top
thresholds 300/310. These branches are not marked as dynamically validated.

The versioned `scenarios/ep13-limited-parity.json` has exactly 46 inputs. Both
CLIs produce identical 171,586-byte traces with SHA-256
`9ecb7e255c814fc673f2712addaf553bc8b7753b1700b88cb8dd73ff2aa20384` and
identical snapshots with SHA-256
`d1efbfa5f6efd6bb2404f9308012aa9bcec9c27c5a5f7cf60e3955b5131fa8db`:
46 frames/138 steps, zero divide faults and zero loop guards. EP1 and EP2
baseline hashes are unchanged. Four additional static EP13 scenarios pass.

EP13 remains limited: `sensors.lockout_per_ball`, all sensor dispatch/table
rules, side/top gates and upper-kick/kick override branches, cooldown-before-
tilt and other main-loop effects are unimplemented. Ball-ball remains limited
to (0,1), (0,2), (1,2).

## M2f EP7 headless flat-wall-only sandbox

EP7 metadata is decoded from the user's EXE without executing it. Real-data
inspection confirms five gravity slots, no extra decay or gravity terms,
collision limit 384, drain 399, standard five-slot drain metadata, layer-0
serve marker and the plunger lane-layer signature. Required instruction
provenance includes `gravity.slots.cs=0x117a`, `drain.slots.cs=0x9be`,
`drain.serve_when_empty.cs=0x9ff`, `serve.cs=0xa04` and
`plunger.lane.cs=0xa3d`. Empty `loaded_data` is refused: EP7 has no legacy
fixture path and numeric defaults cannot substitute for provenance.

Execution requires both the exact `ep7_flat_wall_scope` capability and the
explicit `ClassicPhysics::ExecutionScope::flat_wall_only` opt-in. Default
construction refuses EP7, and the opt-in is refused for every other table.
The native policy additionally requires an explicit scenario, one active
layer-0 slot-0 ball, zero inputs/timers/pokes/parameter overrides,
`on_drain="stop"` and `serve_on_empty=false`. Only integration, gravity and
plain `empty`/`wall` probe/push-out/reflection run. Serve, drain processing,
plunger, additional balls, active/conditional/flipper pixels, ball-ball,
nudge/tilt, sensors, rules, snapshot and WAV are refused. DS
`50EE`/`50F0`/`50F6` are not modeled, poked, cleared or reported as zero.
Interactive launcher and `--play` remain EP1/EP2/EP13 only; static Viewer
remains available for all 13 tables.

Independent reviews led to explicit guards for empty fixtures, parameter and
response-limit overrides, public flipper updates, auxiliary rule storage and
signed/unsigned drain handling. Public `flipper_update()` now refuses EP7
before redraw; reset and validated steps use a separate internal helper.
Drain termination is a state, not an exception: the crossing record is written
once, then frame/native loops stop without drain or serve behavior. Native
pre-checks use `bits16(y)` only for EP7, preserving the signed comparison on
other tables, and `executed_frames` advances only when a step actually ran.
Missing `EP7.EXE`, `EP7.DAT` or `ID7.DAT` returns skip 77. Final focused review
reported no remaining blocker in this scope.

The versioned two-frame scenario produces exactly six records. Records 0–4
have no contact; record 5 is frame 1 step 2 with `collided=true`, `k=25`,
`k_all=[25,25,25]`, zero kick, zero flipper contact, layer 0, active 1,
rest flippers 9 and zero divide/loop-guard/ball-ball counters. Two in-process
runs and two native CLI runs are byte-identical. Drain boundaries at y=398,
393 and 388 stop cleanly after 1, 2 and 3 records respectively; y=399 and y=-1
stop with `frames=0 steps=0` and no records. Ten out-of-scope process requests
are refused without producing trace/snapshot/WAV outputs.

Port-only regression hashes, **not original-execution goldens**:

- normalized LF, used by the in-process string and portable native check:
  `e2e982293e9b36700061d634e246b4f75c1e37dbccd222c495f767099f3f285b`;
- raw Windows CLI file using CRLF:
  `dffe7d4aa4d01092ebf5fa51bcba18589d628ed5de96e815853ee858215f2871`.

The six JSON records are identical after newline normalization; the raw hash
difference is solely Windows text-mode CRLF versus LF. Current results are
**63/63 synthetic physics tests**, **30/30 CTest**, **32/32 Python tests**, and
**3/3 headless CTest targets in an `EPIC_BUILD_SDL=OFF` MSVC build**. Existing
EP1/EP2/EP13 trace and snapshot goldens remain unchanged. No original EXE,
Unicorn harness, QEMU, AArch64 execution or physical console was run, and no
complete EP7 drain/serve/plunger/sensor/rule fidelity is claimed.

## M3a EP1 sensors, ramps and scoring

The integrated build passes **22/22 CTest entries**, preserving all 19 earlier
tests and adding EP1 game parity, SDL smoke and refusals. Detailed suites pass
56/56 physics tests and 10/10 play tests. EP2 and EP13 `--game` are refused.

The rules-off path is unchanged: EP1 `2a49fe…`, EP2 `1c9d1b…` and EP13
`9ecb7e…` baselines remain exact. The EP1 game path implements a 15×14
(210-pixel) scan with occlusion LUTs, local lockout, global event cooldown,
tilt/layer filters and `always_fires=0xFE` (which ignores lockout but not
cooldown). F0 sets layer 1, extra gravity 13 and lockout 1; F1 returns to layer
0/extra gravity 0 and applies the documented unsigned-y writeback. Extra
gravity decays once per frame before gravity (real F0 check: 13 → 12).

Semantic scoring includes pop bumpers 10,000 and slingshots 5,000; F6 centre
500,000 at timer 45 and 10,000,000 at power level ≥10; F8 left million awards;
and FA top-lane rollovers/skill shot. The real FA scenario awards **2,050,000**
(2,000,000 skill + 50,000 rollover) with two refreshes. Big digits are 12×17,
ten cells with leading blanks and a final zero. A simplified three-ball loop
preserves score between balls and resets on new game; it is not the original
bonus sequence.

Versioned scenario results, identical between both CLIs:

| Scenario | Trace SHA-256 | Snapshot SHA-256 |
| --- | --- | --- |
| FA | `d09522d0f97c885d487666b4754dd56067ea502e8f3b6c4a56bac006d1c6ccbc` | `017f696279e1496c08be45d94308e21d9125fbff3bc6f10bd84d0ba649419801` |
| F0 | `7c05e44961371ed07f229af79e63358db3a33021af8a1963d96953e56a989e9d` | `51c587d426099de73089c4d7e93fb6f79a4c2e622afd7ac9597ea2fd99a48817` |
| F1 | `0f827e9dfe90330394e66f29b6146846dc0e4597999ad6cb943f12935f7a84c9` | `0a818abace6e1dda1e05955f55cfcaf17b2398d1e448e136dc712edacbd0dc9a` |

These are documented invariants, not proof of original execution. Drop targets
F2/F3/F4, test hole F5, right sink F6/F7, awards F9/FB, other F8 branches,
diverter pixel edits, full bumper/IQ progression, bonus/payout/multiball/modes,
extra balls, player changes, persistent high scores, lamps/messages and audio
remain unimplemented or simplified as documented.

## M3b EP1 partial lamps and dot-matrix presentation

The integrated build retains **22/22 passing CTest entries**, with 20/20 play
tests and 56/56 physics tests. FA/F0/F1 traces and BMPs are identical between
CLIs, and `--no-presentation` restores the exact M3a hashes. Physics-only
baselines are unchanged. EP2 and EP13 `--game` remain refused.

Lamp mappings are limited to M3a handlers: pop bumper slots 0/1, slingshot slots
50/51, FA top lanes 2..5, F6 centre 53 and power levels 32..41, and F8 left
58/53/57/60. Raw states implement 0 off, 1/2 draw once then 5/6 steady and 3/4
blink, with pending draws before the EXE phase/order table and three visits per
frame. `lamp_writes` records handler writes separately from `lamp_draws`.
Overlays are opaque A/B records with reset/rest and flipper/ball preservation;
no semantic mapping is invented for other slots.

Messages use runtime EXE/DS bytes, not embedded text: FA skill `DS 1076`,
AX `0x0001`, DI `1600`; FA set `DS 1605`, AX `0x0101`, DI `3200` with live
multiplier; F6 power `DS 1513` and full power `DS 1522`, AX `0x0101`, DI `640`;
F8 millions `DS 1192`, AX `0x0001`, DI `640` with live count. DotText implements
font5/font8 advances 11/16, two-pixel rows, vertical stride `0x280`, bounded
31-byte scan (at most 30 accepted characters), width limits and lowercase fold.
Only static AL=1 is presented; other effects are rejected. EP1 decoded timing
is end 200/fade 62; the real FA message has serial 1, counter 2, renderFrames 1
and framesRemaining 259.

New M3b hashes, identical between CLIs:

| Scenario | Trace SHA-256 | Snapshot SHA-256 |
| --- | --- | --- |
| FA | `608a976624e77a507767e9d5dce029fb73377474056993329850ad18a93fb1e7` | `fec326e5f56b6b2cb70a183ae11bada6f05c43773450701eac86af688f3c2d13` |
| F0 | `55ec1e657bc1b7b33e7db4b20982ab86b5791370871335fe25f3e29d05c33a17` | `262d17eca0baffda9d1762e6f3dca2b275c41b902a51721c5591d15b29d07b8b` |
| F1 | `f3a0cdb969a4193c44752fc8f8a142a1fe35b7b54c8f509d49629d231d38a9bf` | `1984e3d5c4b7a50b920da0ee6d8916c07460f87ffe3432254a2b91a65c5a1967` |

Snapshots are 320×420 with a 20-row WIP strip; interactive camera is 320×260.
The image was visually checked for “SKILL SHOT” and the 2,050,000 score.
Complex scroll/fade/DMD effects, other handlers, full idle/attract/game-over,
palette fades, original split-screen VGA and audio remain unimplemented.

## M3c EP1 base drop-target bank

M3c implements only the `phys_armed != 1` F2/F3/F4 base path. It does not
implement right-hole arming, physical-level progression, the armed AL=8 message,
or the F9 consumers of `req_ai`/`req_activate`. Those objective bits are recorded
as player state and F9 remains explicitly unsupported; no progression is claimed.

The reconstructed sequence matches the static handler evidence:

- an already-down target only sets lockout 1 and emits no score/audio/lamp event;
- a new incomplete target writes lamps `29+i=2`, then `26+i=2`, scores 10,000,
  and shares the refresh/sound-1/lockout-15 tail;
- the completing target first writes its own activation lamps, then resets all
  three targets with `29+i=1` and `26+i=3`. It scores 1,000,000, **not** an
  additional 10,000, increments the 16-bit bank counter, records objective bits,
  and starts sweep 9/0 before the common tail;
- F2→F3→F4 therefore scores **10,000 → 20,000 → 1,020,000**. A second bank,
  completed out of order, brings the total to **2,040,000** and raises the sweep
  from 4,000 to 5,000 Hz. The rate caps at 33,000 Hz from count 30 onward.

Direct tests verify exact event order, lamp states, repeat-hit suppression,
out-of-order completion, tilt/layer refusal, and player-state persistence across
`ball_lost` with reset on `new_game`. A completed bank and its objective bits
also survive a drain. The actual 16-bit boundary is exercised through 65,536
complete banks: the counter wraps to zero and the rate returns to 3,000 Hz.
After objective bits are set, F9 is still refused with `EP1.ramp_awards` and
leaves score and objective state unchanged. An independent static review found
no blocker in this scope.

The new tests failed before implementation (**56/59 physics and 30/31 play**),
then passed after it: **59/59 physics**, **31/31 play**, **29/29 CTest**, and
**31/31 Python**. One synthetic scan assertion was corrected to read events from
`StepReport`, where `collect_rule_events()` transfers them, rather than from the
now-empty runtime queue.

Real EP1 data scenarios at `(49,214)`, `(49,230)` and `(49,245)` each produce
10,000 points, one refresh, 11 candidates, one dispatch, one handled sensor and
lockout 15. Repeated native/`epic-pinball` CLI traces and BMPs are identical,
including muted runs. The following M3B-schema hashes are now pinned by the
integration test; M3A/M3B trace labels remain unchanged for compatibility:

| Scenario | Trace SHA-256 | Snapshot SHA-256 |
| --- | --- | --- |
| F2 | `ce442e7dde4416ac729f3aa7addf3ae0627b5266d9790caecb9247a9a3611f4b` | `a98288835f697779c7c7fa7b7d4b451c5c7dbbd698546a553fa0e1691b000a84` |
| F3 | `e4040205b2edfae2ecf1ef676edeeffaafe9d747e782909b6b337224dbcf9971` | `dcb677ffcad9520ea4ce875426be5dc8630546d3800d2ecfe7e8e4fc98cada34` |
| F4 | `e810c08ac58a8900cbd1352f692d93fa4729331b775aacdb2a5bdd29af041f53` | `ef31da4a95389e3791563caac89799191ed3737a1ed3e45f969c6cbcfe9f62f1` |

Existing FA/F0/F1 trace and snapshot hashes are unchanged. These are documented
invariants of the semantic C++ implementation, not comparisons with or proof of
original executable behavior. Full-bank sequencing is covered synthetically;
the real-data scenarios cover each actual sensor region independently.

## M3d EP1 FA multiplier-cap message edge

The static FA graph branches directly to the 2,000,000 award when
`bonus_mult >= 5`; only lower values increment the multiplier, patch its digit
and emit message 1605. The previous C++ code performed the patch and message
unconditionally after the capped increment, creating one extra message at the
cap.

The new test completes five lane sets. The first four bring the multiplier to 5
and the score to 10,800,000, with message serials 2, 3, 4 and 5 (the first set
also emits the skill-shot message). The fifth set must preserve the multiplier,
emit no new message and leave the serial at 5, while adding 2,200,000 points,
five score refreshes and 20 lamp writes. Final invariants are **13,000,000
points**, **26 refreshes**, **100 lamp writes**, and no `message` event in the
cap set's event stream.

Before the fix, the test failed only because the serial reached 6 instead of 5.
Moving the digit patch and message inside the `bonus_multiplier < 5` branch
fixed it without changing scoring or lamps. Results are **32/32 play tests**,
**30/30 CTest**, **32/32 Python tests**, and **4/4 headless CTest targets in an
`EPIC_BUILD_SDL=OFF` build**, plus a real-EP1 integration check with the same
score/serial/event invariants. Existing FA/F0/F1 and M3c trace/snapshot goldens
remain unchanged; M3A/M3B trace schema labels are retained for compatibility.

## M3e EP1 F6 entry objective and tilt-scoped bonus counter

M3e completes the F6 centre-entry writes in graph order: increment the entry
count, set `req_database | 4`, emit sound 11, increment `bonus_power_ups`, start
the 50-count timer, then write lamp 53 state 2. A second dispatch while the
timer is active does not repeat those writes. The entry event stream therefore
contains exactly the sound followed by the lamp, with no score refresh.

`req_database` is player-scoped and survives ordinary `ball_lost` calls and
resets on `new_game`. `bonus_power_ups` follows the separate `L33b0` path: it is
cleared when `ball_lost` observes `tilted == true`, not unconditionally between
balls. Non-tilted drains preserve it, tilted drains clear it, and a new game
clears both state items. Entry while tilted still records the objective and
counter, but the timer-45 award remains suppressed.

The new test failed before implementation because `req_database` was zero.
After implementation, **64/64 physics tests** pass, covering first-entry event
order, no double increment, two awards, ordinary-ball persistence, tilt reset,
new-game reset and tilted entry. Real-EP1 integration independently verifies
the same state transitions and a complete tilted entry with zero award. Its
setup discards the `new_game` event emitted by `reset_interactive()` before
checking the entry stream. Focused review found no blocker.

Results also include **30/30 CTest**, **32/32 Python tests**, and **4/4 headless
CTest targets in an `EPIC_BUILD_SDL=OFF` build**, with existing
FA/F0/F1/M3c/M3d goldens unchanged. F9 objective consumption, bonus count/
payout and the complete original ball-end/next-ball flow remain outside M3e.
The simplified single-player loop does not dynamically test persistence across
player switching; that remains an explicit validation limit.

## M3f opt-in EP1 FA flipper-lane rotation

Historical: since S5d the default game rotates; see above.

M3f implements `flipper_lane_change` only when `--flipper-lane-rotation` is
explicitly supplied with `--game`. This opt-in is required because enabling the
hook unconditionally would change established traces containing flipper input.
Default constructors and both CLIs preserve the previous default-off path.

The reconstructed hook runs at the start of `before_gravity`, before
`update_lamps()` and `update_lamp_flash()`, matching the original main-loop
order. A new press rotates `top_lanes` from `[old0, old1, old2, old3]` to
`[old1, old2, old3, old0]`, mirrors lamps 2..5, and writes `skill_lane + 2` as
state 3 when the lane is in 0..3. Values `>= 4`, including `0xffff`, emit no
skill lamp. This is a lamp state, not a new `lamp_flash` timer. The latch is set
on a press and clears only when both flippers are released; releasing just one
does not re-arm it, and it persists across ordinary ball losses until release
or `new_game`.

Tests cover default-off state, exact lamp-write order, direction, held input,
both-flippers initial press, release of only one flipper, full release, latch
persistence across balls, new-game reset, and the exact `skill_lane == 4`
boundary through a shared pure helper. A presentation test also verifies the
actual pending-one-shot order: three visits draw `{3,2}`, `{4,2}` and `{5,2}`;
the skill lamp remains state 3 with no `{2,1}` draw and no `EP1.lamp_flash`
write. Real-EP1 integration covers opt-in rotation and a separate legacy
session with no lamp writes.

The automated CLI matrix proves:

- legacy physics-only SHA-256 remains
  `2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66`;
- default-off native and `epic-pinball` traces are identical and contain no
  `EP1.flipper_lane_change` records;
- opt-in traces are identical between CLIs, contain the handler, and differ
  from default-off traces;
- the flag is refused outside `--game` in both parsers.

Current port-only baselines, **not pre-M3f or original-execution goldens**, are:
default-off game trace
`76981af2b9a299b839c11464e740a9c999232c650551c18c975978e5ccb1bfc9` and opt-in
trace `98db252c38752c9014aba3bd2de8da199e9717491f6b89855b26c64988aa09af`.
A pre-M3f golden for this exact flipper sequence is not available; compatibility
is instead supported by the disabled code path and the older scenario goldens.

Results are **37/37 play tests**, **30/30 CTest**, **32/32 Python tests**, and
**4/4 headless CTest targets in an `EPIC_BUILD_SDL=OFF` build**, plus real
integration and focused review with no concrete blocker. Existing FA/F0/F1,
M3c, M3d and M3e goldens remain unchanged.

## M3g FC/FD/FE boundary validation

M3g adds tests without changing the existing one-way-gate production handlers.
The **66/66 physics/rules tests** at this slice cover FC lockout 15, FD/FE
direction refusal, zero velocity, reflection and `x ± 3`, exact pitch thresholds,
16-bit wrapped rate arithmetic including `INT16_MIN`/`INT16_MAX`, and the
distinct FD scan-lockout versus FE cooldown/always-fires paths. Real-EP1 direct
integration independently checks the same handler events and writeback values.
These are port invariants derived from the static graph, not original-execution
comparisons.

## M3h bounded EP1 right sink

M3h implements only the first two ordinary right-sink entries: F6 with unsigned
`x >= 220` or direct F7, `kicker_lit == 0` and gate0 closed. Boundary tests cover
`x=219`, `x=220` and `x=-1` (`0xffff` unsigned, therefore right sink). The static evidence
is `L24cc..L2637`; the third-entry/gate sequence at `L2500`, the kicker award at
`L25ae` and their collision/presentation effects are deliberately outside this
slice. A third entry, any nonzero `kicker_lit` or an open gate is refused before
handler state, ball context or collision mutation. The actual third-entry test
compares the complete player state, context, collision buffer and presentation
state; only the explicit `EP1.right_sink.third_entry` diagnostic is added. Pure
helpers cover the currently unreachable kicker/gate predicates, including values
2 and 255, without adding a mutable test-only production API. Dispatch-level
snapshots for those two alternate states remain unavailable until their real
producers are implemented.

Focused review found that `dispatch_sensor` initially wrote the cached
`presentation_.tilted` before this preflight. A synthetic third F6 entry with
incoming tilt `true` and cached tilt `false` reproduced the bug: **38/39 play
tests**, failing only the complete-presentation comparison while player,
context and collision snapshots stayed unchanged. The dispatch now computes the
request/filter/refusal before deciding that write. Only a post-filter right-sink
refusal suppresses it; accepted requests and all legacy/filter-refused paths
retain their previous ordering. Separate accepted, F7-filtered and non-right
filter tests plus the real tilted third-entry snapshot verify the fix.

Accepted entry writes follow graph order: objective bits `req_basic_io | 4`,
`req_ai | 4`, `req_ai2 | 4`, `req_database | 2`; sound 11; `right_sink_count`,
`bonus_ramps` and `sink_count_for_gate` increments; timer 80 and lamp 54 state 2;
then an immediate decrement to 79 and ball hold. Further dispatches do not
repeat entry writes. At timer 75, a non-tilted ordinary award emits sweep
10/0 at 14,000 Hz, toggles the message selector, logs the message, adds 50,000
and refreshes once, then returns to the decrement block and reaches 74 in the
same dispatch. A tilted entry suppresses the award and toggle but retains that
double decrement. Timer 40 writes lamp 54 state 1, lamp 55 state 2 and sound 11.
Timer 0 ejects at `(247,232)` with velocity `(-120,90)`, sound 11, lamp 55 state
1 and lockout 15.

With gate0 closed, the first ordinary message is **1537** and the second is
**1561**. When the toggle is not 1, the pure branch helper preserves the graph's
exact `gate0.open ne 1` direction: only gate value 1 selects 1583, while other
gate values retain 1561. M3h itself refuses every open-gate state and therefore
never emits 1583. The
message uses AX=3/DI=3200. Presentation logs the message and then an explicit
`EP1.message.effect` unsupported event, preserving the previous message and
serial. Without presentation, no new unsupported event is fabricated and the
legacy diagnostic stream remains sweep/message/refresh.

Objective/gate state is player-scoped and resets on `new_game`. `bonus_ramps`
is preserved on an ordinary ball end and cleared with the other bonus counters
on the tilted `L33b0` path. The inspected graph has no ball-end clear for
`right_sink_count` or `left_lane_msg_toggle`; they reset on `new_game`. The reset
test completes one award first, so toggle 1 must survive both ordinary and
tilted ball ends before new game clears it; the assertion is not vacuous at zero.
`right_sink_timer` is not added to the per-ball reset. Drain during an active
hold, player switching and the original gate timer remain unvalidated.

Real-EP1 integration covers direct F6/F7 entries, both awards, timer actions,
eject and fail-closed third entry. A separate real scan starting at `(255,206)`
reaches the `EP1.right_sink` sound/lamp events. Its aggregate `handled=6`
includes other sensors in the region and is **not** presented as six proven F6
dispatches; F7 has no pixels and is covered by direct dispatch only.

The new real-scan port-only baseline, **not an original-execution golden**, is:

- trace SHA-256 `ba2e66042a276836582b948e78abcf00fd105f7896aa9ad68d1bdfe26d36d3ba`;
- snapshot SHA-256 `434e8fe1cddce0f97545645a39493f1dde25f2d25562fa03e30cab00355b8aba`.

The real `--no-presentation` path also has a **new M3h port-only** baseline;
no pre-M3h right-sink golden exists. Its trace SHA-256 is
`bb27c5f1d6d824e1600542f7233d8799571293b377de3a4c6847e294c3646b1a` and its BMP
SHA-256 is `2af718a17d29fc96f93a99be64fe966ac895439b2ebfb63dd41788862aa58f54`.
Native/app and muted/no-audio bytes are identical, with no presentation fields.

Current results are **70/70 physics/rules tests**, **40/40 play tests**,
**30/30 CTest**, **16/16 CTest entries in the `EPIC_BUILD_SDL=OFF` build**, and
**32/32 Python tests**. Focused re-review found no concrete remaining blocker.
Real parity and the older FA/F0/F1/F2/F3/F4, M3a, M3f
and EP2/EP7/EP13 hashes remain unchanged. F9 consumption, bonus payout, the
third/kicker/gate branches, complete DMD effects and the full game remain
unimplemented.

## M3i EP1 right-sink gate0 opening

M3i replaces M3h's third-entry/gate refusal for the supported `kicker_lit == 0`
path. On the third and every later new entry, the order is objective bits,
sound 11, the three counters, then `L2500`: lamp 61 state 2, `gate0.open = 1`
and the gate pixel write. Only afterwards does `L250d` set timer 80 and lamp 54
state 2, followed by the common decrement to 79 and hold. Later entries repeat
the lamp/state/pixel sequence rather than only opening once.

The 24 writes use the static `gates[0]` bottom-half table. Raw rows 166..173
become full rows 366..373, with `full_offset = 64000 + raw_y * 320 + x`.
Production and tests use independent representations; `tests/ep1_test_access.h`
contains explicit full-linear literals rather than reusing the production
conversion. Real-data integration starts with the unmodified initial buffer and
proves that only those 24 offsets change to `0x01`; it does not assume that the
initial art was already normalized to `0xEB`.

Between the third and fourth entries, tests perturb every gate pixel to `0x5A`
and an outside sentinel at offset 0 to `0x6B`. The fourth entry must restore all
24 pixels to `0x01` while preserving that sentinel, proving an actual repeated
write and no collateral edit. The third award brings the score to 150,000 with
toggle 1/message 1537; the fourth brings it to 200,000 with toggle 0 and, because
`gate0.open == 1`, message **1583**. This message comparison is deliberately
distinct from the gate pixel routine's zero/nonzero value selection.

Gate state, sink count and pixels survive the tested ordinary `ball_lost`.
`new_game` resets the player/rule state and restores the initial collision
buffer; it does not fabricate an `0xEB` normalization of the initial art.
Timed close (`L06ed..L06ff`), left kickback and the `L25ae` kicker award remain
unimplemented. The F8 kickback request is explicitly refused without changing
the open gate. Effect-3 presentation remains unsupported.

Only the kicker branch remains fail-closed. Values 1, 2 and 255 are covered by
pure helpers, and dispatch/presentation snapshots prove that refusal leaves
player state, context, collision pixels and cached tilt unchanged. The new
`write_ep1_collision_pixels` API requires the exact validated EP1 scope, accepts
at most 64 offsets and validates every offset before the first write. Tests
cover a later invalid offset with no partial write, excessive count, empty input
and non-EP1 refusal.

Current results are **72/72 physics/rules tests**, **41/41 play tests**,
**30/30 CTest**, **16/16 CTest entries in the `EPIC_BUILD_SDL=OFF` build**, and
**32/32 Python tests**. Real integration covers third/fourth entries, exact
pixels, repeated writes, 1583, ordinary-ball persistence, kicker refusal and
new-game reset. Focused review found no concrete blocker; its two
test-strengthening suggestions (independent literals and perturbation) are included.
All older hashes, including the M3h first-entry baselines, remain unchanged.
The third/fourth-entry checks are port invariants, not original-execution
goldens; no pre-M3i golden exists for that sequence.

## M3j EP1 left kickback and timed gate close

M3j implements `L27a6` and `L06ed..L06ff`. Entry order is writeback with
`vx=0`, `vy=-300`, lamp 59 state 2, lamp 61 state 1, five flash frames, flash
slot 60 (one-based for lamp 59), sound 3, lockout 15, `gate0.open=1`, the 24
pixels to `0x01`, then `gate_timer=120`. A separate closed/perturbed-gate test
proves that entry changes exactly those 24 pixels and preserves an outside
sentinel; it does not increment the sink count or alter score/toggle state.

The F8 split uses signed `y`: 320 selects the existing left hole, 321 selects
kickback and -1 also selects the left hole. `L27a6` does not write layer.
Layer-0 tilted F8 is refused without mutation; layer-1 F8 remains dispatchable
while tilted and preserves layer 1, matching the sensor table.

A new default-no-op `RulesRuntime::frame_timers` hook is called by
`ClassicPhysics::frame_logic` **immediately after extra-gravity decay and before
frameCounters**, drain, plunger, nudge and `before_gravity`. This matches
`cs:06E2..0711`; putting the close in `before_gravity` would have been too late.
`run_frame` invokes the hook once at step 0, not once per each of its three
physics steps. Timer zero is a no-op, so existing runtimes and old traces are
unchanged.

At timer zero after 120 decrements, close order is sink count 0, lamp 61 state
1, `gate0.open=0`, then the 24 pixels to `0xEB`. Frame 119 performs no close
write. Perturbing the pixels to `0x5A` and an outside sentinel to `0x6B` proves
the actual close write and absence of collateral edits. Score, right-sink count,
bonus count and message toggle are preserved. Ordinary and tilted ball ends
preserve the timer/gate/sink state; only the documented tilt-scoped bonus
counters clear. `new_game` resets timer/rule state and restores the initial
buffer without assuming initial-art `0xEB` normalization.

Presentation verifies that the gate-close lamp write precedes `EP1.lamp_flash`
restoration in the same main-loop frame. Real integration covers direct entry,
the exact 119/120 boundary, reset and layer-1 tilt, plus a genuine scan at
`(29,391)`. New **port-only** baselines, not original-execution goldens:

- default trace `b187f383adc5c8e9627802fe8558e563397f2c95a59e61ebde3d8381e8702ff9`;
- default BMP `853dcbfb86e18fd0e7660849e14d00079b5df9937877f2863549df1ed8db0649`;
- `--no-presentation` trace `b51d1d64c650226fdfad64b62280657feec14bf4452cd19b19e79eb2fef1f355`;
- `--no-presentation` BMP `570329e45b21683fa8c3dd01950d87ed1efae731589d7f15c8d453bfb9c18284`.

Current results are **78/78 physics/rules tests**, **42/42 play tests**,
**30/30 CTest**, **16/16 CTest entries in the `EPIC_BUILD_SDL=OFF` build**, and
**32/32 Python tests**. All older hashes remain unchanged. Focused review found
no concrete blocker; its signed-negative-y and closed-gate hardening suggestions
are included. Other F8 right-hole/multiball/diverter branches and the `L25ae`
kicker award remain unsupported. Drain during a right-sink hold remains outside
the simplified loop.

## M3k EP1 FB mode 0, number_text and kicker award effect 9

M3k implements the FB mode-0 prefix in graph order: `kicker_lit=1`,
`req_ai2 | 0x10`, sweep 13/10 at 16000 Hz, `bonus_left_lanes++`, lamp 7 state 3,
message 910/AX 1/DI 3840 and lockout 15, with no score or refresh. Every nonzero
mode is refused before that prefix and before the cached presentation-tilt write.
`bonus_left_lanes` survives ordinary ball loss and clears on the documented
tilted path; no unproven new-game reset is invented.

The right-sink branch direction now matches the graph: every `kicker_lit != 1`
takes the existing ordinary path and preserves its value, including 2 and 255,
with the usual 50,000-point award and refresh. Exactly `kicker_lit == 1` uses
`L25ae` only when number formatting, effect 9 and the final message are valid.
Missing capabilities refuse before entry or presentation-tilt mutation;
`--no-presentation` therefore refuses the exactly-1 award explicitly.

The capability check builds a 64-byte candidate, applies the six explicit spaces
and prospective `bumper_value + 30000`, then shares effect/text validation with
`present_message`. `MessageStringInfo` carries useful size and termination, not
span capacity. A direct unterminated message is rejected without replacing the
previous message/serial; the same initial bytes are accepted for `L25ae` after
`number_text` writes the terminator at `buf+12` and limits the final message to
28 bytes. This avoids partial award mutation on a later presentation rejection.

`L25ae` order is initial sweep 10/0 at 14000 Hz, flag clear, lamp 7 state 1,
wrapping dword `bumper_value += 30000`, six spaces at `0x09AA..0x09AF`,
`number_text` at 2471, message 2455/AX 9/DI 320, then sweep 13/0 at 18000 Hz.
There is no direct score or refresh; the next pop bumper awards the new value
(40,000 from the initial 10,000). The shared decimal primitive handles the full
unsigned dword: digits at `buf+1..buf+10`, leading positions untouched, ones
always written and terminator at `buf+12`. Tests compare all 13 buffer bytes for
zero, 1205, `0x80000000` and `UINT32_MAX`, and verify the JSON `number_text`
record with full value, buffer in `auxiliary` and zero `extra`.

Effect 9 starts at counter 1, waits through 99, moves live 16-bit dot words by
four per frame from 100 through 180, wraps at 16 bits and permanently kills a
dot when `offset % 320 >= 315`. Sound 14 occurs only at counter 105 and the
message expires at 181, with no later events. Appended text starts moving from
its own `after_renders` rather than receiving retroactive movement; renderer
tests check eligibility and exact pixels. Real integration verifies the live DS
message, counter 99/100/105/180/181, different rendered frames and the next
bumper at 40,000.

New FB **port-only** baselines, not original-execution goldens:

- default trace `8e611d6ebf96d7e7b0a563b36422d6125542628ac0bb8ea2eef1c8c77d0f796c`;
- default BMP `43fbd42dfa988590a65127791e880bca26f327a81ec25ce0359ffb40c6e4ed5e`;
- `--no-presentation` trace `9e685edae1759d5c09e74386a56d91fc2e55b498eabfc21aab93c1c4e320b6e8`;
- `--no-presentation` BMP `b1e536630cd1d277337bf9129e2b19484bc5ab2da5b828fc512e3b5339f01ad7`.

Results at M3k were **83/83 physics/rules tests**, **50/50 play tests**,
**30/30 CTest**, **16/16 CTest entries in the `EPIC_BUILD_SDL=OFF` build**, and
**32/32 Python tests**. All older hashes remained unchanged. Initial review found
two blockers (non-1 branch direction and incomplete final-message preflight);
both were fixed and the follow-up review found no concrete remaining blocker.
FB mode 1+, other F8/F9 handlers, bonus/end-of-ball, multiplayer and other DMD
effects remained outside M3k. S1 drain/serve and state scopes followed; S2
diverter/pixel edits are next.

## S1a EP1 game-state scopes and S1b bounded drain/serve timing

S1a introduces `Ep1GameState` for `power_level`, `skill_lane`, `mode`,
`mode_seconds`, `mode_frame`, `game_running` and `skill_lane_rng`. Established
power/skill resets are preserved; mode, timers, RNG and game-running state are not
arbitrarily cleared. The RNG advances modulo four exactly once in `frame_counters`,
after `frame_timers` and before lockout/kicker/sensor cooldown decrements and drain.
`new_game` increments `game_running` with 16-bit wrap. Tests cover 0→1→2→3→0,
`0xffff→0`, and explicit mode/timer/RNG persistence across new game.

S1b adds a constructor-only `original_ball_cycle` opt-in, default false and with no
CLI flag. The default simplified immediate ball-loss path remains unchanged. In the
opt-in path, one drained slot does not end the ball while another slot remains active;
a mode-1 drain clears mode seconds/frame/mode. The decoded five-empty threshold is
evaluated on every drain check, so an already-empty table also serves. `serve_ball`
uses `(284,336)`, preserves accumulators and sets delay 7; plunger processing in the
same frame reduces it to 6. At delay 2, `serve2` emits sound 5. At delay 1, `serve1`
emits mode-4 lamp **20=1 then 19=3**, matching static `cs:0AE1`/`0AE6`, then clears
seconds, frame and mode. Only a pending opt-in serve triggers the existing simplified
`ball_lost`; the following 1→0 frame emits no duplicate serve/ball-loss/lamp/audio.
The final ball retires all served slots at game over and later frames cannot serve
again. Three complete synthetic cycles verify one simplified ball-loss per cycle.
A drain during a right-sink hold preserves its timer/count/objective across the
deferred simplified ball-loss and the next hold dispatch continues at 78.

The initial focused review found three concrete blockers: reversed serve1 lamps,
new-drain-only empty serving, and a live served ball after final game over. New tests
failed before the fixes (**87/90** physics/rules and **50/51** play), then passed after
the corrections. Event order is checked through `StepReport::rule_events` and
presentation `lamp_writes`; final DS lamp bytes are not used as a serve1 ordering
oracle because the later `lampUpdate` may legitimately transform them. The
follow-up focused review found no concrete remaining blocker in S1a/S1b.

Results at S1b were **91/91 physics/rules tests**, **51/51 play tests**, **30/30
CTest**, **16/16 CTest entries in the `EPIC_BUILD_SDL=OFF` build**, and **32/32
Python tests**. Real-data integration covers opt-in propagation, serve/countdown,
mode-1 drain, presentation lamp order and default compatibility; all older scenario
hashes remain unchanged. These are port-only regression checks, not original-
execution goldens.

This boundary does **not** implement original `ball_lost_fade`, bonus count/payout,
`endOfTurn`/`release2`, next-ball skill selection, full waits or multiplayer. The
opt-in is a test/constructor boundary, not a claim that interactive EP1 now uses the
original ball cycle. Layer-1 drain and complete mode behavior remain outside S1b.

A separate read-only static F5 review resolved the earlier addressing contradiction:
`award_addr = 0x0821 + 32*(min_unsigned(phys_level,7)-1) + test_step`. The stacked
value is `2*(L-1)`, not the original level; shifting it left by four gives the
32-byte row stride. No F5 handler or award-only path was enabled. The complete
entry/timer/hold/eject/hint/mode/presentation behavior remains required, and the
raw level-6/7, step-16 anomalies must not be silently replaced by a plausible
progression.

## S2 EP1 left-hole and middle-F8 diverter pixel writes

S2 centralizes F8 routing: unsigned `x >= 145` remains the right-hole/S3 route;
otherwise signed `x <= 50` splits at signed `y=320` between left hole and kickback;
the remaining x=51..144 route is the middle diverter. Layer-1 tilted F8 remains
accepted and layer-0 tilted F8 remains filter-refused. Real pixel-scan tests cover
normal lockout-zero left-hole entry and a layer-1 tilted middle diverter.

At left-hole timer 55, the handler emits sound 11, lamps 58=1, 53=2, 57=2, 60=2,
sets `diverter_state=1`, writes 15 zero bytes and decrements 55→54. Entry uses
sound 11 before timer 80/lamp 58=2; timer 75 awards or tilt-bypasses with 75→74;
timer 1 ejects `(178,150)`, velocity `(-65,170)`, sound 11, lamp 53=1 and lockout
15. Focused tests cover 76→74 with and without tilt, exact eject payload, no
repeated timer-55 write at 54→53, and full natural award entries.

Middle F8 emits `audio_rate=22000`, then sound 10 with auxiliary rate 22000,
XORs the byte state, writes lamps 60 then 57 at new-state+1, sets lockout 20 and
commits new state 0→`0xC0`, new state 1→`0x01`. It does not mutate layer, timers,
score, message or ball writeback. The diagnostic rate event is not submitted to
the mixer; the paired audio event submits exactly one sample-10/22000-Hz command.
The actual four-event real-data stream is consumed in the integration test.

`Ep1DiverterWritePlan` validates exactly 14 full-linear offsets and exactly the
`graphics_bit_reverse_e6` target before returning an engaged plan. Every other
enum value, including `0xff` and future values, is rejected. The independent
outside byte models graphics bit-reverse entry E6 at graphics DS `0x04EF`
(half-aware key 129263), not collision offset 65263. A sentinel at valid playfield
`(303,203)` proves there is no raw-offset alias. Validated commit is nonthrowing
and unconditionally writes the outside byte in this order: first 11 playfield
stores, outside E6, final 3 stores. A disabled-by-default test journal verifies
that order both directly and through the real EP1 handlers. Expected buffers are
built from pre-dispatch baselines and 14 independent neighboring/alias sentinels,
so collateral writes cannot be absorbed into the oracle.

Unavailable outside storage, invalid plan/target, diverter state outside 0/1 and
left-hole count outside 0..9 are refused before context, layer, timers, score,
lamps, pixels, outside storage, physics lockout/cooldown or cached presentation
tilt changes. Presentation-enabled tests deliberately cache the opposite tilt and
compare the complete presentation snapshot. The only intended difference is the
scoped unsupported event. Plan lifetime is explicitly immediate while the engine
is alive and not moved; unrelated event-allocation exceptions are outside the
semantic atomicity contract.

The independent outside byte starts at `0x67`, the statically documented
initialization-pass value. It is deliberately preserved by `reset_to_power_on`
while the collision buffer resets. Tests pin that **port policy**, not unproven
original live reset/consumer parity. Arbitrary direct entry with nonzero original
AH remains outside S2; the implemented left-hole value zero is for normal scanned
F8 entry. Journal state is test-only and explicitly reinitialized by tests.

Initial S2 tests failed before handler wiring (**91/96** physics/rules and
**51/52** play). The first review then found an invalid-enum fail-open and a
post-write test oracle; the invalid-target regression failed at **95/96** before
the validator fix. Final review found no concrete production blocker or remaining
oracle bug. Results at S2 were **98/98 physics/rules tests**, **53/53 play
tests**, **14/14 audio tests**, **30/30 CTest**, **16/16 CTest entries in the
`EPIC_BUILD_SDL=OFF` build**, and **32/32 Python tests**. Real-data integration
covers both diverter directions, left-hole timer 55, full buffers, outside bytes,
event order, composed audio and fail-closed refusal. All older CLI hashes remain
unchanged; these are port-only checks, not original-execution goldens.

Right hole, armed physical-systems progression and multiball are not enabled by
S2 and remain S3 work. Effects 3/8 and the original bonus/endOfTurn/multiplayer
systems remain outside this slice.

## S3a/S3b EP1 non-multiball right hole and armed physical progression

S5a above replaces the level-3/5/7 refusals described here.

S3a adds player physical state and global right-hole timer/count/bonus counter.
Entry order is `req_database|1`, wrapping word `bonus_phys_holes++`, sound 11,
wrapping byte `right_hole_count++`, timer 50 and lamp 55=2, followed by 50→49.
Hold preserves x/y/layer with writeback/zero velocity/lockout 1. Eject is
`(239,236)`, velocity `(-190,90)`, sound 11, lamp 55=1 and lockout 15. Action
paths rejoin the countdown for 45→44. Preflight runs at timer 0 or timer≥46;
timer 47 refuses, timer 45 is already past the action and holds, and timer 1
ejects without creating a multiball.

`RightHolePlan` now follows the static priority exactly: level 0, then
`phys_complete==1`, then nonzero `phys_armed`, then the ordinary switch. Level 0
initializes armed/level 1/step 0, lamp 10=3, lamps 13..17=1, message 1484/AX9/
DI640 and sound 10 without score. Complete uses sweep 7/rate 9000 and message
2055/AX3/DI3200; armed hint uses message 1458/AX8/DI3200. These fixed-message
paths remain allowed at levels 3/5/7 and for poked abnormal complete/level
values because they do not access the ordinary lamp/table. Ordinary awards are
limited to levels 2/4/6: sweep 7/rate 9000, armed=1, lamp `40+level`=2, live
body message/AX257/DI3200, +5,000,000 and one refresh. Ordinary level 1/>7 is
refused as invalid state; ordinary 3/5/7 is refused as intentional multiball
before entry, counters, score, mode, slots or cached tilt change.

Presentation-enabled ordinary paths validate the live word at
`0x06D9 + 2*(level-2)`, string termination, text constraints and effect 1 before
mutation. Tests prove an alternate live pointer is followed, while poisoned
pointers, missing effect 1, unterminated text and excessive width refuse at
timer 0 and 46 with complete presentation/player/counter snapshots unchanged.
No-presentation mode uses explicitly labeled initial-DS diagnostic constants,
not live-table validation. Effects 3/8 preserve the complete previous
`MessageRef` and DS controls while emitting their scoped unsupported event.

The first S3a review found an over-broad upfront `complete>1 || level>7` gate.
It was removed. Regression tests for complete=2, level-8 fixed messages and
level-0 priority failed when the old gate was temporarily reinserted (**104/105**)
and passed after its removal. Ordinary right-hole timer/count/bonus persistence
is documented and tested as **simplified-port policy**, not original serve/bonus
behavior; the proven tilted L33b0 path clears `bonus_phys_holes`.

S3b computes bank completion without mutation using the exact post-target-set
predicate: current target exists and is not exactly 1, and every other target is
nonzero. Only an armed==1, level>7 completing hit is refused, before base lamps,
score, objectives or cached tilt. This is an explicit **port safety policy for
corrupt state**, not claimed original L214b behavior. Already-down==1 returns
lockout 1 even for an otherwise complete bank; noncompleting hits and armed 0/2
retain base behavior. Abnormal target bytes 2/255 follow the same nonzero rules
as the handler.

For exactly `phys_armed==1`, completion clears armed before testing level. Old
level≥7 stops without increment/step reset/test lamps/physical message. Old level
<7 increments level, clears step and emits lamps 13..17=1. New level≥7 emits no
physical lamp or message; otherwise lamp `40+new_level`=3 and message 881/AX8/
DI3840 precede the common score refresh, sound 1 and lockout 15. Base completion
still awards only 1,000,000 and preserves objective bits. Tests cover exact
18-event no-presentation and 19-event presentation order, 5→6, 6→7, old 7→7,
armed 0/2, abnormal target bytes and effect-8 previous-message/DS preservation.

The combined acceptance test drives two natural right-hole cycles and two drop
banks: 1,020,000 points/level 2, then 6,020,000/armed, then 7,040,000/level 3.
The next level-3 right-hole entry is refused with score and both counters at 2,
mode unchanged and no additional active slot. Real-data integration covers
right-hole direct and layer-1 scan paths, live body messages, armed progression,
level-7 boundaries and atomic refusals. All older CLI hashes remain unchanged.

Initial S3a/S3b tests failed before implementation (**97/102**, **53/56**, then
**105/108**, **58/60**). Final results are **108/108 physics/rules tests**,
**60/60 play tests**, **14/14 audio tests**, **30/30 CTest**, **16/16 CTest
entries in the `EPIC_BUILD_SDL=OFF` build**, and **32/32 Python tests**. Combined
review found no concrete production blocker or misleading test. F5/F9 consumers,
bonus payout, direct-slot multiball/mode startup and `endOfTurn` remain
unimplemented. External state/DS changes during a multi-frame hold are not
transactional across earlier frames.

## S4 static F5/text-routine analysis — no handler enabled

A follow-up read-only static analysis of `cs:59AC`, `cs:5926` and `cs:5BB3`
completed the F5 evidence without changing production or the S3 package.

The existing full-dword number helper is reusable with candidate-only preflight.
F5 writes ten spaces at `0x5875..0x587E` (candidate indices 0–9), the formatter
writes significant digits at +1..+9, always writes ones at +10, preserves +11
and writes NUL at +12. The real buffer is therefore 13 bytes, not the annotated
10. `TextRef.bytes` must stop at the first NUL: normally index 11, or index 12
when +11 was poisoned nonzero. The formatted value is the **award only** in
DX:AX; the score refresh separately reloads the new **total score**. Delaying
`refresh_score` until after number/text generation is required.

`cs:5926` appends font8 text (7×7 glyph cells, advance 16) at DI `0x1E28`;
`cs:59AC` appends font5 text (5×5, advance 11) at DI `0x11C0`. Both use an object
segment line pointer at `2623:0x050C` and write three terminator words. Existing
renderer geometry is reusable for valid bounded strings. At the time of this
analysis, production had no `TextRef` producer and cleared `presentation_.texts`
every frame. The later S4b1 infrastructure below adds persistent metadata and an
append adapter, but deliberately still has no production producer; object pointers,
font/list safety and strict shown-state integration remain required before F5
awards or the level-0 main+far text pair can be enabled atomically.

Original AL=1 (`cs:3E3F..3EDB`) moves dots, fades and emits sound; production
still implements only a documented static-dots/timeout approximation. Original
AL=3 (`cs:3F60..3FF0`) uses 35 signed wave words, a 0..34 step and a delay buffer,
does not increment the message counter and has no natural expiry. Test-only AL=1/
AL=3 runners now exist, but are not integrated into production. Mode 2 must
therefore remain refused before mutation until effect 3 is integrated and validated
in the production shown-state path; adding effect 3 to the supported enum or
reusing effect 9 would be incorrect.

**User-selected DMD-strict boundary:** to maximize original fidelity, no F5
timer-65 award or hint will be enabled until the AL=1/AL=3 runners, persistent
`TextRef` metadata and strict shown-state/object/font/common-plot integration are
implemented and validated in production. The current bounded slice
allows timer-0 entry, including the no-presentation rules path. Only a dispatch
starting at 66 is refused before its first decrement or cached presentation
write; timers 67–70 continue, and 65 is the post-action 65→64 path without an
award. Earlier entry count/objective/bonus/timer/lamp/sound effects persist and
are **not rolled back** by the later refusal, so a natural strict entry stops at
66 and lower branches are currently exercised through test-set state. This is an
intentional multi-frame limit, not a transactional guarantee. Future action
preflight remains at 66 with revalidation at the action; no-presentation awards/
hints, missing capabilities/fonts/list space, malformed pointers/strings, invalid
S outside `{0,4,8,12,16}`, mode 2 and anomalous level-6/7 S=16 cells remain
refused. A refused action leaves timer 66 and all rule/presentation state
unchanged. This choice does not itself guarantee identity; evidence and remaining
limits must still be documented.

## S4a0 additive DMD data-only layout decoder

The first strict-layout decoder was rejected in review because it claimed to
reject semantic mutations it did not check and because parts of its tests used
decoder-derived addresses as oracles. Rather than hiding those findings behind
more spot checks, the delivered slice was narrowed and renamed to
`Ep1DmdDataLayout` / `decode_ep1_dmd_data_layout` / `dmd_data_layout`.

The current contract is **data-only**. It decodes selected main/effect/append
addresses, table counts and geometry, initial DS/object values, 50 signed
velocity words and 35 signed wave words. Semantic timing, fade updates, DAC
behavior, kill boundaries, primary `cs:584B/58B8` routines and complete
instruction semantics are expressly outside the contract. No strict-DMD
capability is granted, and a separate full semantic validator is required
before any strict effect or F5 use. Production only assigns the optional data
object; no runtime consumer or F5 handler was enabled.

Remaining data signatures and immediates are checked against the reviewed EP1
layout, with supported-address/count/stride gates. DS and object reads are
bounded, signed words use `std::bit_cast`, shift/narrowing preconditions are
checked, and `FormatError` from MZ reads is contained as `nullopt`. Default
construction leaves the optional empty. A legacy `from_executable` test proves
that a data-layout mismatch leaves every legacy DS/lamp/effect field unchanged.

Five synthetic test cases cover coherent DS/image data, valid initial values,
signature and immediate mismatches, derived count/stride gates, zero/odd
velocity bytes, wave `0xFF`, font shift `>=8`, font5 stride 0/`>0xFF`, the exact
`0x5012` delay boundary and `0x5011` rejection, truncated-code containment
without an escaping exception, and legacy-field preservation. The fixture is
explicitly a sparse data-signature fixture, not a complete routine validator.

Real-data integration uses independent literal addresses and values rather than
decoder-derived expectations: effect 0, step 0, counter 0, fade `0x3F`, scratch
`0x7D64`, rate 11000 and object pointer 0; velocity checkpoints 6, 642, -2556
and 2560; wave checkpoints 320, -320 and 0; and font adjacency
`0xBC26 → 0xBE5E → 0xBFC1` with literal 71-glyph ranges. Full velocity/wave
bytes are compared with the user's EXE. Font content and primary-routine
semantics are not claimed to be validated.

Results at S4a0 were **65/65 play tests**, **108/108 physics/rules tests**,
**14/14 audio tests**, **30/30 CTest**, **16/16 CTest entries in the
`EPIC_BUILD_SDL=OFF` build**, and **32/32 Python tests**. Independent real-data
checks and all older CLI hashes pass. Follow-up review found no concrete blocker
within this narrowed data-only contract. Direct callers remain responsible for
CS/DS/executable identity, runtime list/pointer safety, glyph domains and the
separate full semantic validator required before strict use.

## S4a bounded F5 entry, timer 35 and eject

The bounded F5 slice implements the independently verified entry order:
`test_hole_count++`, `req_database|=8`, `req_ai2|=8`, sound 11, word
`bonus_tests++`, timer 70 and lamp 52=2, followed by decrement to 69. Held
dispatches do not repeat entry effects. Timer 35 emits lamp 52=1, lamp 53=2 and
sound 11 without another decrement. Eject is writeback, `vy=170`, `vx=-65`,
`x=178`, `y=150`, sound 11, lamp 53=1 and lockout 15. Byte/word wrapping,
new-game reset and the proven tilted `bonus_tests` clear are covered; ordinary
preservation remains simplified-port policy.

The action boundary is exactly a dispatch **starting at 66**, which would
decrement to the timer-65 action. It is refused before that decrement and before
cached presentation mutation. Timers 67–70 continue normally, while timer 65 is
the post-action 65→64 path without award, hint, sweep, number text, lamp or mode
clear. Layer-1 and layer-0 tilted filters still run before this strict refusal.
Timer-0 entry is intentionally allowed, including no-presentation rules. Earlier
entry effects persist and are **not transactional** with the later refusal:
a natural entry reaches 66 and stops there, while timer-35/eject and post-action
families are exercised through test-set state. This is an intentional strict-
slice limitation, not a reason to roll back entry or broaden the guard.

Natural-sequence and presentation tests snapshot context, player state, balls,
collision bytes, lamp DS, full `PresentationState` and complete DS. They prove
that the 66 refusal changes none of them and does not roll back count, objective
bits, bonus, timer or lamp 52. Accepted presentation tests separately pin entry,
timer-35 and eject lamp/audio order. Level-0 and ordinary post-action tests pin
the complete DS, and the existing mode-2 test pins its timers. No timer-65 award
or hint is enabled by this slice.

Current results for the bounded F5 slice are **112/112 physics/rules tests**,
**69/69 play tests**, **32/32 CTest Release entries**, and **18/18 CTest entries
in the `EPIC_BUILD_SDL=OFF` build**. Real-data entry, timer-35, strict refusal,
post-action, eject and bbox scan pass, and all older CLI hashes remain unchanged.
Final F5 review found no concrete blocker. The natural 66 test compares the
complete DS as well as context, player, balls, collision buffer and complete
`PresentationState`; earlier entry effects intentionally remain unrolled-back.

## S4b0 test-only DMD semantic validator

`validate_ep1_dmd_semantics` is a bounded static operand recognizer covering
`dmd_message`, primary font routines, AL=1, AL=3, appends and the live-rate
slice. It does not execute code and is not linked into `epic_game`, game
binaries or the package. Both semantic test targets compile the decoder and link
only `epic::core`; `build-portmaster` contains no decoder objects and the ZIP has
no `semantic` entries.

The contract accepts only layout-preserving semantically equivalent encodings at
fixed instruction addresses and range lengths. Different-length encodings are
rejected. One ES override is accepted only for an expected explicit memory
operand; one F3 is accepted only before AB STOSW. Repeated, conflicting,
misplaced and other prefixes fail. Tests cover same-length aliases, different-
length rejection, F3 NOP/OUT/MOV, repeated F3, repeated/conflicting ES and both
F3/ES orderings.

Entry DS bytes and `data_segment()==0x0015` are checked. Eleven required MZ
relocations are validated by segment, offset, target and initial value, with
missing/moved/duplicated/wrong/extra records rejected individually. Reviewed
ranges use inclusive endpoints, and the complete two-byte relocation footprint
is checked, including preceding-byte overlaps and `code_base-1`; wholly outside
records remain accepted. The real test uses an independent literal required-
offset set rather than the production range predicate.

Four independent literal font-label tables replace the former shared production
formula. The synthetic suite has **17/17 tests**, including every reviewed byte
against single-bit mutations, all semantic groups, aliases, prefixes, endpoint
and cross-`code_base` cases. The optional real target verifies the supported
EP1 hash, entry CS/DS, 11 required relocations and semantic validation; absent
root/file returns **77**, also verified directly. Final review found no concrete
blocker.

Residual limits: the complete sound routine and out-of-range callees are not
recursively validated, equivalent encodings are not byte-identity proof,
relocated runtime memory and dynamic pointers are not executed or verified,
font contents and runtime list/glyph safety are not proven, and executable
identity is supplied by the real test’s hash check rather than by the API alone.
No runtime presentation capability or timer-65 F5 action is enabled by this
validator.

## S4b1 strict AL=1/AL=3 runners and persistent TextRef metadata

This slice adds test-only native runners and production-side TextRef metadata
infrastructure. It does **not** integrate either runner into `epic_game`, create a
production TextRef producer, enable F5 timer-65 actions, or establish full strict-
DMD readiness. The original EXE was read as data only and was never executed or
emulated.

### Strict AL=1

`src/game/ep1_strict_al1.*` now keeps raw message state separate from the last
plotted snapshot. `start()` and append preserve the previous shown state; the first
accepted tick plots counter 2. Replacement preserves scratch/fade, start DAC is
exactly FF/3F, original three zero guards are retained, and allocation/event-order
checks cover atomic refusal and retry. The earlier 512-word arbitrary limit was
removed. The final suite is **28/28 in Release and Debug**, including exact shared
capacity start/append boundaries and missing-lookahead cases.

The optional real test passes in Release and Debug: 72 original font dots over 62
movement ticks, all 50 velocity slots, 71 kills, 877 survivals and 3516 dead skips,
with complete raw/shown comparisons. It also checks the 723-word and 489-word
shapes. Its supported EP1 SHA-256 is
`74386323e39a039e2864db852a178a7f0829a33490ced83420179f331837365f`.

### Strict AL=3 and shared plot correction

`src/game/ep1_strict_al3.*` implements old-step selection, old 34→wave 0/next 0,
scratch and delay recurrence in groups of seven dots/14 bytes, counter 1 with
infinite frame metadata, original guards, append deferral and no natural expiry or
coordinate kill. Independent review found that word 1 must remain live in raw
movement/append but be skipped by the original shared plot at `cs:43EE..4427`.
The directed test was first red (**21/22**, shown `{1,2,1,3}` instead of `{2,3}`),
then the plot and both test oracles were corrected. Final result: **24/24 in
Release and Debug**. Word-zero zero, word-zero one, modulo-produced one and append
of one have directed coverage.

The optional real test passes in Release and Debug: 72 dots × 140 ticks, four step
wraps, and complete 75-word raw list, 1350-word delay and shown comparisons. The
reference plot is explicitly not independent semantic authority; the original
instruction bytes and literal directed expectations supply that authority.

### Shared capacity policy

`src/game/ep1_strict_dmd_capacity.h` keeps the following distinct, in uint16 words
unless bytes are stated. These are port safety policies, not original limits; the
reviewed original routines have no corresponding bounds checks.

| Structure | Static result |
| --- | ---: |
| Raw list `[10C2,1B56)` | 1354 words maximum; first raw overflow 1355 |
| AL=3 delay `[4586,5012)` | 1353 total words maximum; first delay overflow 1354 |
| Alternative restore regions, conditional on dedicated ownership and worst-case changed records | 1351 total words maximum; first refusal 1352 |
| **Shared policy enforced by both runners** | **1350 total words including three guards; first policy refusal 1351** |

Each restore region contains 2700 words. The common writer emits two words per
changed record and then three tail words, giving `2*R+3<=2700`, hence `R<=1348`.
Exclusive region ownership and a workload-independent changed-record maximum are
not proven, so the shared policy deliberately stops one word earlier at 1350.
There is no restore-writer/canary model yet. AL=3's group-192 test still executes
at the shared boundary: 1347 dots + three guards, 193 visited groups, complete
193-tick recurrence, append 1349→1350 and atomic overflow refusal. Known 489/723-
word shapes fit. Independent capacity review found no concrete blocker.

### Persistent TextRef metadata

`PresentationState.texts` is now append-ordered immutable history for the current
message serial. `after_renders` is EP1 port bookkeeping for the **first eligible
rules-render ordinal**: an append after completed ordinal `k` stamps `k+1`.
Platform render calls do not advance it. This keeps appends between ticks out of
the current image and avoids retroactive effect-9 movement. The metadata count is
bounded to 16 and the string scan to 64 bytes as explicit port policies, not
original limits. Empty terminated strings are accepted; malformed routines, DI,
addresses, strings, timelines and capacity overflow are refused atomically.

History survives `frame_start` and repeated full/camera renders. It clears on
accepted replacement, normal expiry, invalid-timing expiry, live DS counter zero,
and rules reset/new game; rejected replacement preserves it. Byte snapshots do not
follow later DS mutations. EXE offsets use checked subtraction before addition,
with exact `UINT32_MAX` accepted and wrap/`SIZE_MAX` rejected. Empty or blank main
messages no longer suppress eligible appended lines, while the previous no-output
pixel/palette behavior is preserved. A sensor-time DS zero is honored before a
stale cached counter can write it back.

The two medium regressions were initially red (**79/81**), then green (**81/81**)
after those fixes. Final play/presentation result is **87/87 in Release and Debug**,
including exact white-pixel sets, direct palette-255 checks, invalid timelines,
`new_game` reuse, effect-9 first-tick movement and valid/invalid extreme counter
boundaries. No UBSan run was performed; arithmetic safety is a static proof plus
boundary execution, not sanitizer confirmation. Producer-side uint64 serial/
ordinal wrap remains outside this slice.

### Combined validation and remaining limits

- Release: **36/36 CTest**, **112/112 physics**, **87/87 play**, **14/14 audio**,
  **17/17 semantic**, **28/28 AL=1**, **24/24 AL=3**.
- `EPIC_BUILD_SDL=OFF`: **22/22 CTest**. Python: **32/32**.
- Targeted Debug: **87/87 play**, **28/28 AL=1**, **24/24 AL=3**, **17/17 semantic**;
  real AL=1/AL=3 tests also pass.
- Real semantic/AL=1/AL=3 targets pass with legal data and each returns **77**
  when data is absent. EP1 CLI parity and all older scenario hashes remain green.
- Focused independent reviews of the AL=1 fixes, AL=3 word-1 correction, TextRef
  fixes and shared capacity found no remaining concrete production blocker.

Residual limits are substantial: no production strict-runner or TextRef producer
call site, no object-segment pointer/font/common-restore integration, no F5 timer-
65 award/hint/mode action, no original-execution differential proof, no UBSan,
no complete VGA/audio fidelity claim, and no human, Linux desktop, QEMU or physical
PortMaster validation. Existing production effect-1 animation remains an
approximation and production effects 3/8 remain unsupported.

## S21 updates, log, captures and CI

Taken from the commits of *The Incredible Machine — RECOMP*: built-in updates, the `dev` version,
the log of display, controller, sound and picture times, the PortMaster cover and screenshot made
from the port, the sanitizer job and the version tag guard of `release.yml`.

**The two CI failures of the first push.** Both were reproduced or explained without a Linux machine:

- *linux-x64, build*: `tests/quit_screen_sdl_main.cpp` used `SDL_HINT_VIDEODRIVER`, which exists since
  SDL 2.0.22; Ubuntu 22.04 has 2.0.20. Every source was compiled with Zig's Clang against the
  headers of Ubuntu's own packages (libstdc++ 11.4, glibc 2.35, SDL 2.0.20): this was the only error,
  and there is none left. This is not a run on Linux;
- *Python tests*: `test_artwork.py` compared compressed PNG and ICO files. Pillow uses zlib-ng, whose
  output depends on the processor. The log of the job is not public, so this cause is **deduced**: no
  other Python test depends on the platform. Pixels are compared now.

Results on Windows, with the real data: Release **59/59** CTest, no-SDL **38/38**, Python **32/32**.
AddressSanitizer (MSVC, 32-bit, no SDL) **38/38**. UBSan (GCC 11.4 for Windows, trapping): no
undefined behaviour; 37/38, because that library cannot create the symbolic links of three
persistence tests, as before these changes.

AArch64: `epic-pinball` **3,348,712 bytes**, SHA-256
`861cd5a155b56c29989a90dc1329c76ef61bdafbb8bfa4ebefd2819e38f4da24`, maximum glibc 2.27;
`epic-data` **533,784 bytes**, SHA-256
`3689d649347ed05fdb494867208e78014bff67b150bbc4da1ae0ba0e1d5db10b`, maximum glibc 2.17. The ELF
inspection passed; `libdl.so.2` and `libpthread.so.0` are now needed. Two packages were
byte-identical: **2,148,670 bytes**, 27 files + 4 directories, SHA-256
`f16ade27ddb13911f09b88822304abab73e22932cce4f232435bf0b04659450c`.

Updates: the tests replace the network by canned answers and install a small archive over a stand-in
program. By hand, the Windows download code fetched the published Windows archive of *The Incredible
Machine* (1,019,531 bytes, intact), and the dialogs were looked at over the real menu picture.
**Not done**: a real update of this program from one release to the next (there is no release yet),
libcurl on Linux or on a console, any run on Linux or on a console, a Debug build.

## S20 Enigma's colours before the first lost ball

A person saw wrong colours on EP8 from the start, right again after the first lost ball. It was a
fault of the port. The 64 turning colours (160 to 223) are read at ds:5138, which is a part of the
palette the fades work on (ds:4F58). The introduction (cs:12EB) clears it, then raises it to six
bits per component. The port left the file's eight-bit values there and dropped their two high
bits, until the end of a ball loaded the ring properly (cs:3613).

The ring now follows each pass of the fade in, and of the fade out (cs:1359), which left it
bright. No other table's rules use an address of that palette. `epic.ep8_demo_game` compares the
ring with the table's own colours, with and without the introduction, and checks that it darkens
when the player quits; before the correction the colour check failed (48 levels out of 63). EP8's
scripted game is unchanged.

Results: Release **58/58**, no-SDL **37/37**, Python **32/32**. **Not done**: Debug, the AArch64 build and the
package; the figures of S19 below are older than this correction. The picture was not compared
with the original running.

## S19 first faults found by playing: ramps and right flipper

A person played EP9 and asked why its two flippers differ at rest and whether its ramps can be
reached. Both were faults of the port:

- **Ramps of EP9, EP10, EP11 and EP12.** While the ball climbs, 20 is added to gravity, and the
  original takes 1 off at each frame (cs:0545, cs:0566, cs:0540 and cs:04CC). The port did so for
  EP1 and EP13 only: elsewhere the ball stayed heavy and often slid back out of the entrance. With
  the same 1,390 simulated flipper shots on EP9, 27 now get over the top instead of 10. A table
  with extra gravity but no countdown is now refused at load, and `epic.physics_real_data` checks
  the thirteen tables. EP2 to EP8 have no such gravity;
- **Right flipper of EP9 and EP13.** Its rest picture does not have the same position and width as
  its other pictures, and the loader took it for a third flipper. After its first move the flipper
  stayed drawn part-way up; its physical position was right. Pictures are now taken four by four,
  as the original does (EP9 cs:0487). `epic.epN_demo_game` presses each key on EP2 to EP13 and
  compares the flipper zone before and after; EP1 was compared once by a separate program.

Both checks fail without the corrections. The scripted games of EP9 to EP12 change as a result
(sections S15 to S17). In EP9's, the ball balances for ever on the tip of a post: the test's player
now nudges the table when nothing moves for ten seconds. The games of the other tables are the same.

**Not checked**: the ramps by a person, or next to the original. EP3 and EP5 have no raised ramp in
their picture; the ramps of the others were entered in simulation, except EP8's, whose rules have
no raised level.

Results at the end of S19: Release **58/58**, no-SDL **37/37**, Python **32/32**; in Debug,
physics **147/147**, play **125/125**, kernels **20/20**, audio **14/14**, unit 43 passed and
3 skipped (links need a Windows privilege). The AArch64 build passes the ELF inspection and two
packages in a row are identical; nothing was run on AArch64.

| File | Bytes | SHA-256 |
| --- | --- | --- |
| `epic-pinball` | 3,219,064 | `6e08a286639a52ca42d3da9cf9f098c3f4bd29878f9f745c349fe489fe3e522a` |
| `epic-data` | 533,784 | `3689d649347ed05fdb494867208e78014bff67b150bbc4da1ae0ba0e1d5db10b` |
| `epic-pinball-wip.zip` | 1,840,357 | `fc4981260e454a136ab1f3781eaa95710fda94e84a70b11aee0e2f486c85a3ef` |

## S18 the original menu and its help viewer

`PINBALL.EXE`'s menu is rewritten in `src/ui/main_menu.*` and `ORDER.EXE`'s page viewer in
`src/ui/help_viewer.*`, from their disassembly. Texts, tables, pictures and fonts are read from
the user's files. The menu knows nothing of SDL: a host gives it the retraces, keys and sounds.

- `epic.menu_real_data` walks through the menu with scripted keys: registration, titles, main
  menu, credits, options, table list, a table's page, options and rules, two new high scores and
  their initials, ENIGMA's animated page, the help, then the demo that starts by itself. It
  checks what reaches the table and the saved files, over 7,785 frames, and a hash of every
  picture and palette: a baseline of the port, not a result of the original;
- the 24 pictures of that walk were looked at one by one;
- `epic.quit_screen_menu` runs the real window loop with the dummy drivers: menu, EP1 with a
  launch, quit, initials typed with a controller, and the way out, then reads `hiscore.pin`;
- a game started by the menu now ends like the original: after the scores, the 13 fading steps
  that GAME OVER had interrupted, then the menu. Alone, `--game` still keeps the scores shown;
- **port choices**: `REG.DAT` may be missing (the original stops), files are also saved after each
  game and when the window closes, the dissolve between help pages lasts 35 frames (the original
  counts empty loops), and `END.PIN` is only printed when the output is a terminal;
- the wipe between help pages and four drawing operations are refused, as no file uses them;
- **not checked**: the menu in front of a person, with a real controller, with sound, or next to
  the original. The shareware text shown with fewer than four tables was never run: the known
  data has thirteen.

Results at the end of S18: Release **58/58**, no-SDL **37/37**, Python **32/32**; in Debug,
physics **147/147**, play **125/125**, kernels **20/20**, audio **14/14**.

The AArch64 build was made again, the first since S7a. Both ELF files pass the inspection:
glibc 2.27 at most for `epic-pinball` and 2.17 for `epic-data`, stripped, system SDL2. Two
packages in a row are identical. Nothing of it was run on AArch64.

| File | Bytes | SHA-256 |
| --- | --- | --- |
| `epic-pinball` | 3,218,792 | `75126b9955b7cbbb1725fb820c6fe099f41fd027a56bbeeb8c7e1f3798df69d3` |
| `epic-data` | 533,736 | `3ea8d0551d86baa6e8c701b7032185dc967c65500ffa5a1d9d672cee4a927367` |
| `epic-pinball-wip.zip` | 1,840,137 | `df54ffeec849ed95020b66a0d0dcf98b0edb25eb7186f20f9c0bcf88e3230478` |

## S17 rules of EP10 and EP9

Every table now has its own rules. Both are on `PanelRules`, in `Ep10Rules` and `Ep9Rules`.

- 12,000 random states of each table's sensors, kickers and clocks give the same memory, balls
  and texts as the rules decoded from the user's EXE. One run reaches up to 217 of EP10's 225
  decoded blocks and 189 of EP9's 197. The runs found three errors in the port, now fixed: an
  EP10 award that is not the one its text announces, an EP9 lamp that another target also
  lights, and the clock of EP9's deck holes after a TILT;
- the comparison does not see the instructions the decoded rules leave aside: EP9's two
  palettes and the collision pixels of its ice, gate and diverter, and EP10's gate and moving
  animal. Those were read against the disassembly. Panel effects, ball end and screens are
  outside it too, as for EP11;
- since S19, the scripted games last 5,742 frames for 10,945,000 points (EP10) and 13,915 frames
  for 1,141,450 points (EP9): baselines of the port, not results of the original;
- while its ball waits on the plunger, EP9 shows another list of lamps
  (`TableLayout::lane_lamps`); it also keeps one sensor lockout per ball, like EP10 to EP13;
- images of both tables were looked at: introduction, prompt, panel, lamps, messages, EP10's
  moving animal, and EP9's palettes during and after KERNEL PANIC. These two palettes were
  forced for the picture, then the change was removed. Nothing was compared with the original
  running.

Results at the end of S17: Release **56/56**, no-SDL **36/36**, Python **32/32**; in Debug,
physics **147/147**, play **121/121**, kernels **20/20**, audio **14/14**. **Not done since
S7a:** the AArch64 cross-build, the ELF inspection and the package.

## S16 rules of EP12 and EP13

Both tables have the same bumper value, locks, junk heap, lanes and multiball code, now in
`BumperValueRules`; what differs is in `Ep12Rules` and `Ep13Rules`.

- 12,000 random states of each table's sensors, kickers and clocks give the same memory, balls
  and texts as the rules decoded from the user's EXE; one run reaches up to 237 of EP12's 244
  decoded blocks and 172 of EP13's 179. A few states depend on a register the decoded rules do
  not follow: both sides then take zero for it. The first runs found an award of 4,999,990
  points, a text colour that stays, and the place of a text taken from a leftover register: all
  three are the original's own and are kept. Panel effects, ball end and screens are outside
  that comparison, as for EP11;
- the scripted games last 2,959 frames for 980,000 points (EP12, since S19) and 3,415 frames for
  1,070,000 points (EP13): baselines of the port, not results of the original. The test player
  now pulls a little less every eighth time: in EP12, a full pull loses the ball within the
  grace time, which gives it back, and the same game went round for ever;
- the renderer accepts lamp sprites without a state: EP13 has three after its last state;
- images of the introduction, panel, coloured texts, lamps, ramps, bonus and final scores were
  looked at, never compared with the original running.

Results at the end of S16: Release **54/54**, no-SDL **34/34**, Python **32/32**; in Debug,
physics **147/147**, play **121/121**, kernels **20/20**, audio **14/14**. **Not done since
S7a:** the AArch64 cross-build, the ELF inspection and the package.

## S15 dot panel and rules of EP11

EP9 to EP13 are a later generation of the program. Their common part is `PanelDmd` (the dots,
three fonts, effects 1 to 12) and `PanelRules` (scores in the panel, bonus one line at a time
while the next ball waits, end of game, introduction, pause and questions). EP11 is the first
table on it.

- 12,000 random states of EP11's sensors, kickers and clocks give the same memory, balls and
  texts as the rules decoded from the user's EXE, and up to 191 of the 195 decoded blocks are
  reached. A first run found two errors, now fixed: the slingshots gave points, and hints kept
  the colour of the text before. The panel's effects, the ball end and the screens are outside
  that comparison: they were read against the disassembly and have synthetic unit tests;
- the scripted game (`epic.ep11_demo_game`) lasts 5,278 frames and gives 2,015,000 points since S19: a
  baseline of the port, not a result of the original;
- images of the introduction, prompt, one- and two-player panels, coloured messages, pause,
  question, hidden panel, GAME OVER and final scores were looked at, never compared with the
  original running;
- the physics now reads the sensors down to row 395 instead of 400 for these five tables, and
  keeps one sensor lockout per ball (S17 found that EP9 does it too).

Results at the end of S15: Release **52/52**, no-SDL **32/32**, Python **32/32**; in Debug,
physics **147/147**, play **121/121**, kernels **20/20**, audio **14/14**. **Not done since
S7a:** the AArch64 cross-build, the ELF inspection and the package.

## S8 to S14 rules of EP2 to EP8

Seven tables have hand-written rules on a common engine: EP2 (S8), EP3 (S9), EP4 (S10),
EP7 (S11), EP8 (S12), EP6 (S13) and EP5 (S14). Strings and starting values come from the
user's EXE; the port only holds addresses, message parameters and the logic.

Evidence, for each table:

- the sensor, kicker and mode-clock handlers are compared with the rules decoded from the
  user's EXE, on random states, through `epic-table-rules-probe`. The last runs show no
  difference (EP5: 3 x 4,000 states, then 2,500 more). The comparison tool and the decoded
  rules stay outside the repository. Timers, ball end and screens are outside that
  comparison and were only read against the disassembly;
- a scripted game runs to its end in CTest (`epic.epN_demo_game`):

  | Table | Frames | Score |
  | --- | ---: | ---: |
  | EP2 | 6,767 | 12,785,000 |
  | EP3 | 5,776 | 74,700 |
  | EP4 | 6,976 | 8,450,000 |
  | EP5 | 5,176 | 10,500 |
  | EP6 | 7,376 | 4,905,000 |
  | EP7 | 35,776 | 164,222,815 |
  | EP8 | 20,076 | 54,080,000 |

  These totals are baselines of the port, never results of the original;
- a few images of each table were looked at; none was compared with the original running.

Text effects start and sound differently in EP3 and EP5. The port first used EP1's values for
every table; S14 gives each its own, checked against the code of all thirteen.

Bugs of the original that are kept (with addresses and possible fixes in
`docs/BUGS_ORIGINAUX.md`, which is the list to maintain):

- EP3 to EP8: the demo holds the plunger for ever, so its ball never leaves;
- EP3 never reloads the full palette after the introduction;
- EP4 loses points with the eighth car;
- EP5 forgets the carry between the two halves of the score for bumpers, outlanes and the lit
  hundreds (65,536 points lost); it computes a bonus and never pays it; its extra ball can
  never be lit; the slingshot sound is always replaced by the bumper's; one lit lane has no use;
- EP6 forgets the same carry for the FROG and ANT millions, pays the 10,000,000 award after
  the three-apple one, and never shows a hint that is too long;
- EP7 adds a ramp award to the low half of the score only, and shows one digit of the reefs bonus;
- EP8 gives 20,000,000 for "A HAND FOR 12M", keeps the tilt after a TRY AGAIN ball, and drops
  messages that are too wide.

Results at the end of S14: Release **51/51**, no-SDL **31/31**, Python **32/32**, and
physics, play, kernel and audio in Debug. **Not done since S7a:** the AArch64 cross-build,
the ELF inspection and the package; the figures below for them are S7a's.

## S7a EP1 introduction, demo, hints and option keys

Reconstructed from cs:0000..00CA (command line), cs:03CB..04D2 and cs:1301 (introduction),
cs:0813..0898 (hints), cs:0B03..0B44 (arrows), cs:0B44..0B83 and cs:0C48..0D1A (demo),
cs:0D1D..0DB8 (T), cs:0E3C (view jump of a nudge), cs:0E9D..102B (Enter, M, S) and
cs:308D..314A (view):

- the view is now part of the rules, one value per frame, and the game window is the
  original's: 240 rows shared by the table and the panel at the video split line. The older
  320x260 picture remains with the `--legacy-*` and `--no-presentation` modes;
- the fade-in leaves the palette slightly short of its target, as in the original; the first
  launch after a ball end loads the full one;
- the demo holds the plunger past its full charge, holds a flipper for ten frames when a
  ball is above it, and pushes a ball that has not moved for 25 frames.

**Port additions:** the command-line options, `--no-intro`, the left stick, and the pixel
rows shown when the split falls on an odd video line (rounded to a whole row).

Evidence:

- physics **146/146**, play **121/121**, audio **14/14**, kernel **12/12** (also in Debug),
  Release **44/44**, no-SDL **24/24**, Python **32/32**; every earlier trace and image hash
  is unchanged;
- sixteen code ranges equal the bytes of the user's EP1.EXE; a whole demo game of 6,323
  frames ends by itself with 3,215,000 points; app and native outputs are equal for a waiting
  ball, the introduction and the demo;
- the window loop is tested with a key during the demo and with Escape during and after the
  introduction. Eight images were looked at; none was compared with the original running.

## S6b EP1 pause and quit screens

Reconstructed from cs:0DCB..0DFC (P), cs:0E8A..0E9C (Escape, Q), cs:13DD..14FD (quit
screen), cs:136F (dimming) and cs:3AF8 (panel). Both stop the main loop half-way through a
frame, and the rest of that frame runs once they end:

- P clears the panel and draws the banner. Nothing moves, messages included, until P is
  released, then any key pressed and released. With a tilted ball the panel stays empty
  afterwards and the current mode ends, as in the code;
- Escape or Q shows QUIT? [Y/N] in effect 3. N or J removes the text for two frames and
  goes on; Y or Z runs eighteen dimming passes, dots included, and leaves without GAME OVER.
  The original then gives its menu the same scores as after a finished game, so the port
  opens its high-score prompt;
- B in the quit screen puts ball slot 1 at (100,210) with speed (-40,0).

**Left out:** two developer keys of the quit screen, F1 (typed physics parameters) and F9
(raster timing). **Port additions:** the controller buttons. The neighbouring keys T
(tracking speed), M, S and Enter (panel on/off) came with S7a; F10 (joystick) has no use here.

Evidence:

- physics **143/143**, play **117/117**, audio **14/14**, kernel **12/12** (these four also
  in Debug), Release **42/42**, no-SDL **24/24**, Python **32/32**;
- the key tests, texts, added ball, pass count and mode store equal the bytes of the user's
  EP1.EXE. The banner comes from that file through the existing sprite reader;
- a whole scripted game (2,506 frames) is played twice, once with 21 pauses and 21 refused
  quits. After every frame, balls, player state, lamps, panel, dimming and lane counter are
  equal in both. The same holds in a synthetic test with flippers and nudges held;
- app and native programs give the same traces and images when paused, on the quit screen and
  after leaving. Port baseline of the last trace
  `8961edbee3d8f63960972bff3ef74cae27264aaf364ff9f83f72835de778d513`;
- the real window loop runs under SDL's dummy driver with pushed events: keyboard,
  controller, simplified cycle, and an abandoned game whose score is saved. These four tests
  are new in CTest. In their first version one failed under load, because the test pressed
  the plunger before the loop ran; they now wait for the loop, and 24 copies at once passed;
- four images (pause, question, dimming, end) were looked at. They are not versioned;
- every earlier trace, snapshot and WAV baseline is unchanged.

No comparison with the original running, no human session and no physical controller.

## S6a EP1 games for two to four players

Reconstructed from cs:3436..3463 and cs:352F..358C (change of player), cs:04D2..06DF
(waiting screens), cs:0BB1 (gate at launch), cs:136F, cs:3832.. (end screens) and the
dot-matrix effect 5 (cs:406B..4112):

- the 116 bytes DS 5A6C..5ADF (score, lamps, objectives) are saved for the player whose
  ball ended and loaded for the next one. The ball number goes up, and the turn returns to
  player 1, once everyone has played. TRY AGAIN keeps the player;
- while the ball waits, a counter starts at 150: at 300, SCORES with GO PLAYER n and the
  last player's score in large digits; at 600, the bonus screen again. As in the code,
  that second bonus screen uses the next player's multiplier;
- at launch, the gate pixels follow the player who launches. The diverter pixels do not:
  the original leaves them as the previous player set them;
- end of game, also for one player: PRESS ENTER, five dimming passes, GAME OVER (at most
  410 frames, any key), SCORES (until a key is pressed and released). The original then
  returns to its menu with all the scores; the port asks for the initials of each player whose score
  qualifies. **Port choices:** `--players` and the launcher line replace the original
  menu's player choice, and SCORES stays visible until a new game.

Evidence:

- physics **139/139**, play **113/113**, audio **14/14**, kernel **12/12** (these four also
  in Debug), Release **38/38**, no-SDL **24/24**, Python **32/32**;
- turn code, positions, texts, time limits and the four 116-byte player blocks are compared
  with the user's EP1.EXE. All four blocks equal the live initial one;
- GAME OVER and both score screens with four nine-digit scores match the dot-matrix checks
  (**47,657** ticks in total). The largest score screen uses 1,322 of the 1,350 words.
  Effect 5 is checked against a closed form, not a separate instruction runner;
- six whole scripted games (three for one player, then two, three and four players) end
  after 36 balls and 59,116 frames. On every frame the state of the players who are not
  playing is unchanged; every payment goes to the player whose ball ended; the last screen
  shows the real scores. No ball was replayed there: only synthetic tests cover TRY AGAIN;
- app and native programs give the same trace (720 frames, up to player 3) and the same
  images at 720, 1,800 (waiting SCORES) and 7,300 frames (final SCORES) for a three-player
  scenario. Trace port baseline
  `d97ec1eb9452c75e3fea41c83616eba912098dfd5c0bd659a7ba9992d3f54317`;
- the waiting SCORES, bonus, GAME OVER, final SCORES, launcher and initials screens were
  looked at. They are not versioned;
- every earlier trace, snapshot and WAV baseline is unchanged.

Limits: a score screen above 1,350 words would be refused; that needs scores of at least
ten digits. No comparison with the original running and no human session.

## S5d EP1 lane rotation by default

The original rotates the top lanes on every flipper press without any condition
(cs:102E..1080, before the lamp update). The M3f reconstruction was compared with that
code again and needed no change; only its default did. The rotation now comes with the
original ball cycle, in both programs and the launcher (when its presentation setting is
on). `--legacy-ball-cycle`, `--legacy-dmd` and `--no-presentation` leave it out unless
`--flipper-lane-rotation` is given. Library constructors still leave it off.

Evidence:

- play **108/108** (also in Debug), physics **137/137**, audio **14/14**, kernel **11/11**,
  Release **38/38**, no-SDL **24/24**, Python **32/32**;
- the whole routine, cs:102E..107F, equals the expected bytes in the user's EP1.EXE;
- synthetic: a lit lane is back after four presses of either flipper; the skill lamp is
  written again at its own place until the first lane is entered (cs:1F8E); a tilt changes
  nothing, as the original tests only the keys and a tilt does not clear them;
- the three scripted whole games of S5c now rotate: 145 rotations, exactly one per press,
  all of them moving a lit lane and none during the final prompt. They still last 17,140
  frames. None happened with the skill lamp lit; only the synthetic test covers that;
- for `scenarios/ep1-plunger-flippers.json` (120 frames), app and native traces are
  identical in each mode. New default port baseline
  `5b0fe3a21bb646f5b4fb524545491aa66863c2098cfda15322dc0e4bea34e1fc`. The
  `--legacy-ball-cycle` trace, recorded with the S5c program before the change, is
  unchanged with and without the flag, and so are both M3f baselines. The FA scenario
  has no flipper press and keeps its S5c hashes.

No comparison with the original running and no human session.

## S5c EP1 original ball end, bonus and end of game

Reconstructed from cs:32E9..35D0 (ball end), cs:35D1..3831 (bonus screen), cs:0B83..0C46
(launch), cs:04B4..04D2 (game start), cs:0E72..0E85 (tilt), cs:3AF8..3B6D (panel) and the
dot-matrix tests cs:3E3F..431A. It is now the default of the game; S1b's drain and serve
timing leads to it:

- at serve delay 1: three dimming passes on the palette, lamps 32..41 off, power level 0;
- score equal to the ball's starting score and no tilt: TRY AGAIN, same ball, nothing
  counted. A tilt clears the counters first, so it shows NO BONUS and does end the ball;
- bonus: 400,000, 100,000, 200,000, 60,000 and 300,000 per test, power-up, physical-system
  hole, ramp and left lane, each capped at 99, added once per multiplier step. The
  multiplier returns to 1. The counters are cleared by the next launch, not here;
- next ball: every lamp redrawn, skill lane from the per-frame counter, sweep 15;
- after the third ball everything stops: two frames, PRESS ENTER, then at most 251 frames.
  The original reads only Enter. **Port addition:** a fresh plunger or Space press also
  answers. S6a adds the GAME OVER and SCORES screens that follow;
- a game starts with the ball already in the lane, skill lane 2 and no ball end;
- effects 0 and 100 are static, 2 is TILT's delayed wave, 6 a longer fade.

The original contains SHOOT AGAIN, but its flag DS 0x5885 is only ever cleared, so EP1
never gives an extra ball; the port does not either. A launch released during the serve
countdown postpones the ball end until the ball is next in the lane, as in the code.

`--legacy-ball-cycle` (game only) restores the earlier loop. `--legacy-dmd` and
`--no-presentation` imply it, so all their baselines hold. The launcher uses the original
cycle when its presentation setting is on.

Evidence:

- physics **137/137**, play **106/106**, audio **14/14**, kernel **11/11** (these four also
  in Debug), Release **38/38**, no-SDL **24/24**, Python **32/32**;
- texts, positions, units, clears, limits and lamp stores equal the bytes of the user's
  EP1.EXE, as does the absence of any other reference to DS 0x5885;
- six more real messages match the dot-matrix checks (**47,147** ticks in total). The
  largest bonus screen uses 1,291 of the 1,350 words. Effects 0, 2, 6 and 100 are checked
  against closed forms, not a separate instruction runner;
- three whole games driven only by a scripted plunger and flippers end after nine balls
  (17,140 frames, seven balls with a bonus); every payment equals its counters and the
  paid score reaches the high-score prompt;
- eight images (start, replay, launch, tilt, no bonus, bonus, end) were looked at. They
  are not versioned;
- with `--legacy-ball-cycle`, the S4d trace and snapshot and the S4e WAVs are unchanged.

New default baselines, identical between the app and native CLIs, for the FA scenario. They
differ from S4d by the start message, lit skill lane and panel: trace
`e351bd1c3e827f0e51ac75383d1ab0bcf3b77090823c964b78dcea41b7c6d658`, snapshot
`5a090b74a2b05eb7560ed2798a920a4a74aeb3a4f0e8765cb31630af46c0d04d`.

Not covered: two- to four-player games and their per-player state, the demo, the pause and
score screens, and the introduction scroll. No comparison with the original running, no
listening test and no human session.

## S5b EP1 F9 ramp objectives, modes 3/4 and effect 11

Reconstructed from cs:2AB8..2E9F (ramps), cs:1134..119A (I.Q. message), cs:08E1..0922
(activation sound) and cs:4313..436E (dot-matrix effect 11):

- x below 75 is the left ramp (bit 1), above 280 the right ramp (bit 2), the rest bit 4;
  the bit goes to basic IO, AI and AI2 together. Lockout 35, or 15 after a super jackpot;
- right ramp: first link (level 1, I.Q. 99), then I.Q. x 10,000; in mode 4 it scores
  15,000,000 and ends the mode instead;
- left ramp: 100,000 before the link, then masks 7, 0x0F, 0x1F, 0x0F and exactly 1 for
  5, 10, 20 and 35 million and the activation. Each success clears the next mask;
- AI and database start mode 4 with 10 s and a frame word of -40 or -50, activation
  starts mode 3 with 30 s and -30: the first second is longer, as in the original;
- mode 3 left ramp: 100,000,000, no ramp count. Its order of stores is kept;
- the I.Q. message appears before the ball step when the I.Q. changed and is at least 100;
- activation sound: both sweeps stop, sample 18 at 9000, 9500 and 10000 Hz, 32 frames
  apart, then 11000 Hz silently. A sweep started meanwhile is cancelled but its rate stays;
- effect 11: still until counter 119, sound 14 at 125, one row up per frame, end after 150.

With `--legacy-dmd` or `--no-presentation` the rules and scores are the same; effects 8
and 11 are then diagnosed and leave the previous message alone.

Evidence:

- physics **130/130**, play **100/100**, audio **14/14**, kernel **10/10**, Release
  **38/38**, no-SDL **24/24**, Python **32/32**; the first four suites also pass in Debug;
- limits, masks, awards, clocks, sounds, texts and effect-11 constants equal the bytes of
  the user's EP1.EXE;
- 16 more real messages match the independent dot-matrix checks (45,140 ticks in total).
  Effect 11 is checked against a closed form, not a separate instruction runner;
- the real collision map has F9 pixels on the two ramps only, so the middle branch is
  covered by synthetic tests alone. `run_frame` dispatches both ramps from their pixels;
- of 378 simulated shots from the flippers, 52 reached the left ramp's F9 and 34 the
  right one's, all on the ramp layer. That probe and four check images are not versioned;
- every earlier trace, snapshot and WAV hash is unchanged. No scenario reaches F9, so
  there is no new app/native hash.

No comparison with the original running, no listening test and no human session.

## S5a EP1 right-hole multiball, mode clock and jackpots

Reconstructed from cs:2984..2AB5 (starts), cs:3B6E..3C11 (clock), cs:2EA2..2F39 (left
lane), cs:0A31..0A9A (drain) and cs:308D..30BB (camera target):

- an unarmed, incomplete level 3/5/7 visit first makes the ordinary +5,000,000 award;
- levels 3/5 write slot 0 = (284,318), velocity (0,-400), and slot 1 = (284,336),
  velocity (0,-380), whichever slot is in the hole, then return without object
  writeback: sound 11, lamp 55=1, lockout 15, hole timer 0, 30 s, mode 1, lamp 8=3;
- level 7 writes mode 2 and 30 s, slot 0 position (239,236), slot 1 = (284,336),
  velocity (0,-400), slot 2 = (178,150) at rest, sweep 16 from 16000 Hz and
  `phys_complete=1`. The visiting ball stays held and is ejected as usual;
- sub-pixel accumulators and layers are never written by a start;
- the clock runs after the cooldown decrements and before the drain test. Every 60
  frames it shows the mode text with two font8 digits, capped at 99; at zero it sets
  lamp 8=1 (mode 3 also 48=2, mode 4 also 20=1 and 19=3) and clears the mode;
- FB in mode 1 scores 15,000,000, shows message 2487 and starts sweep 10/15 at 12000 Hz.
  Every other mode takes the ordinary path. The former nonzero-mode refusal is gone;
- any drained ball ends mode 1; the last serve-countdown step clears any mode. Both now
  apply to the simplified ball cycle too. The ball count drops only on an empty table;
- the interactive camera follows the largest y among active balls. With none active it
  rests where it is, a port choice.

Refusals left here: levels 1/>7, an unreadable award text, or a mode word above 4 in the
countdown, none produced by the game. The F5 mode-2 award still needs the strict kernel.
Modes 3 and 4 came with S5b above.

Evidence:

- physics **126/126**, play **99/99**, audio **14/14**, kernel **9/9**, Release **38/38**,
  no-SDL **24/24**, Python **32/32**; the first four suites also pass in Debug;
- 33 store instructions and both text tables equal the bytes of the user's EP1.EXE;
- 120 more real messages (three award texts, the jackpot, 29 countdown values in four
  modes) match the independent dot-matrix oracles: 41,360 ticks in total;
- with real data, in both dot-matrix modes, `run_frame` starts each multiball from the
  hole's pixels, launches the balls, shows 29 after one second and loses one ball at the
  end; FB pays 15,000,000, and F5 pays 60,000,000 with the strict kernel;
- a local image shows both lane balls, then three balls with the countdown. It is not
  versioned;
- every earlier trace, snapshot and WAV hash is unchanged. No scenario reaches a
  multiball, so there is no new app/native hash: only the shared code is tested.

No comparison with the original running and no human play session were done.

## S4e EP1 sound queue, live rate and rate sweeps

`src/game/ep1_sound.*` reproduces the per-frame block cs:0898..09D6 and its words:

- one waiting sound (DS 0x12), replaced by any later request and played at 11000 Hz.
  After a sound, four frames of delay (DS 0x14) remain and count down only while
  another sound waits. Flippers clear the delay; their sound is dropped in a sweep;
- one-shots with their own rate, which then stays in DS 0x0ADC;
- upward sweeps (+2000 Hz every 8 frames up to 24000, then an end sound) and downward
  sweeps (-1000 Hz every 16 frames down to 3000). The downward counter is a byte, so a
  start at 19000 Hz or more stops after 255 frames and leaves its rate behind;
- the dot-matrix effects' direct sounds use the live rate.

Four producers of the same words were missing and now sound: flippers (4), plunger
(0xF006), a fast upward wall hit with exactly nine probes (3) and ball start (5, then
sweep 15 from 5000 Hz). They leave no trace record. The remaining ramp DS 0x0AE5 is
absent: only the mode-3 start at cs:2D32 uses it, and the port does not reach it.

Trace `audio*` records remain the handlers' requests, so every trace and snapshot hash
is unchanged, with or without `--legacy-dmd`. The sounds really played travel in
`StepReport::sound_plays`, which feeds SDL and WAV. This has no legacy option.

Evidence:

- physics **120/120** (5 driver and 3 rules tests), play **99/99**, audio **14/14**,
  Release **38/38**, no-SDL **24/24**, Python **32/32**, Debug play/physics/audio green;
- driver results equal closed-form frame/rate sequences for every start rate used;
- the constants, producers, sweep directions and initial DS words equal the bytes of
  the user's EP1.EXE;
- with real data, a ball on the FB sensor restarts then completes its sweep on the
  expected frames, and app/native SFX WAVs are identical (SHA-256
  `2be8e2b0ec27c82b24de1e71e69ee23f74ea9878ebce2f23f73a02ce34ef556e`).

SFX WAV baselines changed on purpose, both explained by the queue. FA lasts one frame
and is now silent, its sound being heard in the next frame:
`98fa196bf6e013c8d4909d61748dbd844dee582618c923ccebb346c5920b6adf` (with music
`999150f3f1f707e0e551635eaa30a84c24f1fd046cc002d5a4bb74fb92607aa2`). Multi-events plays
two sounds instead of three, the last still waiting at the end:
`a45a6596a093743f0cd99dad9ececa2452fa9575444e27ac88a961b22f648039` (with music
`13b6c7ab8f3f5f5c1256e940df822c826f8afbb2a1726f5891cde44b82314736`).

No listening test and no comparison with the original running were done.

## S4d effect 8, raw award cell and strict DMD by default

- **Effect 8** (cs:41C2..4226) joins the kernel: counter 1..180, sound 0x000E at 105,
  then from 100 each live dot moves by -4 and dies when its new column is <= 5. The
  test follows the subtraction, so columns 0..3 wrap to the previous row. The armed
  hints DS 881 (drop bank) and DS 1458 (right hole) are therefore displayed.
- **Level-6/7 step-16 cell**: 0x0EE27840 (249,722,944) is scored raw like cs:230D..2319.
  The S4c refusal is removed, so every level 1..7 and step 0..16 cell is accepted.
- **Default**: `--strict-dmd` is replaced by the opt-out `--legacy-dmd`, valid only with
  `--game`. The launcher always uses the kernel when its presentation setting is on.
  Existing scenario baselines now run with `--legacy-dmd` and keep their hashes; the
  library constructors still default to the legacy path, which the older tests use.

Evidence:

- kernel **9/9**, play **98/98**, Release **38/38**, no-SDL **24/24**, Python **32/32**,
  Debug play/physics/kernel green;
- effect 8 equals an independent closed form, including appends before and during the
  movement and columns 0..5. With real data, 37 F5 and 2 armed messages (**10,070**
  ticks) match the oracles;
- integration with real data: all **40** F5 actions, and both armed hints expire at 180;
- default traces and snapshots are identical between the app and native CLIs. New port
  baselines: trace
  `093c7e42f8d4447c44aac50178ffc1414a2398cb34a5de56986bd899ab6623aa`, snapshot
  `fec326e5f56b6b2cb70a183ae11bada6f05c43773450701eac86af688f3c2d13`.

The effect-8 result was checked by tests only, not by looking at a rendered frame. The
remaining S4c limits below still apply.

## S4c production strict DMD kernel and F5 timer-65 actions

This section records S4c as validated then; S4d above supersedes its opt-in default,
its refused award cell and its effect-8 limit.

Opt-in (`--strict-dmd`, constructor `strict_dmd`), default off. Construction fails
if the presentation path or the decoded kernel data is missing: there is no fallback
to the static approximation, and the renderer uses only the kernel's last plot.

`src/game/ep1_dmd_kernel.*` holds one raw list, delay buffer, scratch, counter, step,
fade and DAC grey for `dmd_message` cs:15DE, the primary fonts cs:584B/58B8, the
appends cs:5926/59AC, effects 1 (cs:3E3F), 3 (cs:3F60) and 9 (cs:4229) and the shared
plot cs:43EA..4425. The object pointer 2623:050C is represented by the end of the
list. F5 follows cs:2258..2376. Evidence is static disassembly only.

### Evidence

- `epic-dmd-kernel-tests` **8/8**: tick-by-tick comparison with the independent
  AL=1/AL=3 runners and with the legacy rasterizer/effect-9 code, including mid-message
  appends, effect changes, blank text, atomic refusals and the 1350/1351 boundary.
- `epic-dmd-kernel-real-data-tests`: **37** F5 messages, **9,710** ticks equal to the
  oracles with the user's EXE tables and fonts; skip **77** without data.
- `epic-play-tests` **96/96** (9 new): natural entry, order sweep/message/lamp/number/
  refresh, step cap, level clamp, mode 2, 13 refusal cases with DS, presentation and
  player state unchanged, fade/expiry, trace and renderer exclusivity.
- EP1 integration with real data: all 38 accepted level/step actions, both refused
  cells, one visit from the real F5 pixels to eject, and app/native trace parity.
- A headless snapshot of the real hint was inspected at frames 30 and 235.
- Release **38/38**, `EPIC_BUILD_SDL=OFF` **24/24**, Python **32/32**, Debug play/
  physics/kernel green. Every earlier scenario hash is unchanged.

### Limits

- Agreement with the oracles is not agreement with the original running: all were
  derived from the same static disassembly.
- (Resolved in S4e.) The AL=1 fade sound keeps its explicit pan but uses the default rate. The original
  reads the live word DS 0x0ADC, which sweeps and other handlers change; the port does
  not model it.
- Raw 0x0EE27840 at level 6/7 step 16 is refused, not awarded or corrected. F5 then
  stays at timer 66 until the step is reset; the original would score it.
- Effect 8 and effects 2/4..7/10/11 stay refused. No production path enters mode 2.
- Scratch and fade restart with a new game, a port simplification. DAC 255 returns to
  the table palette after expiry instead of keeping the last grey.
- The launcher does not expose the option.

## M4a deterministic SFX mixer and SDL audio

The integrated build passes **24/24 CTest entries**, adding `epic.audio_unit`
and `epic.audio_real_data` to the 22 earlier tests. All **14/14 real banks**
produce **1,356 nonzero PCM renders** at source rates 3000/11000/24000 Hz and
output rates 11025/48000 Hz. Missing banks skip with 77.

The mixer implements four voices in round-robin order 1→2→3→0, oldest-voice
replacement, signed 8-bit samples scaled by 1/128, 16.16 steps
`floor(rate*65536/output_rate)`, nearest/linear interpolation, stop/start/
stopAll and hard clipping. Pan and master/SFX balance are estimates, not
measurements of MASI. Invalid sample/rate consumes no voice.

Offline events use `floor(frame * output_rate * 50 / 2997)` and stable ordering,
with sweep ticks before an event at the same sample. WAV is stereo PCM16 at
48 kHz with a 44-byte RIFF header. Real-time SDL uses preallocated buffers and
an SPSC queue without allocation or locks on the normal callback path. Dummy
smoke reports one callback, 1,024 rendered frames, zero callback errors and zero
dropped commands. `--mute` also succeeds with an intentionally invalid audio
driver, proving that audio is not initialized.

Versioned WAV results at that stage, byte-identical between CLIs. S4e replaces these
baselines and the diagnostic-only handling of sweeps described below:

| Scenario | SHA-256 | Frames | Events | PCM peak |
| --- | --- | ---: | ---: | ---: |
| FA | `e9e4e705b321cec5a63a3bd00d0494bd480efc129a9216039a12be5c531ea971` | 801 | 1 | 14,630 |
| Multi-events | `b5861b3f6aeb1758dc1e6b91d599535e06115fa120539f07404792429543b433` | 16,017 | 3 | 22,694 |

Twenty-seven trace/BMP pairs (54 files) are identical across default,
`--no-audio` and `--mute`. Original `audio_sweep` diagnostics are counted as
`unsupported_sweeps` because their counter/mask/limit is insufficient to
reconstruct the original retrigger train; no timing is invented. Generic
continuous mixer sweeps are implemented and tested.

The main AArch64 build also passed ELF inspection: `epic-pinball` is 939,208
bytes with SDL/libm/libc/libpthread/libdl dependencies, empty RPATH, stripped
symbols and maximum glibc 2.17. An unused lambda capture was cleaned up after
that build and requires the next rebuild. No PSM music, PC-speaker fallback,
listening test, human real-time validation, latency/glitch measurement or
AArch64 hardware execution is claimed.

## M4b1 offline PSM music and libopenmpt builds

The integrated build passes **27/27 CTest entries**. `cmake/Libopenmpt.cmake`
fetches the pinned 0.8.11 archive, verifies its SHA-256 and builds exactly 149
baseline translation units with no `NO_REVERB` or `NO_PLUGINS`. MSVC uses
`/EHsc /GR` and the MSVC runtime (`MSVCP140.dll`, `VCRUNTIME140.dll` and
`VCRUNTIME140_1.dll`), not the MinGW proof ABI. AArch64 uses Zig/libc++ and
passes ELF inspection with maximum glibc **2.27**, empty RPATH and no dynamic
libstdc++/libc++.

`PsmMusic` creates/configures modules on the control thread, uses repeat -1,
preallocated buffers and `openmpt_free_string` RAII, and destroys only after
rendering stops. Pause/resume preserves position. All 14 commercial modules
were read locally, never copied into the repository:

| Module | Channels | Orders | Subsongs | Duration (s) |
| --- | ---: | ---: | ---: | ---: |
| SONG0 | 8 | 16 | 1 | 61.6533 |
| SONG1 | 4 | 26 | 1 | 111.18 |
| SONG2 | 4 | 11 | 1 | 63.36 |
| SONG3 | 4 | 21 | 1 | 153.6 |
| SONG4 | 4 | 10 | 1 | 73.84 |
| SONG5 | 4 | 4 | 1 | 46.08 |
| SONG6 | 4 | 51 | 1 | 153.952 |
| SONG7 | 4 | 27 | 1 | 138.24 |
| SONG8 | 4 | 18 | 1 | 34.8035 |
| SONG9 | 4 | 15 | 1 | 55.38 |
| SONG10 | 4 | 20 | 1 | 81.28 |
| SONG11 | 4 | 28 | 1 | 170.8667 |
| SONG12 | 4 | 14 | 1 | 65.92 |
| SONG13 | 8 | 24 | 1 | 93.056 |

Every module renders 48,000 initial nonzero frames, repeats after a near-end
seek and preserves pause/resume position and frame counters. `--no-music`
preserves the exact M4a WAVs. Music-enabled results at that stage (replaced by
S4e), identical between CLIs:

| Scenario | WAV SHA-256 with music | WAV SHA-256 with `--no-music` |
| --- | --- | --- |
| FA | `33e68f6d4bf8ac053c5d12c70f52285968398c881330e042a779ffdb8d76b0f7` | `e9e4e705b321cec5a63a3bd00d0494bd480efc129a9216039a12be5c531ea971` |
| Multi-events | `e41195e31c098131223504f4d6b8bb91dc4f81526495e4480817d70e9a1e5a71` | `b5861b3f6aeb1758dc1e6b91d599535e06115fa120539f07404792429543b433` |

Traces and snapshots are unchanged by the music option. `--play` remains silent
with WAV SHA-256 `98fa196bf6e013c8d4909d61748dbd844dee582618c923ccebb346c5920b6adf`.
This stage was offline validation only; gains, pan and clipping remain estimates,
not proof of original MASI fidelity.

## M4b2 real-time audio and license packaging

The integrated build passes **28/28 CTest entries**. `PsmMusic` is now created
and configured before `SDL_OpenAudioDevice`, with 4096-frame preallocated
stereo buffers and SPSC pause/resume/stop/start/gain commands. No module,
metadata or string creation/destruction occurs in the callback; destruction is
after SDL closes. Stop/start silences and resumes without destroying or
rewinding the module.

Local dummy verification reports `music=on`, **1,024 music frames and 1,024
nonzero frames**, zero callback errors and zero queue drops. `--no-music`
reports zero music/nonzero frames, and `--mute` with an invalid driver reports
no audio device initialized. Pause/resume preserves exact position and counter;
stop/start and device restart also pass. Timings are descriptive only, not a
real-time deadline or glitch-free guarantee.

An initial subagent report listed a **1,598,117-byte** package with SHA-256
`073ef189abf5415c44498e0e7ac42c80c986e3084cede20f89adfc8a274a0fab`.
That result was historical, not accepted as the current artifact. The main
session regenerated the stale `runtime_linkage` metadata through the build,
then reproduced the AArch64 binary and package independently. The current
M4b2 package contains **27 files + 4 directories**, is **1,598,101 bytes** and
has SHA-256
`6edce6b0f5111e67b10f616a1f7d563fe59ce1fe8836fadf460d6d22755d19a0`.
Two consecutive packaging runs produced identical bytes; its `epic-pinball`
binary is 2,694,496 bytes.

The package includes 13 notices, adding the six audio notices for libopenmpt,
MPT BSD/BSL, TinyFFT, DigiBooster Echo and MO3/OPL/Opal attributions. A
`-fmacro-prefix-map` build fix removes libopenmpt `__FILE__` build paths without
disabling assertions. No commercial asset, source archive, SDL stub or separate
libopenmpt binary is included.

## M4b2 PortMaster AArch64 build and package (historical)

`python tools/portmaster/build.py --version 0.1.0` cross-built both executables
with Zig 0.16.0 and SDL 2.0.12 headers. The 119 compiler warnings came from
Zig's libc++ nullability annotations, not from project sources.

Independent ELF inspection passed for both binaries:

- ELF64 little-endian AArch64, executable and stripped;
- `epic-pinball` needs `libSDL2-2.0.so.0`, libm, libc, libpthread and libdl;
- `epic-data` needs libc, libpthread and libdl, not SDL;
- empty RPATH/RUNPATH, no build-path dependency and no dynamic libstdc++/libc++;
- all observed glibc requirements are below the 2.28 ceiling; the maximum for
  `epic-pinball` is **2.27**.

The M4b2 package has 27 files + 4 directories and is 1,598,101 bytes,
with SHA-256 `6edce6b0f5111e67b10f616a1f7d563fe59ce1fe8836fadf460d6d22755d19a0`.
Two consecutive packaging runs produced identical bytes. Its `epic-pinball`
binary is 2,694,496 bytes and passes AArch64, SDL/libm/libc/libpthread/libdl,
maximum glibc 2.27, empty-RPATH and stripped checks. All 13 license notices are
present, and no commercial asset, source archive or stub is included.
**No QEMU or physical-console run has been performed**, so it remains
WIP/experimental.

## M5a custom launcher, persistence and high scores

The main-session Visual Studio 2022 x64 Release build passed **29/29 CTest
entries**, including the existing physics/presentation/audio parity checks and
the new real-process persistence test. Direct executables reported:

- `epic-unit-tests.exe`: **39/42 passed, 3 skipped**. The only skips are three
  symlink fixtures for which Windows reports `ERROR_PRIVILEGE_NOT_HELD`;
  other fixture errors fail the test.
- `epic-play-tests.exe`: **30/30 passed** at the M5a baseline; later slices are recorded separately.
- `python -m unittest discover -s tests -p "test_*.py" -v`: **31/31 passed**.

The custom launcher smoke tests passed for an explicit `--launcher` (3 frames),
the existing PortMaster `--data ... --saves ... --fullscreen` alias (2 frames),
and EP1 `--game` (2 frames). The last reported 1,024 nonzero music frames,
1,024 total music frames, zero callback errors and zero queue drops with SDL's
dummy driver. These are counters, not a listening or glitch-free proof.

The real-data integration command:

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy EPIC_TEST_TEMP="<approved-temp>" \
  build/Release/epic-ep1-game-integration-tests.exe --mode smoke --data data \
  --pinball build/Release/epic-pinball.exe --physics build/Release/epic-physics.exe
```

produced both expected passes, including `M3a real FA score 2050000, game-over
initials, rank #1, atomic save/restart and BMP frames`. The scenario reaches
2,050,000 points, calls `ball_lost()` three times, enters `MAA`, saves rank #1
and reloads it. A separate SDL dummy regression verifies actual window geometry
through **320×260 → 640×480 → 320×260**, covering the initials/rank transition
that isolated BMP checks could not catch.

Persistence regressions for current-directory changes, stale instances and
non-regular-file I/O were reproduced failing before their fixes. The final code
uses stable absolute paths, final-symlink refusal, exclusive temporary files,
per-file locks around read/diagnostic/quarantine/write, and local high-score
copies committed only after a successful write. A failed insertion preserves
the previous in-memory book. Three threads and, separately, three real child
processes preserve all six test scores; the process test also keeps settings
valid during concurrent readers/writers. Three consecutive process-test runs
passed:

```sh
EPIC_TEST_TEMP="<approved-temp>" build/Release/epic-persistence-process-tests.exe
# Three persistence processes preserved six high scores and valid settings
```

The persistence threat model is accidental conflicts between cooperating port
processes with stable directory topology, not a hostile local attacker swapping
parents during a call. Low-level `atomic_write_text` callers must provide their
own synchronization. Linux quarantine requires `renameat2(RENAME_NOREPLACE)`;
there is no `link()+unlink()` fallback. Power-loss durability, fault injection
for close/rename failures and concurrent-reader stress on Windows remain
unvalidated.

The M5a `python tools/portmaster/build.py --version 0.1.0` cross-build passed.
Independent ELF inspection reported `epic-pinball` at **2,803,488 bytes** and
`epic-data` at **531,304 bytes**, with maximum glibc **2.27** and **2.17**
respectively. Two consecutive packages were identical. The historical M5a ZIP
was **1,650,374 bytes**, with SHA-256
`493d4d3dc2b099335b7e8e8a88e0ef79ae6818487c37eb1cd7325446fa9f1c19`.

## M3c AArch64 build and package (historical)

The final M3c `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,805,040 bytes**, AArch64, stripped, empty RPATH/RUNPATH,
  SDL2/libm/libc/libpthread/libdl dependencies and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, AArch64, stripped, empty RPATH/RUNPATH, no SDL
  dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical M3c ZIP is **1,650,836 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`084ac1a73bc48afc4f70eea1efc94d9b848ca80cec49358b9e233c814232e648`.
The full **31/31 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M2f AArch64 build and package (historical)

The final M2f `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,813,600 bytes**, AArch64, stripped, empty RPATH/RUNPATH,
  SDL2/libm/libc/libpthread/libdl dependencies and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, AArch64, stripped, empty RPATH/RUNPATH, no SDL
  dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical M2f ZIP is **1,654,614 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`a0f02f9d55fa02a3026d43409d13a643759423f0f39b7618da72a4be6b6f06ab`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. EP7 M2f is not exposed by the
package's launcher. No QEMU, AArch64 execution or physical-console trial has
been performed; the package remains WIP/experimental.

## M3d AArch64 build and package (historical)

The final M3d `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,813,744 bytes**, AArch64, stripped, empty RPATH/RUNPATH,
  SDL2/libm/libc/libpthread/libdl dependencies and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, AArch64, stripped, empty RPATH/RUNPATH, no SDL
  dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical M3d ZIP is **1,654,581 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`9e922bc0567c2e2d4b33a937dc56729f6bd93376a1a5fad61578b183cd789738`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M3e AArch64 build and package (historical)

The final M3e `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,814,080 bytes**, AArch64, stripped, empty RPATH/RUNPATH,
  SDL2/libm/libc/libpthread/libdl dependencies and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, AArch64, stripped, empty RPATH/RUNPATH, no SDL
  dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical M3e ZIP is **1,654,486 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`adafb3415e23691b8ed006ca4ac648607684b42cf5e36f2e4b1161e22ab3c953`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M3f AArch64 build and package (historical)

The final M3f `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,815,312 bytes**, AArch64, stripped, empty RPATH/RUNPATH,
  SDL2/libm/libc/libpthread/libdl dependencies and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, AArch64, stripped, empty RPATH/RUNPATH, no SDL
  dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical M3f ZIP is **1,654,948 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`6c4d3cf3a46cf690e0dca93e361241701ef76a535e906f2a0a7169ea630c56be`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M3h AArch64 build and package (historical)

Focused re-review found no concrete remaining blocker. The final M3h
`python tools/portmaster/build.py --version 0.1.0` cross-build passed.
Independent ELF inspection reports:

- `epic-pinball`: **2,817,728 bytes**, SHA-256
  `5ea95cd5454e7c192cc300f54e64a6abba95baedcb55da3024cce9844fcc9884`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Four consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical M3h ZIP is **1,656,086 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`0b6974dfd0a03c92e31c06978947efa431ad1a01ca0444144bcde02ae73ce337`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M3i AArch64 build and package (historical)

The final M3i `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,818,736 bytes**, SHA-256
  `2d47b0eb5ac9ae09448ec5c2c106b5201acefa4a5882f5f6af89757ea76f5ac2`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Consecutive `package.py --allow-wip --overwrite` runs produced identical bytes.
The historical M3i ZIP is **1,656,533 bytes**, with **27 files + 4 directories**,
all 13 planned license files, no forbidden payload entries and a matching
sidecar. Its SHA-256 is
`65d76b259bad9a2d812057dd9f45ffec1a3fad5b6db27b72bd657155bc25b9e0`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M3j AArch64 build and package (historical)

The final M3j `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,820,064 bytes**, SHA-256
  `6b41dc267c1c81c01bd023ab94cf8e214ad83aa32e8b8a7db6c79ae27c53a883`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Consecutive `package.py --allow-wip --overwrite` runs produced identical bytes.
The historical M3j ZIP is **1,657,254 bytes**, with **27 files + 4 directories**,
all 13 planned license files, no forbidden payload entries and a matching
sidecar. Its SHA-256 is
`60c2e6fcb8c2dd01a832cf1cdeb2954b970c833f073fa828a4ba1931e5464a29`.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## M3k AArch64 build and package

The final M3k `python tools/portmaster/build.py --version 0.1.0` cross-build
passed. Independent ELF inspection reports:

- `epic-pinball`: **2,825,048 bytes**, SHA-256
  `d5095bc50d3faad967394b769a02e2bb993fb78bceceb68738c3ddb88125bebd`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Consecutive `package.py --allow-wip --overwrite` runs produced identical bytes.
The historical M3k ZIP is **1,659,878 bytes**, with **27 files + 4 directories**,
all 13 planned license files, no forbidden payload entries and a matching
sidecar. Its SHA-256 is
`b3046cc9b682c0ce834531fabb89ba8f6e1f21bf81d7122baf1d076e7e2331d6`.
The full **32/32 Python suite** passed against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. It predates S1a/S1b.

## S1a/S1b AArch64 build and package

The final S1b `python tools/portmaster/build.py --version 0.1.0` cross-build
passed after the review fixes. Independent ELF inspection reports:

- `epic-pinball`: **2,826,424 bytes**, SHA-256
  `7d2f17b753eaf4c48cf70e49109010ca8d6825ccf4a4686d0633417fdcef5b9d`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical S1a/S1b ZIP is **1,660,484 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`4bdc05dd3c213129fc910126f6377889ad72c0c22391366867e7261c673ebfba`.
The full **32/32 Python suite** passed against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. It predates S2.

## S2 AArch64 build and package

The final S2 `python tools/portmaster/build.py --version 0.1.0` cross-build
passed after the review fixes. Independent ELF inspection reports:

- `epic-pinball`: **2,828,576 bytes**, SHA-256
  `816598a26cee7e8a46e0fd58327cdd9952943cdd123a8d397d7f505c1a98ecce`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical S2 ZIP is **1,661,818 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`12056ec638818c8a45fe3bd2fb8eaf1e3dfad8b10b017bc7da1a755d09685276`.
The full **32/32 Python suite** passed against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. It predates S3a/S3b.

## S3a/S3b AArch64 build and package

The final combined S3 `python tools/portmaster/build.py --version 0.1.0`
cross-build passed. Independent ELF inspection reports:

- `epic-pinball`: **2,833,504 bytes**, SHA-256
  `64b7c01f980b896f2af87ca395fd02117bd31ec8caad6c1e9961d1d9d5883069`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical S3a/S3b ZIP is **1,664,339 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`bc161ac7f8a18b38516412f4e8eb717ea5074ad054f7008d66d69d726097cc6e`.
The full **32/32 Python suite** passed against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. It predates the DMD data-only decoder.

## S4a0 DMD data-only AArch64 build and package

The additive data-only `python tools/portmaster/build.py --version 0.1.0`
cross-build passed. Independent ELF inspection reports:

- `epic-pinball`: **2,837,624 bytes**, SHA-256
  `9ab4fd137c66a0df74d864c2c379a598a211a6cfadd51f2e35f70eb0b514deb3`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical DMD data-only ZIP is **1,666,533 bytes**, with **27 files +
4 directories**, all 13 planned license files, no forbidden payload entries and
a matching sidecar. Its SHA-256 is
`87e05328d31a57061c55737963bf71a1b3f54349ed9f707a4db88bfb4b0a7935`.
The full **32/32 Python suite** passed against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. It predates bounded F5 and the
test-only semantic validator.

## Historical S4a/S4b0 bounded F5 and test-only validator AArch64 package

The bounded-F5/test-only-validator `python tools/portmaster/build.py --version
0.1.0` cross-build passed. Independent ELF inspection reports:

- `epic-pinball`: **2,838,824 bytes**, SHA-256
  `7e7c1d2308b960f482724adb1d7a79a6494fa5e831a7c09e15798a8beb7b1c9d`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical bounded-F5/test-only-validator ZIP is **1,666,914 bytes**,
with **27 files + 4 directories**, all 13 planned license files, no forbidden
payload entries and a matching sidecar. Its SHA-256 is
`5f10b267ca6406b8c38e7f592005c872bba81882b34319137cc91c68f5dabe62`.
It predates the strict AL=1/AL=3 runners and persistent TextRef infrastructure.
The full **32/32 Python suite** passes against this package, including exact
allowlist, reproducibility, changed-binary rejection and
commercial-asset/source/stub exclusions. Only `data/PUT_GAME_DATA_HERE.txt` is
present under the package data directory, and no `semantic` entries are present.
The package adds bounded F5 entry/timer-35/eject only; timer-65 awards/hints
remain refused and the semantic decoder is absent. No QEMU, AArch64 execution or
physical-console trial has been performed; the package remains WIP/experimental.

## S4b1 strict infrastructure AArch64 build and package

The S4b1 `python tools/portmaster/build.py --version 0.1.0` cross-build passed.
Independent ELF inspection reports:

- `epic-pinball`: **2,840,632 bytes**, SHA-256
  `b9282aa735ae2eea6f0f71d52cb7d4fda91f5ec059e2a35280d54d9072904c87`, AArch64,
  stripped, empty RPATH/RUNPATH, SDL2/libm/libc/libpthread/libdl dependencies
  and maximum glibc **2.27**;
- `epic-data`: **531,304 bytes**, SHA-256
  `91fa2afd4b74e509377471a7ff5310bf540be535e5e2ff8d4b7d9840f97b234f`, AArch64,
  stripped, empty RPATH/RUNPATH, no SDL dependency and maximum glibc **2.17**.

Two consecutive `package.py --allow-wip --overwrite` runs produced identical
bytes. The historical S4b1 ZIP is **1,667,903 bytes**, with **27 files + 4
directories**, all 13 planned license files, no forbidden payload entries and a
matching sidecar. Its SHA-256 is
`138ee475fbfe99b5c245f2a47045dbef2cdc0252767026c95f02cbc6a0966bac`.
`SHA256SUMS` matches both packaged binaries. No `strict_al*`, `dmd_semantics`,
commercial-data or SDL-stub entries are present; the only data file is
`PUT_GAME_DATA_HERE.txt`. The full **32/32 Python suite** passes against this
package, including exact allowlist, reproducibility, changed-binary rejection
and commercial-asset/source/stub exclusions.

The package contains the production TextRef metadata changes but no strict
runner, semantic decoder, production TextRef producer or F5 timer-65 action.
No QEMU, AArch64 execution or physical-console trial has been performed; the
package remains WIP/experimental and no official PortMaster acceptance is
claimed.

## S7a AArch64 build and package

- `epic-pinball`: **2,902,536 bytes**, SHA-256
  `aed48f3e83b02c79f46a7e9d36e3d8f58e23a57b9abf42bdc490807016c6f624`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S6b, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,698,389 bytes**, 27 files + 4
directories, SHA-256
`7f5d4ad6c67a58c456d62ccead3d537fc00d1fc0c4cee4af3b05108e681a46b6`, with a
matching sidecar. No QEMU, AArch64 execution or console trial.

## S6b AArch64 build and package

Historical; superseded by the S7a package above.

- `epic-pinball`: **2,892,504 bytes**, SHA-256
  `37c5f14dda02ddbca6d398fb048b48f8c55e4b50f6fac91b1bd5a1063ad21815`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S6a, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,693,424 bytes**, 27 files + 4
directories, SHA-256
`f0a7a5e00dc7319e518ae8605454fffb7942ad59574abcf00b9389713517bfec`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S6a AArch64 build and package

Historical; superseded by the S6b package above.

- `epic-pinball`: **2,887,912 bytes**, SHA-256
  `bc6e5c96b98ce20ec15fd02e4fe7ac6c079c00fe8e0e94e20e13b35dfcac0ca8`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S5d, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,691,441 bytes**, 27 files + 4
directories, SHA-256
`88cff6159fc893d47b24054bc94b8a3f79d57762146ff4c00d51cdcfa782294a`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S5d AArch64 build and package

Historical; superseded by the S6a package above.

- `epic-pinball`: **2,880,712 bytes**, SHA-256
  `c27b654cbfa134b467dcd3eaed0ec2b2916fe083467d0ac50a4cf241fb6900d2`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S5c, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,687,709 bytes**, 27 files + 4
directories, SHA-256
`5262aa8e4a43e71e3c164471ec9b34f24ca9fdc3484d6148aa2cc95203883ff3`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S5c AArch64 build and package

Historical; superseded by the S5d package above.

- `epic-pinball`: **2,880,520 bytes**, SHA-256
  `aaf14e8c107dd7977280c21bdc6788378fefc0679d20924d74b7267e9aebab0c`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S5b, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,687,655 bytes**, 27 files + 4
directories, SHA-256
`795ba29393f4cc38a99bb531634613baeb1d35b6e6ff6f0de7557f07d319757c`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S5b AArch64 build and package

Historical; superseded by the S5c package above.

- `epic-pinball`: **2,872,376 bytes**, SHA-256
  `eb4bfe873fb7569e20387597d92c3e0e67cb908516b36293656aa07687b3bab8`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S5a, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,683,462 bytes**, 27 files + 4
directories, SHA-256
`8df58a82c5499d9d00dc88daad4278d4846721f7a1b3d7a76aa1c27e053e4196`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S5a AArch64 build and package

Historical; superseded by the S5b package above.

- `epic-pinball`: **2,865,128 bytes**, SHA-256
  `befc28fbcbc6a6de5f9070c031ed08a1b8650f8720faeeae4993d12d5dee1fc7`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S4e, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,680,529 bytes**, 27 files + 4
directories, SHA-256
`7103a021523d910fb427b31143900f58159f51242df9b835c0515cf78e78e770`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S4e AArch64 build and package

Historical; superseded by the S5a package above.

- `epic-pinball`: **2,861,624 bytes**, SHA-256
  `163f675ba446dd1a366d0c333891ac9e899e026a577ac7f409ce9b1c4e9712a8`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S4d, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,678,564 bytes**, 27 files + 4
directories, SHA-256
`325103a9267f8e1cf16c2ffd2667683e273f60de94f21caeb39e7a57f7fbfa5d`, with a
matching sidecar. The 32 Python tests pass against it. No QEMU, AArch64 execution or
console trial.

## S4d AArch64 build and package

Historical; superseded by the S4e package above.

- `epic-pinball`: **2,856,872 bytes**, SHA-256
  `79d15c86ad220132d25348fbdd8c70de5a26d5473cbcea90f51d8294c06cd7e3`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S4c, maximum glibc **2.27**;
- `epic-data`: unchanged (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,676,154 bytes**, 27 files + 4
directories, SHA-256
`55e201d10032833f33f8c213bb2fa8e8e1d45974613b6a337c27114c83308729`, with a
matching sidecar. The 32 Python tests pass against it. The strict runners and the
semantic validator are absent. No QEMU, AArch64 execution or console trial.

## S4c strict DMD kernel AArch64 build and package

Historical; superseded by the S4d package above.

- `epic-pinball`: **2,856,712 bytes**, SHA-256
  `eb18a3c4b937039a9f69b01edca0c58c3f5e29159613f3c81004d56355d32ca6`, AArch64, stripped,
  empty RPATH/RUNPATH, same dependencies as S4b1, maximum glibc **2.27**;
- `epic-data`: unchanged from S4b1 (**531,304 bytes**, glibc **2.17**).

Two consecutive packages were identical: **1,676,068 bytes**, 27 files + 4
directories, SHA-256
`dba95fb046a229a8289fffe028191f2622d36b45f3d938b32bf56d18ff563576`, with a
matching sidecar. The 32 Python tests pass against it. The strict runners and the
semantic validator are absent. No QEMU, AArch64 execution or console trial.

## Repository tool tests already run

| Command | Result |
| --- | --- |
| `python -m unittest discover -s tests -p "test_rea.py" -v` | 6 tests passed |
| `python tests/test_portmaster.py` | 13 tests passed, including the real AArch64 package test |
| `python tests/test_icon.py` | 2 tests passed |
| `python -m py_compile …` for the analysis/PortMaster/art scripts | passed |
| `python -m unittest discover -s tests -p "test_*.py" -v` | 32/32 tests passed, including scenario bounds, EP7 scope, persistence-state ignores and the real AArch64 package test |
| JSON, XML and YAML parsing; launcher/hook syntax with Git Bash | passed |

Most PortMaster policy tests use stand-in binaries. `test_real_build` also
packages the actual AArch64 build. These tests prove the allowlist,
reproducible ZIP, metadata, launcher syntax, ELF checks and rejection rules;
they do not prove console behavior.

## Not yet validated

- The static viewer and M5a custom launcher have only been exercised with
  SDL's dummy driver; no interactive human window or physical-controller
  session has been run.
- EP1/EP2/EP13 physics, EP7 M2f flat-wall only,
  M3a/M3b/M3c/M3d/M3e/M3f/M3g/M3h/M3i/M3j/M3k partial rules/presentation,
  S1a state scopes, S1b constructor-only drain/serve timing, S2 diverter/pixel
  writes, S3a/S3b non-multiball physical progression, S4a0 data-only layout
  decoding, S4a bounded F5 entry/timer-35/eject, S4b0 test-only semantic
  validation and M4a/M4b audio are validated as headless/scripted/dummy-callback
  slices; no prolonged human
  session or listening test has been run. M3k covers FB mode 0 and the
  presentation-gated kicker award/effect 9; S5a covers modes 1/2 and the right-hole
  multiballs, S5b the F9 ramps and modes 3/4, S5c the one-player ball
  end, bonus and end of game, S5d the default lane rotation, S6a games for two to four
  players and the end screens, S6b the pause and quit screens, S7a the introduction, the demo and the option keys.
  S2 does not validate arbitrary nonzero direct-entry AH or original live
  graphics reset/consumer behavior; its outside-byte reset preservation is an
  explicit port policy. Ordinary right-hole persistence and the level>7
  armed-drop refusal are explicit port policies. Effects 3/8 are displayed by the
  default kernel only, not with `--legacy-dmd`. S4a0 does not validate complete instruction semantics, primary
  routines, font contents or strict capabilities. S4b0 is test-only and does not
  prove relocated runtime memory, dynamic pointers, font contents or out-of-range
  callees. The S4c/S4d production kernel and F5 actions are checked only
  against static analysis and independent port code. EP7's `flat_wall_only`
  scope stays headless and separate from its rules. No complete gameplay session is claimed;
  M5a is explicitly a custom port menu, separate from the original one of S18.
- No Linux desktop, AArch64/QEMU or physical PortMaster trial has been run.
  POSIX persistence and quarantine paths were cross-compiled but not executed
  on Linux; XDG selection also lacks a runtime test.
- The three Windows symlink runtime cases are skipped for missing privilege.
  Hostile directory-topology races are outside the documented threat model.
  Power-loss durability, close/rename fault injection and Windows
  concurrent-reader stress remain unvalidated.
- No manual full game or careful listening test has been run.

Update this document with exact commands and outcomes as each vertical slice
lands; do not copy test totals from the reference project.
