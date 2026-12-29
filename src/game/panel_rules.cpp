#include "game/panel_rules.h"

#include "core/mz_image.h"
#include "engine/physics_data.h"
#include "game/classic_physics.h"

#include <algorithm>
#include <bit>

namespace epic::game {
namespace {

constexpr std::uint8_t text_red = 0xff;
constexpr std::uint8_t intro_passes = 34;
constexpr std::uint16_t scores_period = 200; // Frames for each player.

} // namespace

PanelRules::PanelRules(const PanelLayout& layout, const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(layout, data, executable), panel_(layout) {
    dots_data_.common = dmd_data();
    const auto word = [&executable](const std::uint16_t segment, const unsigned address) {
        const auto bytes = executable.bytes(segment, static_cast<std::uint16_t>(address), 2);
        return static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[0]) |
                                          (std::to_integer<unsigned>(bytes[1]) << 8U));
    };
    // The stairs of effect 4 come just before the table of effect 5.
    for (std::size_t index = 0; index < dots_data_.stairs.size(); ++index) {
        dots_data_.stairs[index] = std::bit_cast<std::int16_t>(
            word(executable.data_segment(), layout.sway - 18U + 2U * static_cast<std::uint32_t>(index)));
    }
    const auto code = executable.entry_cs();
    const auto objects = word(code, layout.font_segment_code + 1U);
    const auto glyphs = executable.bytes(objects, word(code, layout.font4_code + 2U), dots_data_.font4.size());
    std::transform(glyphs.begin(), glyphs.end(), dots_data_.font4.begin(),
                   [](const std::byte value) { return std::to_integer<std::uint8_t>(value); });
    memory_reset();
}

void PanelRules::hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
}

void PanelRules::send(SensorContext& ball, const std::int16_t x, const std::int16_t y, const std::int16_t vx,
                      const std::int16_t vy) noexcept {
    ball.writeback = 1;
    ball.x = x;
    ball.y = y;
    ball.vx = vx;
    ball.vy = vy;
}

bool PanelRules::hole_gives(SensorContext& ball, const std::uint16_t timer, const int lit,
                            const bool to_lower_layer) {
    if (b(timer) == 0) {
        if (to_lower_layer) {
            ball.layer = 0;
        }
        sound(11);
        b(timer) = 90;
        if (lit != no_lamp) {
            lamp(static_cast<std::size_t>(lit), 1);
        }
    }
    b(timer) -= 1U;
    if (b(timer) != 85) {
        return false;
    }
    b(timer) -= 1U; // The original comes back to its own start.
    return true;
}

bool PanelRules::hole_empties(SensorContext& ball, const std::uint16_t timer) {
    if (b(timer) == 0) {
        sound(11);
        return true;
    }
    hold(ball);
    ball.lockout = 1;
    return false;
}

void PanelRules::one_way_wall(SensorContext& ball) noexcept {
    const bool left = ball.x <= 150;
    if (left ? ball.vx <= 0 : ball.vx >= 0) {
        ball.writeback = 1;
        ball.vx = wrap_neg16(ball.vx);
        ball.x = wrap_add16(ball.x, left ? 3 : -3);
    }
    ball.lockout = 2;
}

void PanelRules::climb(SensorContext& ball) noexcept {
    ball.layer = 1;
    ball.physics->set_extra_gravity(20);
    ball.lockout = 1;
}

void PanelRules::come_down(SensorContext& ball) noexcept {
    if (ball.layer != 1) {
        return;
    }
    ball.layer = 0;
    ball.physics->set_extra_gravity(0);
    ball.lockout = 1;
    if (bits16(ball.y) >= 200) {
        hold(ball);
    }
}

bool PanelRules::lane_completes(SensorContext& ball) {
    const auto x = bits16(ball.x);
    std::uint8_t lane = 0;
    while (lane < 3 && x >= bits16(panel_.lane_edges[lane])) {
        ++lane;
    }
    lamp(lane + 2U, 1);
    const std::uint32_t lanes = panel_.lanes;
    if (b(lanes + lane) == 1) {
        ball.lockout = 15;
        return false;
    }
    sound(panel_.lane_sound);
    b(lanes + lane) = 1;
    award(10000);
    ball.lockout = 10;
    for (std::uint32_t index = 0; index < 4; ++index) {
        if (b(lanes + index) == 2) {
            return false;
        }
    }
    std::fill_n(ds().begin() + lanes, 4, std::uint8_t{2});
    lamps({2, 3, 4, 5}, 2);
    award(20000);
    return true;
}

