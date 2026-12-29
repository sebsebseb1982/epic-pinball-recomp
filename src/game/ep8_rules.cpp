#include "game/ep8_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

enum Sweep : std::size_t { up, down };

constexpr TableLayout ep8_layout = [] {
    TableLayout at;
    at.table = 8;
    at.name = "EP8";
    at.ds_size = 29456;
    at.lamp_order_code = 0x45f2;
    at.font_segment_code = 0x55e2;
    at.font8_code = 0x5612;
    at.font5_code = 0x568e;
    at.effect = 2688;
    at.scratch = 2694;
    at.velocity = 18904;
    at.wave = 19086;
    at.shake = 19006;
    at.sway = 19188;
    at.palette = 19544;
    at.text_color = {20, 63, 20};
    at.score = 0x5cbf;
    at.player_block = 0x5cbe;
    at.player_block_size = 121;
    at.player_block_pointers = 0x5d38;
    at.player = 0x5f36;
    at.ball = 0x5f35;
    at.balls = 0x5f6a;
    at.last_player = 0x5f38;
    at.ball_start_score = 0x077e;
    at.score_dirty = 0x02ff;
    at.lamps = 0x5cc3;
    at.attract_lamps = 0x5c80;
    at.flash_slot = 0x5f39;
    at.queue = 0x009e;
    at.rate = 0x0361;
    at.now = 0x0364;
    at.now_drops_queue = false;
    at.sweeps[up] = {0x0363, 7, 3, 2000, 24000, 0x0366, 0x0368, true};
    at.sweeps[down] = {0x036a, 15, 3, -1000, 5000, 0x036b, 0x036d, true};
    at.hint = 0x00c1;
    at.hint_limit = 24;
    at.mode = 0x5ae9; // Nothing starts one.
    at.mode_seconds = 0x5ae1;
    at.scroll = 0x6cf2;
    at.view_speed = 0x5ace;
    at.manual_scroll = 0x5ade;
    at.lowest_row = 0x035b;
    at.view_slots = 3;
    at.view_rests_low = true;
    at.number = 0x5ad0;
    at.prompt = {0x05d6, 6, 0x9600};
    at.try_again = {0x0682, 0x0101, 0x6400};
    at.game_over = {0x0607, 0x0105, 0x7080};
    at.tilt = {0x06a5, 0x0102, 0xc800};
    at.quit = {0x06e7, 0x0103, 0xc800};
    at.tracking = {0x06f3, 0x0100, 0xc800};
    at.tracking_keys = 0x0707;
    at.music_on = 0x0757;
    at.music_off = 0x0760;
    at.no_music = 0x076a;
    at.sound_on = 0x073e;
    at.sound_off = 0x074a;
    at.scores_title = 0x04d2;
    at.player_names = {0x04d9, 0x04e2, 0x04eb, 0x04f4};
    at.go_player_table = 0x0380;
    at.score_name_di = 0x5de8;
    at.score_di = 0x5e54;
    at.large_score_di = 0x5b9e;
    at.demo_text = {0x7286, 0x0100, 0xe100};
    at.demo_holds_plunger = true;
    at.panel_ball = 0x068c;
    at.panel_ball_digit = 0x0692;
    at.panel_player = 0x0696;
    at.panel_player_digit = 0x069e;
    return at;
}();

// Per player.
constexpr std::uint16_t level = 0x5d07;        // One to five.
constexpr std::uint16_t path_step = 0x5d09;
constexpr std::uint16_t third_step = 0x5d0a;
constexpr std::uint16_t fourth_step = 0x5d0b;
constexpr std::uint16_t ring_frames = 0x5d0c;
constexpr std::uint16_t locked_balls = 0x5d0d;
constexpr std::uint16_t bank = 0x5d12;         // Five drop targets.
constexpr std::uint16_t banks_down = 0x5d1c;
constexpr std::uint16_t gems = 0x5d22;         // Four bits.
constexpr std::uint16_t fifth_step = 0x5d23;
constexpr std::uint16_t play_frames = 0x5d05;

