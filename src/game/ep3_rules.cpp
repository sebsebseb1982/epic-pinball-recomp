#include "game/ep3_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

enum Sweep : std::size_t { up, down };

constexpr TableLayout ep3_layout = [] {
    TableLayout at;
    at.table = 3;
    at.name = "EP3";
    at.ds_size = 24080;
    at.lamp_order_code = 0x3ab8;
    at.font_segment_code = 0x44b5;
    at.font8_code = 0x44e5;
    at.font5_code = 0x4561;
    at.effect = 0x0325;
    at.scratch = 0x032b;
    at.velocity = 0x3b75;
    at.wave = 0x3c2b;
    at.shake = 0x3bdb;
    at.sway = 0x3c91;
    at.palette = 0x3df5;
    at.effect_timing = {200, 0x700b, 200, 0}; // cs:309D; the slides are silent.
    at.score = 0x4b5a;
    at.player_block = 0x4b59;
    at.player_block_size = 121;
    at.player_block_pointers = 0x4bd3;
    at.player = 0x4dc4;
    at.ball = 0x4dc3;
    at.balls = 0x4dfc;
    at.last_player = 0x0314;
    at.ball_start_score = 0x030f;
    at.score_dirty = 0x01a1;
    at.lamps = 0x4b5e;
    at.attract_lamps = 0x4b15;
    at.first_color_lamp = 50;
    at.color_lamps = 0xb0;
    at.flash_slot = 0x4dc6;
    at.queue = 0x009e;
    at.rate = 0x0315;
    at.now = 0x0318;
    at.now_drops_queue = false;
    at.sweeps[up] = {0x0317, 7, 1, 2000, 24000, 0x031a, 0x031c, true};
    at.sweeps[down] = {0x031e, 31, 3, -1000, 9000, 0x031f, 0x0321, true};
    at.mode = 0x4971;
    at.mode_seconds = 0x4969;
    at.scroll = 0x5b35;
    at.view_speed = 0x4956;
    at.manual_scroll = 0x4966;
    at.lowest_row = 0x02ca;
    at.nudge_jump = 4;
    at.view_slots = 2; // Not the captive ball.
    at.number = 0x4958;
    at.prompt = {0x00f6, 6, 0xc800};
    at.plain_ball_end = true;
    at.try_again = {0x01e0, 0x0108, 0x9600};
    at.shoot_again = {0x013a, 0x0101, 0xe100};
    at.game_over = {0x0127, 0x0105, 0x7080};
    at.tilt = {0x021c, 0x0102, 0xc800};
    at.quit = {0x025e, 0x0103, 0xc800};
    at.tracking = {0x026a, 0x0100, 0xc800};
    at.tracking_keys = 0x027e;
    at.music_on = 0x02e9;
    at.music_off = 0x02f2;
    at.no_music = 0x02fc;
    at.sound_on = 0x02d0;
    at.sound_off = 0x02dc;
    at.scores_title = 0x00c1;
    at.player_names = {0x00c8, 0x00d1, 0x00da, 0x00e3};
    at.demo_text = {0x5d66, 0x0100, 0xe100};
    at.demo_holds_plunger = true;
    at.panel_ball = 0x01ea;
    at.panel_ball_digit = 0x01f0;
    at.panel_player = 0x01f4;
    at.panel_player_digit = 0x01fc;
    return at;
}();

// Per player.
constexpr std::uint16_t right_kickback = 0x4ba4;
constexpr std::uint16_t left_kickback = 0x4ba5;
constexpr std::uint16_t right_ramp_value = 0x4ba6; // Zero: the ramp gives an extra ball.
constexpr std::uint16_t left_ramp_value = 0x4ba8;
constexpr std::uint16_t saucer_value = 0x4baa;
constexpr std::uint16_t saucer_level = 0x4bac;     // 1 to 4.
constexpr std::uint16_t multiplier = 0x4bb8;
constexpr std::uint16_t rich_ramp_timer = 0x4bba;  // Frames left with a right ramp worth 20,000.
constexpr std::uint16_t ramps_made = 0x4bc0;       // Bit 0 right, bit 1 left.
constexpr std::uint16_t shots_made = 0x4bc1;       // The same and bit 2, the saucer.
constexpr std::uint16_t goals = 0x4bc2;            // Both bits light the extra ball.
constexpr std::uint16_t bumper_value = 0x4bc3;
constexpr std::uint16_t ramp_pairs = 0x4bc7;
constexpr std::uint16_t lanes = 0x4bcd;            // Five: 1 lit, 2 not.

