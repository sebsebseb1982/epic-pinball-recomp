#include "test_framework.h"
#include "ep1_test_access.h"

#include "engine/physics_data.h"
#include "game/classic_physics.h"
#include "game/ep1_rules.h"
#include "game/trace.h"
#include "platform/game_presentation.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <tuple>
#include <vector>

namespace {

namespace engine = epic::engine;

using epic::engine::PhysicsData;
using epic::game::BallState;
using epic::game::ClassicPhysics;
using epic::game::Ep1PresentationData;
using epic::game::Ep1RulesRuntime;
using epic::game::Ep1TextRefRejection;
using epic::game::FrameInput;
using epic::game::InputBit;
using epic::game::MessageRef;
using epic::game::PresentationState;
using epic::game::RulesRuntime;
using epic::game::SensorContext;
using epic::game::TextRef;
using epic::platform::ColorPalette;
using epic::platform::DotTextRejection;
using epic::platform::GamePresentationRenderer;
using epic::platform::IndexedFrame;

std::vector<std::uint8_t> empty_buffer(const std::uint8_t value = 0) {
    return std::vector<std::uint8_t>(epic::engine::physics_playfield_size, value);
}

PhysicsData make_rules_data() {
    PhysicsData data;
    data.source_sha256 = "synthetic-ep1-m3b-not-an-executable";
    data.initial_collision_buffer = empty_buffer();
    data.parameters = {17, 17, 8, 4, 5, 2, 4, 3, 3, 4};
    data.ball.width = 15;
    data.ball.height = 14;
    data.ball.pixels.assign(15U * 14U, 9);
    data.flipper_groups.resize(1);
    data.flipper_groups[0].left = true;
    data.flipper_groups[0].rest_angle = 9;
    data.flipper_groups[0].initial_angle = 2;
    data.flipper_groups[0].initial_drawn = 2;
    data.flippers.resize(1);
    data.flippers[0].group = 0;
    data.flipper_map = {0, 0, 0, 0};
    data.has_extra_gravity = true;
    data.extra_gravity_variable = 0x06d7;
    data.gravity_terms = {{epic::engine::GravityTermOp::add, 0x06d7, 0}};
    data.rule_variables = {{0x06d7, 2, 0}};
    data.drain_y = 399;
    data.serve.x = 284;
    data.serve.y = 336;
    data.serve.delay = 7;
    for (std::uint16_t value = 0xf0; value <= 0xfe; ++value) {
        for (auto& layer : data.occlusion_classes) {
            layer[value] = epic::engine::OcclusionClass::sensor_conditional;
        }
    }
    epic::engine::validate_physics_data(data);
    return data;
}

void put_bytes(Ep1PresentationData& data, const std::uint32_t ds,
               const std::vector<std::uint8_t>& bytes) {
    std::copy(bytes.begin(), bytes.end(), data.data_segment.begin() + ds);
    data.data_segment.at(ds + bytes.size()) = 0;
}

void put_u16(Ep1PresentationData& data, const std::uint32_t ds, const std::uint16_t value) {
    data.data_segment.at(ds) = static_cast<std::uint8_t>(value & 0xffU);
    data.data_segment.at(ds + 1U) = static_cast<std::uint8_t>(value >> 8U);
}

Ep1PresentationData make_presentation_data() {
    Ep1PresentationData data;
    data.data_segment.assign(Ep1PresentationData::data_segment_size, 0);
    data.data_segment_file_offset = 0x550;
    data.data_segment[0x5a71] = 1;
    data.data_segment[0x5a72 + Ep1PresentationData::lamp_count] = 0xff;
    for (std::size_t index = 0; index < data.lamp_order.size(); ++index) {
        data.lamp_order[index] = static_cast<std::uint8_t>(index);
    }
    data.lamp_phase_limit = Ep1PresentationData::lamp_count;
    data.lamp_order_valid = true;
    data.message_effects[1] = {2, 0, true}; // Synthetic short timeout, not an EXE timing claim.
    data.message_effects[9] = {180, 0, true}; // EP1 effect-9 counter contract.
    // Arbitrary synthetic bytes, not text copied from EP1.EXE.
    for (const std::uint32_t ds : {910U, 1076U, 1192U, 1513U, 1522U, 1605U}) {
        put_bytes(data, ds, {'A'});
    }
    put_bytes(data, 2455, std::vector<std::uint8_t>(27, 'A'));
    put_bytes(data, 0x300, {'A'});
    put_bytes(data, 881, std::vector<std::uint8_t>(27, 'A'));
    put_bytes(data, 1458, std::vector<std::uint8_t>(24, 'A'));
    put_bytes(data, 1484, std::vector<std::uint8_t>(27, 'A'));
    put_bytes(data, 2055, std::vector<std::uint8_t>(24, 'A'));
    constexpr std::array<std::uint16_t, 6> body_messages{1765, 1784, 1804, 1823, 1843, 1858};
    for (std::size_t index = 0; index < body_messages.size(); ++index) {
        put_u16(data, 0x06d9U + static_cast<std::uint32_t>(index * 2U), body_messages[index]);
        put_bytes(data, body_messages[index], std::vector<std::uint8_t>(14U + index, 'A'));
    }
    return data;
}

struct RulesFixture {
    explicit RulesFixture(Ep1PresentationData presentation = make_presentation_data(),
                          bool flipper_lane_rotation = false, bool original_ball_cycle = false)
        : data(make_rules_data()), physics(data),
          rules(data, std::move(presentation), flipper_lane_rotation, original_ball_cycle) {
        physics.attach_rules(&rules);
        physics.set_serve_on_empty(false);
        clear_balls();
    }

    void clear_balls() {
        for (std::size_t index = 0; index < physics.balls().size(); ++index) {
            physics.set_ball(index, BallState{});
        }
    }

    void set_only_ball(const BallState& ball) {
        clear_balls();
        physics.set_ball(0, ball);
    }

    PhysicsData data;
    ClassicPhysics physics;
    Ep1RulesRuntime rules;
};

SensorContext context_for(RulesFixture& fixture, const std::uint8_t value, const int x = 100,
                          const int y = 100, const std::uint8_t layer = 0) {
    SensorContext context;
    context.physics = &fixture.physics;
    context.value = value;
    context.layer = layer;
    context.x = static_cast<std::int16_t>(x);
    context.y = static_cast<std::int16_t>(y);
    context.tilted = fixture.physics.tilted();
    return context;
}

const PresentationState& presentation(const RulesFixture& fixture) {
    const auto* result = fixture.rules.presentation();
    if (result == nullptr) {
        throw std::runtime_error("synthetic M3b presentation is absent");
    }
    return *result;
}

void check_lamp_write(const PresentationState& state, const std::size_t index,
                      const std::string_view handler, const std::uint32_t slot,
                      const std::uint8_t expected_state) {
    CHECK(index < state.lamp_writes.size());
    const auto& write = state.lamp_writes[index];
    CHECK(write.handler == handler && write.slot == slot && write.state == expected_state);
}

void complete_fa_set(RulesFixture& fixture) {
    for (const int x : {169, 189, 220, 250}) {
        auto context = context_for(fixture, 0xfa, x, 31);
        CHECK(fixture.rules.dispatch_sensor(context));
    }
}

void press_flippers(RulesFixture& fixture, const FrameInput& input) {
    fixture.physics.set_input(input);
    fixture.rules.before_gravity(fixture.physics);
}

void run_center_entry(RulesFixture& fixture, SensorContext& context) {
    context.value = 0xf6;
    context.layer = 0;
    context.x = 183;
    context.y = 146;
    context.vx = 0;
    context.vy = 0;
    context.writeback = 0;
    context.tilted = false;
    for (unsigned call = 0; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    unsigned guard = 0;
    while (fixture.rules.center_hole_timer() != 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
        if (++guard > 60) {
            throw std::runtime_error("center-hole test timer did not eject");
        }
    }
}

void run_left_entry(RulesFixture& fixture, SensorContext& context) {
    context.value = 0xf8;
    context.layer = 0;
    context.x = 10;
    context.y = 252;
    context.vx = 0;
    context.vy = 0;
    context.writeback = 0;
    context.tilted = false;
    for (unsigned call = 0; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    unsigned guard = 0;
    while (fixture.rules.center_hole_timer() != 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
        if (++guard > 90) {
            throw std::runtime_error("left-hole test timer did not eject");
        }
    }
}

engine::Font make_font(const epic::engine::FontKind kind) {
    engine::Font font;
    font.kind = kind;
    font.first_character = 0x20;
    font.glyph_count = 96;
    font.width = kind == epic::engine::FontKind::font8 ? 8U : 5U;
    font.height = font.width;
    font.bytes_per_glyph = font.width;
    font.pixels.assign(static_cast<std::size_t>(font.glyph_count) * font.width * font.height, 0);
    const std::size_t glyph = static_cast<std::size_t>('A' - 0x20);
    const auto set = [&](const std::uint32_t row, const std::uint32_t column) {
        font.pixels[(glyph * font.height + row) * font.width + column] = 1;
    };
    set(0, 0);
    if (kind == epic::engine::FontKind::font8) {
        set(6, 6);
    } else {
        set(1, 2);
    }
    return font;
}

engine::SpriteSet make_dot_fonts() {
    engine::SpriteSet sprites;
    sprites.fonts.push_back(make_font(epic::engine::FontKind::font5));
    sprites.fonts.push_back(make_font(epic::engine::FontKind::font8));
    return sprites;
}

MessageRef dot_message(const std::vector<std::uint8_t>& bytes, const std::uint16_t ax,
                       const std::int32_t di = 0) {
    MessageRef message;
    message.bytes = bytes;
    message.mode_word = ax;
    message.mode = static_cast<std::uint8_t>(ax & 0xffU);
    message.position = di;
    message.effect_support = epic::game::MessageEffectSupport::static_only;
    return message;
}

PhysicsData make_render_data() {
    PhysicsData data;
    data.initial_collision_buffer = empty_buffer();
    data.ball.width = 1;
    data.ball.height = 1;
    data.ball.pixels = {9};
    data.flipper_groups.resize(1);
    data.flipper_groups[0].left = true;
    data.flipper_groups[0].rest_angle = 9;
    data.flipper_groups[0].initial_angle = 2;
    data.flipper_groups[0].initial_drawn = 2;
    data.flippers.resize(1);
    data.flippers[0].group = 0;
    epic::engine::validate_physics_data(data);
    return data;
}

engine::Sprite make_sprite(const std::string& name, const epic::engine::SpriteKind kind,
                           const std::uint32_t width, const std::uint32_t height,
                           const std::uint8_t colour, const int x = 0, const int y = 0) {
    engine::Sprite sprite;
    sprite.name = name;
    sprite.kind = kind;
    sprite.width = width;
    sprite.height = height;
    sprite.x = static_cast<std::uint16_t>(x);
    sprite.y = static_cast<std::uint16_t>(y);
    sprite.has_position = true;
    sprite.pixels.assign(static_cast<std::size_t>(width) * height, colour);
    return sprite;
}

engine::SpriteSet make_render_sprites() {
    engine::SpriteSet sprites;
    sprites.sprites.push_back(make_sprite("lamp000_a", epic::engine::SpriteKind::lamp, 4, 4, 11, 0, 0));
    sprites.sprites.push_back(make_sprite("lamp000_b", epic::engine::SpriteKind::lamp, 4, 4, 12, 0, 0));
    sprites.sprites.push_back(make_sprite("lamp001_a", epic::engine::SpriteKind::lamp, 4, 4, 21, 2, 0));
    sprites.sprites.push_back(make_sprite("lamp001_b", epic::engine::SpriteKind::lamp, 4, 4, 22, 2, 0));
    for (std::size_t frame = 0; frame < 4; ++frame) {
        sprites.sprites.push_back(make_sprite("flipper0L_" + std::to_string(frame),
                                              epic::engine::SpriteKind::flipper, 4, 4,
                                              static_cast<std::uint8_t>(40 + frame), 8, 8));
    }
    auto ball = make_sprite("ball", epic::engine::SpriteKind::ball, 1, 1, 9, 0, 0);
    ball.transparent_index = std::uint8_t{0};
    sprites.sprites.push_back(std::move(ball));
    for (std::size_t index = 0; index < 11; ++index) {
        sprites.sprites.push_back(make_sprite(index < 10 ? "digit_" + std::to_string(index) : "digit_blank",
                                              epic::engine::SpriteKind::digit, 12, 17,
                                              index < 10 ? static_cast<std::uint8_t>(index + 1U) : 0));
    }
    return sprites;
}

class SyntheticPresentationRules final : public RulesRuntime {
public:
    SyntheticPresentationRules() {
        state_.scores[0] = 12345;
        state_.lamps = {false, false};
        state_.lamp_states = {0, 0};
        state_.lamp_sprites = {0, 0};
    }

    const PresentationState* presentation() const noexcept override { return &state_; }
    PresentationState state_;
};

struct RenderFixture {
    RenderFixture()
        : data(make_render_data()), physics(data), sprites(make_render_sprites()),
          renderer(sprites, empty_buffer(7), ColorPalette{}, physics) {
        physics.attach_rules(&rules);
        for (std::size_t index = 0; index < physics.balls().size(); ++index) {
            physics.set_ball(index, BallState{});
        }
        physics.set_ball(0, BallState{20, 20});
    }

    PhysicsData data;
    ClassicPhysics physics;
    SyntheticPresentationRules rules;
    engine::SpriteSet sprites;
    GamePresentationRenderer renderer;
};

std::uint8_t pixel(const IndexedFrame& frame, const std::uint32_t x, const std::uint32_t y) {
    return frame.pixels.at(static_cast<std::size_t>(y) * frame.width + x);
}

} // namespace

TEST_CASE("EP1 M3b lamp pending draws and all raw transitions 0 through 6") {
    auto config = make_presentation_data();
    config.data_segment[0x5a72 + 0] = 1;
    config.data_segment[0x5a72 + 1] = 2;
    config.data_segment[0x5a72 + 2] = 1;
    config.data_segment[0x5a72 + 3] = 3;
    config.data_segment[0x5a72 + 4] = 4;
    config.data_segment[0x5a72 + 5] = 5;
    config.data_segment[0x5a72 + 6] = 6;
    config.data_segment[0x5a72 + 7] = 0;
    RulesFixture fixture(config);
    fixture.rules.before_gravity(fixture.physics);
    const auto& state = presentation(fixture);
    CHECK((state.lamp_draws == std::vector<epic::game::LampDraw>{{0, 1}, {1, 2}, {2, 1}}));
    CHECK(state.lamp_update_serial == 1);
    CHECK(state.lamp_states[0] == 5 && state.lamp_states[1] == 6 && state.lamp_states[2] == 5);
    CHECK(state.lamp_sprites[0] == 1 && state.lamp_sprites[1] == 2 && state.lamp_sprites[2] == 1);
    CHECK(state.lamp_states[3] == 3 && state.lamp_states[4] == 4);
    CHECK(state.lamp_states[5] == 5 && state.lamp_states[6] == 6 && state.lamp_states[7] == 0);
    CHECK(state.lamps[0] && !state.lamps[1] && state.lamps[2]);

    // No one-shot draws remain. Phase order services blink 3->4/a, 4->3/b,
    // then skips steady 5. Off and steady 6 are never redrawn.
    config = make_presentation_data();
    config.data_segment[0x5a72 + 0] = 3;
    config.data_segment[0x5a72 + 1] = 4;
    config.data_segment[0x5a72 + 2] = 5;
    config.data_segment[0x5a72 + 3] = 6;
    config.data_segment[0x5a72 + 4] = 0;
    RulesFixture blinking(config);
    blinking.rules.before_gravity(blinking.physics);
    const auto& blink = presentation(blinking);
    CHECK((blink.lamp_draws == std::vector<epic::game::LampDraw>{{0, 1}, {1, 2}}));
    CHECK(blink.lamp_states[0] == 4 && blink.lamp_states[1] == 3);
    CHECK(blink.lamp_states[2] == 5 && blink.lamp_states[3] == 6 && blink.lamp_states[4] == 0);
    CHECK(blink.lamp_sprites[2] == 0 && blink.lamp_sprites[3] == 0 && blink.lamp_sprites[4] == 0);
    CHECK(blink.lamp_phase == 4);
}

TEST_CASE("EP1 M3b lamp phase wrap and lampDrawn follow the last actual blit") {
    auto config = make_presentation_data();
    config.lamp_phase_limit = 2;
    config.lamp_order[1] = 1;
    config.lamp_order[2] = 2;
    config.data_segment[0x5a71] = 1;
    config.data_segment[0x5a72] = 3;
    RulesFixture fixture(config);
    fixture.rules.before_gravity(fixture.physics);
    const auto& state = presentation(fixture);
    // Visit 1 draws a and advances to phase 2; visit 2 wraps and consumes the
    // visit; visit 3 draws b on the same slot. The final record is therefore b.
    CHECK((state.lamp_draws == std::vector<epic::game::LampDraw>{{0, 1}, {0, 2}}));
    CHECK(state.lamp_states[0] == 3 && state.lamp_sprites[0] == 2 && !state.lamps[0]);
    CHECK(state.lamp_phase == 2);

    auto steady = make_presentation_data();
    steady.lamp_phase_limit = 2;
    steady.lamp_order[1] = 1;
    steady.lamp_order[2] = 2;
    steady.data_segment[0x5a71] = 2;
    steady.data_segment[0x5a72] = 5;
    steady.data_segment[0x5a72 + 1] = 6;
    RulesFixture wrapped(steady);
    wrapped.rules.before_gravity(wrapped.physics);
    CHECK(presentation(wrapped).lamp_draws.empty());
    CHECK(presentation(wrapped).lamp_phase == 1);
    CHECK(presentation(wrapped).lamp_sprites[0] == 0 && presentation(wrapped).lamp_sprites[1] == 0);
}

TEST_CASE("EP1 M3b FA F6 F8 and kicker use only their documented lamp and message mappings") {
    RulesFixture fa;
    auto context = context_for(fa, 0xfa, 169, 31);
    CHECK(fa.rules.dispatch_sensor(context));
    auto state = presentation(fa);
    CHECK(state.lamp_states[2] == 1 && state.lamp_states[3] == 2 &&
          state.lamp_states[4] == 2 && state.lamp_states[5] == 2);
    CHECK(state.message && state.message->ds_offset == 1076 && state.message->mode_word == 1 &&
          state.message->position == 1600 && state.message->serial == 1);
    CHECK(state.lamp_writes.size() == 4);
    check_lamp_write(state, 0, "EP1.FA.top_lanes", 2, 1);
    check_lamp_write(state, 1, "EP1.FA.top_lanes", 3, 2);
    check_lamp_write(state, 2, "EP1.FA.top_lanes", 4, 2);
    check_lamp_write(state, 3, "EP1.FA.top_lanes", 5, 2);
    CHECK(fa.rules.dispatch_sensor(context)); // Already-made lane mirrors all four states, without a new message.
    CHECK(presentation(fa).message->serial == 1);
    CHECK(presentation(fa).lamp_states[2] == 1 && presentation(fa).lamp_states[3] == 2);
    CHECK(presentation(fa).lamp_writes.size() == 8);
    check_lamp_write(presentation(fa), 4, "EP1.FA.top_lanes", 2, 1);
    check_lamp_write(presentation(fa), 5, "EP1.FA.top_lanes", 3, 2);
    check_lamp_write(presentation(fa), 6, "EP1.FA.top_lanes", 4, 2);
    check_lamp_write(presentation(fa), 7, "EP1.FA.top_lanes", 5, 2);

    context.x = 189;
    CHECK(fa.rules.dispatch_sensor(context));
    context.x = 220;
    CHECK(fa.rules.dispatch_sensor(context));
    context.x = 250;
    CHECK(fa.rules.dispatch_sensor(context));
    state = presentation(fa);
    CHECK(fa.rules.player_state(0).bonus_multiplier == 2);
    CHECK(state.message && state.message->ds_offset == 1605 && state.message->mode_word == 257 &&
          state.message->position == 3200 && state.message->serial == 2);
    CHECK(!state.message->bytes.empty() && state.message->bytes[0] == '2');
    CHECK(state.lamp_states[2] == 2 && state.lamp_states[3] == 2 &&
          state.lamp_states[4] == 2 && state.lamp_states[5] == 2);
    // Completion writes 2..5=2, then the common tail writes the states16 pair
    // again. This duplicate sequence is intentional and comes from rules.json.
    CHECK(state.lamp_writes.size() == 24);
    for (std::size_t index = 16; index < 24; ++index) {
        check_lamp_write(state, index, "EP1.FA.top_lanes",
                         static_cast<std::uint32_t>(2U + (index - 16U) % 4U), 2);
    }

    RulesFixture center;
    auto center_context = context_for(center, 0xf6, 183, 146);
    for (unsigned call = 0; call < 5; ++call) {
        CHECK(center.rules.dispatch_sensor(center_context));
    }
    state = presentation(center);
    CHECK(state.lamp_states[32] == 3 && state.lamp_states[53] == 2);
    CHECK(state.message && state.message->ds_offset == 1513 && state.message->mode_word == 257 &&
          state.message->position == 640);
    CHECK(state.lamp_writes.size() == 2);
    check_lamp_write(state, 0, "EP1.F6.center_hole", 53, 2);
    check_lamp_write(state, 1, "EP1.F6.center_hole", 32, 3);
    while (center.rules.center_hole_timer() != 0) {
        CHECK(center.rules.dispatch_sensor(center_context));
    }
    CHECK(presentation(center).lamp_states[53] == 1);
    CHECK(presentation(center).lamp_writes.size() == 3);
    check_lamp_write(presentation(center), 2, "EP1.F6.center_hole", 53, 1);

    RulesFixture left;
    auto left_context = context_for(left, 0xf8, 10, 252);
    unsigned guard = 0;
    do {
        CHECK(left.rules.dispatch_sensor(left_context));
        CHECK(++guard < 30);
    } while (left.rules.center_hole_timer() != 54);
    state = presentation(left);
    CHECK(state.lamp_states[58] == 1 && state.lamp_states[53] == 2 &&
          state.lamp_states[57] == 2 && state.lamp_states[60] == 2);
    CHECK(state.message && state.message->ds_offset == 1192 && state.message->mode_word == 1 &&
          state.message->position == 640 && !state.message->bytes.empty() &&
          state.message->bytes[0] == '1');
    CHECK(state.lamp_writes.size() == 5);
    check_lamp_write(state, 0, "EP1.F8.left_hole", 58, 2);
    check_lamp_write(state, 1, "EP1.F8.left_hole", 58, 1);
    check_lamp_write(state, 2, "EP1.F8.left_hole", 53, 2);
    check_lamp_write(state, 3, "EP1.F8.left_hole", 57, 2);
    check_lamp_write(state, 4, "EP1.F8.left_hole", 60, 2);

    RulesFixture kicker;
    kicker.set_only_ball(BallState{100, 100});
    kicker.rules.kicker(kicker.physics, 0, 0xcf);
    CHECK(presentation(kicker).lamp_states[0] == 2);
    CHECK(presentation(kicker).audio_events.size() == 1 &&
          presentation(kicker).audio_events[0].kind == epic::game::RuleEventKind::audio &&
          presentation(kicker).audio_events[0].value == 0);
    for (unsigned frame = 0; frame < 4; ++frame) {
        kicker.rules.before_gravity(kicker.physics);
    }
    CHECK(presentation(kicker).lamp_states[0] == 1); // lamp_flash timeout restores state 1.
    CHECK(presentation(kicker).lamp_writes.size() == 2);
    check_lamp_write(presentation(kicker), 0, "EP1.kicker", 0, 2);
    check_lamp_write(presentation(kicker), 1, "EP1.lamp_flash", 0, 1);
    kicker.rules.before_gravity(kicker.physics);
    CHECK(presentation(kicker).lamp_states[0] == 5 && presentation(kicker).lamp_sprites[0] == 1);
    CHECK(presentation(kicker).lamp_writes.size() == 2); // lamp_update draws are a separate record.
    kicker.set_only_ball(BallState{100, 200});
    kicker.rules.kicker(kicker.physics, 0, 0xcf);
    CHECK(presentation(kicker).lamp_states[50] == 2);
    kicker.set_only_ball(BallState{145, 200});
    kicker.rules.kicker(kicker.physics, 0, 0xcf);
    CHECK(presentation(kicker).lamp_states[51] == 2);
}

TEST_CASE("M3f flipper lane rotation is default-off and latches skill lamp") {
    RulesFixture legacy;
    CHECK(!legacy.rules.flipper_lane_rotation_enabled());
    press_flippers(legacy, FrameInput{InputBit::left});
    CHECK((legacy.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 2}));
    CHECK(presentation(legacy).lamp_writes.empty());
    CHECK(legacy.rules.take_events().empty());

    RulesFixture fixture(make_presentation_data(), true);
    CHECK(fixture.rules.flipper_lane_rotation_enabled());
    press_flippers(fixture, FrameInput{InputBit::left});
    auto state = presentation(fixture);
    CHECK(state.lamp_writes.size() == 5);
    for (std::size_t index = 0; index < 4; ++index) {
        check_lamp_write(state, index, "EP1.flipper_lane_change", static_cast<std::uint32_t>(index + 2U), 2);
    }
    check_lamp_write(state, 4, "EP1.flipper_lane_change", 2, 3);
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 2}));
    CHECK(fixture.rules.take_events().size() == 5);

    press_flippers(fixture, FrameInput{InputBit::left});
    CHECK(presentation(fixture).lamp_writes.size() == 5);
    CHECK(fixture.rules.take_events().empty());
    press_flippers(fixture, FrameInput{});
    CHECK(presentation(fixture).lamp_writes.size() == 5);
    CHECK(fixture.rules.take_events().empty());
    press_flippers(fixture, FrameInput{InputBit::right});
    CHECK(presentation(fixture).lamp_writes.size() == 10);
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 2}));
}