// Per game.
constexpr std::uint16_t launch_guard = 0x037f; // A ball lost before it ends was not played.
constexpr std::uint16_t magnet = 0x0454;       // One pushes, any other value is off.
constexpr std::uint16_t magnet_x = 0x0456;
constexpr std::uint16_t magnet_y = 0x0458;
constexpr std::uint16_t magnet_force = 0x0460;
constexpr std::uint16_t tube_stage = 0x04a3;   // One falls, two climbs.
constexpr std::uint16_t tube_timer = 0x04a4;
constexpr std::uint16_t ring_clock = 0x04a5;
constexpr std::uint16_t front_limit = 0x04a6;  // Below: over the table.
constexpr std::uint16_t wall_limit = 0x04a7;   // Below: no wall.
constexpr std::uint16_t hidden_limit = 0x04a9; // Below: under the table.
constexpr std::uint16_t tube_exit = 0x04aa;
constexpr std::uint16_t ramp_value = 0x04ab;
constexpr std::uint16_t ball_locked = 0x055e;
constexpr std::uint16_t mode_running = 0x0624; // Nothing sets it.
constexpr std::uint16_t mode_texts = 0x0625;
constexpr std::uint16_t seconds_text = 0x072d;
constexpr std::uint16_t enigma_timer = 0x0739;
constexpr std::uint16_t pit_timer = 0x073b;
constexpr std::uint16_t spring_timer = 0x073c;
constexpr std::uint16_t lock_timer = 0x073d;
constexpr std::uint16_t message_counter = 0x0a83;
constexpr std::uint16_t gravity = 0x5f65;      // The tenth physics parameter.

// Tables of the data segment.
constexpr std::uint16_t target_records = 0x0780; // Eight bytes a lamp, from the first one on:
constexpr std::uint16_t target_shapes = 0x0962;  // x, y, shape, drawn, colour.
// Sixty-four of them, six bits per component. This is colour 0xa0 of the palette the fades
// work on (ds:4F58), so they fill the ring at first and darken it at the end.
constexpr std::uint16_t ring_colors = 0x5138;
constexpr std::uint16_t level_rings = 0x525c;

constexpr std::uint8_t first_ring_color = 0xa0;
constexpr std::uint32_t ring_size = 192;
constexpr std::uint16_t text_row = 0x0c80;

void hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
    ball.lockout = 1;
}

} // namespace

Ep8Rules::Ep8Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep8_layout, data, executable) {}

void Ep8Rules::set_lamps(const LampChanges changes) {
    for (const auto& [slot, state] : changes) {
        lamp(slot, state);
    }
}

// cs:3613. The next levels bring other colours.
void Ep8Rules::load_ring() {
    const auto index = std::min<unsigned>(static_cast<std::uint16_t>(w(level) - 1U), 3);
    const std::uint32_t source = w(level_rings + 2U * index);
    for (std::uint32_t part = 0; part < ring_size; ++part) {
        b(ring_colors + part) = static_cast<std::uint8_t>(b(source + part) >> 2U);
    }
}

void Ep8Rules::show_ring() {
    for (std::uint8_t index = 0; index < 64; ++index) {
        const std::uint32_t color = ring_colors + index * 3U;
        set_color(static_cast<std::uint8_t>(first_ring_color + index), b(color), b(color + 1U), b(color + 2U));
    }
}

// Without the introduction, which the original always plays, the ring has its full colours.
void Ep8Rules::memory_reset() {
    for (std::uint32_t part = 0; part < ring_size; ++part) {
        b(ring_colors + part) = static_cast<std::uint8_t>(b(at_.palette + first_ring_color * 3U + part) >> 2U);
    }
}

// cs:12EB. The ring turns meanwhile, so a part may already be above its new goal: it stays.
void Ep8Rules::palette_raised(const std::uint8_t pass) {
    for (std::uint32_t part = 0; part < ring_size; ++part) {
        auto& level_now = b(ring_colors + part);
        if (pass == 1) {
            level_now = 0;
        }
        const auto goal = static_cast<std::uint8_t>(b(at_.palette + first_ring_color * 3U + part) >> 2U);
        if (level_now < goal) {
            level_now = static_cast<std::uint8_t>(level_now + ((goal - level_now) >> 3U) + 1U);
        }
    }
    show_ring();
}

