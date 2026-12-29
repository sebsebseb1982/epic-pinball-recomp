#include "audio/offline.h"
#include "core/data_locator.h"
#include "engine/physics_data.h"
#include "engine/table_assets.h"
#include "game/classic_physics.h"
#include "game/scenario.h"
#include "game/trace.h"
#include "platform/framebuffer.h"
#include "platform/game_audio.h"
#include "platform/play_sandbox.h"
#include "platform/viewer.h"
#include "platform/viewer_options.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using epic::engine::TableAssets;
using epic::game::ClassicPhysics;

struct Arguments {
    fs::path data;
    fs::path scenario;
    fs::path trace;
    fs::path snapshot;
    fs::path wav;
    int table = 0;
    std::uint32_t frames = 0;
    bool frames_present = false;
    bool inspect_table = false;
    bool check_tables = false;
    bool game = false;
    bool presentation_enabled = true;
    bool flipper_lane_rotation = false;
    bool legacy_dmd = false;
    bool legacy_ball_cycle = false;
    unsigned players = 0; // Zero when not given.
    std::optional<unsigned> balls;
    std::optional<int> gravity;
    bool demo = false;
    bool intro = false;
    bool window = false;
    bool audio_enabled = true;
    bool music_enabled = true;
    bool help = false;
};