// Per game.
constexpr std::uint16_t slow_lane_timer = 0x00ec;
constexpr std::uint16_t loop_timer = 0x00ed;
constexpr std::uint16_t saucer_visits = 0x00ee;
constexpr std::uint16_t odd_frame = 0x00f0;
constexpr std::uint16_t spinner_pause = 0x00f1;
constexpr std::uint16_t spinner_half = 0x00f2;
constexpr std::uint16_t spinner_speed = 0x00f3;
constexpr std::uint16_t spinner_steps = 0x00f5;
constexpr std::uint16_t saucer_timer = 0x02be;
constexpr std::uint16_t side_lane_timer = 0x02c6;
constexpr std::uint16_t side_lanes = 0x02c7;       // Bit 0 left, bit 1 right.
constexpr std::uint16_t left_light = 0x02c8;       // Where the light runs in the odd colours,
constexpr std::uint16_t right_light = 0x02c9;      // and in the even ones, of A0 to AF.
constexpr std::uint16_t shoot_again_lit = 0x4968;
constexpr std::uint16_t bonus = 0x496d;            // Shots, in thousands.
constexpr std::uint16_t bonus_high = 0x496f;

void hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
}

} // namespace

Ep3Rules::Ep3Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep3_layout, data, executable) {}

// cs:06B3..071B, after the sounds.
void Ep3Rules::frame_counters(ClassicPhysics& physics) {
    TableRules::frame_counters(physics);
    if (b(slow_lane_timer) != 0) {
        --b(slow_lane_timer);
    }
    if (b(side_lane_timer) != 0 && --b(side_lane_timer) == 0) {
        lamps({38, 39}, 1);
        b(side_lanes) = 0;
    }
    if (w(rich_ramp_timer) != 0) {
        w(rich_ramp_timer) -= 1;
        if (w(rich_ramp_timer) == 0) {
            lamp(16, 1);
            lamp(15, 3);
            w(right_ramp_value) = 1000;
        }
    }
    if (b(loop_timer) != 0) {
        --b(loop_timer);
    }
    b(odd_frame) ^= 1U;
    if (b(odd_frame) == 1) {
        ramp_light(b(right_light), 0xa0);
        ramp_light(b(left_light), 0xa1);
    }
}

void Ep3Rules::rest_color(const std::uint8_t index) { set_color(index, 7, 4, 2); }

// cs:36C0 and 374F: a white light climbs the eight steps of a ramp (0 to 9), or comes down
// them (10 to 17).
void Ep3Rules::ramp_light(std::uint8_t& position, const std::uint8_t first) {
    const unsigned end = first + 16U;
    if (position < 10) {
        const unsigned lit = first + 2U * position;
        if (lit < end) {
            set_color(static_cast<std::uint8_t>(lit), 63, 63, 63);
        }
        if (position != 0) {
            if (lit - 2U >= end) {
                return; // It stays out.
            }
            rest_color(static_cast<std::uint8_t>(lit - 2U));
        }
        ++position;
    } else if (position <= 17) {
        const unsigned lit = first + 2U * (17U - position);
        set_color(static_cast<std::uint8_t>(lit), 63, 63, 63);
        if (lit + 2U < 0xb0U) {
            rest_color(static_cast<std::uint8_t>(lit + 2U));
        }
        ++position;
    } else {
        position = 9;
        rest_color(first);
    }
}