TEST_CASE("M3f flipper lane rotation direction and latch scope") {
    RulesFixture fixture(make_presentation_data(), true);
    auto context = context_for(fixture, 0xfa, 169, 31);
    CHECK(fixture.rules.dispatch_sensor(context));
    static_cast<void>(fixture.rules.take_events());
    const auto score_before = fixture.rules.score(0);
    press_flippers(fixture, FrameInput{InputBit::right});
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 1}));
    const auto writes = presentation(fixture).lamp_writes.size();
    CHECK(writes >= 4);
    const auto first = writes - 4U;
    check_lamp_write(presentation(fixture), first, "EP1.flipper_lane_change", 2, 2);
    check_lamp_write(presentation(fixture), first + 1U, "EP1.flipper_lane_change", 3, 2);
    check_lamp_write(presentation(fixture), first + 2U, "EP1.flipper_lane_change", 4, 2);
    check_lamp_write(presentation(fixture), first + 3U, "EP1.flipper_lane_change", 5, 1);
    CHECK(fixture.rules.score(0) == score_before);

    press_flippers(fixture, FrameInput{InputBit::right});
    CHECK(presentation(fixture).lamp_writes.size() == writes);
    press_flippers(fixture, FrameInput{InputBit::left});
    CHECK(presentation(fixture).lamp_writes.size() == writes);
    press_flippers(fixture, FrameInput{});
    CHECK(presentation(fixture).lamp_writes.size() == writes);
    press_flippers(fixture, FrameInput{InputBit::left});
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 1, 2}));
    CHECK(presentation(fixture).lamp_writes.size() == writes + 4U);

    fixture.rules.ball_lost(fixture.physics);
    press_flippers(fixture, FrameInput{InputBit::left});
    CHECK(presentation(fixture).lamp_writes.size() == writes + 4U);
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 1, 2}));
    press_flippers(fixture, FrameInput{});
    press_flippers(fixture, FrameInput{InputBit::right});
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 1, 2, 2}));
    CHECK(presentation(fixture).lamp_writes.size() == writes + 8U);
    CHECK(fixture.rules.score(0) == score_before);
}

TEST_CASE("S5d lanes rotate around the fixed skill lamp until a lane is entered") {
    RulesFixture fixture(make_presentation_data(), true, true);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.game_state().skill_lane == 2);
    const auto press = [&](const InputBit key, const std::array<std::uint8_t, 4>& lanes, const bool skill) {
        press_flippers(fixture, FrameInput{});
        const auto writes = presentation(fixture).lamp_writes.size();
        press_flippers(fixture, FrameInput{key});
        CHECK(fixture.rules.player_state(0).top_lanes == lanes);
        const auto& state = presentation(fixture);
        CHECK(state.lamp_writes.size() == writes + (skill ? 5U : 4U));
        for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
            check_lamp_write(state, writes + lane, "EP1.flipper_lane_change",
                             static_cast<std::uint32_t>(lane + 2U), lanes[lane]);
        }
        if (skill) {
            check_lamp_write(state, writes + 4U, "EP1.flipper_lane_change", 4, 3);
        }
    };
    press(InputBit::left, {2, 2, 2, 2}, true);
    press(InputBit::right, {2, 2, 2, 2}, true);

    // cs:1F8E: the first lane entered ends the skill shot, whichever it is.
    auto context = context_for(fixture, 0xfa, 169, 31);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.game_state().skill_lane == 0xffffU);
    // Both flippers turn the same way: one lit lane is back after four presses.
    press(InputBit::left, {2, 2, 2, 1}, false);
    press(InputBit::right, {2, 2, 1, 2}, false);
    fixture.physics.set_tilted(true); // cs:102E tests the keys only: a tilt changes nothing.
    press(InputBit::left, {2, 1, 2, 2}, false);
    press(InputBit::right, {1, 2, 2, 2}, false);
}

TEST_CASE("S1b serve1 presentation writes lamp 20 before lamp 19") {
    RulesFixture fixture(make_presentation_data(), false, true);
    fixture.set_only_ball(BallState{100, 399});
    fixture.physics.set_ball(1, BallState{200, 399});
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 4, 30, 40);
    epic::game::Ep1RulesTestAccess::set_score(fixture.rules, 0, 500);

    std::vector<epic::game::RuleEvent> events;
    const auto run_frame = [&]() {
        events.clear();
        fixture.physics.run_frame([&](const std::uint64_t, const unsigned,
                                     const epic::game::StepReport& report) {
            events.insert(events.end(), report.rule_events.begin(), report.rule_events.end());
        });
    };
    run_frame();
    CHECK(fixture.physics.serve_delay() == 6);
    while (fixture.physics.serve_delay() > 2) {
        run_frame();
    }
    run_frame();
    CHECK(fixture.physics.serve_delay() == 1);
    CHECK(events.size() > 3);
    CHECK(events[0].kind == epic::game::RuleEventKind::lamp && events[0].value == 20 &&
          events[0].auxiliary == 1);
    CHECK(events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 19 &&
          events[1].auxiliary == 3);

    // Then lamps 32..41 and the next skill lane of the ball end.
    const auto& state = presentation(fixture);
    CHECK(state.lamp_writes.size() == 13);
    check_lamp_write(state, 0, "EP1.serve1", 20, 1);
    check_lamp_write(state, 1, "EP1.serve1", 19, 3);
    // before_gravity subsequently runs lampUpdate, which may advance the DS
    // states. The handler-order contract is the exact lamp_writes sequence above.
}

TEST_CASE("S2 diverter presentation order and fail-closed refusal") {
    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
    auto context = context_for(fixture, 0xf8, 83, 268, 1);
    context.tilted = true;
    CHECK(fixture.rules.dispatch_sensor(context));
    const auto& state = presentation(fixture);
    CHECK(state.lamp_writes.size() == 2);
    if (state.lamp_writes.size() == 2) {
        check_lamp_write(state, 0, "EP1.F8.diverter", 60, 2);
        check_lamp_write(state, 1, "EP1.F8.diverter", 57, 2);
    }
    CHECK(state.audio_events.size() == 2);
    if (state.audio_events.size() == 2) {
        CHECK(state.audio_events[0].kind == epic::game::RuleEventKind::audio_rate &&
              state.audio_events[0].value == 22000);
        CHECK(state.audio_events[1].kind == epic::game::RuleEventKind::audio &&
              state.audio_events[1].value == 10 && state.audio_events[1].auxiliary == 22000);
    }

    RulesFixture refused;
    epic::game::Ep1RulesTestAccess::set_diverter_outside_available(refused.rules, false);
    epic::game::Ep1RulesTestAccess::set_center_hole_timer(refused.rules, 56);
    epic::game::Ep1RulesTestAccess::set_millions_count(refused.rules, 2);
    auto denied = context_for(refused, 0xf8, 10, 252, 1);
    denied.tilted = true;
    refused.physics.write_ep1_collision_pixels(epic::game::ep1_diverter_test_offsets, 0x5a);
    refused.physics.write_ep1_collision_pixels(epic::game::ep1_diverter_test_sentinels, 0x6b);
    epic::game::Ep1RulesTestAccess::set_diverter_outside(refused.physics, 0xa5);
    const auto before_context = denied;
    const auto before_player = refused.rules.player_state(0);
    const auto before_buffer = refused.physics.collision_buffer();
    const auto before_presentation = presentation(refused);

    CHECK(!refused.rules.dispatch_sensor(denied));
    CHECK(denied == before_context && refused.rules.player_state(0) == before_player);
    CHECK(refused.physics.collision_buffer() == before_buffer);
    CHECK(refused.physics.ep1_diverter_outside_value() == 0xa5);
    CHECK(refused.rules.center_hole_timer() == 56 && refused.rules.millions_count() == 2);
    CHECK(presentation(refused) == before_presentation);
    const auto events = refused.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
          events[0].handler == "EP1.F8.left_hole.diverter_pixels");
}

TEST_CASE("S2 invalid count and state refusals preserve presentation and physics") {
    const auto perturb = [](RulesFixture& fixture) {
        fixture.physics.write_ep1_collision_pixels(epic::game::ep1_diverter_test_offsets, 0x5a);
        fixture.physics.write_ep1_collision_pixels(epic::game::ep1_diverter_test_sentinels, 0x6b);
        epic::game::Ep1RulesTestAccess::set_diverter_outside(fixture.physics, 0xa5);
    };
    for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{76}}) {
        RulesFixture fixture;
        epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, timer);
        epic::game::Ep1RulesTestAccess::set_millions_count(fixture.rules, 10);
        epic::game::Ep1RulesTestAccess::set_presentation_tilt(fixture.rules, true);
        auto context = context_for(fixture, 0xf8, 10, 252, 1);
        context.tilted = false;
        perturb(fixture);
        fixture.physics.set_sensor_lockout(7);
        fixture.physics.set_sensor_cooldown(9);
        const auto before_context = context;
        const auto before_player = fixture.rules.player_state(0);
        const auto before_buffer = fixture.physics.collision_buffer();
        const auto before_presentation = presentation(fixture);

        CHECK(!fixture.rules.dispatch_sensor(context));
        CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
        CHECK(fixture.physics.collision_buffer() == before_buffer);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        CHECK(fixture.physics.sensor_lockout() == 7 && fixture.physics.sensor_cooldown() == 9);
        CHECK(fixture.rules.center_hole_timer() == timer && fixture.rules.millions_count() == 10);
        CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0);
        CHECK(presentation(fixture) == before_presentation);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
              events[0].handler == "EP1.F8.left_hole.diverter_pixels");
    }

    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 2);
    epic::game::Ep1RulesTestAccess::set_presentation_tilt(fixture.rules, true);
    auto context = context_for(fixture, 0xf8, 83, 268, 1);
    context.tilted = false;
    perturb(fixture);
    fixture.physics.set_sensor_lockout(7);
    fixture.physics.set_sensor_cooldown(9);
    const auto before_context = context;
    const auto before_player = fixture.rules.player_state(0);
    const auto before_buffer = fixture.physics.collision_buffer();
    const auto before_presentation = presentation(fixture);
    CHECK(!fixture.rules.dispatch_sensor(context));
    CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
    CHECK(fixture.physics.collision_buffer() == before_buffer);
    CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
    CHECK(fixture.physics.sensor_lockout() == 7 && fixture.physics.sensor_cooldown() == 9);
    CHECK(presentation(fixture) == before_presentation);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
          events[0].handler == "EP1.F8.diverter.pixels");
}

TEST_CASE("S3a right-hole level-zero presentation and lamp order") {
    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_phys_complete(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
    auto context = context_for(fixture, 0xf8, 145, 229, 1);
    context.tilted = true;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_hole_timer() == 44 &&
          fixture.rules.player_state(0).phys_level == 1 &&
          fixture.rules.player_state(0).phys_complete == 1 &&
          fixture.rules.player_state(0).test_step == 0);
    const auto& state = presentation(fixture);
    CHECK(state.message.has_value() && state.message->ds_offset == 1484 &&
          state.message->mode == 9 && state.message->position == 640 &&
          state.message->effect_support == epic::game::MessageEffectSupport::animated);
    CHECK(state.lamp_writes.size() == 6);
    if (state.lamp_writes.size() == 6) {
        check_lamp_write(state, 0, "EP1.F8.right_hole", 10, 3);
        for (std::size_t index = 0; index < 5; ++index) {
            check_lamp_write(state, index + 1U, "EP1.F8.right_hole",
                             static_cast<std::uint32_t>(13U + index), 1);
        }
    }
}

TEST_CASE("S3a right-hole body message table and poisoned pointer refusal") {
    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 2);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
    auto context = context_for(fixture, 0xf8, 246, 229, 1);
    context.tilted = true;
    CHECK(fixture.rules.dispatch_sensor(context));
    const auto& state = presentation(fixture);
    CHECK(state.message.has_value() && state.message->ds_offset == 1765 &&
          state.message->mode_word == 257 && state.message->position == 3200 &&
          state.message->effect_support == epic::game::MessageEffectSupport::static_only);
    CHECK(state.lamp_writes.size() == 1);
    if (state.lamp_writes.size() == 1) {
        check_lamp_write(state, 0, "EP1.F8.right_hole", 42, 2);
    }
    CHECK(fixture.rules.score(0) == 5000000 && fixture.rules.score_refreshes() == 1);

    auto alternate_config = make_presentation_data();
    put_u16(alternate_config, 0x06d9, 1784U);
    RulesFixture alternate(alternate_config);
    epic::game::Ep1RulesTestAccess::set_phys_level(alternate.rules, 0, 2);
    auto alternate_context = context_for(alternate, 0xf8, 246, 229, 1);
    alternate_context.tilted = true;
    for (const std::uint8_t expected : {std::uint8_t{49}, std::uint8_t{48}, std::uint8_t{47},
                                       std::uint8_t{46}, std::uint8_t{44}}) {
        CHECK(alternate.rules.dispatch_sensor(alternate_context));
        CHECK(alternate.rules.right_hole_timer() == expected);
        if (expected != 44U) {
            static_cast<void>(alternate.rules.take_events());
        }
    }
    CHECK(alternate.rules.score(0) == 5000000 && alternate.rules.right_hole_count() == 1 &&
          alternate.rules.bonus_phys_holes() == 1 && presentation(alternate).message.has_value() &&
          presentation(alternate).message->ds_offset == 1784);

    for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{46}}) {
        auto config = make_presentation_data();
        put_u16(config, 0x06d9, 0xffffU);
        RulesFixture refused(config);
        epic::game::Ep1RulesTestAccess::set_phys_level(refused.rules, 0, 2);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(refused.rules, timer);
        epic::game::Ep1RulesTestAccess::set_presentation_tilt(refused.rules, true);
        auto denied = context_for(refused, 0xf8, 246, 229, 1);
        denied.tilted = false;
        const auto before_context = denied;
        const auto before_player = refused.rules.player_state(0);
        const auto before_presentation = presentation(refused);
        CHECK(!refused.rules.dispatch_sensor(denied));
        CHECK(denied == before_context && refused.rules.player_state(0) == before_player);
        CHECK(refused.rules.right_hole_timer() == timer && refused.rules.right_hole_count() == 0 &&
              refused.rules.bonus_phys_holes() == 0 && refused.rules.score(0) == 0 &&
              refused.rules.score_refreshes() == 0);
        CHECK(presentation(refused) == before_presentation);
        const auto events = refused.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
              events[0].handler == "EP1.F8.right_hole.message_table");
    }
}

TEST_CASE("S3a invalid body presentations refuse before entry or award") {
    enum class InvalidBody : std::uint8_t { effect, unterminated, width };
    for (const auto invalid : {InvalidBody::effect, InvalidBody::unterminated, InvalidBody::width}) {
        for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{46}}) {
            auto config = make_presentation_data();
            switch (invalid) {
                case InvalidBody::effect:
                    config.message_effects[1] = {0, 0, false};
                    break;
                case InvalidBody::unterminated:
                    std::fill_n(config.data_segment.begin() + 1765, 64, 'A');
                    break;
                case InvalidBody::width:
                    put_bytes(config, 1765, std::vector<std::uint8_t>(30, 'A'));
                    break;
            }
            RulesFixture fixture(config);
            epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 2);
            epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, timer);
            epic::game::Ep1RulesTestAccess::set_presentation_tilt(fixture.rules, true);
            auto context = context_for(fixture, 0xf8, 246, 229, 1);
            context.tilted = false;
            const auto before_context = context;
            const auto before_player = fixture.rules.player_state(0);
            const auto before_presentation = presentation(fixture);
            CHECK(!fixture.rules.dispatch_sensor(context));
            CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
            CHECK(fixture.rules.right_hole_timer() == timer && fixture.rules.right_hole_count() == 0 &&
                  fixture.rules.bonus_phys_holes() == 0 && fixture.rules.score(0) == 0 &&
                  fixture.rules.score_refreshes() == 0);
            CHECK(presentation(fixture) == before_presentation);
            const auto events = fixture.rules.take_events();
            CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
                  events[0].handler == "EP1.F8.right_hole.message_table");
        }
    }
}

TEST_CASE("S5a unreadable multiball text refuses before any mutation at entry and action") {
    for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{46}}) {
        auto config = make_presentation_data();
        put_u16(config, 0x06db, 0x2000); // Level-3 text pointer: no terminator in reach.
        put_bytes(config, 0x2000, std::vector<std::uint8_t>(200, 'X'));
        RulesFixture fixture(config);
        epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 3);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, timer);
        epic::game::Ep1RulesTestAccess::set_right_hole_count(fixture.rules, 7);
        epic::game::Ep1RulesTestAccess::set_bonus_phys_holes(fixture.rules, 8);
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 6, 30, 40);
        epic::game::Ep1RulesTestAccess::set_presentation_tilt(fixture.rules, true);
        auto context = context_for(fixture, 0xf8, 145, 229, 1);
        context.tilted = false;
        const auto before_context = context;
        const auto before_player = fixture.rules.player_state(0);
        const auto before_buffer = fixture.physics.collision_buffer();
        const auto before_balls = fixture.physics.balls();
        const auto before_presentation = presentation(fixture);
        CHECK(!fixture.rules.dispatch_sensor(context));
        CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
        CHECK(fixture.physics.collision_buffer() == before_buffer &&
              fixture.physics.balls() == before_balls);
        CHECK(fixture.rules.right_hole_timer() == timer && fixture.rules.right_hole_count() == 7 &&
              fixture.rules.bonus_phys_holes() == 8 && fixture.rules.score(0) == 0 &&
              fixture.rules.score_refreshes() == 0 && fixture.rules.game_state().mode == 6 &&
              fixture.rules.game_state().mode_seconds == 30 &&
              fixture.rules.game_state().mode_frame == 40);
        CHECK(presentation(fixture) == before_presentation);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
              events[0].handler == "EP1.F8.right_hole.message_table" &&
              events[0].auxiliary == 0x06dbU);
    }
}