void PanelRules::flippers_pressed() {
    const std::uint32_t lanes = panel_.lanes;
    std::rotate(ds().begin() + lanes, ds().begin() + lanes + 1, ds().begin() + lanes + 4);
    for (std::uint8_t lane = 0; lane < 4; ++lane) {
        lamp(lane + 2U, b(lanes + lane));
    }
}

void PanelRules::flash_bumper(const std::uint8_t bumper) {
    lamp(bumper + 26U, 1);
    b(std::uint32_t{panel_.bumper_lamps} + bumper) = static_cast<std::uint8_t>(bumper + 27U);
    b(panel_.bumper_lamps + 4U + bumper) = 4;
}

// EP11 cs:1107..1176.
void PanelRules::before_scan(ClassicPhysics& physics) {
    static_cast<void>(physics);
    for (std::uint32_t index = 0; index < 3; ++index) {
        const std::uint32_t entry = panel_.bumper_lamps + index;
        if (b(entry) == 0) {
            continue;
        }
        if (b(entry + 4U) != 0) {
            b(entry + 4U) -= 1U;
            continue;
        }
        lamp(b(entry) - 1U, 2);
        b(index == 2 ? entry - 1U : entry) = 0; // EP11 cs:116A, a bug: the third forgets the second.
    }
}

void PanelRules::release_ball(ClassicPhysics& physics, const std::size_t slot, const std::int16_t x,
                              const std::int16_t y, const std::int16_t vy) {
    auto released = physics.balls()[slot];
    if (released.active == 1) {
        return;
    }
    released.active = 1;
    released.x = x;
    released.y = y;
    released.vx = 0;
    released.vy = vy;
    physics.set_ball(slot, released);
}

void PanelRules::echo_sweep(const std::uint16_t rate, const std::uint16_t sound, const std::uint16_t echo) noexcept {
    sweep(down_echo, rate, sound);
    w(at_.sweeps[down_echo].echo_sound) = echo;
}

bool PanelRules::count_down(const std::uint16_t timer) noexcept {
    if (w(timer) == 0) {
        return false;
    }
    w(timer) -= 1;
    return w(timer) == 0;
}

void PanelRules::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    static_cast<void>(physics);
    static_cast<void>(slot);
    if (b(panel_.extra_balls) == 0) {
        return;
    }
    b(panel_.extra_balls) -= 1U;
    if (b(panel_.extra_balls) == 0) {
        lamp(0, 2);
        w(panel_.jackpot) = 0;
    }
}

void PanelRules::ball_ended(ClassicPhysics& physics) {
    static_cast<void>(physics);
    w(panel_.jackpot) = 0;
    lamp(0, 2);
    b(panel_.extra_balls) = 0;
}

void PanelRules::tilt_penalty() { b(panel_.extra_ball) = 0; }

void PanelRules::memory_reset() {
    dots_ = PanelDmd(dots_data_);
    drawn_ = false;
    tilted_ = false;
    question_ = false;
    end_ = End::none;
    end_frames_ = 0;
}

bool PanelRules::start_text(const std::uint16_t text, const std::uint16_t ax, const std::uint16_t di) {
    PanelDmd::State state{b(at_.effect), w(at_.effect + 1U), w(at_.effect + 3U), b(at_.effect + 5U)};
    const auto refusal = dots_.start(string_at(text), ax, di, b(panel_.dot_color), state);
    w(panel_.panel_age) = 0; // Even when the text does not fit.
    if (refusal == PanelDmd::Refusal::none) {
        b(at_.effect) = state.effect;
        w(at_.effect + 1U) = state.step;
        w(at_.effect + 3U) = state.counter;
    } else if (refusal != PanelDmd::Refusal::too_wide) {
        log_unsupported(at_.name, text, static_cast<std::uint32_t>(refusal));
    }
    return refusal == PanelDmd::Refusal::none;
}