// cs:0958..0985: both lights come down with every launch.
void Ep3Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    b(left_light) = 10;
    b(right_light) = 10;
    for (unsigned index = 0xa0; index < 0xb0; ++index) {
        rest_color(static_cast<std::uint8_t>(index));
    }
    sound_now(11, 13000);
}

// cs:0D84..0DCE.
void Ep3Rules::flippers_pressed() {
    std::rotate(ds().begin() + lanes, ds().begin() + lanes + 1, ds().begin() + lanes + 5);
    show_top_lanes();
}

void Ep3Rules::show_top_lanes() {
    for (std::uint8_t lane = 0; lane < 5; ++lane) {
        lamp(lane + 3U, b(lanes + lane));
    }
}

// cs:259B..25AB.
void Ep3Rules::ball_ended(ClassicPhysics& physics) {
    w(spinner_speed) = 0;
    for (const std::size_t slot : {0U, 1U}) {
        auto ball = physics.balls()[slot];
        ball.layer = 0;
        physics.set_ball(slot, ball);
    }
}

void Ep3Rules::tilt_penalty() { b(shoot_again_lit) = 0; }

// cs:25F9..2622: the product keeps its low word only.
void Ep3Rules::plain_bonus() {
    const std::uint32_t points = (w(bonus) * static_cast<std::uint32_t>(w(multiplier)) * 1000U) & 0xffffU;
    int passes = from_bits16(w(multiplier));
    do {
        award(points);
    } while (--passes > 0);
}

bool Ep3Rules::shoot_again() {
    if (b(shoot_again_lit) != 1) {
        return false;
    }
    b(shoot_again_lit) = 0;
    return true;
}

// cs:2787..2AF0.
void Ep3Rules::ball_started(ClassicPhysics& physics) {
    static_cast<void>(physics);
    w(bonus) = 0;
    w(bonus_high) = 0;
    w(saucer_visits) = 0;
    for (std::uint8_t slot = 50; slot < 66; ++slot) {
        lamp(slot, 0xfd);
    }
}

void Ep3Rules::spinner_award() {
    if (++b(spinner_steps) < 6) {
        return;
    }
    sound(7);
    b(spinner_steps) = 0;
    award(500);
}

// cs:0E6C..0F1C. As in EP2, cs:AADC is called twice per half-turn, once for each page.
void Ep3Rules::before_scan(ClassicPhysics& physics) {
    static_cast<void>(physics);
    const auto turn = [this] {
        if (!spinner_second_half_) {
            spinner_frame_ = static_cast<std::uint8_t>((spinner_frame_ + 1U) % 6U);
        }
        spinner_second_half_ = !spinner_second_half_;
        set_animation(0, spinner_frame_);
    };
    if (b(spinner_half) == 1) {
        turn();
        b(spinner_half) = 0;
        spinner_award();
    }
    if (w(spinner_speed) == 0) {
        return;
    }
    w(spinner_speed) -= 1;
    const unsigned speed = w(spinner_speed) >> 5U;
    if (speed > 9) {
        turn();
        turn();
        spinner_award();
        return;
    }
    if (++b(spinner_pause) >= 9U - speed) {
        turn();
        b(spinner_half) = 1;
        b(spinner_pause) = 0;
    }
}

// cs:1753..17F0.
void Ep3Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    const auto& ball = physics.balls()[ball_index];
    b(at_.score_dirty) = 1;
    sound(0);
    if (bits16(ball.y) < 200) {
        flash(static_cast<std::uint8_t>(contact - 208U), 3);
        add_score(d(bumper_value));
    } else {
        add_score(100);
        flash(bits16(ball.x) < 145 ? 19 : 20, 5);
    }
}