TEST_CASE("S3a right-hole effects 3 and 8 preserve the previous message") {
    for (const bool complete : {false, true}) {
        RulesFixture fixture;
        epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 3);
        epic::game::Ep1RulesTestAccess::set_phys_complete(fixture.rules, 0, complete ? 1 : 0);
        epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, complete ? 0 : 2);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
        fixture.rules.show_message(910, 1, 640);
        const auto previous = *presentation(fixture).message;
        const auto previous_controls = epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x0b3a, 5);
        auto context = context_for(fixture, 0xf8, 145, 229, 1);
        context.tilted = true;
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.right_hole_timer() == 44 && fixture.rules.score(0) == 0);
        const auto& state = presentation(fixture);
        CHECK(state.message.has_value() && *state.message == previous);
        CHECK(epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x0b3a, 5) == previous_controls);
        const auto events = fixture.rules.take_events();
        const std::uint32_t expected_ds = complete ? 2055U : 1458U;
        const std::uint32_t expected_effect = complete ? 3U : 8U;
        CHECK(events.size() == 3 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
              events[1].kind == epic::game::RuleEventKind::message &&
              events[1].value == expected_ds && events[1].auxiliary == expected_effect &&
              events[2].kind == epic::game::RuleEventKind::unsupported &&
              events[2].handler == "EP1.message.effect" && events[2].value == expected_effect);
    }
}

TEST_CASE("S3b armed drop presentation order and effect 8 preservation") {
    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_drop_targets(fixture.rules, 0, {1, 1, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
    fixture.rules.show_message(910, 1, 640);
    const auto previous = *presentation(fixture).message;
    const auto previous_controls = epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x0b3a, 5);
    auto context = context_for(fixture, 0xf4, 49, 245);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.player_state(0).phys_level == 2 &&
          fixture.rules.player_state(0).phys_armed == 0 &&
          fixture.rules.player_state(0).test_step == 0 && fixture.rules.score(0) == 1000000);
    const auto& state = presentation(fixture);
    CHECK(state.message.has_value() && *state.message == previous);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x0b3a, 5) == previous_controls);
    CHECK(state.lamp_writes.size() == 14);
    if (state.lamp_writes.size() == 14) {
        for (std::size_t index = 0; index < 5; ++index) {
            check_lamp_write(state, 8U + index, "EP1.drop_targets",
                             static_cast<std::uint32_t>(13U + index), 1);
        }
        check_lamp_write(state, 13, "EP1.drop_targets", 42, 3);
    }
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 19 && events[15].kind == epic::game::RuleEventKind::message &&
          events[15].value == 881 && events[15].auxiliary == 8 &&
          events[16].kind == epic::game::RuleEventKind::unsupported &&
          events[16].handler == "EP1.message.effect" && events[16].value == 8 &&
          events[17].kind == epic::game::RuleEventKind::score_refresh &&
          events[18].kind == epic::game::RuleEventKind::audio && events[18].value == 1);
}

TEST_CASE("S3b unsafe armed drop state refuses before base and presentation") {
    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_drop_targets(fixture.rules, 0, {1, 1, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 8);
    epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
    epic::game::Ep1RulesTestAccess::set_presentation_tilt(fixture.rules, true);
    auto context = context_for(fixture, 0xf4, 49, 245);
    context.tilted = false;
    const auto before_context = context;
    const auto before_player = fixture.rules.player_state(0);
    const auto before_buffer = fixture.physics.collision_buffer();
    const auto before_balls = fixture.physics.balls();
    const auto before_presentation = presentation(fixture);
    CHECK(!fixture.rules.dispatch_sensor(context));
    CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
    CHECK(fixture.physics.collision_buffer() == before_buffer &&
          fixture.physics.balls() == before_balls && fixture.rules.score(0) == 0 &&
          fixture.rules.score_refreshes() == 0);
    CHECK(presentation(fixture) == before_presentation);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
          events[0].handler == "EP1.drop_targets.phys_state");
}

TEST_CASE("S4a F5 strict DMD refusal preserves presentation") {
    RulesFixture fixture;
    epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 66);
    epic::game::Ep1RulesTestAccess::set_test_hole_count(fixture.rules, 7);
    epic::game::Ep1RulesTestAccess::set_bonus_tests(fixture.rules, 8);
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 2, 30, 40);
    epic::game::Ep1RulesTestAccess::set_presentation_tilt(fixture.rules, true);
    auto context = context_for(fixture, 0xf5, 10, 16);
    context.tilted = false;
    const auto before_context = context;
    const auto before_player = fixture.rules.player_state(0);
    const auto before_buffer = fixture.physics.collision_buffer();
    const auto before_balls = fixture.physics.balls();
    const auto before_presentation = presentation(fixture);
    CHECK(!fixture.rules.dispatch_sensor(context));
    CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
    CHECK(fixture.physics.collision_buffer() == before_buffer &&
          fixture.physics.balls() == before_balls);
    CHECK(fixture.rules.test_hole_timer() == 66 && fixture.rules.test_hole_count() == 7 &&
          fixture.rules.bonus_tests() == 8 && fixture.rules.score(0) == 0 &&
          fixture.rules.game_state().mode == 2 &&
          fixture.rules.game_state().mode_seconds == 30 &&
          fixture.rules.game_state().mode_frame == 40);
    CHECK(presentation(fixture) == before_presentation);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
          events[0].handler == "EP1.test_hole.dmd_strict");
}

TEST_CASE("S4a F5 natural entry reaches strict boundary without rollback") {
    RulesFixture fixture;
    auto context = context_for(fixture, 0xf5, 10, 16);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_timer() == 69);
    for (const std::uint8_t expected : {std::uint8_t{68}, std::uint8_t{67}, std::uint8_t{66}}) {
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.test_hole_timer() == expected);
        static_cast<void>(fixture.rules.take_events());
    }
    CHECK(fixture.rules.test_hole_count() == 1 && fixture.rules.bonus_tests() == 1 &&
          (fixture.rules.player_state(0).req_database & 8U) != 0 &&
          (fixture.rules.player_state(0).req_ai2 & 8U) != 0 &&
          presentation(fixture).lamp_states[52] == 2);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x5aa6, 1)[0] == 2);
    static_cast<void>(fixture.rules.take_events());

    const auto before_context = context;
    const auto before_player = fixture.rules.player_state(0);
    const auto before_buffer = fixture.physics.collision_buffer();
    const auto before_balls = fixture.physics.balls();
    const auto before_presentation = presentation(fixture);
    const auto before_lamp_ds = epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x5aa6, 1);
    const auto before_full_ds = epic::game::Ep1RulesTestAccess::read_ds(
        fixture.rules, 0, epic::game::Ep1PresentationData::data_segment_size);
    CHECK(!fixture.rules.dispatch_sensor(context));
    CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
    CHECK(fixture.physics.collision_buffer() == before_buffer &&
          fixture.physics.balls() == before_balls);
    CHECK(fixture.rules.test_hole_timer() == 66 && fixture.rules.test_hole_count() == 1 &&
          fixture.rules.bonus_tests() == 1 && presentation(fixture).lamp_states[52] == 2);
    CHECK(presentation(fixture) == before_presentation);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x5aa6, 1) == before_lamp_ds);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(
              fixture.rules, 0, epic::game::Ep1PresentationData::data_segment_size) == before_full_ds);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
          events[0].handler == "EP1.test_hole.dmd_strict");
    // Earlier entry effects intentionally persist: refusal is not multi-frame transactional.
}

TEST_CASE("S4a F5 accepted presentation order") {
    RulesFixture fixture;
    auto context = context_for(fixture, 0xf5, 10, 16);
    CHECK(fixture.rules.dispatch_sensor(context));
    const auto* state = &presentation(fixture);
    CHECK(state->lamp_writes.size() == 1 && state->audio_events.size() == 1);
    check_lamp_write(*state, 0, "EP1.test_hole", 52, 2);
    CHECK(state->audio_events[0].kind == epic::game::RuleEventKind::audio &&
          state->audio_events[0].value == 11);
    static_cast<void>(fixture.rules.take_events());

    epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 36);
    CHECK(fixture.rules.dispatch_sensor(context));
    state = &presentation(fixture);
    CHECK(state->lamp_writes.size() == 3 && state->audio_events.size() == 2);
    check_lamp_write(*state, 1, "EP1.test_hole", 52, 1);
    check_lamp_write(*state, 2, "EP1.test_hole", 53, 2);
    CHECK(state->audio_events[1].kind == epic::game::RuleEventKind::audio &&
          state->audio_events[1].value == 11);
    static_cast<void>(fixture.rules.take_events());

    epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 1);
    context.writeback = 0;
    context.vx = 77;
    context.vy = 88;
    context.lockout = 0;
    CHECK(fixture.rules.dispatch_sensor(context));
    state = &presentation(fixture);
    CHECK(state->lamp_writes.size() == 4 && state->audio_events.size() == 3);
    check_lamp_write(*state, 3, "EP1.test_hole", 53, 1);
    CHECK(state->audio_events[2].kind == epic::game::RuleEventKind::audio &&
          state->audio_events[2].value == 11);
    CHECK(context.writeback == 1 && context.x == 178 && context.y == 150 &&
          context.vx == -65 && context.vy == 170 && context.lockout == 15);
}

TEST_CASE("S4a F5 post-action hint and award families leave DS unchanged") {
    for (const bool ordinary : {false, true}) {
        RulesFixture fixture;
        epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, ordinary ? 2 : 0);
        epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, ordinary ? 8 : 12);
        epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 65);
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 0, 30, 40);
        epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x0941, {1, 2, 3, 4});
        epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x095e, {5, 6});
        epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x0752, {7, 8});
        epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x0821, {9, 10, 11, 12});
        epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x5875,
                                                 {13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25});
        auto context = context_for(fixture, 0xf5, 10, 16);
        const auto before_player = fixture.rules.player_state(0);
        const auto before_presentation = presentation(fixture);
        const auto before_ds = epic::game::Ep1RulesTestAccess::read_ds(
            fixture.rules, 0, epic::game::Ep1PresentationData::data_segment_size);
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.test_hole_timer() == 64 && fixture.rules.player_state(0) == before_player &&
              fixture.rules.game_state().mode == 0 && fixture.rules.game_state().mode_seconds == 30 &&
              fixture.rules.game_state().mode_frame == 40);
        CHECK(context.writeback == 1 && context.vx == 0 && context.vy == 0 && context.lockout == 1 &&
              context.x == 10 && context.y == 16 && context.layer == 0);
        CHECK(presentation(fixture) == before_presentation);
        CHECK(epic::game::Ep1RulesTestAccess::read_ds(
                  fixture.rules, 0, epic::game::Ep1PresentationData::data_segment_size) == before_ds);
        CHECK(fixture.rules.take_events().empty());
    }
}

// ---- S4c: strict DMD opt-in. Synthetic glyphs/texts; the addresses, awards and
// order come from the static cs:21BD..2376 evidence, written here as literals.
Ep1PresentationData make_strict_data() {
    auto data = make_presentation_data();
    epic::game::Ep1DmdKernelData kernel;
    kernel.velocity.fill(-320);
    kernel.wave.fill(1);
    // One dot per visible font5 glyph and two per font8 glyph; blanks stay empty.
    for (std::size_t glyph = 1; glyph < epic::game::Ep1DmdKernelData::glyph_count; ++glyph) {
        kernel.font5[glyph * 5U] = 0x80;
        kernel.font8[glyph * 8U] = 0x80;
        kernel.font8[glyph * 8U + 6U] = 0x02;
    }
    data.dmd_kernel_data = kernel;
    const auto text = [](const std::string_view value) {
        return std::vector<std::uint8_t>(value.begin(), value.end());
    };
    put_bytes(data, 0x0562, text("JACKPOT"));
    put_bytes(data, 0x0941, text("HINT"));
    put_bytes(data, 0x095e, text("SECOND"));
    for (std::uint16_t row = 0; row < 7; ++row) {
        const auto label = static_cast<std::uint16_t>(0x0762U + row * 0x10U);
        put_u16(data, 0x0752U + row * 2U, label);
        put_bytes(data, label, text("LEVEL 0: T"));
        for (std::uint32_t step = 0; step < 5; ++step) {
            const std::uint32_t award = (row + 1U) * 1000000U + step * 100000U;
            const std::uint32_t cell = 0x0821U + row * 32U + step * 4U;
            put_u16(data, cell, static_cast<std::uint16_t>(award & 0xffffU));
            put_u16(data, cell + 2U, static_cast<std::uint16_t>(award >> 16U));
        }
    }
    put_bytes(data, 0x5875, std::vector<std::uint8_t>(11, ' '));
    return data;
}

struct StrictFixture {
    explicit StrictFixture(Ep1PresentationData presentation = make_strict_data(), const bool original_cycle = false)
        : data(make_rules_data()), physics(data),
          rules(data, std::move(presentation), false, original_cycle, true) {
        physics.attach_rules(&rules);
        physics.set_serve_on_empty(false);
        for (std::size_t index = 0; index < physics.balls().size(); ++index) {
            physics.set_ball(index, BallState{});
        }
    }

    SensorContext f5() {
        SensorContext context;
        context.physics = &physics;
        context.value = 0xf5;
        context.x = 10;
        context.y = 16;
        return context;
    }
    const PresentationState& state() const { return *rules.presentation(); }
    std::vector<std::uint8_t> ds() const {
        return Access::read_ds(rules, 0, Ep1PresentationData::data_segment_size);
    }
    using Access = epic::game::Ep1RulesTestAccess;

    PhysicsData data;
    ClassicPhysics physics;
    Ep1RulesRuntime rules;
};

using StrictAccess = epic::game::Ep1RulesTestAccess;

std::string event_order(const std::vector<epic::game::RuleEvent>& events) {
    std::string order;
    for (const auto& event : events) {
        switch (event.kind) {
            case epic::game::RuleEventKind::audio_sweep: order += 'W'; break;
            case epic::game::RuleEventKind::message: order += 'M'; break;
            case epic::game::RuleEventKind::lamp: order += 'L'; break;
            case epic::game::RuleEventKind::number_text: order += 'N'; break;
            case epic::game::RuleEventKind::score_refresh: order += 'S'; break;
            case epic::game::RuleEventKind::audio: order += 'A'; break;
            default: order += '?'; break;
        }
    }
    return order;
}

TEST_CASE("S4c strict DMD is explicit and fails closed at construction") {
    RulesFixture legacy(make_strict_data());
    CHECK(!legacy.rules.strict_dmd() && !presentation(legacy).strict_dmd);
    // Decoded kernel data alone enables nothing: F5 still stops at 66.
    StrictAccess::set_test_hole_timer(legacy.rules, 66);
    auto context = context_for(legacy, 0xf5, 10, 16);
    CHECK(!legacy.rules.dispatch_sensor(context) && legacy.rules.test_hole_timer() == 66);

    CHECK_THROWS(StrictFixture(make_presentation_data()));
    StrictFixture strict;
    CHECK(strict.rules.strict_dmd() && strict.state().strict_dmd && !strict.state().strict_dmd->visible);
}

TEST_CASE("S4c F5 level-zero hint runs once from a natural entry") {
    StrictFixture fixture;
    auto context = fixture.f5();
    for (const unsigned expected : {69U, 68U, 67U, 66U}) {
        CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.test_hole_timer() == expected);
    }
    static_cast<void>(fixture.rules.take_events());
    const auto before = fixture.rules.player_state(0);
    CHECK(fixture.rules.dispatch_sensor(context));
    // cs:21E6 is re-entered: 66 -> 65 (action) -> 64 in one dispatch.
    CHECK(fixture.rules.test_hole_timer() == 64 && context.writeback == 1 && context.lockout == 1);
    const auto events = fixture.rules.take_events();
    CHECK(event_order(events) == "WM");
    CHECK(events[0].value == 13 && events[0].auxiliary == 0 && events[0].extra == 10000);
    CHECK(events[1].value == 0x0941 && events[1].auxiliary == 1);
    CHECK(fixture.rules.player_state(0) == before && fixture.rules.score_refreshes() == 0);
    const auto& texts = fixture.state().texts;
    CHECK(texts.size() == 1 && texts[0].ds_offset == 0x095e && texts[0].routine == 0x59ac &&
          texts[0].position == 0x11c0);
    CHECK(!fixture.state().strict_dmd->visible); // Nothing is plotted before render_frame.

    fixture.rules.after_gravity(fixture.physics);
    const auto& frame = *fixture.state().strict_dmd;
    // 4 centred font5 glyphs (320-44)/2+1 after 0x280, then 6 appended at 0x11C0.
    CHECK(frame.visible && frame.grey == 0x3f && frame.dots.size() == 10);
    CHECK(frame.dots[0] == 0x0280 + 139 && frame.dots[1] == 0x0280 + 150 && frame.dots[4] == 0x11c0);

    unsigned holds = 0;
    while (fixture.rules.test_hole_timer() != 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(++holds <= 64);
    }
    CHECK(holds == 64 && context.x == 178 && context.y == 150 && context.vx == -65 && context.vy == 170);
    CHECK(fixture.rules.score(0) == 0 && event_order(fixture.rules.take_events()) == "LLAAL");
}

TEST_CASE("S4c F5 award order, number text, lamps and step cap") {
    StrictFixture fixture;
    StrictAccess::set_phys_level(fixture.rules, 0, 2);
    std::uint32_t score = 0;
    const std::array<std::uint16_t, 6> steps_after{4, 8, 12, 16, 16, 16};
    for (std::size_t visit = 0; visit < steps_after.size(); ++visit) {
        const auto index = static_cast<std::uint32_t>(std::min<std::size_t>(visit, 4));
        const std::uint32_t award = 2000000U + index * 100000U;
        StrictAccess::set_test_hole_timer(fixture.rules, 66);
        static_cast<void>(fixture.rules.take_events());
        auto context = fixture.f5();
        CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.test_hole_timer() == 64);
        score += award;
        CHECK(fixture.rules.score(0) == score && fixture.rules.score_refreshes() == visit + 1U);
        CHECK(fixture.rules.player_state(0).test_step == steps_after[visit] &&
              fixture.rules.player_state(0).phys_level == 2);
        const auto events = fixture.rules.take_events();
        CHECK(event_order(events) == "WMLNS");
        CHECK(events[1].value == 0x0772 && events[2].value == 13U + index && events[2].auxiliary == 2);
        CHECK(events[3].value == award && events[3].auxiliary == 0x5875 && events[4].value == score);
        // The live label digit is patched and the number is right-aligned in blanks.
        CHECK(StrictAccess::read_ds(fixture.rules, 0x0772 + 6, 1)[0] == '1' + index);
        const std::string number = "    " + std::to_string(award);
        CHECK((StrictAccess::read_ds(fixture.rules, 0x5875, 12) ==
               [&] {
                   std::vector<std::uint8_t> bytes(number.begin(), number.end());
                   bytes.push_back(0);
                   return bytes;
               }()));
        CHECK(fixture.state().message->bytes[6] == '1' + index);
        CHECK(fixture.state().texts.size() == 1 && fixture.state().texts[0].routine == 0x5926 &&
              fixture.state().texts[0].position == 0x1e28);
        fixture.rules.after_gravity(fixture.physics);
        // Label: 8 visible font5 glyphs; number: 7 font8 digits, four cells in.
        const auto& dots = fixture.state().strict_dmd->dots;
        CHECK(dots.size() == 8 + 14 && dots[8] == 0x1e28 + 4 * 16);
    }
}

TEST_CASE("S4c F5 award clamps the level locally") {
    for (const std::uint16_t level : {std::uint16_t{1}, std::uint16_t{7}, std::uint16_t{8}, std::uint16_t{0xffff}}) {
        StrictFixture fixture;
        StrictAccess::set_phys_level(fixture.rules, 0, level);
        StrictAccess::set_test_step(fixture.rules, 0, 8);
        StrictAccess::set_test_hole_timer(fixture.rules, 66);
        auto context = fixture.f5();
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.score(0) == std::min<std::uint32_t>(level, 7) * 1000000U + 200000U);
        CHECK(fixture.rules.player_state(0).phys_level == level);
    }
}

TEST_CASE("S4d F5 awards the raw level 6/7 step-16 cell every visit") {
    for (const std::uint16_t level : {std::uint16_t{6}, std::uint16_t{7}, std::uint16_t{0xffff}}) {
        auto data = make_strict_data();
        const std::uint32_t cell = 0x0821U + (std::min<std::uint32_t>(level, 7) - 1U) * 32U + 16U;
        put_u16(data, cell, 0x7840);
        put_u16(data, cell + 2U, 0x0ee2);
        StrictFixture fixture(std::move(data));
        StrictAccess::set_phys_level(fixture.rules, 0, level);
        StrictAccess::set_test_step(fixture.rules, 0, 16);
        for (std::uint32_t visit = 1; visit <= 2; ++visit) {
            StrictAccess::set_test_hole_timer(fixture.rules, 66);
            auto context = fixture.f5();
            CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.test_hole_timer() == 64);
            CHECK(fixture.rules.score(0) == visit * 249722944U &&
                  fixture.rules.player_state(0).test_step == 16);
        }
    }
}

TEST_CASE("EP1 effect 1 fades at the live rate and F5 sweeps down") {
    StrictFixture fixture;
    StrictAccess::set_test_step(fixture.rules, 0, 0);
    StrictAccess::set_phys_level(fixture.rules, 0, 1);
    StrictAccess::set_test_hole_timer(fixture.rules, 66);
    auto context = fixture.f5();
    CHECK(fixture.rules.dispatch_sensor(context));
    fixture.rules.show_message(910, 1, 3840);
    std::vector<epic::game::SoundPlay> plays;
    for (unsigned frame = 1; frame <= 210; ++frame) {
        fixture.rules.frame_counters(fixture.physics);
        fixture.rules.after_gravity(fixture.physics);
        for (const auto& play : fixture.rules.take_sound_plays()) {
            plays.push_back(play);
        }
        if (frame == 120) { // The sweep from 10000 Hz ended at frame 112.
            CHECK(plays.size() == 6 && plays.front() == (epic::game::SoundPlay{13, 0, 9000}) &&
                  plays.back() == (epic::game::SoundPlay{13, 0, 4000}));
            context.value = 0xfd; // One-way gate: a one-shot that leaves its rate behind.
            context.vx = -20;
            CHECK(fixture.rules.dispatch_sensor(context));
            plays.clear();
        }
    }
    CHECK(plays.size() == 2 && plays[0].sample == 17 && plays[0].rate_hz != 11000 &&
          plays[1] == (epic::game::SoundPlay{13, 7, plays[0].rate_hz}));
}

