#include "game/ep5_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

enum Sweep : std::size_t { up, down };

constexpr TableLayout ep5_layout = [] {
    TableLayout at;
    at.table = 5;
    at.name = "EP5";
    at.ds_size = 21536;
    at.lamp_order_code = 0x318b;
    at.font_segment_code = 0x3ced;
    at.font8_code = 0x3d17;
    at.font5_code = 0x3d8d;
    at.effect = 0x020c;
    at.scratch = 0x0212;
    at.velocity = 0x31ec;
    at.wave = 0x32a2;
    at.shake = 0x3252;
    at.sway = 0x3308;
    at.palette = 0x346c;
    at.effect_timing = {100, 0, 150, 0}; // cs:2695 and 2963.
    at.score = 0x41f7;
    at.player_block = 0x41f6;
    at.player_block_size = 93;
    at.player_block_pointers = 0x4254;
    at.player = 0x43d5;
    at.ball = 0x43d4;
    at.balls = 0x3fc9;
    at.score_dirty = 0x3a6e;
    at.lamps = 0x41fb;
    at.attract_lamps = 0x41a2;
    at.first_color_lamp = 50;
    at.color_lamps = 0xa0;
    at.faint_color_lamps = true;
    at.flash_slot = 0x43d7;
    at.queue = 0x000e;
    at.rate = 0x0017;
    at.now = 0x001a;
    at.now_drops_queue = false;
    at.sweeps[up] = {0x0019, 7, 1, 2000, 28000, 0x001c, 0x001e, true};
    at.sweeps[down] = {0x0020, 7, 1, -1000, 4000, 0x0021, 0x0023, true};
    at.mode = 0x3fee;
    at.mode_seconds = 0x3fe6;
    at.scroll = 0x513f;
    at.view_speed = 0x3fd3;
    at.manual_scroll = 0x3fe3;
    at.lowest_row = 0x018a;
    at.number = 0x3fd5;
    at.prompt = {0x0025, 6, 0xc800};
    at.prompt_counter = 1;
    at.game_over = {0x01bd, 0x0105, 0x7080};
    at.tilt = {0x00ef, 0x0102, 0xc800};
    at.quit = {0x0131, 0x0103, 0xc800};
    at.tracking = {0x013d, 0x0100, 0xc800};
    at.tracking_keys = 0x0151;
    at.music_on = 0x01e0;
    at.music_off = 0x01e9;
    at.no_music = 0x01f3;
    at.sound_on = 0x01c7;
    at.sound_off = 0x01d3;
    at.scores_title = 0x0190;
    at.player_names = {0x0197, 0x01a0, 0x01a9, 0x01b2};
    at.demo_text = {0x5370, 0x0100, 0xe100};
    at.demo_holds_plunger = true;
    at.demo_hides_messages = true;
    at.panel_ball = 0x00bd;
    at.panel_ball_digit = 0x00c3;
    at.panel_player = 0x00c7;
    at.panel_player_digit = 0x00cf;
    return at;
}();

// Per player.
constexpr std::uint16_t target_value = 0x424f; // 1 to 4, in hundreds.
constexpr std::uint16_t lane_lit = 0x4250;     // Lights two lamps and nothing else, see kicker().
constexpr std::uint16_t bumpers_lit = 0x4251;
constexpr std::uint16_t loops = 0x4252;        // Up to two.

// Per game.
constexpr std::uint16_t saucer_timer = 0x0016;
constexpr std::uint16_t top_lanes = 0x4007;    // Five.

// Lamps; from 50 on they are colours that glow.
constexpr std::uint8_t extra_lamp = 52;
constexpr std::uint8_t value_lamps = 66;       // Four pairs.
constexpr std::uint8_t lane_lamps = 74;
constexpr std::uint8_t loop_lamps = 78;
constexpr std::uint8_t dark = 0xfd;
constexpr std::uint8_t faint = 0xfe;
constexpr std::uint8_t glowing = 10;

} // namespace

Ep5Rules::Ep5Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep5_layout, data, executable) {}

// Several awards forget the carry between the two words of the score (cs:1571, 1C8E, 1CE5
// and 1D19), a bug: the score then loses 65,536 points.
void Ep5Rules::add_low(const std::uint16_t points) noexcept { w(at_.score) += points; }

// cs:04A7, 15AD and 2105: the lit pair moves with every slingshot and every ball.
void Ep5Rules::next_target_value() {
    b(target_value) = static_cast<std::uint8_t>(b(target_value) + 1U);
    if (b(target_value) >= 5) {
        b(target_value) = 1;
    }
    show_target_value();
}

void Ep5Rules::show_target_value() {
    for (std::uint8_t slot = value_lamps; slot < lane_lamps; ++slot) {
        lamp(slot, dark);
    }
    const auto pair = static_cast<std::size_t>(value_lamps + 2U * (b(target_value) - 1U));
    lamp(pair, glowing);
    lamp(pair + 1U, glowing);
}

// cs:0834..0857. The sound of the ball end comes from the ball end itself.
void Ep5Rules::serve_delay(ClassicPhysics& physics, const std::uint8_t remaining) {
    if (remaining == 1) {
        clear_mode();
        ball_end(physics);
    }
}