void PanelRules::append_text(const std::uint16_t text, const std::uint16_t routine, const std::uint16_t di) {
    const auto font = routine == font8 ? PanelFont::large : routine == font4 ? PanelFont::small : PanelFont::medium;
    const auto refusal = dots_.append(string_at(text), font, di, b(panel_.dot_color));
    if (refusal != PanelDmd::Refusal::none) {
        log_unsupported(at_.name, text, static_cast<std::uint32_t>(refusal));
    }
}

void PanelRules::message(const std::uint16_t text, const std::uint16_t ax, const std::uint16_t di) {
    message_called();
    log_message(at_.name, text, ax);
    if (start_text(text, ax, di)) {
        describe_message(text, ax, di, string_at(text));
        message_accepted();
    }
}

void PanelRules::message(const std::uint8_t color, const std::uint16_t text, const std::uint16_t ax,
                         const std::uint16_t di) {
    b(panel_.dot_color) = color;
    message(text, ax, di);
    b(panel_.dot_color) = text_red;
}

void PanelRules::line(const std::uint16_t text, const std::uint16_t routine, const std::uint16_t di) {
    append_text(text, routine, di);
    describe_line(text, routine, di, string_at(text));
}

// cs:3F8C. A running message is never interrupted by the score.
void PanelRules::refresh_score(const std::uint32_t value) {
    ++score_refreshes_;
    emit(RuleEventKind::score_refresh, at_.name, value, static_cast<std::uint32_t>(score_refreshes_));
    if (!options().demo && w(panel_.panel_age) != 0) {
        redraw_panel(tilted_);
    }
}

// cs:34D4 and cs:357E: ten characters, the number at the right; "P2" is written over the
// place of the two first ones when a player is named.
void PanelRules::score_text(std::uint32_t value, const std::uint8_t player) {
    const std::uint32_t buffer = panel_.score_text;
    std::fill_n(ds().begin() + buffer, 10, std::uint8_t{' '});
    b(buffer + 10U) = 0;
    b(buffer + 11U) = 0;
    std::uint32_t place = 9;
    std::uint32_t power = 1000000000U;
    std::uint32_t digit = 0;
    bool started = false;
    const auto name = [&](const std::uint32_t at) {
        if (player != 0) {
            b(buffer + at - 2U) = static_cast<std::uint8_t>('0' + player);
            b(buffer + at - 3U) = 'P';
        }
    };
    for (; place != 0; --place, power /= 10U) {
        digit = value / power;
        value %= power;
        const std::uint32_t at = 10U - place;
        if (!started && digit == 0) {
            continue;
        }
        if (!std::exchange(started, true)) {
            name(at);
        }
        b(buffer + at) = static_cast<std::uint8_t>('0' + digit);
    }
    if (!started) {
        name(10);
    }
    b(buffer + 10U) = static_cast<std::uint8_t>('0' + value);
    b(buffer + 12U) = 0;
}

// cs:340F.
void PanelRules::redraw_panel(const bool tilted) {
    if (options().demo) {
        message(at_.demo_text);
    } else if (tilted) {
        w(at_.mode) = 0; // The last picture stays.
    } else {
        presentation_.message.reset();
        presentation_.texts.clear();
        b(at_.panel_ball_digit) = static_cast<std::uint8_t>('0' + std::min<unsigned>(b(at_.ball), 9));
        b(at_.panel_player_digit) = static_cast<std::uint8_t>('0' + b(at_.player));
        b(panel_.dot_color) = panel_.ball_line_color;
        start_text(panel_.ball_line.text, panel_.ball_line.ax, panel_.ball_line.di);
        b(panel_.dot_color) = text_red;
        score_text(d(at_.score), 0);
        append_text(panel_.score_text, font8, panel_.score_di);
        b(panel_.dot_color) = panel_.others_color;
        std::uint16_t di = panel_.others_di;
        for (std::uint8_t player = 1; player <= std::min<std::uint8_t>(b(at_.player + 1U), 4); ++player) {
            if (player == b(at_.player)) {
                continue;
            }
            score_text(player_score(player - 1U), player);
            append_text(static_cast<std::uint16_t>(panel_.score_text - 4U), font4, di);
            di = static_cast<std::uint16_t>(di + panel_.others_step);
        }
    }
    w(panel_.panel_age) = 1;
    b(panel_.dot_color) = text_red;
}