TEST_CASE("S4d armed drop bank shows its effect-8 hint and sound") {
    StrictFixture fixture;
    StrictAccess::set_phys_armed(fixture.rules, 0, 1);
    StrictAccess::set_drop_targets(fixture.rules, 0, {0, 1, 1});
    auto context = fixture.f5();
    context.value = 0xf2;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.player_state(0).phys_level == 1 && fixture.state().message &&
          fixture.state().message->ds_offset == 881 && fixture.state().message->mode == 8);
    static_cast<void>(fixture.rules.take_events());
    std::string sounds;
    unsigned frames = 0;
    while (fixture.state().message) {
        fixture.rules.after_gravity(fixture.physics);
        for (const auto& event : fixture.rules.take_events()) {
            CHECK(event.kind == epic::game::RuleEventKind::audio && event.value == 14 &&
                  event.handler == "EP1.render_frame.effect8" && fixture.state().message_counter == 105);
            sounds += 'A';
        }
        CHECK(++frames <= 180);
    }
    CHECK(frames == 180 && sounds == "A" && !fixture.state().strict_dmd->visible);

    // The legacy path still refuses effect 8.
    RulesFixture legacy;
    legacy.rules.show_message(881, 8, 3840);
    CHECK(!presentation(legacy).message);
}

TEST_CASE("S4c F5 mode 2 jackpot precedes levels and clears the mode") {
    StrictFixture fixture;
    StrictAccess::set_phys_level(fixture.rules, 0, 3);
    StrictAccess::set_test_step(fixture.rules, 0, 7); // Not read on this path.
    StrictAccess::set_mode_state(fixture.rules, 2, 30, 40);
    StrictAccess::set_test_hole_timer(fixture.rules, 66);
    auto context = fixture.f5();
    CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.test_hole_timer() == 64);
    CHECK(fixture.rules.score(0) == 60000000 && event_order(fixture.rules.take_events()) == "WMS");
    CHECK(fixture.rules.game_state().mode == 0 && fixture.rules.game_state().mode_seconds == 0 &&
          fixture.rules.game_state().mode_frame == 0 && fixture.rules.player_state(0).test_step == 7);
    CHECK(fixture.state().message->mode == 3 && fixture.state().texts.empty());
    for (unsigned frame = 1; frame <= 500; ++frame) {
        fixture.rules.before_gravity(fixture.physics);
        fixture.rules.after_gravity(fixture.physics);
        CHECK(fixture.state().message && fixture.state().message->counter == 1 &&
              fixture.state().message->frames_remaining == -1 &&
              fixture.state().message->render_frames == static_cast<std::int64_t>(frame));
        CHECK(StrictAccess::read_ds(fixture.rules, 0x0b3b, 1)[0] == (frame % 35U));
    }
}

TEST_CASE("S4c F5 refusals at 66 change nothing") {
    struct Case {
        std::string_view handler;
        std::uint16_t level, step, mode;
        std::uint32_t poke_at;
        std::vector<std::uint8_t> poke;
    };
    const std::vector<std::uint8_t> endless(70, 'A');
    const std::vector<Case> cases{
        {"EP1.test_hole.step", 2, 20, 0, 0, {}},
        {"EP1.test_hole.step", 2, 6, 0, 0, {}},
        {"EP1.test_hole.text", 1, 0, 0, 0x0752, {0xff, 0xff}},   // Label pointer outside DS.
        {"EP1.test_hole.text", 1, 0, 0, 0x0762, {'S', 'H', 0}},  // Digit past the terminator.
        {"EP1.test_hole.text", 1, 0, 0, 0x0762, {0x1f}},         // No such glyph.
        {"EP1.test_hole.text", 1, 0, 0, 0x5880, {0x9f}},         // Unwritten cell before the NUL.
        {"EP1.test_hole.text", 0, 0, 0, 0x0941, {0}},            // Empty main text.
        {"EP1.test_hole.text", 0, 0, 0, 0x095e, {0}},            // Empty appended text.
        {"EP1.test_hole.text", 0, 0, 0, 0x095e, endless},
        {"EP1.test_hole.text", 0, 0, 2, 0x0562, endless},
    };
    for (const auto& test : cases) {
        StrictFixture fixture;
        fixture.rules.show_message(910, 1, 3840); // A live message must survive.
        fixture.rules.after_gravity(fixture.physics);
        StrictAccess::set_phys_level(fixture.rules, 0, test.level);
        StrictAccess::set_test_step(fixture.rules, 0, test.step);
        StrictAccess::set_mode_state(fixture.rules, test.mode, 30, 40);
        StrictAccess::write_ds(fixture.rules, test.poke_at, test.poke);
        StrictAccess::set_test_hole_timer(fixture.rules, 66);
        StrictAccess::set_presentation_tilt(fixture.rules, true);
        static_cast<void>(fixture.rules.take_events());
        auto context = fixture.f5();
        const auto before_context = context;
        const auto before_state = fixture.state();
        const auto before_player = fixture.rules.player_state(0);
        const auto before_ds = fixture.ds();
        CHECK(!fixture.rules.dispatch_sensor(context));
        CHECK(context == before_context && fixture.state() == before_state && fixture.ds() == before_ds &&
              fixture.rules.player_state(0) == before_player && fixture.rules.test_hole_timer() == 66 &&
              fixture.rules.game_state().mode == test.mode &&
              fixture.rules.game_state().mode_seconds == 30);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
              events[0].handler == test.handler);
        // The kernel itself is untouched: the old message keeps running.
        fixture.rules.after_gravity(fixture.physics);
        CHECK(fixture.state().message && fixture.state().message->counter == 3);
    }
}

TEST_CASE("S4c strict messages fade, sound, expire and refuse atomically") {
    StrictFixture fixture;
    fixture.rules.show_message(910, 1, 3840);
    for (unsigned frame = 1; frame < 260; ++frame) {
        fixture.rules.before_gravity(fixture.physics);
        fixture.rules.after_gravity(fixture.physics);
        const auto counter = static_cast<int>(frame) + 1;
        CHECK(fixture.state().message && fixture.state().message->counter == counter &&
              fixture.state().message->frames_remaining == 261 - counter);
        CHECK(fixture.state().strict_dmd->grey == (counter < 200 ? 63 : 262 - counter));
        const auto events = fixture.rules.take_events();
        CHECK(event_order(events) == (counter == 200 ? "A" : ""));
        CHECK(counter != 200 || events[0].value == 0x700d);
        if (counter == 150) {
            const auto before = fixture.state();
            fixture.rules.show_message(910, 4, 3840); // Effect 4 stays refused.
            CHECK(fixture.state() == before);
            CHECK(fixture.rules.take_events()[0].handler == "EP1.message.effect");
        }
    }
    fixture.rules.after_gravity(fixture.physics);
    CHECK(!fixture.state().message && !fixture.state().strict_dmd->visible &&
          fixture.state().strict_dmd->dots.empty() && fixture.state().message_counter == 0);

    // A live-counter clear blanks the kernel, and a new game resets it.
    fixture.rules.show_message(910, 3, 3840);
    fixture.rules.after_gravity(fixture.physics);
    CHECK(fixture.state().strict_dmd->visible);
    StrictAccess::write_ds(fixture.rules, 0x0b3d, {0, 0});
    fixture.rules.after_gravity(fixture.physics);
    CHECK(!fixture.state().message && !fixture.state().strict_dmd->visible);
    fixture.rules.show_message(910, 3, 3840);
    fixture.rules.after_gravity(fixture.physics);
    fixture.rules.new_game(fixture.physics);
    CHECK(!fixture.state().message && !fixture.state().strict_dmd->visible);
}

// ---- S5c: what the original ball cycle shows. Synthetic texts at the EXE's addresses.
Ep1PresentationData make_cycle_data() {
    auto data = make_strict_data();
    const auto text = [&](const std::uint32_t ds, const std::string_view value) {
        put_bytes(data, ds, {value.begin(), value.end()});
    };
    text(0x031d, "TITLE");
    text(0x033a, "SCORES");
    text(0x0341, "PL 1");
    text(0x034a, "PL 2");
    text(0x0353, "PL 3");
    text(0x035c, "PL 4");
    text(0x0365, "GO PLAYER 1");
    text(0x05a2, "OVER");
    text(0x0323, "LAUNCH");
    text(0x0571, "START");
    text(0x09f3, "ENTER");
    text(0x09ff, "REPLAY");
    text(0x0a09, "_BA  0");
    text(0x0a13, "bPLA   0");
    text(0x0a3b, "TI");
    text(0x0a7d, "QUIT?");
    text(0x0ab4, "TOTAL X1");
    text(0x0abd, "NONE");
    for (const std::uint32_t line : {0x03adU, 0x03c8U, 0x03e3U, 0x03feU, 0x0419U}) {
        text(line, std::string(24, 'L') + "00");
    }
    data.data_segment[0x0dc0 + 765] = 0xa7;
    return data;
}

std::vector<epic::game::RuleEvent> finish_ball(StrictFixture& fixture) {
    for (std::size_t index = 0; index < 5; ++index) {
        fixture.physics.set_ball(index, index == 0 ? BallState{100, 399} : BallState{});
    }
    std::vector<epic::game::RuleEvent> events;
    for (unsigned frame = 0; frame < 6; ++frame) {
        events.clear();
        fixture.physics.run_frame([&](const std::uint64_t, const unsigned, const epic::game::StepReport& report) {
            events.insert(events.end(), report.rule_events.begin(), report.rule_events.end());
        });
    }
    CHECK(fixture.physics.serve_delay() == 1);
    CHECK(std::none_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == epic::game::RuleEventKind::unsupported;
    }));
    return events;
}

std::string bytes_text(const std::vector<std::uint8_t>& bytes) {
    return {bytes.begin(), bytes.end()};
}

TEST_CASE("S5c bonus screen lists the nonzero counters and stays until the launch") {
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.state().message->ds_offset == 0x0571 && fixture.state().message->counter == 50 &&
          fixture.state().message->frames_remaining == 212);
    CHECK(fixture.state().lamp_states[4] == 3 && fixture.state().palette_dim_passes == 0);
    CHECK(fixture.state().status_panel && bytes_text(fixture.state().status_panel->ball) == "_BA  01" &&
          bytes_text(fixture.state().status_panel->player) == "bPLA   01");
    fixture.physics.run_frame();
    CHECK(fixture.state().message->counter == 51);

    StrictAccess::set_score(fixture.rules, 0, 5);
    StrictAccess::set_bonus_counters(fixture.rules, {4, 0, 0, 0, 120});
    StrictAccess::set_bonus_multiplier(fixture.rules, 0, 2);
    static_cast<void>(finish_ball(fixture));
    const auto& state = fixture.state();
    CHECK(state.message->ds_offset == 0x031d && state.message->mode_word == 0x0064 &&
          state.message->position == 0x2584 && state.message->frames_remaining == -1);
    CHECK(state.texts.size() == 4);
    CHECK(bytes_text(state.texts[0].bytes) == std::string(24, 'L') + " 4" && state.texts[0].position == 0x3e94);
    CHECK(bytes_text(state.texts[1].bytes) == std::string(24, 'L') + "99" && state.texts[1].position == 0x8e94);
    CHECK(bytes_text(state.texts[2].bytes) == "TOTAL X2" && state.texts[2].position == 0xaa7a);
    CHECK(bytes_text(state.texts[3].bytes).find("31300000") != std::string::npos &&
          state.texts[3].position == 0xc354);
    CHECK(std::all_of(state.texts.begin(), state.texts.end(), [](const auto& line) {
        return line.routine == 0x59ac;
    }));
    CHECK(state.scores[0] == 5U + 2U * 31300000U && state.ball_number == 2);
    CHECK(bytes_text(state.status_panel->ball) == "_BA  02");
    CHECK(state.palette_dim_passes == 3 && state.strict_dmd->grey == 63 && state.strict_dmd->visible);
    const auto lane = fixture.physics.balls()[0];
    for (unsigned frame = 0; frame < 400; ++frame) {
        fixture.physics.set_ball(0, lane); // This synthetic table has no lane floor.
        fixture.physics.run_frame();
    }
    fixture.physics.set_ball(0, lane);
    CHECK(state.message && state.message->ds_offset == 0x031d && state.texts.size() == 4);

    fixture.physics.set_input(FrameInput{InputBit::plunger});
    fixture.physics.run_frame();
    CHECK(state.palette_dim_passes == 3);
    fixture.physics.set_input(FrameInput{});
    fixture.physics.run_frame();
    CHECK(state.message->ds_offset == 0x0323 && state.texts.empty() && state.palette_dim_passes == 0);
    CHECK(state.strict_dmd->grey == 41); // The restored DAC entry, 0xA7 >> 2, not white.
}

TEST_CASE("S5c ball end redraws every steady lamp, a replay does not") {
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.new_game(fixture.physics);
    std::vector<std::uint8_t> steady(Ep1PresentationData::lamp_count);
    for (std::size_t slot = 0; slot < steady.size(); ++slot) {
        steady[slot] = static_cast<std::uint8_t>(slot % 7U);
    }
    for (const bool scored : {false, true}) {
        StrictAccess::set_score(fixture.rules, 0, scored ? 100 : 0);
        for (std::size_t index = 0; index < 5; ++index) {
            fixture.physics.set_ball(index, index == 0 ? BallState{100, 399} : BallState{});
        }
        for (unsigned frame = 0; frame < 5; ++frame) {
            fixture.physics.run_frame();
        }
        StrictAccess::write_ds(fixture.rules, 0x5a72, steady);
        // The hook alone, before lamp_update consumes three of the pending draws.
        fixture.rules.serve_delay(fixture.physics, 1);
        const auto after = StrictAccess::read_ds(fixture.rules, 0x5a72, steady.size());
        const auto lane = fixture.rules.game_state().skill_lane + 2U;
        for (std::size_t slot = 0; slot < steady.size(); ++slot) {
            auto expected = slot >= 32 && slot <= 41 ? std::uint8_t{1} : steady[slot];
            if (scored && expected >= 5) {
                expected = static_cast<std::uint8_t>(expected - 4U);
            }
            CHECK(after[slot] == (slot == lane ? 3 : expected));
        }
        CHECK(fixture.state().message->ds_offset == (scored ? 0x0abdU : 0x09ffU));
        fixture.physics.run_frame();
    }
}

TEST_CASE("S5c last ball shows its bonus for two frames, then the prompt") {
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.new_game(fixture.physics);
    for (unsigned ball = 1; ball <= 3; ++ball) {
        StrictAccess::set_score(fixture.rules, 0, ball * 100U);
        StrictAccess::set_bonus_counters(fixture.rules, {});
        static_cast<void>(finish_ball(fixture));
    }
    CHECK(fixture.rules.simulation_paused() && fixture.state().message->ds_offset == 0x0abd);
    CHECK(fixture.state().ball_number == 3 && fixture.state().texts.empty() && fixture.state().strict_dmd->visible);
    const auto lamps = fixture.state().lamp_update_serial;
    fixture.physics.run_frame(); // Second frame: the prompt is appended after it.
    const auto two = fixture.state().strict_dmd->dots.size();
    CHECK(fixture.state().texts.size() == 1 && fixture.state().texts[0].ds_offset == 0x09f3);
    fixture.physics.run_frame();
    CHECK(fixture.state().strict_dmd->dots.size() == two + 5U && fixture.state().lamp_update_serial == lamps);
    fixture.physics.set_input(FrameInput{InputBit::enter});
    fixture.physics.run_frame();
    CHECK(fixture.rules.simulation_paused() && !fixture.state().status_panel);
    fixture.physics.set_input(FrameInput{});
    CHECK(fixture.state().palette_dim_passes == 9); // No launch in between.
    for (unsigned frame = 1; frame <= 5; ++frame) {
        CHECK(fixture.state().message->ds_offset == 0x0abd);
        fixture.physics.run_frame();
        CHECK(fixture.state().palette_dim_passes == 9 + frame);
    }
    CHECK(fixture.state().message->ds_offset == 0x05a2 && fixture.state().message->mode_word == 0x0105);
    for (unsigned frame = 0; frame < 410; ++frame) {
        CHECK(fixture.state().message->ds_offset == 0x05a2);
        fixture.physics.run_frame();
    }
    CHECK(fixture.state().message->ds_offset == 0x033a && fixture.state().message->position == 0x5780);
    CHECK(fixture.state().texts.size() == 2 && bytes_text(fixture.state().texts[0].bytes) == "PL 1" &&
          fixture.state().texts[0].position == 0x8368 && fixture.state().texts[1].position == 0x83d4 &&
          bytes_text(fixture.state().texts[1].bytes).ends_with("300"));
    fixture.physics.set_input(FrameInput{InputBit::right});
    fixture.physics.run_frame();
    fixture.physics.set_input(FrameInput{});
    fixture.physics.run_frame();
    CHECK(fixture.rules.game_over() && fixture.state().game_over && !fixture.rules.simulation_paused());
    CHECK(fixture.state().message->ds_offset == 0x033a && fixture.state().palette_dim_passes == 14);
    fixture.physics.run_frame();
    fixture.physics.set_input(FrameInput{InputBit::enter});
    fixture.physics.run_frame();
    CHECK(!fixture.rules.game_over() && fixture.state().palette_dim_passes == 0 &&
          fixture.state().message->ds_offset == 0x0571);
}

TEST_CASE("S18 a game started by the menu fades out after its scores and leaves") {
    StrictFixture fixture(make_cycle_data(), true);
    epic::game::GameOptions options;
    options.returns_to_menu = true;
    fixture.rules.set_options(options);
    fixture.rules.new_game(fixture.physics);
    for (unsigned ball = 1; ball <= 3; ++ball) {
        StrictAccess::set_score(fixture.rules, 0, ball * 100U);
        StrictAccess::set_bonus_counters(fixture.rules, {});
        static_cast<void>(finish_ball(fixture));
    }
    for (unsigned frame = 0; fixture.state().message->ds_offset != 0x033a && frame < 1000; ++frame) {
        fixture.physics.run_frame();
    }
    const auto dimmed = fixture.state().palette_dim_passes;
    fixture.physics.set_input(FrameInput{InputBit::right});
    fixture.physics.run_frame();
    fixture.physics.set_input(FrameInput{});
    fixture.physics.run_frame();
    for (unsigned pass = 1; pass <= 13; ++pass) { // Eighteen with the five before GAME OVER.
        CHECK(!fixture.rules.game_over() && !fixture.rules.left_game());
        fixture.physics.run_frame();
        CHECK(fixture.state().palette_dim_passes == dimmed + pass);
    }
    CHECK(fixture.rules.game_over() && fixture.rules.left_game() && fixture.rules.score(0) == 300);
}

TEST_CASE("S7a hints take turns until the first launch") {
    auto data = make_cycle_data();
    const auto text = [&](const std::uint32_t ds, const std::string_view value) {
        put_bytes(data, ds, {value.begin(), value.end()});
    };
    for (std::uint32_t entry = 0; entry < 32; ++entry) {
        const auto ds = 0x79U + entry * 6U;
        put_u16(data, 0x39U + entry * 2U, static_cast<std::uint16_t>(ds));
        text(ds, entry % 2U == 0 ? "ONE" : "TWO");
    }
    StrictFixture fixture(data, true);
    fixture.rules.new_game(fixture.physics);
    std::vector<unsigned> shown;
    std::uint32_t last = 0x0571;
    const auto lane = fixture.physics.balls()[0];
    for (unsigned frame = 1; frame <= 160U + 16U * 281U; ++frame) {
        fixture.physics.set_ball(0, lane); // This table has no floor.
        fixture.physics.run_frame();
        if (fixture.state().message && fixture.state().message->ds_offset != last) {
            last = fixture.state().message->ds_offset;
            shown.push_back(frame);
            CHECK(fixture.state().message->mode_word == 6 && fixture.state().message->position == 0x5f00);
            CHECK(fixture.state().texts.size() == 1 && fixture.state().texts[0].ds_offset == last + 6U);
            CHECK(fixture.state().texts[0].position == 0x7800 + (320 - 33) / 2 + 1);
        }
    }
    CHECK(shown.size() == 17 && shown[0] == 160 && shown[1] == 441 && last == 0x79);
    fixture.physics.set_ball(0, lane);
    fixture.physics.set_input(FrameInput{InputBit::plunger});
    fixture.physics.run_frame();
    fixture.physics.set_ball(0, lane);
    fixture.physics.set_input(FrameInput{});
    for (unsigned frame = 0; frame < 600; ++frame) {
        fixture.physics.run_frame();
        CHECK(!fixture.state().message || fixture.state().message->mode_word != 6);
    }
}

TEST_CASE("S7a M and S toggle the music and the sounds with their messages") {
    using epic::game::InputKey;
    auto data = make_cycle_data();
    const auto text = [&](const std::uint32_t ds, const std::string_view value) {
        put_bytes(data, ds, {value.begin(), value.end()});
    };
    text(0x0aeb, "S ON");
    text(0x0af7, "S OFF");
    text(0x0b04, "M ON");
    text(0x0b0d, "M OFF");
    text(0x0b17, "NO M");
    for (const bool available : {true, false}) {
        StrictFixture fixture(data, true);
        epic::game::GameOptions options;
        options.music_available = available;
        fixture.rules.set_options(options);
        fixture.rules.new_game(fixture.physics);
        const auto hold = [&](const InputKey key, const unsigned frames) {
            for (unsigned frame = 0; frame < frames; ++frame) {
                fixture.physics.set_input(FrameInput{key});
                fixture.physics.run_frame();
            }
            return fixture.state().message ? fixture.state().message->ds_offset : 0U;
        };
        static_cast<void>(hold(InputKey::none, 12));
        CHECK(hold(InputKey::music, 1) == (available ? 0x0b0dU : 0x0b17U) && fixture.rules.music_on() == !available);
        CHECK(fixture.state().message->mode_word == 9 && fixture.state().message->position == 0xe740);
        // A held key repeats after ten frames.
        CHECK(hold(InputKey::music, 9) != 0x0b04U);
        if (available) {
            CHECK(hold(InputKey::music, 2) == 0x0b04U && fixture.rules.music_on());
        }
        static_cast<void>(hold(InputKey::none, 12));
        CHECK(hold(InputKey::sound, 1) == 0x0af7U && !fixture.rules.sound_on());
        static_cast<void>(hold(InputKey::none, 12));
        CHECK(hold(InputKey::sound, 1) == 0x0aebU && fixture.rules.sound_on());
    }
}