// cs:1359.
void Ep8Rules::palette_dimmed() {
    for (std::uint32_t part = 0; part < ring_size; ++part) {
        auto& level_now = b(ring_colors + part);
        if (level_now != 0) {
            level_now = static_cast<std::uint8_t>(level_now - (level_now >> 3U) - 1U);
        }
    }
    show_ring();
}

// cs:1281.
void Ep8Rules::screen_refreshed() {
    b(ring_clock) += 1U;
    if (b(ring_clock) < b(ring_frames)) {
        return;
    }
    b(ring_clock) = 0;
    show_ring();
    const auto ring = ds().begin() + ring_colors;
    std::rotate(ring, ring + (ring_size - 3U), ring + ring_size);
}

// cs:045E..0843.
void Ep8Rules::frame_timers(ClassicPhysics& physics) {
    if (running() && !simulation_paused()) {
        if (b(launch_guard) != 0) {
            b(launch_guard) -= 1U;
        }
        w(play_frames) += 1;
        if (w(level) == 1) {
            switch (static_cast<std::uint8_t>(w(play_frames) >> 2U)) {
                case 20: lamp(34, 1); break;
                case 60: lamp(35, 1); break;
                case 100: lamp(39, 1); break;
                case 110: lamp(34, 2); break;
                case 150: set_lamps({{35, 2}, {34, 1}}); break;
                case 200: set_lamps({{39, 1}, {34, 1}, {35, 1}}); break;
                case 240: set_lamps({{37, 1}, {39, 2}, {35, 1}}); break;
                default: break;
            }
        }
        repel(physics);
        travel(physics);
        screen_refreshed();
    }
    TableRules::frame_timers(physics);
}

// cs:05D4. The gem in the middle pushes the first ball away.
void Ep8Rules::repel(ClassicPhysics& physics) {
    if (b(magnet) != 1) {
        return;
    }
    auto ball = physics.balls()[0];
    const int dx = from_bits16(static_cast<std::uint16_t>(w(magnet_x) - bits16(ball.x)));
    const int dy = from_bits16(static_cast<std::uint16_t>(w(magnet_y) - bits16(ball.y)));
    const int distance = dx * dx + dy * dy;
    if (dx >= 60 || dx <= -60 || dy >= 60 || dy <= -60 || distance == 0) {
        return;
    }
    const int force = from_bits16(w(magnet_force));
    const int divisor = std::max(distance, 20);
    ball.vx = wrap_sub16(ball.vx, static_cast<std::int16_t>(dx * force / divisor));
    ball.vy = wrap_sub16(ball.vy, static_cast<std::int16_t>(dy * force / divisor));
    physics.set_ball(0, ball);
}

// Open, the first ball falls through everything and is drawn under the table.
void Ep8Rules::tubes(const bool open) noexcept {
    b(front_limit) = open ? 1 : 0xe0;
    b(wall_limit) = open ? 0xff : 0xeb;
    b(hidden_limit) = open ? 0xff : 0xdf;
}

