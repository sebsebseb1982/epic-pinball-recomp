// Runtime collision/physics data read from the user's EP1..EP13 executables.
//
// Addresses, instruction signatures and structural metadata come from the static
// analysis references. No extracted asset or derived numeric table is read or
// embedded: playfield bytes, probe/normal/push-out tables, outlines, sprite
// pixels, parameter blocks and code immediates are decoded from the user's EXE.
// EP1 keeps its original scenario-validation level. EP2 carries the bounded
// sandbox_validated level for its explicitly implemented physics subset. EP13
// and EP7 have separate, narrower sandbox_validated scopes described by
// validated_scope. EP7 execution requires an additional explicit flat_wall_only
// opt-in. EP3..EP6 and EP8..EP12 are inspectable data_only inputs.
#pragma once

#include "core/data_locator.h"
#include "engine/table_assets.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace epic::engine {

inline constexpr std::size_t physics_playfield_width = 320;
inline constexpr std::size_t physics_playfield_height = 400;
inline constexpr std::size_t physics_playfield_size = physics_playfield_width * physics_playfield_height;
inline constexpr std::size_t physics_probe_count = 48;
inline constexpr std::size_t physics_flipper_angle_count = 10;
inline constexpr std::size_t physics_ball_slot_count = 5;
inline constexpr std::uint32_t physics_default_response_limit = 10000;
inline constexpr std::size_t physics_max_rule_variables = 8;

struct Int16Pair {
    std::int16_t x = 0;
    std::int16_t y = 0;
};

// Values deliberately match collision.json's class_codes/occlusion_codes so
// real-data tests can compare the generated LUTs without a lossy remapping.
enum class WallClass : std::uint8_t {
    empty = 0,
    wall = 1,
    wall_conditional = 2,
    active = 3,
    active_conditional = 4,
    flipper = 5,
};

enum class OcclusionClass : std::uint8_t {
    front = 0,
    occludes = 1,
    sensor = 2,
    sensor_conditional = 3,
};

enum class PhysicsValidationLevel : std::uint8_t {
    ep1_validated = 0,
    data_only = 1,
    sandbox_validated = 2,
};

// Exact M2f perimeter shared by the loader, constructor and trace writer. The
// long form is intentional: a numeric sandbox level alone never implies EP7
// drain/serve/plunger/sensor/rule behavior or the three drain DS side effects.
inline constexpr std::string_view ep7_flat_wall_scope =
    "EP7 M2f headless flat-wall-only: integration/gravity/plain-wall probe/push-out/reflection; "
    "drain/serve/plunger/other contacts/sensors/rules and DS 50EE/50F0/50F6 side effects not validated";

struct PhysicsDataLimitation {
    std::string feature;
    std::string reason;
};

struct PhysicsCapabilities {
    // The default preserves the legacy synthetic/EP1 PhysicsData API. Real
    // loaders always assign the level and validated table explicitly. Zero means
    // that no scenario/sandbox behavior is validated (data_only).
    PhysicsValidationLevel level = PhysicsValidationLevel::ep1_validated;
    int validated_table = 1;
    // Empty for the legacy EP1/EP2 APIs. EP13 uses this to state the exact
    // limited perimeter instead of implying complete table fidelity.
    std::string validated_scope;
    std::vector<std::string> required_unvalidated_features;
    std::vector<PhysicsDataLimitation> unavailable_data;
};

const char* physics_validation_level_name(PhysicsValidationLevel level) noexcept;

// Structural capabilities and known common-data gaps, without reading an EXE.
// This does not assert scenario fidelity for any table.
PhysicsCapabilities physics_capabilities_for_table(int table);

struct InitialSubstitution {
    std::uint16_t code_ip = 0;
    std::uint16_t segment_variable = 0;
    std::uint8_t low = 0;
    std::uint8_t high = 0;
    std::uint8_t replacement = 0;
    std::uint8_t half = 0;
};

struct IntegrationData {
    int x_positive_cap = 5;
    int x_negative_cap = 5;
    int y_positive_cap = 5;
    int y_negative_cap = 5;
    std::int16_t accumulator_clamp_positive = 2000;
    std::int16_t accumulator_clamp_negative = -2000;
    std::int16_t minimum_x = 1;
    std::int16_t minimum_x_set = 1;
    std::int16_t minimum_y = 1;
    std::int16_t y_reset = 3;
    std::uint16_t collision_y_limit = 0x180;
    bool has_maximum_x = false;
    std::uint16_t maximum_x = 0;
};