void help(std::ostream& output) {
    output <<
        "epic-physics - EP1/EP2/EP7-flat-wall/limited-EP13 sandboxes, partial EP1 M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k + M4a SFX and inspection\n\n"
        "Usage:\n"
        "  epic-physics --data DIR --table 1|2|7|13 --frames N [--scenario FILE]\n"
        "               EP7 requires the explicit M2f flat-wall scenario policy described below\n"
        "               [--trace FILE.jsonl] [--snapshot FILE.bmp] [--wav FILE.wav]\n"
        "  epic-physics --data DIR --table 1 --game [--no-presentation | --legacy-dmd]\n"
        "               [--legacy-ball-cycle] [--flipper-lane-rotation] [--players N] [--frames N]\n"
        "               [--balls N] [--gravity N] [--demo] [--intro] [--window]\n"
        "               --scenario FILE\n"
        "               [--trace FILE.jsonl] [--snapshot FILE.bmp] [--wav FILE.wav] [--mute] [--no-music]\n"
        "  epic-physics --data DIR --inspect-table N\n"
        "  epic-physics --data DIR --check-tables\n"
        "  epic-physics --help\n\n"
        "--game is the same headless EP1 M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k partial-rules path as epic-pinball, without\n"
        "SDL. EP2/EP13 are refused. --no-presentation retains the exact M3a trace/BMP path.\n"
        "The FA top-lane lamps rotate on each new flipper press, as in the original.\n"
        "--flipper-lane-rotation adds this to the modes below, which leave it out (--game only).\n"
        "--legacy-dmd replaces the default DMD kernel and F5 timer-65\n"
        "actions by the pre-S4c static approximation; valid only with --game.\n"
        "--legacy-ball-cycle serves the next ball at once, without the original bonus,\n"
        "end-of-ball sequence and lane rotation; --legacy-dmd and --no-presentation imply it.\n"
        "--players N (1..4, default 1) plays a game of several players taking turns; the\n"
        "--legacy-* and --no-presentation modes only take one.\n"
        "--balls N (1..9, default 3) and --gravity N (-1..1, default 0) are the options of the\n"
        "original menu; --demo lets the table play by itself; --intro fades in and scrolls first.\n"
        "--window makes --snapshot show the 320x240 game window instead of the full table.\n"
        "--wav renders deterministic 48 kHz stereo PCM16 SFX offline from diagnostic events;\n"
        "game mode adds table PSM/libopenmpt music by default, while physics-only/play stays\n"
        "silent without an explicit request. --no-music selects the exact M4a SFX-only WAV.\n"
        "It never changes game state/traces. --mute/--no-audio cut all audio and cannot be\n"
        "combined with --wav. WAV paths must be outside DIR and distinct from trace/snapshot\n"
        "paths. Pan/volume/music balance is estimated. This tool is headless/offline only;\n"
        "SDL real-time PSM is provided by epic-pinball, with no fidelity/RT guarantee.\n"
        "--frames may be omitted only when the scenario has a frames field. Without --game\n"
        "this tool remains physics-only.\n\n"
        "Inspection loads and validates data from the strictly identified EP1..EP13\n"
        "EXEs without constructing ClassicPhysics or running a scenario. EP1 keeps\n"
        "ep1_validated for its legacy bounded scope. EP2 is sandbox_validated only\n"
        "for its listed serve/plunger/drain-transfer/kicker subset. EP13 is\n"
        "sandbox_validated with validated_table=13 only for gravity slots 0..2 and\n"
        "auxiliary terms/decay, plunger, collision y/drain/serve and two-row outlines.\n"
        "None provides complete table fidelity. EP3..EP6 and EP8..EP12 are data_only; EP7 is\n"
        "limited to the explicit M2f headless flat-wall scope. Execution on\n"
        "data_only data is refused with its missing capabilities, never simulated as\n"
        "another table. Unknown/development hashes are refused. Scenario N is\n"
        "0..1000000 and uses integer arithmetic, main-loop\n"
        "work once before step 0, then 3 steps/frame at the documented 59.94 Hz.\n"
        "No mode executes the original EXE. Trace and snapshot paths must be outside\n"
        "DIR. Physics-only/M3a BMPs are 320x400. Default M3b appends a 20-row strip for\n"
        "320x420, using the indexed framebuffer, sprites and 24-bit BMP writer.\n\n"
        "SCENARIO (valid bounded JSON, at most 1 MiB, 100000 nodes; no external library):\n"
        "{\n"
        "  \"table\": 1,\n"
        "  \"frames\": 5,\n"
        "  \"ball\": {\"active\": 1, \"x\": 284, \"y\": 336, \"vx\": 0, \"vy\": 0,\n"
        "             \"xf\": 0, \"yf\": 0, \"layer\": 0},\n"
        "  \"balls\": [{\"active\": 1, \"x\": 100, \"y\": 100, \"vx\": 10, \"vy\": -20}],\n"
        "  \"inputs\": [4, 4, 0, {\"left\": true}, {\"right\": true, \"space\": false}],\n"
        "  \"params\": [null, 17, null, null, null, null, null, null, null, 4],\n"
        "  \"max_response_iterations\": 10000,\n"
        "  \"on_drain\": \"continue\",\n"
        "  \"serve_on_empty\": true,\n"
        "  \"mode\": \"physics\"\n"
        "}\n"
        "table is optional but only 1, 2, 7 and 13 are accepted for scenario execution.\n"
        "frames is optional and must match --frames when both are present. In --game\n"
        "mode it can supply the frame count when --frames is omitted. EP3..EP6 and EP8..EP12 are\n"
        "data_only and are refused before scenario parsing or simulation. EP7 accepts only the\n"
        "restricted M2f policy below. ball is\n"
        "required (slot 0); balls optionally specifies slots 1..4 in order, at most\n"
        "four entries. on_drain defaults to 'stop', which\n"
        "stops before a frame whose slot-0 y is at the drain line; 'continue' runs\n"
        "drain/serve.\n\n"
        "Ball fields: active/layer are 0..1 (active defaults to 1); x,y are required and\n"
        "x,y,vx,vy,xf,yf are signed 16-bit integers. xf/yf are the 1/128-pixel\n"
        "accumulators; accx/accy are accepted aliases. Unspecified slots are inactive.\n"
        "Inputs are held for all 3 steps of their frame; frames past the input array\n"
        "use zero. An input is either a bitmask (1=left, 2=right, 4=plunger, 8=nudgeA,\n"
        "16=nudgeB, 32=space), or an object with any of those six names as booleans\n"
        "(0/1 is also accepted), enter, and key: pause, quit, yes, no, addBall or other\n"
        "(the last key event, for EP1's pause and quit screens). params is exactly 10 entries (null keeps the EXE value),\n"
        "in this order:\n"
        "  rest_div_x,rest_div_y,kicker,flip_top_x,flip_top_y,flip_side_x,\n"
        "  flip_side_y,up_div_y,up_div_x,gravity\n"
        "It can instead be an object using those names; rest_x/rest_y/up_y/up_x aliases\n"
        "are accepted. max_response_iterations is 1..10000 (default 10000). Optional\n"
        "pokes accepts kicker_cooldown/sensor_lockout/sensor_cooldown (0..255),\n"
        "extra_gravity (signed 16-bit), tilted (boolean or 0/1), and rule_vars as an\n"
        "object of at most 8 entries with 0xNNNN hexadecimal DS addresses and integer\n"
        "values; unknown addresses and values too wide for the decoded variable are\n"
        "refused. DS pokes are applied last. mode only accepts 'physics'; --game is the\n"
        "separate CLI switch that attaches the partial EP1 rules runtime.\n"
        "name/description strings are accepted and ignored. Unknown\n"
        "fields, duplicate keys, excess nesting/nodes and non-integer numbers are errors.\n\n"
        "Without --scenario, one ball is served at the EXE serve position and all inputs\n"
        "are zero. JSONL has one record per physics step with frame/step, all five ball\n"
        "states, position/accumulators/velocity/layer, contact directions, flipper\n"
        "angles, plunger/nudge/tilt state, collision/probe/response counters, loop guard\n"
        "and divide faults. Identical data, scenario and options produce identical bytes.\n\n"
        "DEFAULT PHYSICS SANDBOX/WIP (without --game): no sensor dispatch (including EP2\n"
        "sensors.sprite_mask and EP13 sensors.lockout_per_ball), scoring, lamps, messages,\n"
        "table modes or table/multiball rules. EP2 validates only its documented serve\n"
        "layer 1 and layer-1 plunger charging, five-slot drain/serve, slot transfer + DS\n"
        "0x0171 clear, and decoded active-kicker path. EP13 validates only three gravity\n"
        "slots (0..2), bounded two-byte auxiliary add/sub terms with wrapping once-per-frame\n"
        "extra decay, step=20/maximum=800 jae plunger and release, collision_y_limit=381,\n"
        "drain_y=399 with standard five-slot drain/serve, and both rows of every flipper\n"
        "outline. EP13 side/top/upper-kick/kick-override branches are statically\n"
        "unreachable and remain required_unvalidated, not dynamic successes. Other\n"
        "physics and complete EP2/EP13 behavior are not validated. Ball-ball is limited\n"
        "to pairs (0,1),(0,2),(1,2). Advanced table-specific collision edits are absent.\n\n"
        "EP7 M2F HEADLESS FLAT-WALL-ONLY/WIP: validated_table=7 with an explicit opt-in scope.\n"
        "A scenario file is mandatory and uses reset_to_rest, one active layer-0 slot-0 ball,\n"
        "zero inputs/timers/pokes/parameter overrides, on_drain='stop' and serve_on_empty=false.\n"
        "Only integration/gravity/plain-wall empty/wall probe/push-out/reflection and JSONL traces\n"
        "are in scope. Default construction, no-scenario serve, drain/serve/plunger, additional\n"
        "balls, active/conditional/flipper pixels, ball-ball, nudge/tilt, sensors/rules, snapshot\n"
        "and WAV are refused. DS 50EE/50F0/50F6 side effects are not modeled or reported as zero.\n\n"
        "EP1 GAME M3A/M3B/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K/WIP (--game): partial 15x14 sensor scan with occlusion LUTs,\n"
        "lockout/cooldown/tilt/always-FE; F0/F1 ramps and FC/FD/FE gates; kicker bumper=\n"
        "10,000 initially/slingshot=5,000; F6 centre 500,000 and level-ten 10,000,000;\n"
        "F6 entry records req_database|4 and bonus_power_ups, reset only on tilted ball-end;\n"
        "F8 left millions_count*1,000,000; FA lane=50,000, set=2,000,000 and documented\n"
        "skill_value. At multiplier 5, another completed set keeps score/lamps but emits no extra 1605 message.\n"
        "M3f opt-in flipper_lane_change rotates top_lanes left and re-lights skill_lane state 3;\n"
        "M3h/M3i right sink (F6 x>=220/F7): ordinary path for kicker_lit!=1 and gated L25ae for ==1,\n"
        "objective bits/counters, 80-frame hold,\n"
        "(247,232) v=(-120,90) eject, timer-75 +50,000 and timer-40 lamp/sound order. Ordinary\n"
        "awards use the toggle/gate messages 1537/1561/1583. Third and later entries write lamp61=2,\n"
        "gate0.open=1 and the exact 24 gate pixels to 0x01 before timer 80/lamp 54; gate state persists\n"
        "across ordinary balls. Exactly kicker_lit==1 requires number_text/effect 9; other values take\n"
        "the ordinary path. Missing support is refused before mutation. M3j F8 left kickback\n"
        "writes vx=0/vy=-300, lamps 59/61, five-frame flash, sound 3/lockout 15, gate0=1/pixels 0x01\n"
        "and gate_timer=120. The frame hook closes at zero with sink reset, lamp 61=1, gate0=0 and\n"
        "pixels 0xEB. M3k FB mode 0 records kicker_lit/req_ai2/bonus_left_lanes, lamp 7=3, sweep\n"
        "13/10 at 16000, message 910 and lockout 15 without score. With number_text/effect 9 available,\n"
        "right-sink kicker_lit=1 adds 30000 to bumper_value, writes decimal digits and animates effect\n"
        "9 (movement 100..180, sound 14 at 105, expiry 181) without direct score. Missing support,\n"
        "nonzero FB mode or no-presentation requests with kicker_lit==1 are refused before mutation.\n"
        "F2/F3/F4 base bank=10,000 per incomplete target and 1,000,000 per\n"
        "completed bank, with exact lamps/reset and a count-based sweep capped at 33,000 Hz.\n"
        "req_basic_io/req_ai/req_ai2/req_database/req_activate are recorded without an F9 consumer\n"
        "or armed progression. Score_refresh, per-player score and the original\n"
        "three-ball drain/bonus/next-ball/game-over cycle are included for one player. NO original\n"
        "HISCORE.PIN import. Custom M5a high scores are separate. Test hole,\n"
        "FB mode 1+ and other modes/effects, other ramp/lane awards, armed drop-target progression\n"
        "and other F8 branches are not implemented.\n\n"
        "Default M3b/M3c/M3h/M3i/M3j/M3k adds three-visit lamp_update with pending draws and the EXE order\n"
        "table, states 0..6/lampSprites 0/1/2 plus exact lamp_writes, and only these mappings: kicker\n"
        "0/1/50/51+lamp_flash, FB/kicker 7, FA 2..5, F6-centre 32..41/53, right-sink 54/55/61,\n"
        "F8-left 53/57/58/59/60+kickback flash,\n"
        "drop targets 26..31. Other lamps keep their baked raw state without invented semantics.\n"
        "Opaque A/B overlays preserve draw order and reset/restore playfield, remaining lamps and\n"
        "flippers; balls are fresh each frame. Rendered messages are limited to DS/AX/DI\n"
        "1076/0001/1600, 1605/0101/3200, 1513+1522/0101/640, 1192/0001/640 and 910/0001/3840.\n"
        "Right-sink 1537/1561/1583 with AX=0003/DI=3200 are diagnostic only: AL=3 is rejected\n"
        "without replacing the previous message/serial. Kicker 2455/0009/320 uses the native\n"
        "effect-9 counter/dot animation and sound 14 at counter 105. Rendered text bytes, number\n"
        "buffers and patched digits are read live from the user's EXE/DS. Font5/8 static dots,\n"
        "centring, lowercase fold, AL=1 timeout and the decoded AL=9 movement are included;\n"
        "other fonts/effects remain rejected or explicitly absent. M4a renders\n"
        "explicit diagnostic audio events as SFX only; audio_sweep records without counter/\n"
        "limit timing remain unsupported. M4b1/M4b2 offline PSM music remains deterministic;\n"
        "this headless tool has no real-time device, listening test or original-audio fidelity claim.\n"
        "The appended 20-row strip is WIP, not original VGA fidelity.\n"
        "--no-presentation removes these additive fields and preserves M3a trace/BMP\n"
        "bytes. Kicker_lit=1 is refused there because number_text/effect 9 is unavailable.\n"
        "Static scenarios/goldens are invariants, not original-execution proofs.\n\n"
        "Inspection of data_only tables reports loaded fields and limitations; it is not\n"
        "a claim that those tables are playable, validated or faithful. No sandbox or\n"
        "M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k slice is a complete playable game or complete table-rule fidelity.\n";
}