// cs:06B2. The four ramps lead below the table to one of four exits.
void Ep8Rules::travel(ClassicPhysics& physics) {
    auto ball = physics.balls()[0];
    const auto come_out = [&](const std::int16_t x, const std::int16_t y, const std::int16_t vx,
                              const std::int16_t vy) {
        ball.x = x;
        ball.y = y;
        ball.vx = vx;
        ball.vy = vy;
    };
    const auto left_exits = [&] {
        b(tube_stage) = 0;
        tubes(false);
        physics.set_sensor_lockout(10);
        if (b(tube_exit) == 2) {
            come_out(173, 26, -300, -100);
        } else {
            come_out(39, 69, 0, -300);
        }
    };
    if (b(tube_timer) != 0) {
        b(tube_timer) -= 1U;
        if (b(front_limit) > 163) {
            b(front_limit) -= 5U; // It sinks.
        }
        if (b(tube_timer) == 0) {
            tubes(true);
            if (bits16(ball.y) > 150) {
                ball.x = 300;
                ball.vx = 0;
                b(tube_stage) = 2;
                if (b(tube_exit) <= 2) {
                    left_exits();
                }
            } else {
                b(tube_stage) = 1;
                come_out(296, 70, 0, 10);
            }
        }
    }
    if (b(tube_stage) == 1) {
        if (b(tube_exit) == 1 || b(tube_exit) == 2) {
            if (bits16(ball.y) >= 100) {
                left_exits();
            }
        } else if (bits16(ball.y) > 164 && bits16(ball.y) <= 170) {
            tubes(false);
            ball.vy = 100;
        }
    }
    if (b(tube_stage) == 2) {
        if (bits16(ball.y) > 350) {
            ball.vy = -500;
            ball.y = 340;
            ball.x = 300;
        } else if (bits16(ball.y) <= 20) {
            b(tube_stage) = 0;
            tubes(false);
            physics.set_sensor_lockout(10);
            if (b(tube_exit) == 4) {
                come_out(300, 36, -300, -100);
            } else {
                come_out(256, 80, -150, -150);
            }
        }
    }
    physics.set_ball(0, ball);
}

// cs:397A.
void Ep8Rules::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    switch (mode_second()) {
        case ModeTick::none:
            break;
        case ModeTick::over:
            w(at_.mode) = 0;
            break;
        case ModeTick::second:
            digits(seconds_text, w(at_.mode_seconds));
            b(seconds_text + 2U) = 0;
            message(w(mode_texts + 2U * w(at_.mode)), 1, 0x0140);
            line(seconds_text, font8, 0x12c3);
            break;
    }
}

// cs:1095..10A7: a target only exists while its lamp shows the first picture.
void Ep8Rules::draw_targets(ClassicPhysics& physics) {
    for (std::uint32_t slot = 0; slot < lamp_count(); ++slot) {
        const std::uint32_t record = target_records + 8U * slot;
        const auto wanted = static_cast<std::uint8_t>(b(at_.lamps + 1U + slot) & 1U);
        if (b(record + 8U) == wanted) {
            continue;
        }
        b(record + 8U) = wanted;
        const std::uint32_t shape = w(target_shapes + 2U * std::min<std::uint32_t>(w(record + 6U), 5));
        const std::size_t origin = w(record + 4U) * std::size_t{320} + w(record + 2U);
        for (std::uint32_t index = 0; index < w(shape); ++index) {
            const std::size_t pixel = origin + w(shape + 2U + 2U * index);
            if (pixel < physics.collision_buffer().size()) {
                physics.write_collision_pixel(pixel, wanted != 0 ? b(record + 9U) : std::uint8_t{0});
            }
        }
    }
}

void Ep8Rules::before_gravity(ClassicPhysics& physics) {
    draw_targets(physics);
    TableRules::before_gravity(physics);
}

void Ep8Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    message(0x0583, 1, 0x1400); // ENIGMA
    b(launch_guard) = 150;
}

// cs:0A49..0A8A. The ball that locks itself falls out this way too, but costs nothing.
void Ep8Rules::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    static_cast<void>(slot);
    if (b(ball_locked) == 1) {
        b(ball_locked) = 0;
        tubes(false);
        return;
    }
    physics.set_serve_delay(physics.data().plunger.launch_delay);
    if (b(mode_running) == 1) {
        b(mode_running) = 0;
        clear_mode();
    }
}

void Ep8Rules::serve_delay(ClassicPhysics& physics, const std::uint8_t remaining) {
    if (remaining == 1) { // No sound before.
        TableRules::serve_delay(physics, remaining);
    }
}