// cs:1BBF..1BF3. The upper level only has the ramp exits and the loop, and a tilted ball
// only those and the ramp entrances.
bool Ep3Rules::dispatch_sensor(SensorContext& ball) {
    const bool live = ball.layer == 1 ? ball.value == 0xf1 || ball.value == 0xf9 : ball.value == 0xf0 || !ball.tilted;
    if (ball.value >= 0xaa && live) {
        switch (ball.value) {
            case 0xf0:
                ball.layer = 1;
                ball.lockout = 1;
                break;
            case 0xf1:
                if (ball.layer == 1) {
                    ball.layer = 0;
                    ball.lockout = 1;
                    if (bits16(ball.y) >= 200) {
                        hold(ball);
                    }
                }
                break;
            case 0xf2: side_lane(ball); break;
            case 0xf3: { // cs:1E73, the inlanes.
                const bool right = bits16(ball.x) > 145;
                b(right ? right_kickback : left_kickback) = 1;
                lamp(right ? 18 : 17, 3);
                ball.lockout = 15;
                break;
            }
            case 0xf4: top_lane(ball); break;
            case 0xf5: right_ramp(ball); break;
            case 0xf6: left_ramp(ball); break;
            case 0xf7: // cs:2022.
                if (b(slow_lane_timer) == 0) {
                    award(1000);
                    b(slow_lane_timer) = 50;
                }
                ball.lockout = 1;
                break;
            case 0xf8: // cs:204C.
                if (b(loop_timer) == 0) {
                    award(5000);
                    sweep(down, 15000, 8);
                    b(loop_timer) = 50;
                }
                ball.lockout = 1;
                break;
            case 0xf9: // cs:208D: the loop makes the right ramp rich for a while.
                award(10000);
                w(rich_ramp_timer) = 1000;
                lamp(16, 3);
                lamps({15, 14}, 1);
                sweep(down, 17000, 11);
                ball.lockout = 15;
                break;
            case 0xfa: saucer(ball); break;
            case 0xfb: // cs:20D7, the spinner.
                w(spinner_speed) = bits16(ball.vy >= 0 ? ball.vy : wrap_neg16(ball.vy));
                ball.lockout = 3;
                break;
            case 0xfc: outlane(ball); break;
            case 0xfd: // cs:218A and 21AB: two one-way posts.
                if (ball.vx <= 0) {
                    ball.writeback = 1;
                    ball.vx = wrap_neg16(ball.vx);
                    ball.x = wrap_add16(ball.x, 3);
                }
                ball.lockout = 2;
                break;
            case 0xfe:
                if (ball.vx >= 0) {
                    ball.writeback = 1;
                    ball.vx = wrap_neg16(ball.vx);
                    ball.x = wrap_sub16(ball.x, 3);
                }
                ball.cooldown = 2;
                break;
            default:
                if (ball.value >= 0xc8 && ball.value <= 0xcf) {
                    ball.lockout = 1;
                }
                break;
        }
    }
    check_goals();
    return true;
}

// cs:1CAD..1DA2. The five of them raise the multiplier.
void Ep3Rules::top_lane(SensorContext& ball) {
    const auto x = bits16(ball.x);
    const unsigned lane = x < 120 ? 0U : x < 145 ? 1U : x < 169 ? 2U : x < 194 ? 3U : 4U;
    ball.lockout = 1;
    if (b(lanes + lane) == 1) {
        return;
    }
    sound(9);
    b(lanes + lane) = 1;
    const auto first = ds().begin() + lanes;
    if (std::none_of(first, first + 5, [](const std::uint8_t state) { return state == 2; })) {
        std::fill_n(first, 5, std::uint8_t{2});
        show_top_lanes();
        if (w(multiplier) < 5) {
            w(multiplier) += 1;
            lamp(w(multiplier) + 19U, 2);
        }
        award(5000);
    }
    award(500);
    show_top_lanes();
    ball.lockout = 15;
}

// cs:1DE7..1E6B: both within 100 frames raise the saucer.
void Ep3Rules::side_lane(SensorContext& ball) {
    const bool right = bits16(ball.x) >= 145;
    lamp(right ? 39 : 38, 2);
    b(side_lane_timer) = 100;
    b(side_lanes) |= right ? 2U : 1U;
    ball.lockout = 1;
    if (b(side_lanes) != 3) {
        return;
    }
    b(side_lanes) = 0;
    lamps({39, 38}, 3);
    award(5000);
    w(saucer_value) += 1000;
    if (w(saucer_level) >= 4) {
        return;
    }
    b(goals) |= 2U;
    w(saucer_level) += 1;
    const unsigned level = w(saucer_level);
    lamp(level + 6U, 3);
    lamp(37, 2);
    if (level != 2) {
        lamp(level + 5U, 2);
    }
}