std::string take_value(int& index, const int argc, char* argv[], const std::string_view option) {
    if (index + 1 >= argc) {
        throw std::invalid_argument("Missing value after " + std::string(option));
    }
    const std::string value(argv[++index]);
    if (value.empty() || value.size() > 4096) {
        throw std::invalid_argument("Empty or excessive value after " + std::string(option));
    }
    return value;
}

template <typename Integer>
Integer parse_integer(const std::string& text, const std::string_view option) {
    Integer result{};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
        throw std::invalid_argument("Invalid integer for " + std::string(option) + ": " + text);
    }
    return result;
}

void set_once(bool& present, const std::string_view option) {
    if (present) {
        throw std::invalid_argument("Duplicate option: " + std::string(option));
    }
    present = true;
}

Arguments parse_arguments(const int argc, char* argv[]) {
    Arguments result;
    bool data_present = false;
    bool table_present = false;
    bool scenario_present = false;
    bool trace_present = false;
    bool snapshot_present = false;
    bool wav_present = false;
    bool presentation_present = false;
    bool audio_present = false;
    bool music_present = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--help" || argument == "-h") {
            result.help = true;
        } else if (argument == "--data") {
            set_once(data_present, argument);
            result.data = take_value(index, argc, argv, argument);
        } else if (argument == "--table") {
            set_once(table_present, argument);
            result.table = parse_integer<int>(take_value(index, argc, argv, argument), argument);
        } else if (argument == "--inspect-table") {
            set_once(result.inspect_table, argument);
            result.table = parse_integer<int>(take_value(index, argc, argv, argument), argument);
        } else if (argument == "--check-tables") {
            set_once(result.check_tables, argument);
        } else if (argument == "--game") {
            set_once(result.game, argument);
        } else if (argument == "--no-presentation") {
            set_once(presentation_present, argument);
            result.presentation_enabled = false;
        } else if (argument == "--flipper-lane-rotation") {
            set_once(result.flipper_lane_rotation, argument);
        } else if (argument == "--legacy-dmd") {
            set_once(result.legacy_dmd, argument);
        } else if (argument == "--legacy-ball-cycle") {
            set_once(result.legacy_ball_cycle, argument);
        } else if (argument == "--players") {
            if (result.players != 0) {
                throw std::invalid_argument("Duplicate option: --players");
            }
            result.players = parse_integer<unsigned>(take_value(index, argc, argv, argument), argument);
            if (result.players == 0 || result.players > 4) {
                throw std::invalid_argument("--players requires an integer in 1..4");
            }
        } else if (argument == "--balls") {
            if (result.balls) {
                throw std::invalid_argument("Duplicate option: --balls");
            }
            result.balls = parse_integer<unsigned>(take_value(index, argc, argv, argument), argument);
            if (*result.balls == 0 || *result.balls > 9) {
                throw std::invalid_argument("--balls requires an integer in 1..9");
            }
        } else if (argument == "--gravity") {
            if (result.gravity) {
                throw std::invalid_argument("Duplicate option: --gravity");
            }
            result.gravity = parse_integer<int>(take_value(index, argc, argv, argument), argument);
            if (*result.gravity < -1 || *result.gravity > 1) {
                throw std::invalid_argument("--gravity requires -1, 0 or 1");
            }
        } else if (argument == "--demo") {
            set_once(result.demo, argument);
        } else if (argument == "--intro") {
            set_once(result.intro, argument);
        } else if (argument == "--window") {
            set_once(result.window, argument);
        } else if (argument == "--mute" || argument == "--no-audio") {
            set_once(audio_present, "--mute/--no-audio");
            result.audio_enabled = false;
        } else if (argument == "--no-music") {
            set_once(music_present, argument);
            result.music_enabled = false;
        } else if (argument == "--frames") {
            set_once(result.frames_present, argument);
            const std::int64_t frames = parse_integer<std::int64_t>(take_value(index, argc, argv, argument), argument);
            if (frames < 0 || frames > epic::game::maximum_scenario_frames) {
                throw std::invalid_argument("--frames requires an integer in 0..1000000");
            }
            result.frames = static_cast<std::uint32_t>(frames);
        } else if (argument == "--scenario") {
            set_once(scenario_present, argument);
            result.scenario = take_value(index, argc, argv, argument);
        } else if (argument == "--trace") {
            set_once(trace_present, argument);
            result.trace = take_value(index, argc, argv, argument);
        } else if (argument == "--snapshot") {
            set_once(snapshot_present, argument);
            result.snapshot = take_value(index, argc, argv, argument);
        } else if (argument == "--wav") {
            set_once(wav_present, argument);
            result.wav = take_value(index, argc, argv, argument);
        } else {
            throw std::invalid_argument("Unknown argument: " + std::string(argument));
        }
    }
    if (result.help) {
        return result;
    }
    if (!result.presentation_enabled && !result.game) {
        throw std::invalid_argument("--no-presentation is valid only with --game");
    }
    if (result.flipper_lane_rotation && !result.game) {
        throw std::invalid_argument("--flipper-lane-rotation is valid only with --game");
    }
    if (result.legacy_dmd && !result.game) {
        throw std::invalid_argument("--legacy-dmd is valid only with --game");
    }
    if (result.legacy_ball_cycle && !result.game) {
        throw std::invalid_argument("--legacy-ball-cycle is valid only with --game");
    }
    if (result.players != 0 && !result.game) {
        throw std::invalid_argument("--players is valid only with --game");
    }
    const bool original_cycle =
        result.game && !result.legacy_ball_cycle && !result.legacy_dmd && result.presentation_enabled;
    if ((result.balls || result.gravity || result.demo || result.intro) && !original_cycle) {
        throw std::invalid_argument("--balls, --gravity, --demo and --intro require --game without --legacy-ball-cycle, "
                                    "--legacy-dmd or --no-presentation");
    }
    if (result.window && (!original_cycle || result.snapshot.empty())) {
        throw std::invalid_argument("--window requires --game --snapshot without --legacy-ball-cycle, "
                                    "--legacy-dmd or --no-presentation");
    }
    if (result.demo && result.players > 1) {
        throw std::invalid_argument("--demo has one player");
    }
    if (result.players > 1 && (result.legacy_ball_cycle || result.legacy_dmd || !result.presentation_enabled)) {
        throw std::invalid_argument("--players above 1 cannot be combined with --legacy-ball-cycle, "
                                    "--legacy-dmd or --no-presentation");
    }
    if (!result.wav.empty() && !result.audio_enabled) {
        throw std::invalid_argument("--wav cannot be combined with --mute/--no-audio");
    }
    if (!result.wav.empty() &&
        epic::core::ascii_lower(result.wav.extension().string()) != ".wav") {
        throw std::invalid_argument("--wav requires a .wav filename");
    }
    if (!data_present) {
        throw std::invalid_argument("--data is required; use --help");
    }
    if (result.inspect_table || result.check_tables) {
        if (result.inspect_table && result.check_tables) {
            throw std::invalid_argument("--inspect-table and --check-tables are mutually exclusive");
        }
        if (table_present || result.frames_present || scenario_present || trace_present || snapshot_present ||
            wav_present || !result.audio_enabled || result.game || result.flipper_lane_rotation || result.legacy_dmd ||
            result.legacy_ball_cycle) {
            throw std::invalid_argument("Inspection options cannot be combined with scenario options");
        }
        if (result.inspect_table && (result.table < 1 || result.table > 13)) {
            throw std::invalid_argument("--inspect-table requires a table number in 1..13");
        }
        return result;
    }
    if (!table_present || (!result.frames_present && !(result.game && scenario_present))) {
        throw std::invalid_argument(
            "--data and --table are required; --frames is required unless --game uses scenario frames");
    }
    if (result.table < 1 || result.table > 13) {
        throw std::invalid_argument("--table requires a table number in 1..13");
    }
    if (result.game) {
        epic::platform::check_game_table(result.table);
    }
    if (!result.trace.empty() && !result.snapshot.empty() && result.trace == result.snapshot) {
        throw std::invalid_argument("--trace and --snapshot must be different files");
    }
    if (!result.trace.empty() && !result.wav.empty() && result.trace == result.wav) {
        throw std::invalid_argument("--trace and --wav must be different files");
    }
    if (!result.snapshot.empty() && !result.wav.empty() && result.snapshot == result.wav) {
        throw std::invalid_argument("--snapshot and --wav must be different files");
    }
    return result;
}