// cs:3276..3612. No bonus. A tilt lasts when the ball did not count.
void Ep8Rules::ball_end(ClassicPhysics& physics) {
    if (!running()) {
        return;
    }
    b(magnet) = 0;
    lamp(43, 2);
    tubes(false);
    if (b(launch_guard) != 0 && d(at_.score) == d(at_.ball_start_score)) {
        message(at_.try_again);
        load_ring();
        return;
    }
    if (b(locked_balls) != 0) {
        b(locked_balls) -= 1U;
        message(0x05ae, 0, 0x6400);
        line(0x05c6, font5, 0x7d58);
    } else {
        for (const std::size_t slot : {0U, 1U}) {
            auto ball = physics.balls()[slot];
            ball.layer = 0;
            physics.set_ball(slot, ball);
        }
        if (!next_player()) {
            end_screens();
            return;
        }
    }
    physics.set_tilted(false);
    start_ball(physics);
    if (options().players != 1) {
        show_scores(false);
    }
    load_ring();
}

// cs:19BE..1B4B.
void Ep8Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    static_cast<void>(ball_index);
    b(at_.score_dirty) = 1;
    sound(0);
    if (w(level) == 2) {
        physics.set_kick_strength(2);
        target_bank(static_cast<std::uint8_t>(contact - 0xebU));
        return;
    }
    add_score(100000);
    unsigned target = contact - 0xc9U;
    if (target >= 37) {
        ++target;
        if (target == 39) {
            target = 40;
            add_score(100000);
        }
    }
    lamp(target - 1U, 2);
}

void Ep8Rules::target_bank(const std::uint8_t target) {
    lamp(29U + target, 2);
    b(bank + target) = 1;
    add_score(200000);
    const auto first = ds().begin() + bank;
    if (std::any_of(first, first + 5, [](const std::uint8_t state) { return state == 0; })) {
        return;
    }
    std::fill_n(first, 5, std::uint8_t{0});
    add_score(1000000);
    w(banks_down) += 1;
    lamps({29, 30, 31, 32, 33}, 1);
    if (w(banks_down) == 1) {
        lamps({12, 18}, 1);
        message(0x0462, 8, text_row);
    } else if (w(banks_down) == 2) {
        lamps({26, 48}, 1);
        message(0x0462, 8, text_row);
    } else if (w(banks_down) == 3) {
        lamps({43, 16}, 1);
        b(magnet) = 1;
        w(banks_down) = 10;
        message(0x0476, 8, text_row);
        b(third_step) = 0;
    }
}

// cs:1F9F. Only a ramp takes a tilted ball; nothing works on the upper level.
bool Ep8Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    if (value >= 0xaa && ball.layer != 1 && (!ball.tilted || value == 0xe2)) {
        switch (value) {
            case 0xe1: path(ball); break;
            case 0xe2: ramp(ball); break;
            case 0xe3: mine(ball); break;
            case 0xe4: lollipop(ball); break;
            case 0xe5: // cs:2A47.
                if (w(level) != 2 && w(level) != 3) {
                    ball.lockout = 15;
                    break;
                }
                lamps({48, 40}, 2);
                message(0x02df, 0x0101, text_row);
                award(5000000);
                ball.lockout = 5;
                sweep(up, 6000, 12);
                break;
            case 0xe6: second_gem(ball); break;
            case 0xe7: spiked_pit(ball); break;
            case 0xe8: spring(ball); break;
            case 0xe9: // cs:2D41.
                if (w(level) == 3) {
                    lamp(14, 2);
                    message(0x04c8, 0x0101, text_row);
                    award(10000000);
                    sweep(down, 12000, 13);
                } else {
                    gem(ball, 8, 49);
                    sweep(down, 8000, 8);
                }
                ball.lockout = 2;
                break;
            case 0xea: hands(ball); break;
            case 0xeb:
            case 0xec:
            case 0xed:
            case 0xee:
            case 0xef: ball.lockout = 15; break;
            default:
                if (value <= 0xc6) {
                    ball.lockout = 1;
                }
                break;
        }
    }
    if (b(gems) == 15) { // cs:3006, after every sensor.
        message(0x03ba, 8, text_row);
        b(gems) = 0;
        lamp(15, 1);
    }
    return true;
}

// cs:2ADF, cs:2D41, cs:2E32: one of the four gems of the fourth level.
void Ep8Rules::gem(SensorContext& ball, const std::uint8_t bit, const std::uint8_t slot) {
    b(gems) |= bit;
    lamp(slot, 2);
    message(0x0565, 1, text_row);
    award(5000000);
    ball.lockout = 2;
}