TEST_CASE("S7a intro fades in, scrolls one row a frame, then the game begins") {
    auto data = make_cycle_data();
    put_bytes(data, 0x5a2c, {1, 3});
    data.data_segment.at(0x5a2dU + Ep1PresentationData::lamp_count) = 0xff;
    StrictFixture fixture(data, true);
    epic::game::GameOptions options;
    options.intro = true;
    fixture.rules.set_options(options);
    fixture.rules.new_game(fixture.physics);
    CHECK(!fixture.state().message && fixture.state().status_panel && !fixture.rules.music_on());
    for (unsigned frame = 1; frame <= 17U + 177U; ++frame) {
        CHECK(fixture.rules.simulation_paused());
        fixture.physics.run_frame();
        CHECK(fixture.state().palette_rise_passes == std::min(frame, 17U));
        CHECK(fixture.state().view->scroll == (frame <= 17U ? 0U : frame - 17U));
        CHECK(fixture.rules.music_on() == (frame >= 17U));
    }
    CHECK(!fixture.rules.simulation_paused() && fixture.state().message->ds_offset == 0x0571);

    epic::platform::ColorPalette palette{};
    palette[0] = 0xff;
    palette[1] = 0x10;
    const auto first = epic::platform::rise_palette(palette, 1);
    CHECK(first[0] >> 2U == 8 && first[1] >> 2U == 1 && first[2] == 0);
    const auto last = epic::platform::rise_palette(palette, 17);
    CHECK(last[0] >> 2U == 60 && last[1] >> 2U == 4);
}

TEST_CASE("S7a the game window is 240 rows shared by the table and the panel") {
    RenderFixture fixture;
    auto table = empty_buffer(7);
    for (std::size_t row = 0; row < 400; ++row) {
        table[row * 320U + 5U] = static_cast<std::uint8_t>(row % 200U);
    }
    GamePresentationRenderer renderer(fixture.sprites, table, ColorPalette{}, fixture.physics);
    for (const auto& [scroll, split, rows] : {std::tuple{178U, 0x1b9U, 221U}, {159U, 0x1e0U, 240U}, {0U, 0x1c1U, 225U}}) {
        fixture.rules.state_.view = epic::game::TableView{static_cast<std::uint16_t>(scroll), static_cast<std::uint16_t>(split)};
        const auto frame = renderer.render(fixture.physics, false, 0);
        CHECK(frame.width == 320 && frame.height == 240 && frame.pixels.size() == 320U * 240U);
        CHECK(pixel(frame, 5, 0) == scroll % 200U && pixel(frame, 5, rows - 1U) == (scroll + rows - 1U) % 200U);
        if (rows < 240U) {
            CHECK(pixel(frame, 5, rows) == 0x23); // First row of the panel.
        }
    }
    fixture.rules.state_.view.reset();
    CHECK(renderer.render(fixture.physics, false, 0).height == 260);
}

TEST_CASE("S6b pause shows its banner over an empty panel and holds the message") {
    using epic::game::InputKey;
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.new_game(fixture.physics);
    const auto frame = [&](const InputKey key) {
        fixture.physics.set_input(FrameInput{key});
        fixture.physics.run_frame();
    };
    frame(InputKey::none);
    const auto panel = fixture.state().status_panel;
    const auto before = fixture.state().message;
    CHECK(panel && before && !fixture.state().pause_banner);
    frame(InputKey::pause);
    const auto lamps = fixture.state().lamp_update_serial;
    for (const auto key : {InputKey::pause, InputKey::none, InputKey::none, InputKey::other}) {
        frame(key);
        CHECK(fixture.state().pause_banner && !fixture.state().status_panel);
        CHECK(fixture.state().message == before && fixture.state().lamp_update_serial == lamps);
    }
    frame(InputKey::none);
    CHECK(!fixture.state().pause_banner && fixture.state().status_panel == panel);
    CHECK(fixture.state().message->counter == before->counter + 1 && fixture.state().lamp_update_serial == lamps + 1U);

    // A tilted ball: cs:3B16 ends the mode and leaves the panel empty.
    fixture.physics.set_tilted(true);
    StrictAccess::set_mode_state(fixture.rules, 3, 0, 0);
    for (const auto key : {InputKey::pause, InputKey::none, InputKey::quit, InputKey::none}) {
        frame(key);
    }
    CHECK(!fixture.rules.simulation_paused() && !fixture.state().status_panel && fixture.rules.mode() == 0);
}

TEST_CASE("S6b quit text waves, disappears for two frames or darkens with the table") {
    using epic::game::InputKey;
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.new_game(fixture.physics);
    const auto frame = [&](const InputKey key) {
        fixture.physics.set_input(FrameInput{key});
        fixture.physics.run_frame();
    };
    frame(InputKey::quit);
    CHECK(fixture.state().message->ds_offset == 0x0a7d && fixture.state().message->mode_word == 0x0103 &&
          fixture.state().message->position == 0xc800);
    CHECK(fixture.state().strict_dmd->visible && fixture.state().status_panel);
    auto dots = fixture.state().strict_dmd->dots;
    frame(InputKey::none);
    CHECK(fixture.state().strict_dmd->dots != dots); // Effect 3 runs on.
    frame(InputKey::no);
    CHECK(fixture.state().strict_dmd->visible);
    for (unsigned blank = 0; blank < 2; ++blank) {
        frame(InputKey::none);
        CHECK(fixture.rules.simulation_paused() && !fixture.state().message && !fixture.state().strict_dmd->visible);
    }
    frame(InputKey::none);
    CHECK(!fixture.rules.simulation_paused() && !fixture.state().message);

    frame(InputKey::quit);
    frame(InputKey::yes);
    CHECK(fixture.state().palette_dim_passes == 0 && fixture.state().strict_dmd->grey == 63);
    // 0xa7 >> 2 is 41; each pass takes an eighth plus one, dots included.
    constexpr std::array<unsigned, 18> greys{35, 30, 26, 22, 19, 16, 13, 11, 9, 7, 6, 5, 4, 3, 2, 1, 0, 0};
    for (unsigned pass = 0; pass < greys.size(); ++pass) {
        CHECK(!fixture.rules.game_over());
        frame(InputKey::none);
        CHECK(fixture.state().palette_dim_passes == pass + 1U && fixture.state().strict_dmd->grey == greys[pass]);
    }
    CHECK(fixture.rules.left_game() && fixture.state().game_over);
}

TEST_CASE("S6b banner pixels replace the panel, background included") {
    RenderFixture fixture;
    fixture.sprites.sprites.push_back(make_sprite("pause", epic::engine::SpriteKind::pause_banner, 3, 2, 77, 64, 3));
    fixture.sprites.sprites.back().pixels[1] = 0;
    GamePresentationRenderer renderer(fixture.sprites, empty_buffer(7), ColorPalette{}, fixture.physics);
    const auto plain = renderer.render(fixture.physics, true, 0);
    fixture.rules.state_.pause_banner = true;
    const auto shown = renderer.render(fixture.physics, true, 0);
    const auto strip = plain.height - 20U;
    std::size_t changed = 0;
    for (std::size_t index = 0; index < plain.pixels.size(); ++index) {
        changed += plain.pixels[index] != shown.pixels[index] ? 1U : 0U;
    }
    CHECK(changed == 6 && pixel(shown, 64, strip + 3U) == 77 && pixel(shown, 65, strip + 3U) == 0 &&
          pixel(shown, 66, strip + 4U) == 77);
}

TEST_CASE("S6a waiting player sees SCORES and the last bonus by turns") {
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.set_player_count(3);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.state().player_count == 3);
    StrictAccess::set_score(fixture.rules, 0, 40);
    StrictAccess::set_score(fixture.rules, 2, 70);
    StrictAccess::set_bonus_counters(fixture.rules, {0, 1, 0, 0, 0});
    StrictAccess::set_bonus_multiplier(fixture.rules, 0, 3);
    static_cast<void>(finish_ball(fixture));
    CHECK(fixture.state().current_player == 1 && fixture.state().message->ds_offset == 0x031d &&
          fixture.state().ball_number == 1);
    CHECK(bytes_text(fixture.state().status_panel->player) == "bPLA   02");
    const auto lane = fixture.physics.balls()[0];
    const auto wait = [&](const unsigned frames) {
        for (unsigned frame = 0; frame < frames; ++frame) {
            fixture.physics.set_ball(0, lane);
            fixture.physics.run_frame();
        }
    };
    wait(149);
    CHECK(fixture.state().message->ds_offset == 0x031d);
    for (unsigned turn = 0; turn < 2; ++turn) {
        wait(1);
        const auto& state = fixture.state();
        CHECK(state.message->ds_offset == 0x033a && state.message->mode_word == 0x0100 &&
              state.message->position == 0x3200 && state.message->frames_remaining == -1);
        CHECK(state.texts.size() == 7);
        const std::array<std::string, 3> scores{"300040", "0", "70"};
        for (std::size_t player = 0; player < 3; ++player) {
            const auto& name = state.texts[player * 2U];
            const auto& score = state.texts[player * 2U + 1U];
            const auto row = static_cast<std::int32_t>(player * 0x1900U);
            CHECK(bytes_text(name.bytes) == "PL " + std::to_string(player + 1U) && name.position == 0x5de2 + row &&
                  name.routine == 0x59ac);
            CHECK(bytes_text(score.bytes).ends_with(' ' + scores[player]));
            CHECK(score.routine == (player == 0 ? 0x5926U : 0x59acU) &&
                  score.position == (player == 0 ? 0x5ba4 : 0x5e5a) + row);
        }
        CHECK(bytes_text(state.texts[6].bytes) == "GO PLAYER 2" && state.texts[6].position == 0xe79e);
        wait(299);
        CHECK(state.message->ds_offset == 0x033a);
        wait(1);
        // The counters still belong to player 1, the multiplier shown is now player 2's.
        CHECK(state.message->ds_offset == 0x031d && bytes_text(state.texts[1].bytes) == "TOTAL X1" &&
              state.scores[0] == 300040U && state.scores[1] == 0);
        wait(299);
        CHECK(state.message->ds_offset == 0x031d);
    }
    fixture.physics.set_ball(0, lane);
    fixture.physics.set_input(FrameInput{InputBit::plunger});
    fixture.physics.run_frame();
    fixture.physics.set_input(FrameInput{});
    fixture.physics.run_frame();
    CHECK(fixture.state().message->ds_offset == 0x0323);
    wait(700);
    CHECK(!fixture.state().message || fixture.state().message->ds_offset == 0x0323);
}

TEST_CASE("S6a each player gets back their own lamps, redrawn") {
    StrictFixture fixture(make_cycle_data(), true);
    fixture.rules.set_player_count(2);
    fixture.rules.new_game(fixture.physics);
    const auto fresh = StrictAccess::read_ds(fixture.rules, 0x5a72, Ep1PresentationData::lamp_count);
    std::vector<std::uint8_t> first(Ep1PresentationData::lamp_count);
    for (std::size_t slot = 0; slot < first.size(); ++slot) {
        first[slot] = static_cast<std::uint8_t>(slot % 7U);
    }
    const auto change = [&](const std::size_t player) {
        StrictAccess::set_score(fixture.rules, player, fixture.rules.score(player) + 10U);
        for (std::size_t index = 0; index < 5; ++index) {
            fixture.physics.set_ball(index, index == 0 ? BallState{100, 399} : BallState{});
        }
        for (unsigned frame = 0; frame < 5; ++frame) {
            fixture.physics.run_frame();
        }
        if (player == 0) {
            StrictAccess::write_ds(fixture.rules, 0x5a72, first);
        }
        fixture.rules.serve_delay(fixture.physics, 1);
        CHECK(fixture.rules.current_player() == 1U - player);
        return StrictAccess::read_ds(fixture.rules, 0x5a72, first.size());
    };
    const auto check = [&](const std::vector<std::uint8_t>& lamps, const std::vector<std::uint8_t>& saved,
                           const bool dimmed) {
        for (std::size_t slot = 0; slot < lamps.size(); ++slot) {
            auto expected = dimmed && slot >= 32 && slot <= 41 ? std::uint8_t{1} : saved[slot];
            expected = expected >= 5 ? static_cast<std::uint8_t>(expected - 4U) : expected;
            CHECK(lamps[slot] == (slot == fixture.rules.game_state().skill_lane + 2U ? 3 : expected));
        }
    };
    // The EXE's block for player 2 is the unplayed table; the start's skill lamp is not in it.
    auto unplayed = fresh;
    unplayed[4] = make_cycle_data().data_segment[0x5a72 + 4];
    check(change(0), unplayed, false);
    fixture.physics.run_frame();
    check(change(1), first, true);
}

TEST_CASE("S5c palette dimming follows the six-bit DAC loop") {
    epic::platform::ColorPalette palette{};
    for (std::size_t index = 0; index < palette.size(); ++index) {
        palette[index] = static_cast<std::uint8_t>(index & 0xffU);
    }
    CHECK(epic::platform::dim_palette(palette, 0) == palette);
    const auto dimmed = epic::platform::dim_palette(palette, 3);
    // 63 -> 55 -> 48 -> 41; 41 -> 35 -> 30 -> 26; 3 -> 2 -> 1 -> 0.
    CHECK(dimmed[255] == ((41 << 2) | (41 >> 4)) && dimmed[0xa7] == ((26 << 2) | (26 >> 4)));
    CHECK(dimmed[12] == 0 && dimmed[0] == 0 && dimmed[16] == 4);
}

TEST_CASE("S4c trace and renderer use only the strict frame when engaged") {
    StrictFixture fixture;
    RulesFixture legacy(make_strict_data());
    const auto trace = [](const ClassicPhysics& physics) {
        return epic::game::trace_record(0, 0, physics, epic::game::StepReport{});
    };
    CHECK(trace(legacy.physics).find("strict_dmd") == std::string::npos);
    CHECK(trace(fixture.physics).find("\"strict_dmd\":{\"visible\":false,\"grey\":0,\"dots\":[]}") !=
          std::string::npos);

    const auto sprites = make_render_sprites();
    ClassicPhysics physics(make_render_data());
    SyntheticPresentationRules rules;
    physics.attach_rules(&rules);
    GamePresentationRenderer renderer(sprites, empty_buffer(5), ColorPalette{}, physics);
    // An active legacy message with no usable font must be ignored entirely.
    rules.state_.message = dot_message({'A'}, 1, 0);
    rules.state_.strict_dmd = epic::game::StrictDmdFrame{{320U * 50U + 7U, 65535U}, 0x20, true};
    const auto shown = renderer.render(physics, false, 0);
    CHECK(shown.pixels[320U * 50U + 7U] == 255 && shown.pixels[65535] == 255);
    CHECK(std::count(shown.pixels.begin(), shown.pixels.end(), std::uint8_t{255}) == 2);
    CHECK(shown.palette[765] == 0x82 && shown.palette[766] == 0x82 && shown.palette[767] == 0x82);
    rules.state_.strict_dmd = epic::game::StrictDmdFrame{};
    const auto blank = renderer.render(physics, false, 0);
    CHECK(std::count(blank.pixels.begin(), blank.pixels.end(), std::uint8_t{255}) == 0 &&
          blank.palette[765] == 0);
}

TEST_CASE("M3f rotation boundaries and new-game latch reset") {
    CHECK(epic::game::fa_skill_lamp_slot_for_rotation(0) == 2U);
    CHECK(epic::game::fa_skill_lamp_slot_for_rotation(3) == 5U);
    CHECK(!epic::game::fa_skill_lamp_slot_for_rotation(4).has_value());
    CHECK(!epic::game::fa_skill_lamp_slot_for_rotation(0xffffU).has_value());

    RulesFixture fixture(make_presentation_data(), true);
    const auto both = FrameInput{InputBit::left} | FrameInput{InputBit::right};
    press_flippers(fixture, both);
    CHECK(presentation(fixture).lamp_writes.size() == 5);
    press_flippers(fixture, FrameInput{InputBit::right});
    CHECK(presentation(fixture).lamp_writes.size() == 5);
    press_flippers(fixture, FrameInput{});
    CHECK(presentation(fixture).lamp_writes.size() == 5);
    press_flippers(fixture, both);
    CHECK(presentation(fixture).lamp_writes.size() == 10);

    fixture.rules.new_game(fixture.physics);
    CHECK(presentation(fixture).lamp_writes.empty());
    press_flippers(fixture, both);
    CHECK(presentation(fixture).lamp_writes.size() == 5);
    CHECK(fixture.rules.score(0) == 0);
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 2}));
}

TEST_CASE("M3f skill state three interacts with lampUpdate not lamp_flash") {
    RulesFixture fixture(make_presentation_data(), true);
    press_flippers(fixture, FrameInput{InputBit::left});
    const auto& state = presentation(fixture);
    CHECK(state.lamp_writes.size() == 5);
    CHECK(state.lamp_writes[4].state == 3);
    CHECK(state.lamp_states[2] == 3);
    CHECK(state.lamp_sprites[2] == 0);
    for (std::uint32_t slot = 3; slot <= 5; ++slot) {
        CHECK(state.lamp_states[slot] == 6);
    }
    CHECK(state.lamp_draws.size() == 3);
    CHECK((state.lamp_draws[0] == epic::game::LampDraw{3, 2}));
    CHECK((state.lamp_draws[1] == epic::game::LampDraw{4, 2}));
    CHECK((state.lamp_draws[2] == epic::game::LampDraw{5, 2}));
    CHECK(std::find(state.lamp_draws.begin(), state.lamp_draws.end(),
                    epic::game::LampDraw{2, 1}) == state.lamp_draws.end());
    CHECK(std::none_of(state.lamp_writes.begin(), state.lamp_writes.end(),
                       [](const epic::game::LampWrite& write) {
                           return write.handler == "EP1.lamp_flash";
                       }));
}

TEST_CASE("EP1 M3d FA multiplier cap suppresses only the extra cap message") {
    RulesFixture fixture;
    for (unsigned set = 0; set < 4; ++set) {
        complete_fa_set(fixture);
        CHECK(fixture.rules.player_state(0).bonus_multiplier == set + 2U);
        CHECK(presentation(fixture).message_serial == set + 2U);
        static_cast<void>(fixture.rules.take_events());
    }
    const auto writes_before = presentation(fixture).lamp_writes.size();
    complete_fa_set(fixture);
    CHECK(fixture.rules.player_state(0).bonus_multiplier == 5);
    CHECK(fixture.rules.score(0) == 13000000);
    CHECK(fixture.rules.score_refreshes() == 26);
    CHECK(presentation(fixture).message_serial == 5);
    CHECK(presentation(fixture).lamp_writes.size() == writes_before + 20U);
    const auto events = fixture.rules.take_events();
    CHECK(std::none_of(events.begin(), events.end(), [](const epic::game::RuleEvent& event) {
        return event.kind == epic::game::RuleEventKind::message;
    }));
    CHECK(std::count_if(events.begin(), events.end(), [](const epic::game::RuleEvent& event) {
        return event.kind == epic::game::RuleEventKind::score_refresh;
    }) == 5);
}

TEST_CASE("EP1 M3b drop targets preserve base-bank lamp order without a message") {
    RulesFixture fixture;
    const constexpr std::array<std::uint8_t, 3> values{0xf2, 0xf3, 0xf4};
    const constexpr std::array<int, 3> rows{214, 230, 245};
    for (std::size_t index = 0; index < values.size(); ++index) {
        auto context = context_for(fixture, values[index], 49, rows[index]);
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    const auto& state = presentation(fixture);
    const constexpr std::array<std::uint32_t, 12> slots{
        29, 26, 30, 27, 31, 28, 29, 26, 30, 27, 31, 28};
    const constexpr std::array<std::uint8_t, 12> states{2, 2, 2, 2, 2, 2, 1, 3, 1, 3, 1, 3};
    CHECK(state.lamp_writes.size() == slots.size());
    for (std::size_t index = 0; index < slots.size(); ++index) {
        check_lamp_write(state, index, "EP1.drop_targets", slots[index], states[index]);
    }
    for (std::uint32_t slot = 26; slot <= 28; ++slot) {
        CHECK(state.lamp_states[slot] == 3);
    }
    for (std::uint32_t slot = 29; slot <= 31; ++slot) {
        CHECK(state.lamp_states[slot] == 1);
    }
    CHECK(!state.message && state.message_serial == 0);
    CHECK(state.audio_events.size() == 4);
    CHECK(state.audio_events[2].kind == epic::game::RuleEventKind::audio_sweep &&
          state.audio_events[2].extra == 4000);
    CHECK(state.audio_events[3].kind == epic::game::RuleEventKind::audio &&
          state.audio_events[3].value == 1);
}

TEST_CASE("EP1 M3b level-ten reset uses lamps 32 through 41 and the 1522 message") {
    RulesFixture fixture;
    auto context = context_for(fixture, 0xf6, 183, 146);
    for (unsigned entry = 1; entry <= 10; ++entry) {
        run_center_entry(fixture, context);
        CHECK(fixture.rules.game_state().power_level == entry);
    }
    run_center_entry(fixture, context);
    const auto& state = presentation(fixture);
    CHECK(fixture.rules.game_state().power_level == 0);
    for (std::uint32_t slot = 32; slot <= 41; ++slot) {
        CHECK(state.lamp_states[slot] == 1);
    }
    CHECK(state.message && state.message->ds_offset == 1522 && state.message->mode_word == 257 &&
          state.message->position == 640 && state.message->serial == 11);
    CHECK(state.lamp_writes.size() == 42);
    check_lamp_write(state, 30, "EP1.F6.center_hole", 53, 2);
    for (std::size_t index = 31; index <= 40; ++index) {
        check_lamp_write(state, index, "EP1.F6.center_hole",
                         static_cast<std::uint32_t>(32U + index - 31U), 1);
    }
    check_lamp_write(state, 41, "EP1.F6.center_hole", 53, 1);
}

TEST_CASE("EP1 M3b message serial live digits rejection and timeout are explicit") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    auto state = presentation(fixture);
    CHECK(state.message && state.message->serial == 1 && state.message->counter == 1 &&
          state.message->render_frames == 0 && state.message->frames_remaining == 2);
    CHECK(state.message->exe_offset == 0x550U + 0x300U);
    fixture.rules.after_gravity(fixture.physics);
    state = presentation(fixture);
    CHECK(state.message && state.message->counter == 2 && state.message->render_frames == 1 &&
          state.message->frames_remaining == 1);
    fixture.rules.after_gravity(fixture.physics);
    state = presentation(fixture);
    CHECK(!state.message && state.message_serial == 1 && state.message_render_frames == 2 &&
          state.message_counter == 0);
    fixture.rules.show_message(0x300, 1, 0);
    CHECK(presentation(fixture).message && presentation(fixture).message->serial == 2 &&
          presentation(fixture).message_render_frames == 0);

    auto long_config = make_presentation_data();
    put_bytes(long_config, 0x301, std::vector<std::uint8_t>(31, 'A'));
    RulesFixture rejected(long_config);
    rejected.rules.show_message(0x301, 1, 0);
    CHECK(!presentation(rejected).message && presentation(rejected).message_serial == 0);
    const auto events = rejected.rules.take_events();
    CHECK(std::any_of(events.begin(), events.end(), [](const auto& event) {
        return event.handler == "EP1.message.length";
    }));

    auto effect_config = make_presentation_data();
    RulesFixture effect(effect_config);
    effect.rules.show_message(0x300, 2, 0); // AL=2 is not implemented in M3b.
    CHECK(!presentation(effect).message && presentation(effect).message_serial == 0);
}