fs::path resolved_output(const fs::path& path) {
    const fs::path absolute = fs::absolute(path).lexically_normal();
    return fs::weakly_canonical(absolute.parent_path()) / absolute.filename();
}

bool path_component_equal(const fs::path& left, const fs::path& right) {
#ifdef _WIN32
    // std::filesystem::path::operator== remains case-sensitive on Windows;
    // the output guard must not be bypassed by changing drive/directory case.
    return epic::core::ascii_lower(left.string()) == epic::core::ascii_lower(right.string());
#else
    return left == right;
#endif
}

bool path_within(const fs::path& root, const fs::path& candidate) {
    auto root_position = root.begin();
    auto candidate_position = candidate.begin();
    for (; root_position != root.end(); ++root_position, ++candidate_position) {
        if (candidate_position == candidate.end() ||
            !path_component_equal(*root_position, *candidate_position)) {
            return false;
        }
    }
    return true;
}

void check_output_outside_data(const fs::path& output, const fs::path& data_root) {
    if (output.empty()) {
        return;
    }
    const fs::path root = fs::weakly_canonical(data_root);
    const fs::path resolved = resolved_output(output);
    if (path_within(root, resolved)) {
        throw std::invalid_argument("Refusing to write trace/snapshot/WAV inside the data directory: " +
                                    resolved.string());
    }
}