// cs:21AA..28C1: the lit target that leads through the levels.
void Ep8Rules::path(SensorContext& ball) {
    ball.lockout = 5;
    switch (w(level)) {
        case 1: first_level(ball); break;
        case 2:
            lamp(18, 2);
            message(0x04fd, 0x010b, text_row);
            award(3000000);
            sweep(up, 11000, 9);
            break;
        case 3: third_level(ball); break;
        case 4: fourth_level(ball); break;
        case 5: fifth_level(ball); break;
        default: break;
    }
}

void Ep8Rules::first_level(SensorContext& ball) {
    switch (b(path_step)) {
        case 0:
            set_lamps({{2, 2}, {17, 1}});
            b(path_step) = 1;
            message(0x033c, 0x0109, text_row);
            break;
        case 1:
            set_lamps({{17, 2}, {41, 1}, {27, 1}});
            b(path_step) = 2;
            message(0x033c, 0x0109, text_row);
            break;
        case 2:
            set_lamps({{41, 2}, {27, 2}, {57, 1}, {19, 1}});
            ball.lockout = 1;
            b(path_step) = 3;
            message(0x0344, 11, text_row);
            break;
        case 3:
            lamp(19, 2);
            if (bits16(ball.y) < 200) {
                message(0x032b, 0x0108, text_row);
                award(1000000);
                sweep(down, 12000, 7);
                return;
            }
            lamp(57, 2);
            lamps({29, 30, 31, 32, 33, 52}, 1);
            lamps({51, 34, 35, 37, 39}, 2);
            b(path_step) = 100;
            w(level) = 2;
            b(ring_frames) = 3;
            message(0x0517, 0x0101, text_row);
            load_ring();
            award(3000000);
            sweep(up, 8000, 2, 5);
            return;
        default:
            return;
    }
    award(60000);
    sweep(up, 8000, 7, 5);
}

void Ep8Rules::third_level(SensorContext& ball) {
    b(third_step) += 1U;
    std::uint16_t text = 0x0491; // SHOOT NEXT TARGET
    switch (b(third_step)) {
        case 1: set_lamps({{3, 2}, {4, 1}, {44, 1}}); break;
        case 2: set_lamps({{4, 2}, {5, 1}, {44, 2}, {23, 1}, {40, 1}, {0, 1}}); break;
        case 3: set_lamps({{5, 2}, {6, 1}, {23, 2}, {27, 1}, {48, 1}, {0, 2}}); break;
        case 4: set_lamps({{6, 2}, {7, 1}, {27, 2}}); break;
        case 5: set_lamps({{7, 2}, {8, 1}, {40, 1}, {23, 1}, {13, 1}}); break;
        case 6: set_lamps({{8, 2}, {9, 1}, {23, 2}, {14, 1}}); break;
        case 7: set_lamps({{9, 2}, {10, 1}, {11, 1}, {13, 2}}); break;
        case 8:
            set_lamps({{10, 2}, {21, 1}, {20, 1}, {28, 1}, {29, 1}});
            text = 0x0476;
            break;
        case 9:
            lamps({28, 29, 40, 11, 2, 20, 14, 13, 48, 23, 53}, 2);
            w(level) = 4;
            b(ring_frames) = 1;
            message(0x0539, 9, text_row);
            load_ring();
            ball.lockout = 20;
            lamps({54, 49, 43, 22, 21, 16}, 1);
            b(magnet) = 1;
            sweep(up, 7000, 10);
            return;
        default:
            return;
    }
    message(text, 9, text_row);
    ball.lockout = 2;
    sound(10);
}