void PanelRules::publish_dmd() {
    auto& shown = presentation_.dot_panel;
    if (!shown) {
        shown.emplace();
    }
    shown->first_row = panel_.first_row;
    shown->ground = panel_.ground;
    shown->visible = drawn_;
    if (drawn_) {
        dots_.plot(shown->dots, shown->colors);
    }
    shown->red = dots_.red();
}

// cs:38E6. Two frames are enough to draw the panel itself.
void PanelRules::render_message(const ClassicPhysics& physics) {
    ++presentation_.message_render_frames;
    if (w(at_.effect + 3U) != 0) {
        PanelDmd::State state{b(at_.effect), w(at_.effect + 1U), w(at_.effect + 3U), b(at_.effect + 5U)};
        const auto tick = dots_.move(state, w(panel_.marquee_frames));
        w(at_.effect + 1U) = state.step;
        w(at_.effect + 3U) = state.counter;
        b(at_.effect + 5U) = state.fade;
        if (tick.sound_ax) {
            play(*tick.sound_ax, physics);
        }
        if (w(panel_.panel_age) <= 2) {
            if (tick.expired) {
                w(at_.effect + 3U) = 0;
                presentation_.message.reset();
                presentation_.texts.clear();
                redraw_panel(physics.tilted());
                presentation_.dot_panel->red = dots_.red();
            } else {
                drawn_ = true;
                publish_dmd();
            }
        }
    }
    if (w(panel_.panel_age) != 0) {
        w(panel_.panel_age) += 1;
    }
}

void PanelRules::dim_text() { dots_.release_red(); } // Then the palette's own colour darkens.

void PanelRules::open_pause() {
    message(panel_.pause);
    ++presentation_.message_render_frames;
    drawn_ = true;
    publish_dmd();
}

// cs:14D9 and cs:0E1D: the counter is the last one, then two frames.
void PanelRules::close_question(const ClassicPhysics& physics, const unsigned frame) {
    if (frame == 1) {
        w(at_.effect + 3U) = 0xffff;
    } else if (frame == 2) {
        question_ = false;
        publish_view();
    }
    if (frame <= 2) {
        render_message(physics);
    }
}

void PanelRules::publish_view() {
    TableRules::publish_view();
    if (question_ || end_ != End::none) {
        presentation_.view->split_line = at_.split_shown;
    }
}

void PanelRules::frame_keys(ClassicPhysics& physics, const FramePoint point) {
    TableRules::frame_keys(physics, point);
    if (interruption_ == Interruption::quit || interruption_ == Interruption::tracking) {
        question_ = true;
        publish_view();
    }
}

// cs:04F1.
void PanelRules::begin_play() {
    if (!options().demo) {
        message(panel_.prompt_color, at_.prompt.text, at_.prompt.ax, at_.prompt.di);
    }
    w(at_.effect + 3U) = at_.prompt_counter; // Also of what the demo shows.
    play_began();
}

// cs:046C..04E8: the table comes out of the dark while the view goes down one row a frame.
void PanelRules::intro_frame(ClassicPhysics& physics) {
    ++view_scroll_;
    auto& passes = presentation_.palette_rise_passes;
    presentation_.palette_rise_shift = 4;
    if (!passes || *passes < intro_passes) {
        passes = static_cast<std::uint8_t>(passes.value_or(std::uint8_t{0}) + 1U);
        dots_.release_red();
        presentation_.palette_colors.clear();
    }
    render_message(physics);
    publish_dmd();
    update_lamps(at_.attract_lamps);
    sounds(physics);
    physics.flipper_update();
    if (view_scroll_ + 1U == w(at_.scroll)) {
        interruption_ = Interruption::none;
        interruption_frames_ = 0;
        begin_play();
    }
    publish_view();
}

void PanelRules::tilt_started() {
    TableRules::tilt_started();
    tilted_ = true;
}

// cs:050E, the head of the loop.
void PanelRules::frame_start(ClassicPhysics& physics) {
    TableRules::frame_start(physics);
    tilted_ = physics.tilted();
    if (!running() || simulation_paused()) {
        return;
    }
    if (b(panel_.bonus_running) != 0) {
        w(panel_.bonus_clock) += 1;
        bonus_step();
    } else if (b(panel_.last_ball_over) == 1) {
        end_game();
    }
}