const epic::engine::Sprite& ball_template(const TableAssets& assets,
                                          const epic::engine::PhysicsData& data) {
    const std::size_t offset = assets.executable.image_off(assets.executable.data_segment(),
                                                           data.ball.sprite_variable);
    const auto found = std::find_if(assets.sprites.sprites.begin(), assets.sprites.sprites.end(),
                                    [&](const epic::engine::Sprite& sprite) {
                                        return sprite.kind == epic::engine::SpriteKind::ball &&
                                               sprite.file_offset == offset && sprite.width == data.ball.width &&
                                               sprite.height == data.ball.height;
                                    });
    if (found == assets.sprites.sprites.end()) {
        throw std::runtime_error("Could not find the EP" + std::to_string(data.table) +
                                 " ball sprite for the WIP snapshot");
    }
    return *found;
}

epic::platform::IndexedFrame make_snapshot(const TableAssets& assets, const ClassicPhysics& physics) {
    epic::platform::IndexedFrame frame{epic::engine::physics_playfield_width,
                                       epic::engine::physics_playfield_height,
                                       physics.collision_buffer(), assets.palette.colors};
    epic::platform::validate_indexed_frame(frame);

    // Select the existing flipper sprite frame with the reference (angle+2)/3 rule.
    for (std::size_t group = 0; group < physics.flippers().size(); ++group) {
        const std::string prefix = "flipper" + std::to_string(group) +
                                   (physics.data().flipper_groups[group].left ? "L_" : "R_");
        std::vector<std::pair<int, const epic::engine::Sprite*>> frames;
        for (const auto& sprite : assets.sprites.sprites) {
            if (sprite.kind != epic::engine::SpriteKind::flipper ||
                !std::string_view(sprite.name).starts_with(prefix)) {
                continue;
            }
            const std::string_view suffix(std::string_view(sprite.name).substr(prefix.size()));
            int number = -1;
            const auto parsed = std::from_chars(suffix.data(), suffix.data() + suffix.size(), number);
            if (parsed.ec != std::errc{} || parsed.ptr != suffix.data() + suffix.size() || number < 0 || number > 9) {
                throw std::runtime_error("Invalid flipper sprite frame name: " + sprite.name);
            }
            frames.emplace_back(number, &sprite);
        }
        if (frames.empty()) {
            throw std::runtime_error("Missing flipper sprites for snapshot group " + std::to_string(group));
        }
        std::sort(frames.begin(), frames.end(), [](const auto& left, const auto& right) {
            return left.first < right.first;
        });
        for (std::size_t index = 0; index < frames.size(); ++index) {
            if (frames[index].first != static_cast<int>(index) ||
                (index != 0 && frames[index].first == frames[index - 1U].first)) {
                throw std::runtime_error("Flipper sprite frames are not contiguous and unique");
            }
        }
        const int selected = ClassicPhysics::sprite_frame(physics.flippers()[group].angle,
                                                          static_cast<int>(frames.size()));
        const auto& sprite = *frames[static_cast<std::size_t>(selected)].second;
        epic::platform::blit_sprite(frame, sprite, sprite.x, sprite.y);
    }

    auto ball = ball_template(assets, physics.data());
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        if (physics.balls()[index].active != 1) {
            continue;
        }
        ball.pixels = physics.composited_ball_pixels(index);
        epic::platform::blit_sprite(frame, ball, physics.balls()[index].x, physics.balls()[index].y);
    }
    return frame;
}