// One more shot in the bonus and one more light on the sword.
void Ep3Rules::count_shot() {
    w(bonus) += 1;
    const unsigned index = (w(bonus) - 1U) & 0xffffU;
    if (index < 16U) {
        lamp(index + 50U, 10);
    }
}

// cs:1E9F..1EF7.
void Ep3Rules::right_ramp(SensorContext& ball) {
    b(right_light) = 0;
    sweep(down, 11000, 11);
    b(ramps_made) |= 1U;
    b(shots_made) |= 1U;
    count_shot();
    ball.lockout = 15;
    if (w(right_ramp_value) == 0) {
        b(shoot_again_lit) = 1;
    } else {
        award(w(rich_ramp_timer) == 0 ? static_cast<std::uint16_t>(w(right_ramp_value)) : std::uint16_t{20000});
    }
}

// cs:1F0D..1F61.
void Ep3Rules::left_ramp(SensorContext& ball) {
    b(left_light) = 0;
    sweep(down, 11000, 11);
    b(ramps_made) |= 2U;
    b(shots_made) |= 2U;
    count_shot();
    ball.lockout = 15;
    award(w(left_ramp_value));
}

// cs:1F64..201F.
void Ep3Rules::saucer(SensorContext& ball) {
    if (b(saucer_timer) == 0) {
        sound(10);
        w(saucer_visits) += 1;
        b(saucer_timer) = 50;
        sweep(down, 11000, 8);
        lamp(36, 2);
    }
    while (--b(saucer_timer) == 45) {
        count_shot();
        b(shots_made) |= 4U;
        award(w(saucer_value));
    }
    hold(ball);
    if (b(saucer_timer) != 0) {
        ball.lockout = 1;
        return;
    }
    ball.x = 227;
    ball.y = 135;
    ball.vx = -55;
    ball.vy = 190;
    sound(10);
    lamp(36, 1);
    ball.lockout = 15;
}

// cs:20EC..2182.
void Ep3Rules::outlane(SensorContext& ball) {
    const bool right = bits16(ball.x) > 145;
    const auto kickback = right ? right_kickback : left_kickback;
    ball.lockout = 15;
    if (b(kickback) != 1) {
        return;
    }
    sound(10);
    b(kickback) = 0;
    lamp(right ? 18 : 17, 1);
    ball.writeback = 1;
    ball.x = right ? 282 : 4;
    ball.y = 357;
    ball.vx = 0;
    ball.vy = -300;
    flash(right ? 26 : 25, 6);
}

// cs:21CF..22A5, after every sensor.
void Ep3Rules::check_goals() {
    if (b(goals) == 3 && b(shoot_again_lit) != 1) {
        lamp(14, 3);
        lamps({15, 16}, 1);
        w(rich_ramp_timer) = 0;
        w(right_ramp_value) = 0;
    }
    if (b(ramps_made) == 3) {
        b(ramps_made) = 0;
        w(ramp_pairs) += 1;
        if (w(ramp_pairs) < 10) {
            lamp(w(ramp_pairs) + 26U, 1);
        } else {
            for (std::uint8_t slot = 27; slot < 36; ++slot) {
                lamp(slot, 2);
            }
            w(ramp_pairs) = 0;
            if (w(left_ramp_value) > 6000) {
                award(100000);
            } else {
                w(left_ramp_value) = 10000;
                lamp(11, 3);
                lamp(12, 2);
                b(goals) |= 1U;
            }
        }
    }
    if (b(shots_made) == 7) {
        b(shots_made) = 0;
        if (w(left_ramp_value) <= 2000) {
            w(left_ramp_value) = 5000;
            lamp(13, 2);
            lamp(12, 3);
        }
    }
}

} // namespace epic::game