// cs:0BC2: once the last ball is over, pulling the plunger skips the rest of the bonus.
void PanelRules::before_plunger(ClassicPhysics& physics) {
    TableRules::before_plunger(physics);
    const auto input = physics.input();
    const auto& ball = physics.balls()[0];
    const auto& lane = physics.data().plunger;
    if (b(panel_.last_ball_over) == 1 && running() && ball.active != 0 && ball.layer == 0 &&
        bits16(ball.x) >= lane.lane_minimum_x && bits16(ball.y) >= lane.lane_minimum_y && physics.serve_delay() == 0 &&
        !input.view_up && !input.view_down &&
        (input.contains(InputBit::plunger) || input.contains(InputBit::space)) &&
        physics.plunger_charge() < lane.maximum) {
        b(panel_.bonus_running) = 0;
        end_game();
    }
}

// cs:0BE1..0CAC. The panel takes the place of the table's name at once.
void PanelRules::plunger_released(ClassicPhysics& physics) {
    w(at_.manual_scroll) = 0;
    w(at_.hint) = 0;
    message(panel_.table_name);
    sound(6);
    redraw_panel(physics.tilted());
    left_lane(physics);
    if (panel_.grace != 0) {
        w(panel_.grace) = panel_.grace_frames;
    }
    if (panel_hidden_by_player_ && panel_wanted_) {
        panel_motion_ = 1;
        split_line_ = static_cast<std::uint16_t>(at_.split_shown - 4U);
        panel_wanted_ = false;
    }
    if (b(panel_.bonus_running) == 1) {
        w(at_.bonus_multiplier) = 1;
        end_bonus();
        bonus_skipped();
    }
}

void PanelRules::end_bonus() {
    clear_bonus_counts();
    bonus_over();
    b(panel_.bonus_running) = 0;
}

// cs:4070. One line at a time, each called for when the clock reaches its turn.
void PanelRules::bonus_step() {
    const std::uint16_t clock = w(panel_.bonus_clock);
    std::uint16_t due = 0;
    d(at_.bonus_total) = 0;
    if (clock == 2) {
        message(at_.bonus_title);
    }
    for (const auto& item : at_.bonus_lines) {
        if (w(item.count) == 0) {
            continue;
        }
        due += 130;
        if (w(item.count) > 99) {
            w(item.count) = 99;
        }
        digits(item.digits, w(item.count));
        if (clock == due) {
            message(item.text, 1, panel_.bonus_line_di);
            w(at_.effect + 3U) = 40;
        }
        d(at_.bonus_total) += w(item.count) * item.points;
    }
    own_bonus_line(clock, due);
    if (d(at_.bonus_total) == 0) {
        if (panel_.no_bonus_clock == 0 || clock == panel_.no_bonus_clock) {
            message(at_.no_bonus); // Again and again until the last wait is over, but for EP9.
        }
    } else {
        if (panel_.two_digit_multiplier) {
            digits(at_.multiplier_digit, static_cast<std::uint16_t>(bonus_factor_shown()));
        } else {
            b(at_.multiplier_digit) = static_cast<std::uint8_t>(bonus_factor_shown() + '0');
        }
        due += 120;
        if (clock == due) {
            message(at_.multiplier_line);
            number(d(at_.bonus_total));
            line(at_.number, font5, at_.bonus_total_di);
        }
    }
    due += 120;
    w(panel_.bonus_due) = due;
    if (clock == due) {
        end_bonus();
    }
}