void validate_ep7_scenario(const epic::game::Scenario& scenario) {
    if (scenario.drain_mode != epic::game::DrainMode::stop || scenario.serve_on_empty) {
        throw std::invalid_argument("EP7 M2f requires on_drain='stop' and serve_on_empty=false");
    }
    if (!scenario.ball_present[0] || scenario.balls[0].active != 1 || scenario.balls[0].layer != 0) {
        throw std::invalid_argument("EP7 M2f requires one active layer-0 slot-0 ball");
    }
    for (std::size_t index = 1; index < scenario.balls.size(); ++index) {
        if (scenario.ball_present[index]) {
            throw std::invalid_argument("EP7 M2f refuses additional ball slots, including inactive entries");
        }
    }
    if (std::any_of(scenario.inputs.begin(), scenario.inputs.end(),
                    [](const epic::game::FrameInput input) { return input.bits != 0; })) {
        throw std::invalid_argument("EP7 M2f refuses nonzero scenario inputs");
    }
    if (std::any_of(scenario.parameter_overrides.begin(), scenario.parameter_overrides.end(),
                    [](const auto& value) { return value.has_value(); }) ||
        scenario.response_limit.has_value()) {
        throw std::invalid_argument("EP7 M2f refuses parameter and response-limit overrides");
    }
    const auto& pokes = scenario.pokes;
    if (pokes.kicker_cooldown || pokes.sensor_lockout || pokes.sensor_cooldown || pokes.extra_gravity ||
        pokes.tilted || !pokes.rule_variables.empty()) {
        throw std::invalid_argument("EP7 M2f refuses all scenario pokes, including drain DS addresses");
    }
}

void apply_scenario(ClassicPhysics& physics, const epic::game::Scenario& scenario) {
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, epic::game::BallState{});
    }
    for (std::size_t index = 0; index < scenario.balls.size(); ++index) {
        if (scenario.ball_present[index]) {
            physics.set_ball(index, scenario.balls[index]);
        }
    }
    auto parameters = physics.parameters();
    for (std::size_t index = 0; index < parameters.size(); ++index) {
        if (scenario.parameter_overrides[index]) {
            parameters[index] = *scenario.parameter_overrides[index];
        }
    }
    physics.set_parameters(parameters);
    if (scenario.response_limit) {
        physics.set_max_response_iterations(*scenario.response_limit);
    }
    physics.set_serve_on_empty(scenario.serve_on_empty);
    epic::game::apply_scenario_pokes(physics, scenario.pokes);
}

std::string hex_number(const std::uint32_t value) {
    std::ostringstream output;
    output << "0x" << std::hex << value;
    return output.str();
}

std::string joined(const std::vector<std::string>& values, const std::string_view separator = ",") {
    std::string result;
    for (const auto& value : values) {
        if (!result.empty()) result += separator;
        result += value;
    }
    return result.empty() ? "none" : result;
}