TEST_CASE("M3h right-sink effect 3 is explicit and preserves the previous message") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    const auto previous = presentation(fixture).message;
    static_cast<void>(fixture.rules.take_events());

    auto context = context_for(fixture, 0xf6, 260, 212);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 79);
    static_cast<void>(fixture.rules.take_events());
    for (unsigned call = 1; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    CHECK(fixture.rules.right_sink_timer() == 74);
    CHECK(fixture.rules.score(0) == 50000 && fixture.rules.score_refreshes() == 1);

    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 4);
    CHECK(events[0].kind == epic::game::RuleEventKind::audio_sweep &&
          events[0].handler == "EP1.right_sink" && events[0].value == 10 &&
          events[0].auxiliary == 0 && events[0].extra == 14000);
    CHECK(events[1].kind == epic::game::RuleEventKind::message &&
          events[1].value == 1537 && events[1].auxiliary == 3);
    CHECK(events[2].kind == epic::game::RuleEventKind::unsupported &&
          events[2].handler == "EP1.message.effect" && events[2].value == 3 &&
          events[2].auxiliary == 1537);
    CHECK(events[3].kind == epic::game::RuleEventKind::score_refresh &&
          events[3].value == 50000 && events[3].auxiliary == 1);

    const auto& state = presentation(fixture);
    CHECK(state.message == previous);
    CHECK(state.message_serial == 1 && state.message_effect == 1);
    CHECK(state.scores[0] == 50000);
}

TEST_CASE("M3k missing effect9 refusal precedes the cached presentation tilt write") {
    auto config = make_presentation_data();
    config.message_effects[9] = {0, 0, false};
    RulesFixture fixture(config);
    for (unsigned entry = 0; entry < 2; ++entry) {
        auto context = context_for(fixture, 0xf6, 260, 212);
        CHECK(fixture.rules.dispatch_sensor(context));
        unsigned guard = 0;
        while (fixture.rules.right_sink_timer() != 0) {
            CHECK(fixture.rules.dispatch_sensor(context));
            if (++guard > 100U) {
                throw std::runtime_error("right-sink presentation test did not eject");
            }
        }
    }
    CHECK(fixture.rules.score(0) == 100000);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 2);
    static_cast<void>(fixture.rules.take_events());
    epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, 1);

    auto context = context_for(fixture, 0xf6, 260, 212);
    context.tilted = true; // F6 passes the tilt filter; missing-capability refusal must be inert.
    const auto before_context = context;
    const auto before_player = fixture.rules.player_state(0);
    const auto before_buffer = fixture.physics.collision_buffer();
    const auto before_presentation = presentation(fixture);
    CHECK(!before_presentation.tilted);

    CHECK(!fixture.rules.dispatch_sensor(context));
    CHECK(context == before_context);
    CHECK(fixture.rules.player_state(0) == before_player);
    CHECK(fixture.physics.collision_buffer() == before_buffer);
    CHECK(presentation(fixture) == before_presentation);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 &&
          events[0].kind == epic::game::RuleEventKind::unsupported &&
          events[0].handler == "EP1.right_sink.kicker_presentation");
}

TEST_CASE("M3k non-1 kicker values take the ordinary path with presentation") {
    const auto check_value = [](const std::uint8_t value) {
        RulesFixture fixture;
        epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, value);
        auto context = context_for(fixture, 0xf6, 260, 212);
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.right_sink_timer() == 79);
        static_cast<void>(fixture.rules.take_events());
        for (unsigned call = 1; call < 5; ++call) {
            CHECK(fixture.rules.dispatch_sensor(context));
        }
        CHECK(fixture.rules.score(0) == 50000 && fixture.rules.score_refreshes() == 1);
        CHECK(fixture.rules.player_state(0).kicker_lit == value);
        CHECK(fixture.rules.left_lane_msg_toggle() == 1 && fixture.rules.right_sink_timer() == 74);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 4 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
              events[1].kind == epic::game::RuleEventKind::message && events[1].value == 1537 &&
              events[2].kind == epic::game::RuleEventKind::unsupported &&
              events[2].handler == "EP1.message.effect" && events[2].value == 3 &&
              events[3].kind == epic::game::RuleEventKind::score_refresh &&
              events[3].value == 50000);
        unsigned guard = 0;
        while (fixture.rules.right_sink_timer() != 0) {
            CHECK(fixture.rules.dispatch_sensor(context));
            if (++guard > 100U) {
                throw std::runtime_error("ordinary kicker value did not eject");
            }
        }
        CHECK(context.x == 247 && context.y == 232 && context.vx == -120 && context.vy == 90);
    };
    check_value(2);
    check_value(255);
}

TEST_CASE("M3h tilt preflight preserves accepted and filter-refused presentation paths") {
    RulesFixture accepted;
    auto accepted_context = context_for(accepted, 0xf6, 260, 212);
    accepted_context.tilted = true;
    CHECK(accepted.rules.dispatch_sensor(accepted_context));
    CHECK(accepted.rules.right_sink_timer() == 79 && presentation(accepted).tilted);

    RulesFixture filtered_right;
    auto right_context = context_for(filtered_right, 0xf7, 0, 0);
    right_context.tilted = true;
    CHECK(!filtered_right.rules.dispatch_sensor(right_context));
    CHECK(presentation(filtered_right).tilted);
    CHECK(filtered_right.rules.take_events().empty());

    RulesFixture filtered_other;
    auto other_context = context_for(filtered_other, 0xfc, 244, 369);
    other_context.tilted = true;
    CHECK(!filtered_other.rules.dispatch_sensor(other_context));
    CHECK(presentation(filtered_other).tilted);
    CHECK(filtered_other.rules.take_events().empty());
}

TEST_CASE("S5b F9 messages show their second line, or keep the previous message in legacy mode") {
    using Access = epic::game::Ep1RulesTestAccess;
    const auto prepare = [](Ep1PresentationData config) {
        put_bytes(config, 2498, {'R', 'A', 'M', 'P', 0});
        put_bytes(config, 2523, {'T', 'O', 0});
        put_bytes(config, 1608, {'I', 'Q', 0});
        put_bytes(config, 0x5875, std::vector<std::uint8_t>(10, ' '));
        config.message_effects[9] = {180, 0, true};
        return config;
    };
    const auto shoot = [](auto& fixture, const int x) {
        SensorContext context;
        context.physics = &fixture.physics;
        context.value = 0xf9;
        context.layer = 1;
        context.x = static_cast<std::int16_t>(x);
        context.y = 52;
        CHECK(fixture.rules.dispatch_sensor(context));
        return fixture.rules.take_events();
    };
    StrictFixture strict(prepare(make_strict_data()));
    static_cast<void>(shoot(strict, 38));
    CHECK(strict.state().message->mode_word == 0x000b && strict.state().texts.size() == 1 &&
          strict.state().texts[0].ds_offset == 2523 && strict.state().texts[0].routine == 0x59ac &&
          strict.state().texts[0].position == 0x11de);
    // Effect 11 scrolls away after 149 displayed frames and rings at counter 125.
    unsigned frames = 0;
    unsigned chimes = 0;
    while (strict.state().message) {
        strict.rules.after_gravity(strict.physics);
        ++frames;
        for (const auto& event : strict.rules.take_events()) {
            chimes += event.handler == "EP1.render_frame.effect11" && event.value == 14 ? 1U : 0U;
        }
    }
    CHECK(frames == 150 && chimes == 1);
    Access::set_android_level(strict.rules, 0, 6);
    Access::set_iq(strict.rules, 0, 321);
    static_cast<void>(shoot(strict, 290));
    CHECK(strict.state().message->ds_offset == 1608 && strict.state().texts.size() == 1);
    const auto& digits = strict.state().texts[0].bytes;
    CHECK(std::string(digits.end() - 3, digits.end()) == "321");

    RulesFixture legacy(prepare(make_presentation_data()));
    Access::set_android_level(legacy.rules, 0, 6);
    Access::set_iq(legacy.rules, 0, 321);
    static_cast<void>(shoot(legacy, 290));
    CHECK(legacy.rules.presentation()->texts.size() == 1);
    const auto message = legacy.rules.presentation()->message;
    const auto texts = legacy.rules.presentation()->texts;
    Access::set_android_level(legacy.rules, 0, 0);
    const auto events = shoot(legacy, 38);
    CHECK(legacy.rules.presentation()->message == message && legacy.rules.presentation()->texts == texts);
    CHECK(std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.kind == epic::game::RuleEventKind::unsupported &&
               event.handler == "EP1.message.effect" && event.value == 11;
    }) == 1);
    CHECK(legacy.rules.score(0) == 3210000 + 100000);
}

TEST_CASE("S5a countdown message appends its seconds in both dot-matrix modes") {
    const auto prepare = [](Ep1PresentationData config) {
        put_u16(config, 0x066f + 2, 0x0679);
        put_bytes(config, 0x0679, {'S', 'H', 'O', 'O', 'T', 0});
        return config;
    };
    const auto check = [](auto& fixture, const bool strict) {
        using Access = epic::game::Ep1RulesTestAccess;
        Access::set_game_running(fixture.rules, 1);
        struct Case {
            std::uint16_t seconds;
            std::vector<std::uint8_t> digits;
        };
        for (const auto& test : {Case{30, {'2', '9'}}, Case{21, {'2', '0'}}, Case{8, {' ', '7'}},
                                 Case{500, {'9', '9'}}}) {
            Access::set_mode_state(fixture.rules, 1, test.seconds, 59);
            fixture.rules.mode_timer(fixture.physics);
            const auto& state = *fixture.rules.presentation();
            CHECK(state.message.has_value() && state.message->ds_offset == 0x0679 &&
                  state.message->mode_word == 1 && state.message->position == 0x0140);
            CHECK(state.texts.size() == 1 && state.texts[0].ds_offset == 0x0ac6 &&
                  state.texts[0].routine == 0x5926 && state.texts[0].position == 0x12c3 &&
                  state.texts[0].bytes == test.digits);
            CHECK(Access::read_ds(fixture.rules, 0x0ac8, 1)[0] == 0);
            for (const auto& event : fixture.rules.take_events()) {
                CHECK(event.kind == epic::game::RuleEventKind::message);
            }
        }
        CHECK(fixture.rules.strict_dmd() == strict);

        // A mode word the game never writes is reported; the clock keeps running.
        const auto before = fixture.rules.presentation()->message;
        Access::set_mode_state(fixture.rules, 5, 30, 59);
        fixture.rules.mode_timer(fixture.physics);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
              events[0].handler == "EP1.mode_timer.mode" && events[0].value == 5);
        CHECK(fixture.rules.presentation()->message == before &&
              fixture.rules.game_state().mode_seconds == 29);
    };
    RulesFixture legacy(prepare(make_presentation_data()));
    check(legacy, false);
    StrictFixture strict(prepare(make_strict_data()));
    check(strict, true);
}

TEST_CASE("M3k kicker award formats number and boosts the next bumper") {
    auto config = make_presentation_data();
    config.message_effects[9] = {180, 0, true};
    put_bytes(config, 2455, std::vector<std::uint8_t>(27, 'A'));
    RulesFixture fixture(config);
    epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, 1);
    auto context = context_for(fixture, 0xf6, 260, 212);
    CHECK(fixture.rules.dispatch_sensor(context));
    static_cast<void>(fixture.rules.take_events());
    for (unsigned call = 1; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }

    CHECK(fixture.rules.player_state(0).bumper_value == 40000);
    CHECK(fixture.rules.player_state(0).kicker_lit == 0);
    CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0);
    CHECK(fixture.rules.left_lane_msg_toggle() == 0 && fixture.rules.right_sink_timer() == 74);
    std::vector<std::uint8_t> expected(19, 'A');
    expected.insert(expected.end(), 3, ' ');
    expected.insert(expected.end(), {'4', '0', '0', '0', '0'});
    const auto& state = presentation(fixture);
    CHECK(state.message && state.message->mode == 9 && state.message->position == 320 &&
          state.message->effect_support == epic::game::MessageEffectSupport::animated &&
          state.message->bytes == expected);

    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 5);
    CHECK(events[0].kind == epic::game::RuleEventKind::audio_sweep && events[0].value == 10 &&
          events[0].auxiliary == 0 && events[0].extra == 14000);
    CHECK(events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 7 &&
          events[1].auxiliary == 1);
    CHECK(events[2].kind == epic::game::RuleEventKind::number_text && events[2].value == 40000 &&
          events[2].auxiliary == 2471);
    CHECK(events[3].kind == epic::game::RuleEventKind::message && events[3].value == 2455 &&
          events[3].auxiliary == 9);
    CHECK(events[4].kind == epic::game::RuleEventKind::audio_sweep && events[4].value == 13 &&
          events[4].auxiliary == 0 && events[4].extra == 18000);

    fixture.set_only_ball(BallState{100, 100});
    fixture.rules.kicker(fixture.physics, 0, 0xcf);
    CHECK(fixture.rules.score(0) == 40000);
    fixture.rules.before_gravity(fixture.physics);
    CHECK(fixture.rules.score_refreshes() == 1);
}

TEST_CASE("M3k number_text uses the full dword and preserves leading bytes") {
    auto config = make_presentation_data();
    config.message_effects[9] = {180, 0, true};
    put_bytes(config, 2455, std::vector<std::uint8_t>(27, 'A'));
    RulesFixture fixture(config);
    epic::game::Ep1RulesTestAccess::set_bumper_value(fixture.rules, 0, 70000);
    epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, 1);
    auto context = context_for(fixture, 0xf6, 260, 212);
    CHECK(fixture.rules.dispatch_sensor(context));
    static_cast<void>(fixture.rules.take_events());
    for (unsigned call = 1; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }

    CHECK(fixture.rules.player_state(0).bumper_value == 100000);
    std::vector<std::uint8_t> expected(19, 'A');
    expected.insert(expected.end(), 2, ' ');
    expected.push_back('1');
    expected.insert(expected.end(), 5, '0');
    const auto& state = presentation(fixture);
    CHECK(state.message && state.message->bytes == expected);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 5 && events[2].kind == epic::game::RuleEventKind::number_text &&
          events[2].value == 100000 && events[2].auxiliary == 2471);
}

TEST_CASE("M3k final message validation distinguishes direct rejection from award termination") {
    auto config = make_presentation_data();
    config.message_effects[9] = {180, 0, true};
    RulesFixture direct(config);
    direct.rules.show_message(0x300, 1, 0);
    epic::game::Ep1RulesTestAccess::write_ds(direct.rules, 2455,
                                              std::vector<std::uint8_t>(64, 'A'));
    direct.rules.show_message(2455, 9, 320);
    {
        const auto& state = presentation(direct);
        CHECK(state.message && state.message->ds_offset == 0x300 && state.message_serial == 1);
    }
    const auto direct_events = direct.rules.take_events();
    CHECK(std::any_of(direct_events.begin(), direct_events.end(), [](const auto& event) {
        return event.handler == "EP1.message.unterminated";
    }));

    RulesFixture award(config);
    epic::game::Ep1RulesTestAccess::write_ds(award.rules, 2455,
                                              std::vector<std::uint8_t>(64, 'A'));
    epic::game::Ep1RulesTestAccess::set_kicker_lit(award.rules, 0, 1);
    auto context = context_for(award, 0xf6, 260, 212);
    CHECK(award.rules.dispatch_sensor(context));
    static_cast<void>(award.rules.take_events());
    for (unsigned call = 1; call < 5; ++call) {
        CHECK(award.rules.dispatch_sensor(context));
    }
    CHECK(presentation(award).message.has_value());
    CHECK(presentation(award).message->bytes.size() == 28);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(award.rules, 2483, 1) ==
          std::vector<std::uint8_t>{0});
}

TEST_CASE("M3k number_text covers zero small high-bit and maximum dwords") {
    struct NumberCase {
        std::uint32_t value;
        std::vector<std::uint8_t> expected;
    };
    const std::vector<NumberCase> cases{
        {0U, {'A', 'B', 'C', ' ', ' ', ' ', ' ', ' ', ' ', 'J', '0', 'L', 0}},
        {1205U, {'A', 'B', 'C', ' ', ' ', ' ', ' ', '1', '2', '0', '5', 'L', 0}},
        {0x80000000U, {'A', '2', '1', '4', '7', '4', '8', '3', '6', '4', '8', 'L', 0}},
        {0xffffffffU, {'A', '4', '2', '9', '4', '9', '6', '7', '2', '9', '5', 'L', 0}},
    };
    const std::vector<std::uint8_t> initial{'A', 'B', 'C', 'D', 'E', 'F', 'G',
                                            'H', 'I', 'J', 'K', 'L', 'M'};
    for (const auto& test : cases) {
        auto config = make_presentation_data();
        config.message_effects[9] = {180, 0, true};
        put_bytes(config, 2455, std::vector<std::uint8_t>(27, 'A'));
        RulesFixture fixture(config);
        epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 2471, initial);
        epic::game::Ep1RulesTestAccess::set_bumper_value(fixture.rules, 0, test.value - 30000U);
        epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, 1);
        auto context = context_for(fixture, 0xf6, 260, 212);
        CHECK(fixture.rules.dispatch_sensor(context));
        static_cast<void>(fixture.rules.take_events());
        for (unsigned call = 1; call < 5; ++call) {
            CHECK(fixture.rules.dispatch_sensor(context));
        }
        CHECK(fixture.rules.player_state(0).bumper_value == test.value);
        const auto actual = epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 2471, 13);
        CHECK(actual == test.expected);
        CHECK(presentation(fixture).message.has_value());
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 5 && events[2].kind == epic::game::RuleEventKind::number_text &&
              events[2].value == test.value && events[2].auxiliary == 2471 && events[2].extra == 0);
    }
}

TEST_CASE("M3k effect9 dot motion waits kills and wraps at 16 bits") {
    const std::vector<epic::platform::DotOffset> initial{0, 313, 314, 315, 316, 319, 320, 65535, 1};
    CHECK((epic::platform::animate_effect9_dots(initial, 99) ==
           std::vector<epic::platform::DotOffset>{0, 313, 314, 315, 316, 319, 320, 65535}));
    CHECK((epic::platform::animate_effect9_dots(initial, 100) ==
           std::vector<epic::platform::DotOffset>{4, 320, 323, 324, 3}));
    CHECK((epic::platform::animate_effect9_dots(initial, 101) ==
           std::vector<epic::platform::DotOffset>{8, 324, 327, 328, 7}));
    CHECK((epic::platform::animate_effect9_dots({0}, 99) == std::vector<epic::platform::DotOffset>{0}));
    CHECK((epic::platform::animate_effect9_dots({0}, 100) == std::vector<epic::platform::DotOffset>{4}));
    CHECK(epic::platform::animate_effect9_dots({0}, 180).empty());
    CHECK(epic::platform::animate_effect9_dots({313}, 180).empty());
    CHECK(epic::platform::animate_effect9_dots({65535}, 180).empty());
    CHECK(epic::platform::animate_effect9_dots({0}, 181).empty());
    CHECK(epic::platform::animate_effect9_dots({1}, 100).empty());
}

TEST_CASE("M3k effect9 appended text starts at its own render") {
    RenderFixture fixture;
    fixture.sprites.fonts = make_dot_fonts().fonts;
    auto message = dot_message({'A'}, 9, 0);
    message.effect_support = epic::game::MessageEffectSupport::animated;
    message.serial = 1;
    message.counter = 100;
    message.render_frames = 99;
    fixture.rules.state_.message = message;
    epic::game::TextRef line;
    line.position = 1000;
    line.routine = 0x59ac;
    line.bytes = {'A'};
    line.message_serial = 1;
    line.after_renders = 105;
    fixture.rules.state_.texts.push_back(line);

    auto frame = fixture.renderer.render(fixture.physics, false, 0);
    CHECK(pixel(frame, 159, 0) == 255 && pixel(frame, 163, 2) == 255);
    CHECK(pixel(frame, 40, 3) != 255 && pixel(frame, 44, 5) != 255);

    fixture.rules.state_.message->counter = 106;
    fixture.rules.state_.message->render_frames = 105;
    frame = fixture.renderer.render(fixture.physics, false, 0);
    CHECK(pixel(frame, 183, 0) == 255 && pixel(frame, 187, 2) == 255);
    CHECK(pixel(frame, 44, 3) == 255 && pixel(frame, 48, 5) == 255);
    CHECK(pixel(frame, 68, 3) != 255 && pixel(frame, 72, 5) != 255);
}