// cs:1F4A. No bonus: the original works one out and forgets it. Its extra ball can never be
// lit, and the ball of the demo never counts.
void Ep5Rules::ball_end(ClassicPhysics& physics) {
    if (!running()) {
        return;
    }
    if (!options().demo) {
        if (physics.tilted()) {
            lamp(extra_lamp, dark);
            physics.set_tilted(false);
        }
        if (!next_player()) {
            shown().status_panel.reset();
            end_screens();
            return;
        }
        for (std::size_t slot = at_.first_color_lamp; slot < lamp_count(); ++slot) {
            lamp(slot, dark);
        }
    }
    b(bumpers_lit) = 0;
    b(lane_lit) = 0;
    std::fill_n(ds().begin() + top_lanes, 5, std::uint8_t{0});
    b(loops) = 0;
    next_target_value();
    redraw_panel(false);
    sound(5);
    lamps({1, 2, 3, 4, 5, 6}, 1);
}

// cs:1524. The bumpers score nothing until the saucer lights them. The two comparisons with
// colours 8 and 9 (cs:1546, 1552) never match, so lane_lit is of no use.
void Ep5Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    static_cast<void>(contact);
    const auto& ball = physics.balls()[ball_index];
    if (bits16(ball.y) > 275) {
        flash(bits16(ball.x) < 140 ? 7 : 8, 4);
        next_target_value();
    } else {
        if (b(bumpers_lit) == 1) {
            add_low(100);
        }
        b(at_.score_dirty) = 1;
    }
    sound(0); // cs:1424: also instead of the slingshots' own sound 2.
}

// cs:19D7. The upper level only has its exits, and a tilted ball only those and the entrances.
bool Ep5Rules::dispatch_sensor(SensorContext& ball) {
    const bool live = ball.layer == 1 ? ball.value == 0xf1 : ball.value == 0xf0 || !ball.tilted;
    if (!live) {
        return true;
    }
    switch (ball.value) {
        case 0xf0:
            ball.layer = 1;
            ball.lockout = 1;
            break;
        case 0xf1:
            if (ball.layer != 1) {
                break;
            }
            ball.layer = 0;
            ball.lockout = 1;
            if (bits16(ball.y) >= 200) {
                // cs:1AE5 stops the first ball, not the one that is here.
                auto first = ball.physics->balls()[0];
                first.vx = 0;
                first.vy = 0;
                ball.physics->set_ball(0, first);
            }
            break;
        case 0xf2: saucer(ball); break;
        case 0xf3:
        case 0xf4:
        case 0xf5:
        case 0xf6:
        case 0xf7: top_lane(ball); break;
        case 0xf8: loop(ball); break;
        case 0xf9: // cs:1C80.
            add_low(static_cast<std::uint16_t>(b(target_value) * 100U));
            refresh_score();
            sweep(up, 10000, 7);
            ball.lockout = 15;
            break;
        case 0xfa: // cs:1CBC.
            b(lane_lit) = 1;
            lamps({5, 6}, 2);
            ball.lockout = 15;
            sound_now(7, 4000);
            break;
        case 0xfb: // cs:1CDF and 1D13, the outlanes.
        case 0xfc:
            add_low(1000);
            refresh_score();
            ball.lockout = 15;
            sweep(down, 8000, 7);
            break;
        case 0xfd: // cs:1D47, a one-way post.
        case 0xfe:
            if (ball.vx >= 0) {
                ball.writeback = 1;
                ball.vx = wrap_neg16(ball.vx);
                ball.x = wrap_sub16(ball.x, 1);
            }
            ball.lockout = 3;
            break;
        default: break;
    }
    return true;
}

// cs:1AF4: held for 50 frames, it lights the bumpers.
void Ep5Rules::saucer(SensorContext& ball) {
    if (b(saucer_timer) == 0) {
        sound_now(7, 11000);
        b(saucer_timer) = 50;
        lamp(0, 1);
    }
    while (--b(saucer_timer) == 45) {
        b(bumpers_lit) = 1;
        lamps({1, 2, 3, 4}, 2);
    }
    ball.writeback = 1;
    if (b(saucer_timer) != 0) {
        ball.vx = 0;
        ball.vy = 0;
        ball.lockout = 1;
        return;
    }
    ball.x = 150;
    ball.y = 44;
    ball.vx = -30;
    ball.vy = 20;
    lamp(0, 2);
    ball.lockout = 15;
}

// cs:1B81: 10,000 for the five of them.
void Ep5Rules::top_lane(SensorContext& ball) {
    const auto lane = static_cast<std::uint8_t>(ball.value - 0xf3U);
    lamp(static_cast<std::size_t>(lane_lamps + lane), glowing);
    b(top_lanes + std::uint32_t{lane}) = 1;
    ball.lockout = 15;
    const auto first = ds().begin() + top_lanes;
    if (std::none_of(first, first + 5, [](const std::uint8_t state) { return state == 0; })) {
        std::fill_n(first, 5, std::uint8_t{0});
        for (std::uint8_t slot = lane_lamps; slot < lane_lamps + 5; ++slot) {
            lamp(slot, dark);
        }
        award(10000);
        return;
    }
    award(50);
    sound_now(7, 24000);
}

// cs:1C2B: 50 points, then 75, then 100.
void Ep5Rules::loop(SensorContext& ball) {
    const auto made = b(loops);
    if (made <= 1) {
        b(loops) = static_cast<std::uint8_t>(made + 1U);
        lamp(static_cast<std::size_t>(loop_lamps + made + 1U), faint);
        lamp(static_cast<std::size_t>(loop_lamps + made + 2U), glowing);
    }
    award(made == 0 ? 50 : made == 1 ? 75 : 100);
    sound_now(7, 5000);
    ball.lockout = 15;
}

} // namespace epic::game