void inspect_one(const epic::core::DataDirectory& data, const int table, const bool verbose) {
    const auto assets = epic::engine::load_table_assets(data, table);
    const auto physics = epic::engine::load_physics_data(assets);
    std::cout << "table=EP" << table << " name=\"" << assets.name << "\" hash=" << physics.source_sha256
              << " level=" << epic::engine::physics_validation_level_name(physics.capabilities.level)
              << " validated_table=" << physics.capabilities.validated_table << '\n';
    if (!physics.capabilities.validated_scope.empty()) {
        std::cout << "  scope=" << physics.capabilities.validated_scope << '\n';
    }
    std::cout << "  segments cs=" << hex_number(physics.code_segment)
              << " ds=" << hex_number(physics.data_segment)
              << " playfield=" << hex_number(assets.playfield.segments.top) << '/'
              << hex_number(assets.playfield.segments.bottom) << '/'
              << hex_number(assets.playfield.segments.after)
              << " segment_vars=" << hex_number(physics.top_segment_variable) << '/'
              << hex_number(physics.bottom_segment_variable) << '\n';
    std::cout << "  sizes collision=" << physics.initial_collision_buffer.size()
              << " substitutions=" << physics.initial_substitutions.size()
              << " probes=" << physics.probe_offsets.size()
              << " normals=" << physics.normals.size()
              << " pushout=" << physics.pushout.size()
              << " wall_luts=2x256 occlusion_luts=2x256"
              << " wall_variants=" << physics.wall_lut_variants.size()
              << " ball_pixels=" << physics.ball.pixels.size()
              << " slots=" << physics.initial_balls.size() << '\n';
    std::cout << "  parameters=[";
    for (std::size_t index = 0; index < physics.parameters.size(); ++index) {
        if (index != 0) std::cout << ',';
        std::cout << physics.parameters[index];
    }
    std::cout << "] integration_caps=[" << physics.integration.x_positive_cap << ','
              << physics.integration.x_negative_cap << ',' << physics.integration.y_positive_cap << ','
              << physics.integration.y_negative_cap << "] gravity_cutoff=" << physics.gravity_cutoff
              << " gravity_slots=" << static_cast<unsigned>(physics.gravity_slots)
              << " extra_decay=" << (physics.gravity_extra_decay ? "true" : "false")
              << " collision_y_limit=" << physics.integration.collision_y_limit
              << " steps=" << physics.steps_per_frame << " pit=" << physics.pit_step_divisor
              << " frame_rate=" << physics.frame_rate_numerator << '/' << physics.frame_rate_denominator << '\n';
    std::cout << "  flippers=" << physics.flippers.size() << " groups=" << physics.flipper_groups.size()
              << " ball=" << physics.ball.width << 'x' << physics.ball.height
              << " plunger=" << (physics.plunger.kind == epic::engine::PlungerKind::charge ? "charge" : "launch_flag")
              << " step=" << physics.plunger.step << " max=" << physics.plunger.maximum
              << " cmp=" << (!physics.plunger.charge_available ? "n/a"
                                                              : (physics.plunger.add_while_equal ? "ja" : "jae"))
              << " charge_available=" << (physics.plunger.charge_available ? "true" : "false")
              << " serve_available=" << (physics.serve.available ? "true" : "false")
              << " drain_y=" << physics.drain_y << '\n';
    std::cout << "  loaded=" << joined(physics.loaded_data) << '\n';
    std::cout << "  required_unvalidated=" << joined(physics.capabilities.required_unvalidated_features) << '\n';
    std::vector<std::string> unavailable;
    for (const auto& limitation : physics.capabilities.unavailable_data) {
        unavailable.push_back(limitation.feature + " (" + limitation.reason + ")");
    }
    std::cout << "  unavailable=" << joined(unavailable, "; ") << '\n';
    if (verbose) {
        std::cout << "  provenance=" << joined(physics.provenance, " ") << '\n';
    }
}

int inspect_table(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    inspect_one(data, arguments.table, true);
    return 0;
}