enum class GravityTermOp : std::uint8_t {
    add = 0,
    subtract = 1,
};

struct GravityTerm {
    GravityTermOp op = GravityTermOp::add;
    std::uint16_t variable = 0;
    std::int16_t initial = 0;
};

struct FlipperKickData {
    struct Ranges {
        std::uint8_t low = 5;
        std::uint8_t side_max = 31;
        std::uint8_t top_max = 40;
        std::uint8_t side_index = 31;
        std::uint8_t tip_index = 41;
    } ranges;
    std::int16_t vy_zero_side = 30;
    std::int16_t vy_zero_top = 40;
    std::array<std::int16_t, physics_flipper_angle_count> fx{};
    std::array<std::int16_t, physics_flipper_angle_count> fy{};
    bool has_side_min_y = false;
    std::uint16_t side_min_y = 0;
    bool has_top_min_y = false;
    std::uint16_t top_min_y = 0;
    // Above top_min_y the first response is this kick instead: a falling ball stops, moves by
    // (dx, 1) and loses the table's speeds, whatever the parameters. Left of split_x only.
    struct UpperKick {
        bool available = false;
        std::size_t group = 0; // Whose angle picks the speeds.
        std::int16_t dx = 0;
        std::array<std::int16_t, physics_flipper_angle_count> vx{};
        std::array<std::int16_t, physics_flipper_angle_count> vy{};
        std::uint16_t rule_variable = 0; // Set to rule_value when not zero.
        std::uint16_t rule_value = 0;
    };
    std::uint16_t upper_split_x = 0;
    UpperKick upper_left;
    UpperKick upper_right;
};

struct NudgeImpulseData {
    std::uint8_t minimum_timer = 2;
    std::uint8_t direction_min = 4;
    std::uint8_t direction_max = 42;
    std::uint8_t vy_shift = 3;
    std::int16_t vx = 20;
    std::uint8_t skipped_slots = 0; // One bit per ball slot (EP3's captive ball).
};

struct FlipperGroupData {
    bool left = true;
    std::uint8_t value = 0xdf;
    std::int16_t rest_angle = 9;
    std::int16_t initial_angle = 2;
    std::int16_t initial_drawn = 2;
    std::uint16_t angle_variable = 0;
    std::uint16_t drawn_variable = 0;
    std::uint16_t moving_variable = 0;
};

struct FlipperData {
    std::size_t group = 0;
    std::array<std::vector<std::uint32_t>, physics_flipper_angle_count> outlines;
    std::uint16_t pointer_table = 0;
    std::uint16_t draw_ip = 0;
    std::uint16_t base = 0;
    std::uint16_t segment_variable = 0;
    std::uint8_t half = 1;
    std::uint8_t value = 0xdf;
    bool has_second_row = false;
    std::int16_t second_row = 0;
};

struct FlipperMap {
    std::size_t contact1_moving = 0;
    std::size_t contact2_moving = 0;
    std::size_t contact1_angle = 0;
    std::size_t contact2_angle = 0;
};

enum class PlungerKind : std::uint8_t {
    charge = 0,
    launch_flag = 1,
};

struct PlungerData {
    std::uint16_t step = 12;
    std::uint16_t maximum = 700;
    bool add_while_equal = true; // EP1 "ja": charge <= maximum before the add.
    std::uint16_t lane_minimum_x = 280;
    std::uint16_t lane_minimum_y = 220;
    std::uint16_t charge_variable = 0;
    PlungerKind kind = PlungerKind::charge;
    bool charge_available = true;
    bool lane_available = true;
    bool lane_layer_test = false;
    bool lane_layer_test_known = false;
    // The drawn plunger: its first row is sprite_row + (charge >> sprite_shift). Zero row
    // when the table draws none.
    std::uint16_t sprite_row = 0;
    std::uint8_t sprite_shift = 0;
    // launch_flag: with no ball in play, letting the key go puts slot 0 there at that speed.
    // A drained ball delays the next one by launch_delay frames.
    std::uint16_t launch_hold = 0;
    std::uint8_t launch_delay = 0;
    std::int16_t launch_x = 0;
    std::int16_t launch_y = 0;
    std::int16_t launch_vx = 0;
    std::int16_t launch_vy = 0;
};