void Ep8Rules::fourth_level(SensorContext& ball) {
    if (b(fourth_step) >= 10) {
        b(gems) |= 2U;
        lamp(21, 2);
        message(0x0565, 1, text_row);
        sweep(up, 11000, 5);
        return;
    }
    b(fourth_step) += 1U;
    switch (b(fourth_step)) {
        case 1: set_lamps({{24, 2}, {25, 1}}); break;
        case 2: set_lamps({{25, 2}, {38, 1}}); break;
        case 3: set_lamps({{38, 2}, {42, 1}}); break;
        default: return;
    }
    message(b(fourth_step) == 3 ? 0x03de : 0x03ca, 1, text_row);
    award(3000000);
    ball.lockout = 2;
    sweep(up, 6000, 3);
}

void Ep8Rules::fifth_level(SensorContext& ball) {
    b(fifth_step) += 1U;
    std::uint16_t rate = 6000;
    switch (b(fifth_step)) {
        case 1:
            set_lamps({{2, 2}, {17, 1}});
            rate = 9000;
            break;
        case 2: set_lamps({{17, 2}, {41, 1}}); break;
        case 3:
            set_lamps({{41, 2}, {2, 1}});
            b(fifth_step) = 0;
            break;
        default:
            b(fifth_step) = 0;
            return;
    }
    award(1000000);
    ball.lockout = 2;
    sweep(up, rate, 1);
}

// cs:28C4..29C2. The entrances above, and a way down that only starts the trip.
void Ep8Rules::ramp(SensorContext& ball) {
    b(tube_timer) = 10;
    if (bits16(ball.y) > 150) {
        ball.lockout = 15;
        return;
    }
    if (bits16(ball.x) >= 290) {
        b(tube_timer) = 1;
    }
    ball.lockout = 6;
    struct Ramp {
        std::uint8_t exit;
        std::uint32_t points;
        std::uint16_t text;
    };
    const bool right = bits16(ball.x) > 205;
    const bool lower = bits16(ball.y) > (right ? 50 : 41);
    const Ramp& entrance = std::array<Ramp, 4>{{
        {1, 50000, 0x0300},
        {2, 100000, 0x030b},
        {3, 150000, 0x0315},
        {4, 200000, 0x0320},
    }}[(right ? 2U : 0U) + (lower ? 1U : 0U)];
    b(tube_exit) = entrance.exit;
    const auto times = static_cast<std::uint16_t>(2U * w(level) - 1U);
    d(ramp_value) = entrance.points * times;
    if (w(message_counter) == 0) {
        message(entrance.text, 5, 0x2580);
        number(d(ramp_value), 5);
        line(at_.number, font5, 0x39c2);
    }
    award(d(ramp_value));
}

// cs:208D..21A7. A mine sinks the ball; at the second level it is a lock.
void Ep8Rules::mine(SensorContext& ball) {
    if (w(level) == 1 || w(level) == 3) {
        lamps({27, 28, 44, 45}, 2);
        message(0x054a, 3, 0x1900);
        hold(ball);
        ball.lockout = 10;
        tubes(true);
        sweep(down, 18000, 5);
        return;
    }
    if (w(level) != 2) {
        ball.lockout = 5;
        return;
    }
    if (b(lock_timer) == 0) {
        sound(11);
        b(lock_timer) = 70;
        lamp(58, 1);
    }
    while (--b(lock_timer) == 65) {
        message(0x05a2, 0x0101, 0x6400);
        sweep(down, 19000, 8);
    }
    if (b(lock_timer) != 0) {
        hold(ball);
        return;
    }
    ball.writeback = 1;
    lamps({12, 58}, 2);
    b(locked_balls) += 1U;
    b(ball_locked) = 1;
    tubes(true);
    ball.lockout = 15;
}

// cs:29C5.
void Ep8Rules::lollipop(SensorContext& ball) {
    ball.lockout = 5;
    if (w(level) == 2) {
        lamp(26, 2);
        message(0x050a, 0x0101, text_row);
        award(2000000);
        sweep(up, 9000, 13);
        return;
    }
    message(0x0612, 11, text_row); // GRAVITY INCREASED, for the rest of the game.
    w(gravity) += 1;
    auto parameters = ball.physics->parameters();
    parameters[9] = wrap_add16(parameters[9], 1);
    ball.physics->set_parameters(parameters);
    lamp(0, 2);
    sweep(down, 9000, 2);
}