TEST_CASE("M3k effect9 message counter sound and expiry") {
    RulesFixture fixture;
    fixture.rules.show_message(2455, 9, 320);
    {
        const auto& state = presentation(fixture);
        CHECK(state.message && state.message->counter == 1 && state.message->frames_remaining == 180 &&
              state.message->effect_support == epic::game::MessageEffectSupport::animated);
    }
    for (unsigned frame = 0; frame < 98; ++frame) {
        fixture.rules.after_gravity(fixture.physics);
    }
    CHECK(presentation(fixture).message && presentation(fixture).message->counter == 99);
    CHECK(fixture.rules.take_events().empty());
    fixture.rules.after_gravity(fixture.physics);
    CHECK(presentation(fixture).message->counter == 100);
    for (unsigned frame = 100; frame < 105; ++frame) {
        fixture.rules.after_gravity(fixture.physics);
    }
    CHECK(presentation(fixture).message->counter == 105);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::audio &&
          events[0].handler == "EP1.render_frame.effect9" && events[0].value == 14);
    fixture.rules.after_gravity(fixture.physics);
    CHECK(presentation(fixture).message->counter == 106);
    CHECK(fixture.rules.take_events().empty());
    for (unsigned frame = 106; frame < 180; ++frame) {
        fixture.rules.after_gravity(fixture.physics);
    }
    CHECK(presentation(fixture).message && presentation(fixture).message->counter == 180);
    fixture.rules.after_gravity(fixture.physics);
    const auto& state = presentation(fixture);
    CHECK(!state.message && state.message_counter == 0 && state.message_serial == 1 &&
          state.message_render_frames == 180);
    static_cast<void>(fixture.rules.take_events());
    fixture.rules.after_gravity(fixture.physics);
    fixture.rules.after_gravity(fixture.physics);
    CHECK(fixture.rules.take_events().empty() && !presentation(fixture).message);
}

TEST_CASE("M3j kickback flash and gate close keep main-loop order") {
    RulesFixture fixture;
    for (unsigned entry = 0; entry < 3; ++entry) {
        auto context = context_for(fixture, 0xf6, 260, 212);
        CHECK(fixture.rules.dispatch_sensor(context));
        unsigned guard = 0;
        while (fixture.rules.right_sink_timer() != 0) {
            CHECK(fixture.rules.dispatch_sensor(context));
            if (++guard > 100U) {
                throw std::runtime_error("M3j presentation setup did not eject");
            }
        }
    }
    CHECK(fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3);
    static_cast<void>(fixture.rules.take_events());

    auto kickback = context_for(fixture, 0xf8, 29, 391);
    CHECK(fixture.rules.dispatch_sensor(kickback));
    CHECK(fixture.rules.gate_timer() == 120);
    {
        const auto& state = presentation(fixture);
        CHECK(state.lamp_states[59] == 2 && state.lamp_states[61] == 1);
        CHECK(state.lamp_writes.size() >= 2);
        const auto base = state.lamp_writes.size() - 2U;
        check_lamp_write(state, base, "EP1.F8.left_kickback", 59, 2);
        check_lamp_write(state, base + 1U, "EP1.F8.left_kickback", 61, 1);
    }

    // Five calls consume lamp_flash_frames but do not restore the lamp yet.
    for (unsigned frame = 0; frame < 5; ++frame) {
        fixture.rules.before_gravity(fixture.physics);
    }
    CHECK(fixture.rules.gate_timer() == 120);
    for (unsigned frame = 0; frame < 119; ++frame) {
        fixture.rules.frame_timers(fixture.physics);
    }
    CHECK(fixture.rules.gate_timer() == 1);

    // frame_logic closes gate0 before before_gravity consumes the expired flash.
    fixture.physics.frame_logic();
    CHECK(fixture.rules.gate_timer() == 0 && fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    const auto& state = presentation(fixture);
    CHECK(state.lamp_writes.size() == 2);
    check_lamp_write(state, 0, "EP1.frame_timers.gate0", 61, 1);
    check_lamp_write(state, 1, "EP1.lamp_flash", 59, 1);
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        CHECK(fixture.physics.collision_buffer().at(offset) == 0xeb);
    }
}

TEST_CASE("EP1 DotText centring fonts advances lowercase and the 31-byte scan bound") {
    const auto sprites = make_dot_fonts();
    const auto font8 = epic::platform::generate_dot_text(dot_message({'a', 'A'}, 0x0401, 100), sprites);
    CHECK(font8.rejection == DotTextRejection::none);
    CHECK((font8.dots == std::vector<epic::platform::DotOffset>{100, 3952, 116, 3968}));
    const auto font5 = epic::platform::generate_dot_text(dot_message({'a', 'A'}, 0x0300, 50), sprites);
    CHECK(font5.rejection == DotTextRejection::none);
    CHECK((font5.dots == std::vector<epic::platform::DotOffset>{50, 694, 61, 705}));

    const auto centred8 = epic::platform::generate_dot_text(dot_message({'A'}, 0x0101), sprites);
    CHECK((centred8.dots == std::vector<epic::platform::DotOffset>{153, 4005}));
    const auto centred5 = epic::platform::generate_dot_text(dot_message({'A'}, 0x0001), sprites);
    CHECK((centred5.dots == std::vector<epic::platform::DotOffset>{155, 799}));
    CHECK(epic::platform::generate_dot_text(dot_message(std::vector<std::uint8_t>(20, 'A'), 0x0101), sprites).rejection ==
          DotTextRejection::none);
    CHECK(epic::platform::generate_dot_text(dot_message(std::vector<std::uint8_t>(21, 'A'), 0x0101), sprites).rejection ==
          DotTextRejection::too_wide);
    CHECK(epic::platform::generate_dot_text(dot_message(std::vector<std::uint8_t>(29, 'A'), 0x0001), sprites).rejection ==
          DotTextRejection::none);
    CHECK(epic::platform::generate_dot_text(dot_message(std::vector<std::uint8_t>(30, 'A'), 0x0001), sprites).rejection ==
          DotTextRejection::too_wide);
    CHECK(epic::platform::generate_dot_text(dot_message(std::vector<std::uint8_t>(31, 'A'), 0x0001), sprites).rejection ==
          DotTextRejection::too_long);
    CHECK(epic::platform::generate_dot_text(dot_message({'A'}, 0x0201), sprites).rejection ==
          DotTextRejection::unsupported_font);
    CHECK(epic::platform::generate_dot_text(dot_message({'A'}, 0x0601), sprites).rejection ==
          DotTextRejection::unsupported_font);

    const auto unknown = epic::platform::generate_dot_text(dot_message({1, 'A'}, 0x0300, 0), sprites);
    CHECK((unknown.dots == std::vector<epic::platform::DotOffset>{11, 655}));
    auto missing = make_dot_fonts();
    missing.fonts.erase(std::remove_if(missing.fonts.begin(), missing.fonts.end(), [](const auto& font) {
        return font.kind == epic::engine::FontKind::font8;
    }), missing.fonts.end());
    CHECK(epic::platform::generate_dot_text(dot_message({'A'}, 0x0401), missing).rejection ==
          DotTextRejection::missing_font);
    auto invalid = make_dot_fonts();
    invalid.fonts[0].pixels.pop_back();
    CHECK(epic::platform::generate_dot_text(dot_message({'A'}, 0x0300), invalid).rejection ==
          DotTextRejection::invalid_font);

    TextRef line;
    line.bytes = {'A'};
    line.position = 7;
    line.routine = 0x5926;
    CHECK((epic::platform::generate_dot_line(line, sprites).dots ==
           std::vector<epic::platform::DotOffset>{7, 3859}));
    line.routine = 0xffff;
    CHECK(epic::platform::generate_dot_line(line, sprites).rejection == DotTextRejection::unsupported_font);
}

TEST_CASE("EP1 M3b opaque A B order reset rest flippers balls and BMP goldens") {
    RenderFixture fixture;
    fixture.rules.state_.lamp_sprites = {1, 1};
    fixture.rules.state_.lamps = {true, true};
    fixture.rules.state_.lamp_draws = {{0, 1}, {1, 1}};
    fixture.rules.state_.lamp_update_serial = 1;
    const auto first = fixture.renderer.render(fixture.physics, true, 0);
    CHECK(first.width == 320 && first.height == 420);
    CHECK(fixture.renderer.vram_pixels()[0] == 11 && fixture.renderer.vram_pixels()[2] == 21);
    CHECK((fixture.renderer.lamp_records() == std::vector<std::uint8_t>{1, 1}));
    CHECK(pixel(first, 20, 20) == 9 && pixel(first, 8, 8) == 41);

    fixture.rules.state_.lamp_sprites = {2, 2};
    fixture.rules.state_.lamps = {false, false};
    fixture.rules.state_.lamp_draws.clear();
    static_cast<void>(fixture.renderer.render(fixture.physics, true, 0));
    CHECK(fixture.renderer.vram_pixels()[0] == 12 && fixture.renderer.vram_pixels()[2] == 22);

    // Reverse service order: slot 0 is blitted last and wins the overlap.
    fixture.rules.state_.lamp_sprites = {1, 1};
    fixture.rules.state_.lamps = {true, true};
    fixture.rules.state_.lamp_draws = {{1, 1}, {0, 1}};
    fixture.rules.state_.lamp_update_serial = 2;
    static_cast<void>(fixture.renderer.render(fixture.physics, true, 0));
    CHECK(fixture.renderer.vram_pixels()[0] == 11 && fixture.renderer.vram_pixels()[2] == 11);

    // Slot 0 returning to zero resets to the playfield, reapplies slot 1 and
    // forces the current flipper back. The ball is still composited afterwards.
    fixture.rules.state_.lamp_sprites = {0, 1};
    fixture.rules.state_.lamps = {false, true};
    fixture.rules.state_.lamp_draws.clear();
    const auto reset = fixture.renderer.render(fixture.physics, true, 0);
    CHECK(fixture.renderer.vram_pixels()[0] == 7 && fixture.renderer.vram_pixels()[2] == 21);
    CHECK(pixel(reset, 8, 8) == 41 && pixel(reset, 20, 20) == 9);

    fixture.physics.set_flipper_angle(0, 9);
    fixture.physics.set_ball(0, BallState{21, 20});
    fixture.rules.state_.lamp_sprites = {0, 0};
    fixture.rules.state_.lamps = {false, false};
    const auto rest = fixture.renderer.render(fixture.physics, true, 0);
    CHECK(pixel(rest, 8, 8) == 43 && pixel(rest, 20, 20) == 7 && pixel(rest, 21, 20) == 9);
    CHECK(fixture.renderer.vram_pixels()[20U * 320U + 20U] == 7); // No ball trail in VRAM.

    RenderFixture other;
    other.rules.state_ = fixture.rules.state_;
    other.physics.set_flipper_angle(0, 9);
    other.physics.set_ball(0, BallState{21, 20});
    const auto other_frame = other.renderer.render(other.physics, true, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(rest)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(other_frame)));
    const auto repeated = fixture.renderer.render(fixture.physics, true, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(rest)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(repeated)));
    const auto camera = fixture.renderer.render(fixture.physics, false, 0);
    CHECK(camera.width == 320 && camera.height == 260);
    for (std::uint32_t y = 0; y < 20; ++y) {
        for (std::uint32_t x = 0; x < 320; ++x) {
            CHECK(pixel(repeated, x, 400U + y) == pixel(camera, x, 240U + y));
        }
    }
}

TEST_CASE("EP1 M3b renderer consumes each lamp draw batch only once") {
    RenderFixture fixture;
    for (auto& sprite : fixture.sprites.sprites) {
        if (sprite.kind == epic::engine::SpriteKind::flipper) {
            sprite.x = 0;
            sprite.y = 0;
        }
    }
    fixture.rules.state_.lamp_sprites = {1, 1};
    fixture.rules.state_.lamps = {true, true};
    fixture.rules.state_.lamp_draws = {{0, 1}, {1, 1}};
    fixture.rules.state_.lamp_update_serial = 1;
    const auto first = fixture.renderer.render(fixture.physics, true, 0);
    CHECK(pixel(first, 0, 0) == 41); // Current flipper is drawn after this batch.
    const auto second = fixture.renderer.render(fixture.physics, true, 0);
    CHECK(pixel(second, 0, 0) == 41); // The same batch is not replayed over it.
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(first)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(second)));
}

TEST_CASE("EP1 M3b shared score player ball tilt and game-over state stays additive") {
    RulesFixture fixture;
    auto context = context_for(fixture, 0xfa, 169, 31);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(presentation(fixture).scores[0] == 2050000);
    CHECK(presentation(fixture).current_player == 0 && presentation(fixture).player_count == 1 &&
          presentation(fixture).ball_number == 1 && !presentation(fixture).game_over);
    fixture.physics.set_tilted(true);
    fixture.rules.before_gravity(fixture.physics);
    CHECK(presentation(fixture).tilted);

    for (const unsigned expected : {2U, 1U, 0U}) {
        auto ball = fixture.physics.balls()[0];
        ball.active = 1;
        ball.y = static_cast<std::int16_t>(fixture.physics.data().drain_y);
        fixture.physics.set_ball(0, ball);
        fixture.physics.frame_logic();
        CHECK(fixture.rules.balls_remaining() == expected);
        CHECK(presentation(fixture).ball_number == (expected == 0 ? 3 : 4 - static_cast<int>(expected)));
        CHECK(presentation(fixture).game_over == (expected == 0));
    }
    fixture.physics.set_input(FrameInput{epic::game::InputBit::space});
    fixture.physics.frame_logic();
    CHECK(!presentation(fixture).game_over && presentation(fixture).ball_number == 1 &&
          presentation(fixture).scores[0] == 0);
}

TEST_CASE("EP1 M3b presentation traces are deterministic and absent in the M3a compatibility path") {
    RulesFixture first;
    RulesFixture second;
    auto first_context = context_for(first, 0xfa, 169, 31);
    auto second_context = context_for(second, 0xfa, 169, 31);
    CHECK(first.rules.dispatch_sensor(first_context));
    CHECK(second.rules.dispatch_sensor(second_context));
    epic::game::StepReport first_report;
    epic::game::StepReport second_report;
    first_report.rule_events = first.rules.take_events();
    second_report.rule_events = second.rules.take_events();
    const auto first_trace = epic::game::trace_record(0, 0, first.physics, first_report);
    const auto second_trace = epic::game::trace_record(0, 0, second.physics, second_report);
    CHECK(first_trace == second_trace);
    CHECK(first_trace.find("epic-physics-game-m3b-v2") != std::string::npos);
    CHECK(first_trace.find("\"presentation\":") != std::string::npos);
    CHECK(first_trace.find("\"ds_offset\":1076") != std::string::npos);

    auto data = make_rules_data();
    ClassicPhysics physics(data);
    Ep1RulesRuntime m3a(data);
    physics.attach_rules(&m3a);
    CHECK(m3a.presentation() == nullptr);
    const auto legacy = epic::game::trace_record(0, 0, physics, epic::game::StepReport{});
    CHECK(legacy.find("epic-physics-game-m3a-v1") != std::string::npos);
    CHECK(legacy.find("\"presentation\":") == std::string::npos);
}

namespace {

TextRef persistent_text(const std::int64_t serial, const std::int64_t after_renders,
                        const std::int32_t position = 1000) {
    TextRef text;
    text.exe_offset = 0x550U + 0x310U;
    text.ds_offset = 0x310U;
    text.position = position;
    text.routine = 0x59ac;
    text.bytes = {'A'};
    text.message_serial = serial;
    text.after_renders = after_renders;
    return text;
}

void copy_rules_to_renderer(RenderFixture& render, const RulesFixture& fixture) {
    render.rules.state_ = presentation(fixture);
    auto& state = render.rules.state_;
    // RenderFixture has two synthetic lamps; retain the real message/text state.
    state.lamp_sprites.assign(2, 0);
    state.lamp_states.assign(2, 0);
    state.lamps.assign(2, false);
    state.lamp_draws.clear();
    state.lamp_writes.clear();
    state.lamp_update_serial = 0;
}

bool same_frame(const IndexedFrame& left, const IndexedFrame& right) {
    return left.width == right.width && left.height == right.height &&
           left.pixels == right.pixels && left.palette == right.palette;
}

std::array<std::uint8_t, 3> palette_255(const IndexedFrame& frame) {
    return {frame.palette[255U * 3U], frame.palette[255U * 3U + 1U],
            frame.palette[255U * 3U + 2U]};
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> white_pixels(const IndexedFrame& frame) {
    std::vector<std::pair<std::uint32_t, std::uint32_t>> result;
    for (std::uint32_t y = 0; y < frame.height; ++y) {
        for (std::uint32_t x = 0; x < frame.width; ++x) {
            if (pixel(frame, x, y) == 255) {
                result.emplace_back(x, y);
            }
        }
    }
    return result;
}

} // namespace

TEST_CASE("EP1 TextRef history survives frame_start") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    const auto line = persistent_text(1, 1);
    epic::game::Ep1RulesTestAccess::set_texts(fixture.rules, {line});
    fixture.rules.frame_start(fixture.physics);
    CHECK(presentation(fixture).texts == std::vector<TextRef>{line});
}

TEST_CASE("EP1 TextRef accepted replacement clears and rejected replacement preserves history") {
    auto config = make_presentation_data();
    put_bytes(config, 0x340, std::vector<std::uint8_t>(31, 'A'));
    RulesFixture fixture(config);
    fixture.rules.show_message(0x300, 1, 0);
    const auto line = persistent_text(1, 1);
    epic::game::Ep1RulesTestAccess::set_texts(fixture.rules, {line});

    fixture.rules.show_message(0x340, 1, 0);
    CHECK(presentation(fixture).message && presentation(fixture).message->serial == 1);
    CHECK(presentation(fixture).texts == std::vector<TextRef>{line});

    fixture.rules.show_message(0x300, 1, 0);
    CHECK(presentation(fixture).message && presentation(fixture).message->serial == 2);
    CHECK(presentation(fixture).texts.empty());
}

TEST_CASE("EP1 TextRef normal message expiry clears history") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    epic::game::Ep1RulesTestAccess::set_texts(fixture.rules, {persistent_text(1, 1)});
    fixture.rules.after_gravity(fixture.physics);
    CHECK(presentation(fixture).message && presentation(fixture).texts.size() == 1);
    fixture.rules.after_gravity(fixture.physics);
    CHECK(!presentation(fixture).message && presentation(fixture).message_serial == 1);
    CHECK(presentation(fixture).texts.empty());
}

TEST_CASE("EP1 TextRef external counter-zero expiry clears history") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    epic::game::Ep1RulesTestAccess::set_texts(fixture.rules, {persistent_text(1, 1)});
    epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x0b3d, {0, 0});
    fixture.rules.before_gravity(fixture.physics);
    CHECK(!presentation(fixture).message && presentation(fixture).message_serial == 1);
    CHECK(presentation(fixture).texts.empty());
}

TEST_CASE("EP1 TextRef invalid-timing expiry clears history") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    epic::game::Ep1RulesTestAccess::set_texts(fixture.rules, {persistent_text(1, 1)});
    epic::game::Ep1RulesTestAccess::set_message_timing(fixture.rules, 1, {0, 0, false});
    fixture.rules.after_gravity(fixture.physics);
    CHECK(!presentation(fixture).message && presentation(fixture).message_counter == 0);
    CHECK(presentation(fixture).texts.empty());
}

TEST_CASE("EP1 TextRef rules reset clears history") {
    RulesFixture fixture;
    fixture.rules.show_message(0x300, 1, 0);
    epic::game::Ep1RulesTestAccess::set_texts(fixture.rules, {persistent_text(1, 1)});
    fixture.rules.reset();
    CHECK(!presentation(fixture).message && presentation(fixture).message_serial == 0);
    CHECK(presentation(fixture).texts.empty());
}

TEST_CASE("EP1 TextRef append adapter stamps next render and snapshots bytes") {
    auto config = make_presentation_data();
    put_bytes(config, 0x310, {'B', 'C'});
    put_bytes(config, 0x320, {'D'});
    put_bytes(config, 0x330, {});
    RulesFixture fixture(config);
    const auto empty = presentation(fixture);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::no_active_message);
    CHECK(presentation(fixture) == empty);

    fixture.rules.show_message(0x300, 1, 0);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    CHECK(presentation(fixture).texts.size() == 1);
    const auto first = presentation(fixture).texts[0];
    CHECK(first.exe_offset == 0x550U + 0x310U && first.ds_offset == 0x310U);
    CHECK(first.position == 1000 && first.routine == 0x59acU);
    CHECK(first.message_serial == 1 && first.after_renders == 1);
    CHECK((first.bytes == std::vector<std::uint8_t>{'B', 'C'}));

    epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x310, {'Z'});
    CHECK(presentation(fixture).texts[0].bytes == first.bytes);
    fixture.rules.frame_start(fixture.physics);
    fixture.rules.after_gravity(fixture.physics);
    CHECK(presentation(fixture).message && presentation(fixture).message->render_frames == 1);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x320, 0x5926, 2000) ==
          Ep1TextRefRejection::none);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x330, 0x59ac, 0) ==
          Ep1TextRefRejection::none);
    CHECK(presentation(fixture).texts.size() == 3);
    CHECK(presentation(fixture).texts[0] == first);
    CHECK(presentation(fixture).texts[1].message_serial == 1 &&
          presentation(fixture).texts[1].after_renders == 2 &&
          presentation(fixture).texts[1].routine == 0x5926U &&
          presentation(fixture).texts[1].position == 2000);
    CHECK(presentation(fixture).texts[2].bytes.empty() &&
          presentation(fixture).texts[2].after_renders == 2);
}