struct ServeData {
    std::int16_t x = 284;
    std::int16_t y = 336;
    std::int16_t vx = 0;
    std::int16_t vy = 0;
    std::uint8_t delay = 7;
    std::uint16_t delay_variable = 0;
    std::uint16_t active_variable = 0;
    bool available = true;
    bool has_layer_override = false;
    std::uint8_t layer = 0;
    // The reference scenario mode "physics" skips ball_lost_fade. The legacy
    // EP1 port retained its old reset for trace compatibility; EP2 opts out.
    bool skip_ball_lost_fade = false;
};

struct NudgeData {
    std::uint8_t tilt_add = 35;
    std::uint8_t frames = 10;
    std::uint8_t tilt_threshold = 80;
    std::uint16_t lane_minimum_x = 280;
    std::uint16_t lane_maximum_y = 100;
    bool lane_available = true;
};

struct BallBallData {
    std::int16_t divisor = 35;
    std::int16_t maximum_dx = 15;
    std::int16_t maximum_dy = 14;
};

struct BallData {
    std::uint16_t width = 15;
    std::uint16_t height = 14;
    std::uint8_t transparent = 0;
    std::vector<std::uint8_t> pixels;
    std::vector<std::vector<std::uint8_t>> pixels_by_ball; // EP8 changes its ball; empty elsewhere.
    std::uint16_t sprite_variable = 0;
    bool has_sprite_table = false;
    std::uint16_t sprite_table_variable = 0;
};

struct InitialBallSlot {
    std::uint16_t active = 0;
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t vx = 0;
    std::int16_t vy = 0;
    std::int16_t accx = 0;
    std::int16_t accy = 0;
    std::uint8_t layer = 0;
};

struct DrainTransferData {
    bool available = false;
    std::array<std::uint8_t, 2> from_slots{1, 2};
    std::uint8_t to_slot = 0;
    bool copy_x = true;
    bool copy_y = true;
    bool copy_vx = true;
    bool copy_vy = true;
    std::uint16_t source_active_after = 0;
    bool has_rule_variable = false;
    std::uint16_t rule_variable = 0;
};

struct DrainData {
    std::uint8_t slots = physics_ball_slot_count;
    std::uint8_t serve_when_empty = physics_ball_slot_count;
    bool serve_when_empty_present = true;
    bool clear_layer_on_drain = false;
    DrainTransferData transfer;
};

// Bounded auxiliary DS storage for physics side effects whose table rules are
// otherwise outside the sandbox. It is not a general table-rule interpreter.
struct RuleVariableData {
    std::uint16_t address = 0;
    std::uint8_t size = 1;
    std::uint16_t initial = 0;
};

enum class KickerWindowCoord : std::uint8_t {
    x = 0,
    y = 1,
};

enum class KickerWindowBranch : std::uint8_t {
    above = 0, // unsigned ja: outside the window above this value
    below = 1, // unsigned jb: outside the window below this value
};

struct KickerWindow {
    KickerWindowCoord coord = KickerWindowCoord::x;
    KickerWindowBranch no_contact_if = KickerWindowBranch::above;
    std::uint16_t value = 0;
};

struct KickerPathData {
    bool available = false;
    std::uint16_t path_ip = 0;
    bool has_active_max = false;
    std::uint8_t active_max = 0;
    bool cooling_contact = false;
    bool contact_on_fire = false;
    std::vector<KickerWindow> windows;
};

struct KickerHitData {
    bool requires_layer0 = false;
    bool has_kick_constant_when_y_at_least = false;
    std::uint16_t kick_constant_y = 0;
    std::uint8_t kick_constant = 0;
};

struct RuntimeThresholdData {
    std::uint16_t variable = 0;
    std::uint8_t initial = 0;
    std::vector<std::uint8_t> written_values;
};

struct WallLutVariant {
    std::uint16_t variable = 0;
    std::uint8_t value = 0;
    std::array<WallClass, 256> classes{};
};

struct PhysicsData {
    int table = 1;
    std::string source_sha256;
    std::uint16_t code_segment = 0;
    std::uint16_t data_segment = 0;
    PhysicsCapabilities capabilities;
    // Names of complete field groups decoded and checked by the real loader.
    // An empty list denotes a legacy synthetic/EP1 fixture, not a real load.
    std::vector<std::string> loaded_data;

    std::vector<std::uint8_t> initial_collision_buffer;
    std::vector<InitialSubstitution> initial_substitutions;
    std::array<std::uint16_t, physics_probe_count> probe_offsets{};
    std::array<Int16Pair, physics_probe_count> normals{};
    std::array<Int16Pair, physics_probe_count> pushout{};
    std::array<std::int16_t, 10> parameters{};
    IntegrationData integration;