int check_tables(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    int failures = 0;
    for (int table = 1; table <= 13; ++table) {
        try {
            inspect_one(data, table, false);
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "table=EP" << table << " error=" << error.what() << '\n';
        }
    }
    std::cout << "checked=13 failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}

int run(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    const auto same_resolved_file = [](const fs::path& left, const fs::path& right) {
        const fs::path a = resolved_output(left);
        const fs::path b = resolved_output(right);
        return path_within(a, b) && path_within(b, a);
    };
    if (!arguments.trace.empty() && !arguments.snapshot.empty() &&
        same_resolved_file(arguments.trace, arguments.snapshot)) {
        throw std::invalid_argument("--trace and --snapshot resolve to the same file");
    }
    if (!arguments.trace.empty() && !arguments.wav.empty() &&
        same_resolved_file(arguments.trace, arguments.wav)) {
        throw std::invalid_argument("--trace and --wav resolve to the same file");
    }
    if (!arguments.snapshot.empty() && !arguments.wav.empty() &&
        same_resolved_file(arguments.snapshot, arguments.wav)) {
        throw std::invalid_argument("--snapshot and --wav resolve to the same file");
    }
    check_output_outside_data(arguments.trace, data.root());
    check_output_outside_data(arguments.snapshot, data.root());
    check_output_outside_data(arguments.wav, data.root());

    if (arguments.game) {
        // Use the very same headless game path as epic-pinball for trace/BMP
        // parity; this executable never initializes SDL.
        epic::platform::ViewerOptions options;
        options.data = arguments.data;
        options.scenario = arguments.scenario;
        options.trace = arguments.trace;
        options.snapshot = arguments.snapshot;
        options.wav = arguments.wav;
        options.table = arguments.table;
        options.frames = arguments.frames;
        options.data_explicit = true;
        options.table_explicit = true;
        options.frames_explicit = arguments.frames_present;
        options.game = true;
        options.presentation_enabled = arguments.presentation_enabled;
        options.flipper_lane_rotation = arguments.flipper_lane_rotation;
        options.strict_dmd = !arguments.legacy_dmd;
        options.legacy_ball_cycle = arguments.legacy_ball_cycle;
        options.players = std::max(arguments.players, 1U);
        options.balls = arguments.balls.value_or(3U);
        options.gravity = arguments.gravity.value_or(0);
        options.demo = arguments.demo;
        options.intro = arguments.intro;
        options.window = arguments.window;
        options.audio_enabled = arguments.audio_enabled;
        options.music_enabled = arguments.music_enabled;
        options.headless = true;
        return epic::platform::run_play_headless(options);
    }

    if (arguments.table == 7 && (!arguments.snapshot.empty() || !arguments.wav.empty())) {
        throw std::invalid_argument("EP7 M2f is trace-only; snapshot and WAV outputs are outside its scope");
    }
    std::unique_ptr<epic::engine::SfxBank> wav_bank;
    std::vector<epic::audio::TimedAudioCommand> wav_events;
    epic::platform::GameAudioStats wav_stats;
    if (!arguments.wav.empty()) {
        wav_bank = std::make_unique<epic::engine::SfxBank>(
            data.read("SFX" + std::to_string(arguments.table) + ".PIN"));
    }
    auto assets = epic::engine::load_table_assets(data, arguments.table);
    auto physics_data = epic::engine::load_physics_data(assets);
    const auto execution_scope = arguments.table == 7 ? ClassicPhysics::ExecutionScope::flat_wall_only
                                                      : ClassicPhysics::ExecutionScope::validated_table;
    ClassicPhysics physics(std::move(physics_data), execution_scope);
    std::optional<epic::game::Scenario> scenario;
    if (!arguments.scenario.empty()) {
        scenario = epic::game::parse_scenario_file(arguments.scenario);
        if (scenario->table != arguments.table) {
            throw std::invalid_argument("Scenario table and --table differ");
        }
        if (scenario->frames_present && scenario->frames != arguments.frames) {
            throw std::invalid_argument("Scenario frames and --frames differ");
        }
        if (arguments.table == 7) {
            validate_ep7_scenario(*scenario);
            // Only the EP7 native path uses the original scenario's rest setup.
            // Existing EP1/EP2/EP13 power-on traces are deliberately untouched.
            physics.reset_to_rest();
        }
        apply_scenario(physics, *scenario);
    } else {
        if (arguments.table == 7) {
            throw std::invalid_argument("EP7 M2f requires an explicit bounded scenario; no-scenario serve is refused");
        }
        for (std::size_t index = 0; index < physics.balls().size(); ++index) {
            physics.set_ball(index, epic::game::BallState{});
        }
        physics.serve_ball();
    }

    std::ofstream trace;
    if (!arguments.trace.empty()) {
        trace.open(arguments.trace, std::ios::out | std::ios::trunc);
        if (!trace) {
            throw std::runtime_error("Cannot open trace for writing: " + arguments.trace.string());
        }
    }

    std::uint64_t executed_frames = 0;
    std::uint64_t executed_steps = 0;
    for (std::uint32_t frame = 0; frame < arguments.frames; ++frame) {
        const bool drain_stop = scenario && scenario->drain_mode == epic::game::DrainMode::stop &&
                                (arguments.table == 7
                                     ? epic::game::bits16(physics.balls()[0].y) >= physics.data().drain_y
                                     : physics.balls()[0].y >= epic::game::from_bits16(physics.data().drain_y));
        if (drain_stop) {
            break;
        }
        physics.set_input(scenario ? scenario->input(frame) : epic::game::FrameInput{});
        const auto steps_before = executed_steps;
        physics.run_frame([&](const std::uint64_t trace_frame, const unsigned step,
                              const epic::game::StepReport& report) {
            if (trace.is_open()) {
                epic::game::write_trace_record(trace, trace_frame, step, physics, report);
            }
            if (wav_bank) {
                wav_stats.add(epic::platform::submit_sound_plays(
                    report.sound_plays,
                    [&](const epic::audio::AudioCommand& command) {
                        wav_events.push_back({trace_frame, command});
                        return true;
                    }));
            }
            ++executed_steps;
        });
        if (arguments.table != 7 || executed_steps != steps_before) {
            ++executed_frames;
        }
        if (arguments.table == 7 && physics.flat_wall_drained()) {
            break;
        }
    }
    if (trace.is_open()) {
        trace.close();
        if (!trace) {
            throw std::runtime_error("Failed to finish trace: " + arguments.trace.string());
        }
    }

    if (!arguments.snapshot.empty()) {
        const auto frame = make_snapshot(assets, physics);
        epic::platform::write_bmp(arguments.snapshot, epic::platform::to_abgr(frame));
    }
    if (wav_bank) {
        const auto rendered = epic::audio::render_offline(
            *wav_bank, 48000, epic::audio::MixerOptions{},
            std::span<const epic::audio::TimedAudioCommand>(wav_events), executed_frames);
        epic::audio::write_wav(arguments.wav, rendered);
    }

    if (physics.data().table == 1) {
        std::cout << "EP1 PHYSICS SANDBOX/WIP - not a playable game; no sensors or table rules\n";
    } else if (physics.data().table == 2) {
        std::cout << "EP2 PHYSICS SANDBOX/WIP - sandbox_validated bounded physics only; "
                     "no sensors/table rules; not complete or playable\n";
    } else if (physics.data().table == 7) {
        std::cout << "EP7 M2F HEADLESS FLAT-WALL-ONLY/WIP - sandbox_validated validated_table=7; "
                     "integration/gravity/plain-wall probe/push-out/reflection only; drain/serve/plunger/"
                     "other contacts/sensors/rules and DS 50EE/50F0/50F6 side effects not validated\n";
    } else if (physics.data().table == 13) {
        std::cout << "EP13 LIMITED PHYSICS SANDBOX/WIP - sandbox_validated validated_table=13; "
                     "limited gravity/plunger/collision/drain/outlines only; lockout/sensors/rules "
                     "and unreachable gates not validated; not complete or playable\n";
    } else {
        throw std::logic_error("Native output has no reviewed label for this table");
    }
    std::cout << "frames=" << executed_frames << " steps=" << executed_steps
              << " divide_faults=" << physics.divide_faults()
              << " loop_guard_trips=" << physics.loop_guard_trips() << '\n';
    if (!arguments.trace.empty()) {
        std::cout << "trace=" << arguments.trace.string() << '\n';
    }
    if (!arguments.snapshot.empty()) {
        std::cout << "snapshot=" << arguments.snapshot.string() << '\n';
    }
    if (wav_bank) {
        std::cout << "wav=" << arguments.wav.string() << " sample_rate=48000 channels=2 pcm=16"
                  << " sample_frames=" << epic::audio::game_frames_to_samples(executed_frames, 48000)
                  << " sounds=" << wav_stats.received << " submitted=" << wav_stats.submitted << '\n';
    }
    return 0;
}

} // namespace

int main(const int argc, char* argv[]) {
    try {
        const auto arguments = parse_arguments(argc, argv);
        if (arguments.help) {
            help(std::cout);
            return 0;
        }
        if (arguments.inspect_table) {
            return inspect_table(arguments);
        }
        if (arguments.check_tables) {
            return check_tables(arguments);
        }
        return run(arguments);
    } catch (const std::exception& error) {
        std::cerr << "epic-physics: " << error.what() << "\nTry 'epic-physics --help'.\n";
        return 1;
    }
}