// cs:2F70. The bonus is paid at once; its lines come later, from frame_start.
void PanelRules::ball_end(ClassicPhysics& physics) {
    if (!running()) {
        return;
    }
    if (panel_hidden_by_player_ && !panel_wanted_) {
        panel_motion_ = 2;
        split_line_ = 0x1e0;
        panel_wanted_ = true;
    }
    ball_ended(physics);
    for (const std::size_t slot : {0U, 1U, 2U}) {
        auto ball = physics.balls()[slot];
        ball.layer = 0;
        physics.set_ball(slot, ball);
    }
    if (physics.tilted()) {
        tilt_penalty();
        clear_bonus_counts();
        physics.set_tilted(false);
        tilted_ = false;
    } else if ((panel_.grace != 0 && w(panel_.grace) != 0) || d(at_.score) == d(at_.ball_start_score)) {
        message(at_.try_again); // The same ball, and nothing counted.
        d(at_.ball_start_score) = d(at_.score);
        ball_started(physics);
        return;
    }
    b(panel_.bonus_running) = 1;
    w(panel_.bonus_clock) = 0;
    bonus_step();
    for (unsigned pass = 0; pass < std::max(bonus_factor(), 1U); ++pass) {
        add_score(d(at_.bonus_total));
    }
    refresh_score();
    if (shoot_again()) {
        // cs:307C, a bug: the font and the effect are what AX happens to hold.
        const std::uint16_t ax = w(panel_.panel_age) != 0 ? std::uint16_t{0} : w(at_.score);
        if (at_.shoot_again.text != 0) {
            message(at_.shoot_again.text, ax, at_.shoot_again.di);
        }
        b(at_.last_player) = b(at_.player);
        w(panel_.bonus_clock) = panel_.shoot_again_clock;
        hold_frames_ = 1;
    } else {
        redraw_panel(false);
        const bool more = next_player();
        b(panel_.last_ball_over) = more ? std::uint8_t{0} : std::uint8_t{1};
        hold_frames_ = more ? 1 : 3;
    }
    interruption_ = Interruption::ball_hold; // Then start_ball.
}

void PanelRules::start_ball(ClassicPhysics& physics) {
    redraw_panel(physics.tilted());
    d(at_.ball_start_score) = d(at_.score);
    ball_started(physics);
}

// cs:31AB. The simulation stops here; see paused_frame.
void PanelRules::end_game() {
    final_screen_ = FinalScreen::game_over;
    end_ = options().demo ? End::fade : End::over_held;
    end_frames_ = 0;
    if (!options().demo) {
        message(at_.game_over);
    }
    publish_view();
}

// cs:3266: each player's score in turn.
void PanelRules::show_final_score() {
    for (std::size_t player = 0; player < player_count(); ++player) {
        if (end_frames_ != (player == 0 ? 3U : scores_period * player)) {
            continue;
        }
        b(panel_.dot_color) = panel_.final_score_color;
        message(at_.player_names[player], panel_.final_name_ax, panel_.final_name_di);
        number(player_score(player));
        line(at_.number, font8, panel_.final_score_di);
        b(panel_.dot_color) = text_red;
    }
    if (++end_frames_ >= scores_period * player_count()) {
        end_frames_ = 0;
    }
}

void PanelRules::paused_frame(ClassicPhysics& physics) {
    if (end_ == End::none) {
        TableRules::paused_frame(physics);
        return;
    }
    const auto input = physics.input();
    const bool held = input.bits != 0 || input.key != InputKey::none;
    const auto enter = [this](const End next) {
        end_ = next;
        end_frames_ = 0;
    };
    if (end_ == End::fade) {
        set_dim(dim_passes_ + 1U); // All but colour 255.
    }
    render_message(physics);
    switch (end_) {
        case End::none:
            break;
        case End::over_held:
            if (!held) {
                enter(End::over);
            }
            break;
        case End::over:
            if (++end_frames_ >= 410) {
                enter(End::scores);
            } else if (held) {
                enter(End::over_key);
            }
            break;
        case End::over_key:
            if (!held) {
                enter(End::scores);
            }
            break;
        case End::scores:
        case End::scores_key:
            show_final_score();
            if (end_ == End::scores && held) {
                end_ = End::scores_key;
            } else if (end_ == End::scores_key && !held) {
                b(at_.effect) = 1; // The last text flies away.
                b(at_.effect + 5U) = 0x3f;
                w(at_.effect + 3U) = 500;
                enter(End::scatter);
            }
            break;
        case End::scatter:
            if (++end_frames_ == 20) {
                enter(End::fade);
            }
            break;
        case End::fade:
            if (++end_frames_ == 18) {
                enter(End::none);
                final_screen_ = FinalScreen::none;
                left_game_ = true; // Back to the menu, as after the quit screen.
                finish_game(physics);
            }
            break;
    }
    sync(physics);
}

} // namespace epic::game