TEST_CASE("EP1 TextRef append refusals are atomic and capacity is reusable") {
    auto config = make_presentation_data();
    put_bytes(config, 0x310, {'A'});
    std::fill_n(config.data_segment.begin() + 0x340, 64, 'A');
    RulesFixture fixture(config);
    fixture.rules.show_message(0x300, 1, 0);
    const auto expect_refusal = [&fixture](const std::uint32_t ds, const std::uint32_t routine,
                                           const std::int32_t position,
                                           const Ep1TextRefRejection expected) {
        const auto before = presentation(fixture);
        CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, ds, routine, position) ==
              expected);
        CHECK(presentation(fixture) == before);
    };
    expect_refusal(0x310, 0xffff, 1000, Ep1TextRefRejection::invalid_routine);
    expect_refusal(0x310, 0x59ac, -1, Ep1TextRefRejection::invalid_position);
    expect_refusal(0x310, 0x59ac, 0x10000, Ep1TextRefRejection::invalid_position);
    expect_refusal(Ep1PresentationData::data_segment_size, 0x59ac, 1000,
                   Ep1TextRefRejection::invalid_address);
    expect_refusal(0x340, 0x59ac, 1000, Ep1TextRefRejection::invalid_string);

    auto data = make_rules_data();
    Ep1RulesRuntime legacy(data);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(legacy, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::no_presentation);
    CHECK(legacy.presentation() == nullptr);

    for (std::size_t index = 0; index < Ep1RulesRuntime::port_max_text_refs; ++index) {
        CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
              Ep1TextRefRejection::none);
    }
    CHECK(presentation(fixture).texts.size() == Ep1RulesRuntime::port_max_text_refs);
    expect_refusal(0x310, 0x59ac, 1000, Ep1TextRefRejection::list_capacity);

    fixture.rules.show_message(0x300, 1, 0);
    CHECK(presentation(fixture).texts.empty());
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    fixture.rules.after_gravity(fixture.physics);
    fixture.rules.after_gravity(fixture.physics);
    CHECK(!presentation(fixture).message && presentation(fixture).texts.empty());
    expect_refusal(0x310, 0x59ac, 1000, Ep1TextRefRejection::no_active_message);
}

TEST_CASE("EP1 TextRef renderer waits for next rules tick and repeated renders are pure") {
    auto config = make_presentation_data();
    config.message_effects[1] = {20, 0, true};
    put_bytes(config, 0x310, {'A'});
    put_bytes(config, 0x320, {'A'});
    RulesFixture fixture(config);
    RenderFixture render;
    render.sprites.fonts = make_dot_fonts().fonts;
    fixture.rules.show_message(0x300, 1, 0);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);

    copy_rules_to_renderer(render, fixture);
    const auto before = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(before, 155, 0) == 255);
    CHECK(pixel(before, 40, 3) != 255 && pixel(before, 44, 5) != 255);
    const auto before_state = render.rules.state_;
    const auto before_repeated = render.renderer.render(render.physics, false, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(before)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(before_repeated)));
    CHECK(render.rules.state_ == before_state);

    fixture.rules.frame_start(fixture.physics);
    CHECK(presentation(fixture).texts.size() == 1);
    copy_rules_to_renderer(render, fixture);
    const auto same_tick = render.renderer.render(render.physics, false, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(before)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(same_tick)));

    fixture.rules.after_gravity(fixture.physics);
    copy_rules_to_renderer(render, fixture);
    const auto next_tick = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(next_tick, 40, 3) == 255 && pixel(next_tick, 44, 5) == 255);
    const auto visible_state = render.rules.state_;
    const auto visible_repeated = render.renderer.render(render.physics, false, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(next_tick)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(visible_repeated)));
    CHECK(render.rules.state_ == visible_state);

    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x320, 0x5926, 2000) ==
          Ep1TextRefRejection::none);
    CHECK(presentation(fixture).texts.back().after_renders == 2);
    copy_rules_to_renderer(render, fixture);
    const auto pending = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(pending, 80, 6) != 255 && pixel(pending, 92, 18) != 255);
    fixture.rules.after_gravity(fixture.physics);
    copy_rules_to_renderer(render, fixture);
    const auto second_visible = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(second_visible, 80, 6) == 255 && pixel(second_visible, 92, 18) == 255);

    const auto full = render.renderer.render(render.physics, true, 0);
    auto expected_white = std::vector<std::pair<std::uint32_t, std::uint32_t>>{
        {155, 0}, {159, 2}, {40, 3}, {44, 5}, {80, 6}, {92, 18}};
    const auto by_y_then_x = [](const auto& left, const auto& right) {
        return left.second < right.second ||
               (left.second == right.second && left.first < right.first);
    };
    std::sort(expected_white.begin(), expected_white.end(), by_y_then_x);
    CHECK(white_pixels(full) == expected_white);
    CHECK((palette_255(full) == std::array<std::uint8_t, 3>{255, 255, 255}));
    const auto full_state = render.rules.state_;
    const auto full_repeated = render.renderer.render(render.physics, true, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(full)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(full_repeated)));
    CHECK(render.rules.state_ == full_state);
    const auto camera_repeated = render.renderer.render(render.physics, false, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(second_visible)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(camera_repeated)));

    fixture.rules.show_message(0x300, 1, 0);
    CHECK(presentation(fixture).texts.empty());
    copy_rules_to_renderer(render, fixture);
    const auto replaced = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(replaced, 155, 0) == 255);
    CHECK(pixel(replaced, 40, 3) != 255 && pixel(replaced, 44, 5) != 255 &&
          pixel(replaced, 80, 6) != 255 && pixel(replaced, 92, 18) != 255);
}

TEST_CASE("EP1 TextRef effect9 append moves once on its first eligible tick") {
    auto config = make_presentation_data();
    put_bytes(config, 0x310, {'A'});
    RulesFixture fixture(config);
    RenderFixture render;
    render.sprites.fonts = make_dot_fonts().fonts;
    fixture.rules.show_message(0x300, 9, 0);
    for (unsigned frame = 0; frame < 99; ++frame) {
        fixture.rules.after_gravity(fixture.physics);
    }
    CHECK(presentation(fixture).message && presentation(fixture).message->counter == 100 &&
            presentation(fixture).message->render_frames == 99);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    CHECK(presentation(fixture).texts.back().after_renders == 100);

    copy_rules_to_renderer(render, fixture);
    const auto before = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(before, 159, 0) == 255 && pixel(before, 163, 2) == 255);
    CHECK(pixel(before, 40, 3) != 255 && pixel(before, 44, 5) != 255);

    fixture.rules.after_gravity(fixture.physics);
    CHECK(presentation(fixture).message && presentation(fixture).message->counter == 101 &&
            presentation(fixture).message->render_frames == 100);
    copy_rules_to_renderer(render, fixture);
    const auto next = render.renderer.render(render.physics, false, 0);
    CHECK(pixel(next, 44, 3) == 255 && pixel(next, 48, 5) == 255);
    CHECK(pixel(next, 40, 3) != 255 && pixel(next, 44, 5) != 255);
    CHECK(pixel(next, 48, 3) != 255 && pixel(next, 52, 5) != 255);
    const auto next_state = render.rules.state_;
    const auto next_repeated = render.renderer.render(render.physics, false, 0);
    CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(next)) ==
          epic::platform::encode_bmp(epic::platform::to_abgr(next_repeated)));
    CHECK(render.rules.state_ == next_state);
}

TEST_CASE("EP1 TextRef sensor-time DS zero expires before cached counter write") {
    auto config = make_presentation_data();
    put_bytes(config, 0x310, {'A'});
    RulesFixture fixture(config);
    fixture.rules.show_message(0x300, 1, 0);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    fixture.rules.before_gravity(fixture.physics);
    static_cast<void>(fixture.rules.take_events());
    epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x0b3d, {0, 0});

    const auto before_append = presentation(fixture);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::no_active_message);
    CHECK(presentation(fixture) == before_append);
    CHECK(fixture.rules.take_events().empty());

    fixture.rules.after_gravity(fixture.physics);
    CHECK(!presentation(fixture).message && presentation(fixture).texts.empty());
    CHECK(presentation(fixture).message_counter == 0 &&
          presentation(fixture).message_render_frames == 1);
    CHECK((epic::game::Ep1RulesTestAccess::read_ds(fixture.rules, 0x0b3d, 2) ==
           std::vector<std::uint8_t>{0, 0}));
}

TEST_CASE("EP1 TextRef empty or blank main does not suppress eligible lines") {
    for (const std::uint32_t main_ds : {0x330U, 0x340U}) {
        auto config = make_presentation_data();
        config.message_effects[1] = {20, 0, true};
        put_bytes(config, 0x310, {'A'});
        put_bytes(config, 0x350, {});
        if (main_ds == 0x330U) {
            put_bytes(config, main_ds, {});
        } else {
            put_bytes(config, main_ds, {1}); // Unknown blank glyph, still a valid string.
        }
        RulesFixture fixture(config);
        RenderFixture render;
        render.sprites.fonts = make_dot_fonts().fonts;
        fixture.rules.show_message(main_ds, 1, 0);
        CHECK(presentation(fixture).message.has_value());
        copy_rules_to_renderer(render, fixture);
        const auto baseline = render.renderer.render(render.physics, false, 0);

        CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
              Ep1TextRefRejection::none);
        copy_rules_to_renderer(render, fixture);
        const auto pending = render.renderer.render(render.physics, false, 0);
        CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(baseline)) ==
              epic::platform::encode_bmp(epic::platform::to_abgr(pending)));
        CHECK(same_frame(baseline, pending));
        CHECK((palette_255(pending) == std::array<std::uint8_t, 3>{0, 0, 0}));

        fixture.rules.after_gravity(fixture.physics);
        copy_rules_to_renderer(render, fixture);
        const auto visible = render.renderer.render(render.physics, false, 0);
        CHECK(pixel(visible, 40, 3) == 255 && pixel(visible, 44, 5) == 255);

        RulesFixture quiet(config);
        RenderFixture quiet_render;
        quiet_render.sprites.fonts = make_dot_fonts().fonts;
        quiet.rules.show_message(main_ds, 1, 0);
        CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(quiet.rules, 0x350, 0x59ac, 1000) ==
              Ep1TextRefRejection::none);
        quiet.rules.after_gravity(quiet.physics);
        copy_rules_to_renderer(quiet_render, quiet);
        const auto quiet_frame = quiet_render.renderer.render(quiet_render.physics, false, 0);
        CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(baseline)) ==
              epic::platform::encode_bmp(epic::platform::to_abgr(quiet_frame)));
        CHECK(same_frame(baseline, quiet_frame));
        CHECK((palette_255(quiet_frame) == std::array<std::uint8_t, 3>{0, 0, 0}));
    }
}

TEST_CASE("EP1 TextRef EXE offsets reject wrap and preserve the exact boundary") {
    constexpr std::uint32_t text_ds = 0x310;
    auto rejected_config = make_presentation_data();
    put_bytes(rejected_config, 0x300, {'A'});
    rejected_config.data_segment_file_offset = std::numeric_limits<std::size_t>::max();
    RulesFixture rejected(rejected_config);
    const auto rejected_before = presentation(rejected);
    const auto rejected_ds = epic::game::Ep1RulesTestAccess::read_ds(
        rejected.rules, 0, Ep1PresentationData::data_segment_size);
    rejected.rules.show_message(0x300, 1, 0);
    CHECK(presentation(rejected) == rejected_before);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(
              rejected.rules, 0, Ep1PresentationData::data_segment_size) == rejected_ds);
    const auto rejected_events = rejected.rules.take_events();
    CHECK(rejected_events.size() == 1 &&
          rejected_events[0].handler == "EP1.message.address");

    auto config = make_presentation_data();
    put_bytes(config, text_ds, {'A'});
    RulesFixture fixture(config);
    fixture.rules.show_message(0x300, 1, 0);
    static_cast<void>(fixture.rules.take_events());
    epic::game::Ep1RulesTestAccess::set_data_segment_file_offset(
        fixture.rules, std::numeric_limits<std::size_t>::max());
    const auto before = presentation(fixture);
    const auto before_ds = epic::game::Ep1RulesTestAccess::read_ds(
        fixture.rules, 0, Ep1PresentationData::data_segment_size);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, text_ds, 0x59ac, 1000) ==
          Ep1TextRefRejection::invalid_address);
    CHECK(presentation(fixture) == before && fixture.rules.take_events().empty());
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(
              fixture.rules, 0, Ep1PresentationData::data_segment_size) == before_ds);
    CHECK(epic::game::Ep1RulesTestAccess::data_segment_file_offset(fixture.rules) ==
          std::numeric_limits<std::size_t>::max());

    const auto maximum = std::numeric_limits<std::uint32_t>::max();
    epic::game::Ep1RulesTestAccess::set_data_segment_file_offset(fixture.rules, maximum - text_ds);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, text_ds, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    CHECK(presentation(fixture).texts.back().exe_offset == maximum);

    const auto at_boundary = presentation(fixture);
    epic::game::Ep1RulesTestAccess::set_data_segment_file_offset(fixture.rules,
                                                                  maximum - text_ds + 1U);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, text_ds, 0x59ac, 1000) ==
          Ep1TextRefRejection::invalid_address);
    CHECK(presentation(fixture) == at_boundary);
    epic::game::Ep1RulesTestAccess::set_data_segment_file_offset(fixture.rules, maximum);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, text_ds, 0x59ac, 1000) ==
          Ep1TextRefRejection::invalid_address);
    CHECK(presentation(fixture) == at_boundary);

    auto main_config = config;
    main_config.data_segment_file_offset = maximum - 0x300U;
    RulesFixture main_boundary(main_config);
    main_boundary.rules.show_message(0x300, 1, 0);
    CHECK(main_boundary.rules.presentation() != nullptr &&
          main_boundary.rules.presentation()->message &&
          main_boundary.rules.presentation()->message->exe_offset == maximum);

    auto overflow_config = main_config;
    overflow_config.data_segment_file_offset = maximum - 0x300U + 1U;
    RulesFixture main_overflow(overflow_config);
    const auto main_before = presentation(main_overflow);
    const auto main_ds = epic::game::Ep1RulesTestAccess::read_ds(
        main_overflow.rules, 0, Ep1PresentationData::data_segment_size);
    main_overflow.rules.show_message(0x300, 1, 0);
    CHECK(presentation(main_overflow) == main_before);
    CHECK(epic::game::Ep1RulesTestAccess::read_ds(
              main_overflow.rules, 0, Ep1PresentationData::data_segment_size) == main_ds);
    const auto main_events = main_overflow.rules.take_events();
    CHECK(main_events.size() == 1 && main_events[0].handler == "EP1.message.address");
}

TEST_CASE("EP1 TextRef invalid timelines are refused without DS or event mutation") {
    for (unsigned corruption = 0; corruption < 9; ++corruption) {
        auto config = make_presentation_data();
        put_bytes(config, 0x310, {'A'});
        RulesFixture fixture(config);
        fixture.rules.show_message(0x300, 1, 0);
        CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
              Ep1TextRefRejection::none);
        static_cast<void>(fixture.rules.take_events());
        switch (corruption) {
            case 0:
                epic::game::Ep1RulesTestAccess::set_cached_message_serial(fixture.rules, 2);
                break;
            case 1:
                epic::game::Ep1RulesTestAccess::set_cached_render_frames(fixture.rules, 1);
                break;
            case 2:
                epic::game::Ep1RulesTestAccess::set_cached_message_counter(fixture.rules, 2);
                break;
            case 3:
                epic::game::Ep1RulesTestAccess::set_render_frames(
                    fixture.rules, static_cast<std::uint64_t>(
                                       std::numeric_limits<std::int64_t>::max()));
                break;
            case 4:
                epic::game::Ep1RulesTestAccess::write_ds(fixture.rules, 0x0b3d, {2, 0});
                break;
            case 5:
                epic::game::Ep1RulesTestAccess::set_message_ref_serial(fixture.rules, -1);
                break;
            case 6:
                epic::game::Ep1RulesTestAccess::set_message_ref_render_frames(fixture.rules, -1);
                break;
            case 7:
                epic::game::Ep1RulesTestAccess::set_cached_message_serial(
                    fixture.rules, static_cast<std::uint64_t>(
                                       std::numeric_limits<std::int64_t>::max()) + 1U);
                break;
            default:
                epic::game::Ep1RulesTestAccess::set_cached_render_frames(
                    fixture.rules, static_cast<std::uint64_t>(
                                       std::numeric_limits<std::int64_t>::max()) + 1U);
                break;
        }
        const auto before = presentation(fixture);
        const auto before_ds = epic::game::Ep1RulesTestAccess::read_ds(
            fixture.rules, 0, Ep1PresentationData::data_segment_size);
        CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
              Ep1TextRefRejection::invalid_timeline);
        CHECK(presentation(fixture) == before);
        CHECK(epic::game::Ep1RulesTestAccess::read_ds(
                  fixture.rules, 0, Ep1PresentationData::data_segment_size) == before_ds);
        CHECK(fixture.rules.take_events().empty());
    }
}

TEST_CASE("EP1 TextRef new_game clears history and permits reuse") {
    auto config = make_presentation_data();
    put_bytes(config, 0x310, {'A'});
    RulesFixture fixture(config);
    fixture.rules.show_message(0x300, 1, 0);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    fixture.rules.new_game(fixture.physics);
    CHECK(!presentation(fixture).message && presentation(fixture).message_serial == 0);
    CHECK(presentation(fixture).texts.empty());
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::no_active_message);
    fixture.rules.show_message(0x300, 1, 0);
    CHECK(presentation(fixture).message && presentation(fixture).message->serial == 1);
    CHECK(epic::game::Ep1RulesTestAccess::append_text_ref(fixture.rules, 0x310, 0x59ac, 1000) ==
          Ep1TextRefRejection::none);
    CHECK(presentation(fixture).texts.size() == 1 &&
          presentation(fixture).texts[0].after_renders == 1);
}

TEST_CASE("EP1 effect9 extreme synthetic counters do not evaluate line start") {
    RenderFixture render;
    render.sprites.fonts = make_dot_fonts().fonts;
    RenderFixture empty_animation;
    empty_animation.sprites.fonts = make_dot_fonts().fonts;
    auto message = dot_message({'A'}, 9, 0);
    message.effect_support = epic::game::MessageEffectSupport::animated;
    message.serial = 1;
    message.render_frames = std::numeric_limits<std::int64_t>::max();
    render.rules.state_.message = message;
    render.rules.state_.texts = {persistent_text(1, 0)};
    empty_animation.rules.state_.message = message;

    for (const std::int32_t counter : {std::numeric_limits<std::int32_t>::min(), -1, 0, 181,
                                       std::numeric_limits<std::int32_t>::max()}) {
        render.rules.state_.message->counter = counter;
        empty_animation.rules.state_.message->counter = counter;
        const auto before_state = render.rules.state_;
        const auto frame = render.renderer.render(render.physics, false, 0);
        const auto repeated = render.renderer.render(render.physics, false, 0);
        const auto baseline = empty_animation.renderer.render(empty_animation.physics, false, 0);
        CHECK(epic::platform::encode_bmp(epic::platform::to_abgr(frame)) ==
              epic::platform::encode_bmp(epic::platform::to_abgr(repeated)));
        CHECK(same_frame(frame, repeated) && same_frame(frame, baseline));
        CHECK(render.rules.state_ == before_state);
        CHECK(pixel(frame, 40, 3) != 255 && pixel(frame, 44, 5) != 255);
    }
}

TEST_CASE("EP1 effect9 nonempty main retains DAC when animation empties every dot") {
    RenderFixture render;
    render.sprites.fonts = make_dot_fonts().fonts;
    auto message = dot_message({'A'}, 0x0309, 0);
    message.effect_support = epic::game::MessageEffectSupport::animated;
    message.serial = 1;
    message.counter = 180;
    message.render_frames = 179;
    render.rules.state_.message = message;
    const auto main = epic::platform::generate_dot_text(message, render.sprites);
    CHECK(main.rejection == DotTextRejection::none && !main.dots.empty());
    CHECK(epic::platform::animate_effect9_dots(main.dots, message.counter).empty());

    const auto frame = render.renderer.render(render.physics, false, 0);
    CHECK(white_pixels(frame).empty());
    CHECK((palette_255(frame) == std::array<std::uint8_t, 3>{255, 255, 255}));
}

TEST_CASE("EP1 effect9 valid counter line-start boundaries are representable") {
    struct Boundary {
        std::int32_t counter;
        std::int64_t render_frames;
        std::int64_t after_renders;
        std::int32_t expected_start;
    };
    constexpr auto signed_max = std::numeric_limits<std::int64_t>::max();
    const std::array<Boundary, 6> boundaries{{
        {1, 0, 0, 100},
        {180, 0, 0, 180},
        {1, signed_max, 0, 100},
        {180, signed_max, 0, 100},
        {1, signed_max, signed_max, 100},
        {180, signed_max, signed_max, 180},
    }};

    RenderFixture render;
    render.sprites.fonts = make_dot_fonts().fonts;
    const auto initial_line = epic::platform::generate_dot_line(persistent_text(1, 0), render.sprites);
    CHECK(initial_line.rejection == DotTextRejection::none && !initial_line.dots.empty());
    for (const auto& boundary : boundaries) {
        auto message = dot_message(std::vector<std::uint8_t>{}, 9, 0);
        message.effect_support = epic::game::MessageEffectSupport::animated;
        message.serial = 1;
        message.counter = boundary.counter;
        message.render_frames = boundary.render_frames;
        render.rules.state_.message = message;
        render.rules.state_.texts = {persistent_text(1, boundary.after_renders)};
        const auto before_state = render.rules.state_;

        const auto frame = render.renderer.render(render.physics, false, 0);
        const auto repeated = render.renderer.render(render.physics, false, 0);
        CHECK(same_frame(frame, repeated));
        CHECK(render.rules.state_ == before_state);

        const auto expected_dots = epic::platform::animate_effect9_dots(
            initial_line.dots, boundary.counter, boundary.expected_start);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> expected_white;
        for (const auto offset : expected_dots) {
            if (offset < 0) {
                continue;
            }
            const auto x = static_cast<std::uint32_t>(offset % 320U);
            const auto y = static_cast<std::uint32_t>(offset / 320U);
            if (x < frame.width && y < frame.height) {
                expected_white.emplace_back(x, y);
            }
        }
        const auto by_y_then_x = [](const auto& left, const auto& right) {
            return left.second < right.second ||
                   (left.second == right.second && left.first < right.first);
        };
        std::sort(expected_white.begin(), expected_white.end(), by_y_then_x);
        CHECK(white_pixels(frame) == expected_white);
        const auto expected_palette = expected_dots.empty()
                                          ? std::array<std::uint8_t, 3>{0, 0, 0}
                                          : std::array<std::uint8_t, 3>{255, 255, 255};
        CHECK(palette_255(frame) == expected_palette);
    }
}