// cs:2AA8.
void Ep8Rules::second_gem(SensorContext& ball) {
    if (w(level) != 2) {
        gem(ball, 1, 16);
        sweep(up, 10000, 13);
        return;
    }
    lamps({26, 48, 16, 43, 29, 30, 31, 32, 33, 18, 12}, 2);
    b(magnet) = 0;
    w(level) = 3;
    b(ring_frames) = 2;
    message(0x0528, 0x0101, text_row);
    load_ring();
    award(10000000);
    ball.lockout = 15;
    set_lamps({{52, 2}, {53, 1}, {3, 1}});
    sweep(down, 10000, 1);
}

// cs:2B9D.
void Ep8Rules::spiked_pit(SensorContext& ball) {
    if (b(pit_timer) == 0) {
        sound(13);
        b(pit_timer) = 70;
        lamp(59, 1);
    }
    while (--b(pit_timer) == 65) {
        message(0x058a, 1, text_row);
        sweep(down, 12000, 7, 8);
    }
    if (b(pit_timer) != 0) {
        hold(ball);
        return;
    }
    ball.writeback = 1;
    lamps({23, 59}, 2);
    tubes(true);
    ball.lockout = 25;
}

// cs:2C38. The bear at the fourth level, a spring at the third.
void Ep8Rules::spring(SensorContext& ball) {
    if (w(level) != 3) {
        message(0x04b1, 1, text_row);
        award(15000000);
        ball.lockout = 2;
        lamp(15, 2);
        b(magnet) = 2;
        set_lamps({{43, 2}, {24, 1}});
        b(fourth_step) = 0;
        sweep(down, 8000, 12);
        return;
    }
    if (ball.vy > 10) {
        ball.lockout = 15;
        return;
    }
    if (b(spring_timer) == 0) {
        sound(6);
        b(spring_timer) = 40;
        lamp(55, 1);
    }
    while (--b(spring_timer) == 35) {
        message(0x03ef, 0x0101, text_row);
        award(15000000);
    }
    if (b(spring_timer) != 0) {
        hold(ball);
        return;
    }
    ball.writeback = 1;
    ball.x = 297;
    ball.y = 85;
    ball.vx = 100;
    ball.vy = 400;
    sound(6);
    lamps({13, 55}, 2);
    ball.lockout = 15;
}

// cs:2DDA.
void Ep8Rules::hands(SensorContext& ball) {
    if (w(level) != 3) {
        if (bits16(ball.y) >= 250) {
            enigma(ball);
        } else {
            gem(ball, 4, 22);
            sweep(up, 5000, 3);
        }
        return;
    }
    ball.lockout = 2;
    if (bits16(ball.x) >= 160) {
        lamp(11, 2);
        message(0x03fc, 0x0101, text_row);
        award(12000000);
        sweep(up, 10000, 7, 15);
    } else {
        lamp(20, 2);
        message(0x0574, 0x0101, text_row); // It says 12M.
        award(20000000);
        sweep(down, 9000, 6);
    }
}

// cs:2EA4..2F24, more than eight seconds.
void Ep8Rules::enigma(SensorContext& ball) {
    if (w(enigma_timer) == 0) {
        sound(11);
        w(enigma_timer) = 500;
        lamp(56, 1);
    }
    for (bool again = true; again;) {
        w(enigma_timer) -= 1;
        switch (w(enigma_timer)) {
            case 490:
                shown().centre_shown = true;
                message(0x040b, 0, text_row);
                sweep(up, 4000, 8, 12);
                break;
            case 320:
                message(0x041f, 0, text_row);
                award(100000000);
                break;
            case 150: message(0x043b, 0, text_row); break;
            default: again = false; break;
        }
    }
    if (w(enigma_timer) != 0) {
        hold(ball);
        return;
    }
    ball.writeback = 1;
    ball.x = 58;
    ball.y = 271;
    ball.vx = 0;
    ball.vy = 50;
    sound(11);
    lamp(42, 2);
    ball.lockout = 25;
    shown().centre_shown = false;
    w(level) = 5;
    lamps({2, 50}, 1);
}

} // namespace epic::game