    std::int16_t gravity_cutoff = 320;
    // Number of slots visited by the frame gravity/scan loop. Five is the
    // reference default and preserves legacy synthetic, EP1 and EP2 behavior.
    // Integration and collision still visit every active slot independently.
    std::uint8_t gravity_slots = physics_ball_slot_count;
    std::uint16_t scan_last_row = 0x190;  // The last row the sensors and the ball's drawing read.
    bool sensor_lockout_per_ball = false; // One counter per ball (EP9 cs:1346).
    bool has_extra_gravity = false;
    std::uint16_t extra_gravity_variable = 0;
    std::int16_t extra_gravity_initial = 0;
    // Real loaders set this only after decoding the decay instruction. The
    // legacy default retains the original synthetic/EP1 frame timing.
    bool gravity_extra_decay = true;
    std::vector<GravityTerm> gravity_terms;
    bool has_gravity_slot_bonus = false;
    std::uint8_t gravity_slot_bonus_slot = 0;
    std::int16_t gravity_slot_bonus = 0;
    std::uint8_t kicker_cooldown_frames = 3;
    bool kicker_tilt_disables = true;
    bool kicker_cooldown_set_when_tilted = false;
    bool kicker_cooldown_is_sensor_lockout = false; // One counter for both (EP5, EP6).
    std::uint16_t kicker_cooldown_variable = 0;
    std::uint16_t kicker_tilt_variable = 0;
    KickerPathData kicker_path;
    KickerHitData kicker_hit;
    std::uint16_t flipper_contact_split_x = 140;
    FlipperKickData flipper_kick;
    NudgeImpulseData nudge_impulse;

    std::vector<FlipperGroupData> flipper_groups;
    std::vector<FlipperData> flippers;
    FlipperMap flipper_map;
    std::uint8_t flipper_erase_value = 0x2a;
    PlungerData plunger;
    ServeData serve;
    std::uint16_t drain_y = 0x18f;
    DrainData drain;
    std::vector<RuleVariableData> rule_variables;
    NudgeData nudge;
    BallBallData ball_ball;
    BallData ball;

    std::array<std::array<WallClass, 256>, 2> wall_classes{};
    std::array<std::array<OcclusionClass, 256>, 2> occlusion_classes{};
    std::vector<RuntimeThresholdData> wall_runtime_thresholds;
    std::vector<RuntimeThresholdData> occlusion_runtime_thresholds;
    std::vector<WallLutVariant> wall_lut_variants;
    std::array<InitialBallSlot, physics_ball_slot_count> initial_balls{};

    unsigned steps_per_frame = 3;
    std::uint16_t pit_step_divisor = 6300;
    // Exact integer representation of 59.94 Hz; classic physics uses no float.
    std::uint32_t frame_rate_numerator = 2997;
    std::uint32_t frame_rate_denominator = 50;

    // Provenance for diagnostics and oracle checks (DS offsets unless noted).
    std::uint16_t parameter_block_offset = 0;
    std::uint16_t probe_ring_offset = 0;
    std::uint16_t normal_table_offset = 0;
    std::uint16_t pushout_table_offset = 0;
    std::uint16_t top_segment_variable = 0;
    std::uint16_t bottom_segment_variable = 0;
    std::uint16_t ball_sprite_offset = 0;
    std::uint16_t wall_loop_offset = 0;
    std::uint16_t occlusion_loop_offset = 0;
    std::uint16_t pit_step_ip = 0;
    std::uint16_t plunger_ip = 0;
    std::uint16_t serve_ip = 0;
    std::uint16_t drain_ip = 0;
    std::vector<std::string> provenance;

    bool has_loaded_data(std::string_view field) const noexcept;
};

// Validates table numbers 1..13 and the invariants of every available field
// group. It does not apply EP1-only constants to data_only tables. A validated
// level must name its table through PhysicsCapabilities::validated_table.
void validate_physics_data(const PhysicsData& data);

// Reads only the identified user's EXE/DAT assets. EP1 keeps ep1_validated;
// EP2, EP13 and EP7 are sandbox_validated only for their explicit bounded scopes.
// EP7 additionally requires ClassicPhysics::ExecutionScope::flat_wall_only at
// execution time. EP3..EP6 and EP8..EP12 remain data_only.
PhysicsData load_physics_data(const TableAssets& assets);
PhysicsData load_physics_data(const core::DataDirectory& data, int table,
                              const TableLoadOptions& options = {});

} // namespace epic::engine
