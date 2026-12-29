#include "game/table_rules.h"

#include "core/mz_image.h"
#include "engine/physics_data.h"
#include "game/classic_physics.h"
#include "game/ep2_rules.h"
#include "game/ep3_rules.h"
#include "game/ep4_rules.h"
#include "game/ep5_rules.h"
#include "game/ep6_rules.h"
#include "game/ep7_rules.h"
#include "game/ep8_rules.h"
#include "game/ep9_rules.h"
#include "game/ep10_rules.h"
#include "game/ep11_rules.h"
#include "game/ep12_rules.h"
#include "game/ep13_rules.h"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string>

namespace epic::game {
namespace {

constexpr std::uint16_t no_sound = 0xffff;
constexpr std::uint16_t default_rate = 0x2af8; // 11,000 Hz.

std::uint8_t to_u8(const std::byte value) { return std::to_integer<std::uint8_t>(value); }

std::uint16_t code_word(const core::MzImage& executable, const std::uint16_t address) {
    const auto bytes = executable.bytes(executable.entry_cs(), address, 2);
    return static_cast<std::uint16_t>(to_u8(bytes[0]) | (to_u8(bytes[1]) << 8U));
}

} // namespace

bool table_rules_available(const int table) noexcept { return table >= 2 && table <= 13; }

bool game_rules_available(const int table) noexcept { return table == 1 || table_rules_available(table); }

std::unique_ptr<TableRules> make_table_rules(const engine::PhysicsData& data, const core::MzImage& executable) {
    switch (data.table) {
        case 2: return std::make_unique<Ep2Rules>(data, executable);
        case 3: return std::make_unique<Ep3Rules>(data, executable);
        case 4: return std::make_unique<Ep4Rules>(data, executable);
        case 5: return std::make_unique<Ep5Rules>(data, executable);
        case 6: return std::make_unique<Ep6Rules>(data, executable);
        case 7: return std::make_unique<Ep7Rules>(data, executable);
        case 8: return std::make_unique<Ep8Rules>(data, executable);
        case 9: return std::make_unique<Ep9Rules>(data, executable);
        case 10: return std::make_unique<Ep10Rules>(data, executable);
        case 11: return std::make_unique<Ep11Rules>(data, executable);
        case 12: return std::make_unique<Ep12Rules>(data, executable);
        case 13: return std::make_unique<Ep13Rules>(data, executable);
        default: return nullptr;
    }
}

TableRules::TableRules(const TableLayout& layout, const engine::PhysicsData& data,
                       const core::MzImage& executable)
    : at_(layout) {
    if (data.table != layout.table) {
        throw std::invalid_argument(std::string(layout.name) + " rules need the data of the same table");
    }
    const auto segment = executable.data_segment();
    const auto bytes = executable.bytes(segment, 0, layout.ds_size);
    // The routines address the whole segment; what follows the initialised part is zero.
    initial_ds_.assign(0x10000U + 4U, 0);
    std::transform(bytes.begin(), bytes.end(), initial_ds_.begin(), to_u8);
    ds_file_offset_ = executable.image_off(segment);

    // mov cl, cs:[bx + order] and, 0x0c bytes later, cmp byte [si], limit.
    const auto code = executable.bytes(executable.entry_cs(), layout.lamp_order_code, 15);
    if (to_u8(code[0]) != 0x2e || to_u8(code[1]) != 0x8a || to_u8(code[2]) != 0x8f ||
        to_u8(code[12]) != 0x80 || to_u8(code[13]) != 0x3c) {
        throw std::runtime_error(std::string(layout.name) + ": the lamp order does not decode");
    }
    const auto order = executable.bytes(executable.entry_cs(),
                                        code_word(executable, static_cast<std::uint16_t>(layout.lamp_order_code + 3U)),
                                        lamp_order_.size());
    std::transform(order.begin(), order.end(), lamp_order_.begin(), to_u8);
    lamp_phase_limit_ = to_u8(code[14]);
    const auto first = initial_ds_.begin() + layout.lamps + 1U;
    const auto last = std::find(first, first + 128, std::uint8_t{0xff});
    lamp_count_ = static_cast<std::size_t>(last - first);
    if (lamp_count_ == 0 || lamp_count_ == 128 || lamp_phase_limit_ == 0) {
        throw std::runtime_error(std::string(layout.name) + ": the lamps do not decode");
    }

    const auto words = [this](const std::uint16_t address, const std::span<std::int16_t> values) {
        for (std::size_t index = 0; index < values.size(); ++index) {
            const auto at = address + index * 2U;
            values[index] = std::bit_cast<std::int16_t>(
                static_cast<std::uint16_t>(initial_ds_[at] | (initial_ds_[at + 1U] << 8U)));
        }
    };
    words(layout.velocity, dmd_data_.velocity);
    words(layout.wave, dmd_data_.wave);
    words(layout.shake, dmd_data_.shake);
    words(layout.sway, dmd_data_.sway);
    dmd_data_.timing = layout.effect_timing;
    dmd_data_.initial_scratch = static_cast<std::uint16_t>(initial_ds_[layout.scratch] |
                                                           (initial_ds_[layout.scratch + 1U] << 8U));
    dmd_data_.initial_fade = initial_ds_[layout.effect + 5U];
    const auto objects = code_word(executable, static_cast<std::uint16_t>(layout.font_segment_code + 1U));
    const auto glyphs = [&](const std::uint16_t address, const std::span<std::uint8_t> output) {
        const auto source = executable.bytes(
            objects, code_word(executable, static_cast<std::uint16_t>(address + 2U)), output.size());
        std::transform(source.begin(), source.end(), output.begin(), to_u8);
    };
    glyphs(layout.font8_code, dmd_data_.font8);
    glyphs(layout.font5_code, dmd_data_.font5);
    if (layout.first_color_lamp != 0) {
        color_shifts_.resize(lamp_count_ - layout.first_color_lamp);
        const auto shifts = executable.bytes(objects, 0, color_shifts_.size() * 4U);
        for (std::size_t index = 0; index < shifts.size(); ++index) {
            color_shifts_[index / 4U][index % 4U] = to_u8(shifts[index]);
        }
    }
    ds_ = initial_ds_;
    dmd_ = Ep1DmdKernel(dmd_data_);
}

void TableRules::set_options(const GameOptions& options) {
    if (options.players == 0 || options.players > 4) {
        throw std::invalid_argument("A table takes one to four players");
    }
    if (options.balls == 0 || options.balls > 9 || options.gravity < -1 || options.gravity > 1) {
        throw std::invalid_argument("A table takes one to nine balls and a gravity change of -1, 0 or 1");
    }
    if (options.demo && options.players != 1) {
        throw std::invalid_argument("The demo has one player");
    }
    options_ = options;
}

void TableRules::reset() {
    RulesRuntime::reset();
    ds_ = initial_ds_;
    memory_reset();
    b(at_.player + 1U) = static_cast<std::uint8_t>(options_.players);
    b(at_.balls) = static_cast<std::uint8_t>(options_.balls);
    dmd_ = Ep1DmdKernel(dmd_data_);
    score_refreshes_ = 0;
    game_over_ = false;
    left_game_ = false;
    flippers_held_ = false;
    sound_on_ = options_.sound;
    music_on_ = options_.music;
    key_delay_ = 20;
    panel_wanted_ = true;
    panel_hidden_by_player_ = false;
    panel_motion_ = 0;
    split_line_ = at_.split_shown;
    demo_hold_ = 0;
    demo_still_ = 0;
    demo_x_.fill(0);
    demo_y_.fill(0);
    demo_flippers_ = 0;
    dim_passes_ = 0;
    view_scroll_ = w(at_.scroll);
    bonus_visible_ = false;
    continue_armed_ = false;
    final_screen_ = FinalScreen::none;
    final_frames_ = 0;
    final_key_ = FinalKey::wait_press;
    interruption_ = Interruption::none;
    interruption_frames_ = 0;
    hold_frames_ = 0;
    resume_point_.reset();
    add_ball_ = false;

    presentation_ = PresentationState{};
    presentation_.player_count = options_.players;
    presentation_.lamp_sprites.assign(lamp_count_, 0);
    presentation_.lamps.assign(lamp_count_, false);
    presentation_.lamp_states.assign(ds_.begin() + at_.lamps + 1, ds_.begin() + at_.lamps + 1 +
                                                                      static_cast<std::ptrdiff_t>(lamp_count_));
    presentation_.lamp_phase = b(at_.lamps);
    publish_dmd();
}

void TableRules::new_game(ClassicPhysics& physics) {
    // reset_to_rest resets these rules too, and leaves the ball where the EXE has it.
    physics.reset_to_rest();
    physics.set_serve_on_empty(false);
    if (options_.gravity != 0) {
        auto parameters = physics.parameters();
        parameters[9] = static_cast<std::int16_t>(parameters[9] + options_.gravity);
        physics.set_parameters(parameters);
    }
    if (!options_.demo) {
        redraw_panel(false);
    }
    if (options_.intro) {
        interruption_ = Interruption::intro_fade;
        view_scroll_ = 0;
        presentation_.palette_rise_passes = std::uint8_t{0};
    } else {
        begin_play();
    }
    publish_view();
    emit(RuleEventKind::new_game, at_.name, options_.balls);
    sync(physics);
}

void TableRules::frame_start(ClassicPhysics& physics) {
    presentation_.audio_events.clear();
    presentation_.lamp_writes.clear();
    if (game_over_ && continue_pressed(physics)) {
        new_game(physics);
    }
    sync(physics);
}

void TableRules::begin_play() {
    if (!options_.demo) {
        message(at_.prompt);
    }
    if (at_.prompt_counter != 1) { // Also of what the demo shows.
        w(at_.effect + 3U) = at_.prompt_counter;
    }
    if (at_.skill_lane != 0) {
        lamp(at_.prompt_lamp, 3);
        w(at_.skill_lane) = 2;
    }
    play_began();
}

void TableRules::show_next_hint() {
    if (at_.hint == 0 || w(at_.hint) == 0 || game_over_ || simulation_paused()) {
        return;
    }
    w(at_.hint + 2U) += 1;
    if (w(at_.hint + 2U) <= at_.hint_frames) {
        return;
    }
    w(at_.hint + 2U) = 0;
    const std::uint16_t entry = w(at_.hint);
    hint_due();
    message(w(at_.hint + 4U + 2U * (entry - 1U)), at_.hint_ax, at_.hint_di);
    const std::uint16_t second = w(at_.hint + 4U + 2U * entry);
    if (b(second) != 0) {
        centred_line(second, at_.hint_second_di);
    }
    w(at_.hint) += 2;
    if (w(at_.hint) > at_.hint_limit) {
        w(at_.hint) = 1;
    }
}

void TableRules::waiting_screens() {
    if (at_.between_balls == 0 || b(at_.between_balls) != 1 || options_.players == 1 || game_over_ || simulation_paused()) {
        return;
    }
    w(at_.scores_clock) += 1;
    if (w(at_.scores_clock) == 300) {
        show_scores(false);
    } else if (w(at_.scores_clock) == 600) {
        w(at_.scores_clock) = 0;
        static_cast<void>(bonus_screen());
    }
}

void TableRules::frame_timers(ClassicPhysics& physics) {
    static_cast<void>(physics);
    show_next_hint();
    waiting_screens();
}

void TableRules::frame_counters(ClassicPhysics& physics) {
    sounds(physics);
    if (at_.lane_rng == 0) {
        return;
    }
    b(at_.lane_rng) = static_cast<std::uint8_t>(b(at_.lane_rng) + 1U);
    if (b(at_.lane_rng) >= 4) {
        b(at_.lane_rng) = 0;
    }
}

void TableRules::mode_timer(ClassicPhysics& physics) { static_cast<void>(physics); }

TableRules::ModeTick TableRules::mode_second() noexcept {
    if (game_over_ || w(at_.mode_seconds) == 0) {
        return ModeTick::none;
    }
    w(mode_frames()) += 1;
    if (w(mode_frames()) != 60) {
        return ModeTick::none;
    }
    w(mode_frames()) = 0;
    w(at_.mode_seconds) -= 1;
    if (w(at_.mode_seconds) == 0) {
        return ModeTick::over;
    }
    if (w(at_.mode_seconds) > 99) {
        w(at_.mode_seconds) = 99;
    }
    return ModeTick::second;
}

void TableRules::clear_mode() noexcept {
    w(at_.mode_seconds) = 0;
    w(mode_frames()) = 0;
    w(at_.mode) = 0;
}

void TableRules::set_color(const std::uint8_t index, const std::uint8_t red, const std::uint8_t green,
                           const std::uint8_t blue) {
    const auto found = std::find_if(presentation_.palette_colors.begin(), presentation_.palette_colors.end(),
                                    [index](const PaletteColor& color) { return color.index == index; });
    auto& color = found == presentation_.palette_colors.end() ? presentation_.palette_colors.emplace_back() : *found;
    color = {index, red, green, blue};
}

void TableRules::set_animation(const std::size_t sequence, const std::uint8_t frame) {
    if (presentation_.animations.size() <= sequence) {
        presentation_.animations.resize(sequence + 1U);
    }
    presentation_.animations[sequence] = frame;
}

void TableRules::playfield_number(const std::uint16_t x, const std::uint16_t y, std::uint32_t value,
                                  const std::size_t count) {
    presentation_.playfield_digits.assign(count, {});
    for (std::size_t index = count; index-- > 0;) {
        auto& digit = presentation_.playfield_digits[index];
        digit.x = static_cast<std::uint16_t>(x + 12U * index);
        digit.y = y;
        if (value != 0 || index + 1U == count) {
            digit.glyph = static_cast<std::uint8_t>(value % 10U);
        }
        value /= 10U;
    }
}

// The queue plays one sound at the normal rate, then the runs, then the immediate sound.
void TableRules::sounds(const ClassicPhysics& physics) {
    if (w(at_.queue) != no_sound) {
        const bool flipper = (w(at_.queue) & 0xffU) == 4U;
        bool drop = at_.now_drops_queue && w(at_.now) != 0;
        for (const auto& run : at_.sweeps) {
            drop = drop || (b(run.counter) != 0 && (run.drops_queue || (run.mutes_flippers && flipper)));
        }
        if (drop || w(at_.queue + 2U) == 0) {
            if (!drop) {
                const std::uint16_t rate = w(at_.rate);
                w(at_.rate) = default_rate;
                play(w(at_.queue), physics);
                w(at_.rate) = rate;
            }
            w(at_.queue + 2U) = 5;
            w(at_.queue) = no_sound;
        }
        w(at_.queue + 2U) -= 1;
    }
    for (const auto& run : at_.sweeps) {
        if (run.counter == 0 || b(run.counter) == 0) {
            continue;
        }
        b(run.counter) = static_cast<std::uint8_t>(b(run.counter) + 1U);
        if ((b(run.counter) & run.mask) != run.phase) {
            continue;
        }
        w(at_.rate) += static_cast<std::uint16_t>(run.step);
        if (run.step > 0 ? w(at_.rate) >= run.limit : w(at_.rate) <= run.limit) {
            w(at_.rate) = default_rate;
            b(run.counter) = 0;
            if (run.end_sound != 0 && w(run.end_sound) != 0) {
                play(w(run.end_sound), physics);
                w(run.cleared_at_end != 0 ? run.cleared_at_end : run.end_sound) = 0;
            }
            continue;
        }
        play(w(run.step_sound), physics);
        if (run.echo_sound != 0) {
            const std::uint16_t rate = w(at_.rate);
            w(at_.rate) = static_cast<std::uint16_t>(2U * default_rate - rate);
            play(w(run.echo_sound), physics);
            w(at_.rate) = rate;
        }
    }
    if (w(at_.now) != 0) {
        play(w(at_.now), physics);
        w(at_.now) = 0;
    }
}

void TableRules::play(const std::uint16_t ax, const ClassicPhysics& physics) {
    // AH's high nibble, else slot 0's x / 20, capped at 15.
    unsigned pan = ax >> 12U;
    if (pan == 0) {
        pan = std::min((bits16(physics.balls()[0].x) / 20U) & 0xffU, 15U);
    }
    log_audio(at_.name, ax, w(at_.rate));
    presentation_.audio_events.push_back({RuleEventKind::audio, at_.name, ax, w(at_.rate), 0});
    if (sound_on_) {
        play_sound({static_cast<std::uint8_t>(ax & 0xffU), static_cast<std::uint8_t>(pan), w(at_.rate)});
    }
}

void TableRules::sweep(const std::size_t index, const std::uint16_t rate, const std::uint16_t step_sound,
                       const std::uint16_t end_sound) noexcept {
    const auto& run = at_.sweeps.at(index);
    w(at_.rate) = rate;
    b(run.counter) = 1;
    w(run.step_sound) = step_sound;
    if (run.end_sound != 0) {
        w(run.end_sound) = end_sound;
    }
}

void TableRules::flipper_leaves_rest(const bool left) {
    sound(left ? 0x1004U : 0xf004U);
    w(at_.queue + 2U) = 0;
}

void TableRules::wall_contact(const std::size_t hits, const std::int16_t vy) {
    if (hits == 9U && vy < -500 && w(at_.queue) == no_sound) {
        sound(3);
    }
}

void TableRules::plunger_released(ClassicPhysics& physics) {
    w(at_.manual_scroll) = 0;
    sound(6);
    redraw_panel(physics.tilted());
    if (at_.hint != 0) {
        w(at_.hint) = 0;
    }
    left_lane(physics);
    if (at_.between_balls == 0 || b(at_.between_balls) != 1) {
        return;
    }
    if (at_.launch.text != 0) {
        message(at_.launch);
    }
    // The bonus counters live until the next ball leaves, not until they are paid.
    clear_bonus_counts();
    if (at_.between_balls != 0) {
        b(at_.between_balls) = 0;
    }
    dim_passes_ = 0;
    presentation_.palette_dim_passes = 0;
    presentation_.palette_rise_passes.reset(); // The full palette, for the first time.
    dmd_.set_grey(full_grey());
}

void TableRules::tilt_started() {
    message(at_.tilt);
    w(at_.mode_seconds) = 0;
}

void TableRules::serve_drained(ClassicPhysics& physics) {
    if (!game_over_) {
        physics.serve_ball();
    }
}

void TableRules::serve_delay(ClassicPhysics& physics, const std::uint8_t remaining) {
    if (remaining == 2) {
        sound(5);
    } else if (remaining == 1) {
        clear_mode();
        ball_end(physics);
    }
}

std::optional<std::uint16_t> TableRules::variable(const std::uint16_t address) const noexcept {
    return w(address);
}

void TableRules::before_gravity(ClassicPhysics& physics) {
    const auto input = physics.input();
    if (!input.contains(InputBit::left) && !input.contains(InputBit::right)) {
        flippers_held_ = false;
    } else if (!std::exchange(flippers_held_, true)) {
        flippers_pressed();
    }

    std::uint32_t list = at_.lamps;
    if (at_.show_lists != 0 && w(at_.show_index) != 0) {
        if (w(at_.show_frames) == 0) {
            w(at_.show_index) = 0;
            redraw_lamps();
        } else {
            w(at_.show_frames) -= 1;
            list = w(at_.show_lists + 2U * (std::min<std::uint32_t>(w(at_.show_index), 3) - 1U));
        }
    }
    const auto& ball = physics.balls()[0];
    if (at_.lane_lamps != 0 && bits16(ball.x) >= 285 && bits16(ball.y) >= 351) {
        list = at_.lane_lamps;
    }
    update_lamps(list);
    update_lamp_flash();
    before_scan(physics);
    if (b(at_.score_dirty) != 0) {
        b(at_.score_dirty) = 0;
        refresh_score();
    }
    sync(physics);
}

void TableRules::after_gravity(ClassicPhysics& physics) {
    render_message(physics);
    sync(physics);
}

void TableRules::lane_change(const std::uint16_t lanes, const std::uint8_t first_lamp) {
    std::rotate(ds_.begin() + lanes, ds_.begin() + lanes + 1, ds_.begin() + lanes + 4);
    for (std::uint8_t lane = 0; lane < 4; ++lane) {
        lamp(static_cast<std::size_t>(first_lamp + lane), b(lanes + lane));
    }
    if (w(at_.skill_lane) < 4) {
        lamp(static_cast<std::size_t>(first_lamp + w(at_.skill_lane)), 3);
    }
}

void TableRules::lamp(const std::size_t slot, const std::uint8_t state) {
    if (slot >= lamp_count_) {
        throw std::out_of_range(std::string(at_.name) + " lamp slot is out of range: " + std::to_string(slot));
    }
    b(static_cast<std::uint32_t>(at_.lamps + 1U + slot)) = state;
    log_lamp(at_.name, static_cast<std::uint32_t>(slot), state);
    presentation_.lamp_states[slot] = state;
    presentation_.lamp_writes.push_back({at_.name, static_cast<std::uint32_t>(slot), state});
}

void TableRules::lamps(const std::initializer_list<std::uint8_t> slots, const std::uint8_t state) {
    for (const auto slot : slots) {
        lamp(slot, state);
    }
}

void TableRules::flash(const std::uint8_t slot, const std::uint8_t frames, const std::uint16_t index) {
    lamp(slot, 2);
    const std::uint32_t entry = at_.flash_slot + std::uint32_t{index};
    b(entry) = static_cast<std::uint8_t>(slot + 1U);
    b(entry + at_.flash_frames) = frames;
}

void TableRules::update_lamp_flash() {
    if (at_.flash_slot == 0) {
        return;
    }
    for (std::uint32_t entry = at_.flash_slot; entry < std::uint32_t{at_.flash_slot} + at_.flash_count; ++entry) {
        const auto slot = b(entry);
        if (slot == 0) {
            continue;
        }
        if (b(entry + at_.flash_frames) != 0) {
            --b(entry + at_.flash_frames);
            continue;
        }
        lamp(slot - 1U, 1);
        b(entry) = 0;
    }
}

// Drawn states become pending draws again. The scan starts on the phase, as in the original.
void TableRules::redraw_lamps() {
    for (std::uint32_t address = at_.lamps;; ++address) {
        if (at_.first_color_lamp != 0 && address > at_.lamps + std::uint32_t{at_.first_color_lamp}) {
            if (b(address) == 1 || b(address) == 2) {
                b(address) = static_cast<std::uint8_t>(b(address) + 0xfcU);
            }
        } else if (b(address) == 5 || b(address) == 6) {
            b(address) = static_cast<std::uint8_t>(b(address) - 4U);
        }
        if (b(address + 1U) == 0xff) {
            return;
        }
    }
}

// Three visits a frame: the first pending draw, else the next slot of the order table.
void TableRules::update_lamps(const std::uint32_t phase_address) {
    ++presentation_.lamp_update_serial;
    presentation_.lamp_draws.clear();
    for (unsigned visit = 0; visit < 3; ++visit) {
        std::uint32_t entry = 1;
        for (; b(phase_address + entry) != 0xff; ++entry) {
            auto& pending = b(phase_address + entry);
            if (at_.first_color_lamp != 0 && entry > at_.first_color_lamp) {
                if (pending >= 3) {
                    update_color_lamp(pending, entry - at_.first_color_lamp - 1U);
                }
            } else if (pending == 1 || pending == 2) {
                break;
            }
        }
        if (b(phase_address + entry) == 0xff) {
            entry = lamp_order_[b(phase_address)];
            b(phase_address) = static_cast<std::uint8_t>(b(phase_address) + 1U);
            if (b(phase_address) > lamp_phase_limit_) {
                b(phase_address) = 1;
                continue;
            }
        }
        auto& state = b(phase_address + entry);
        if (state == 0xff) {
            b(phase_address) = 1;
        }
        if (state == 0 || state > 4 || entry == 0 || entry > lamp_count_) {
            continue;
        }
        const std::uint8_t sprite = state == 1 || state == 3 ? 1 : 2;
        state = state == 1 ? 5 : state == 2 ? 6 : state == 3 ? 4 : 3;
        const std::size_t slot = entry - 1U;
        presentation_.lamp_sprites[slot] = sprite;
        presentation_.lamps[slot] = sprite == 1;
        presentation_.lamp_draws.push_back({static_cast<std::uint8_t>(slot), sprite});
    }
}

// 0xfd and 0xfe leave it dark or almost; from 5 to 99 it lights up and goes out again.
void TableRules::update_color_lamp(std::uint8_t& state, const std::size_t index) {
    const auto& shifts = color_shifts_.at(index);
    const auto color = static_cast<std::uint8_t>(at_.color_lamps + index);
    if (state == 0xfd) {
        set_color(color, 3, 3, 3);
        state = 1;
        return;
    }
    if (state == 0xfe) {
        const auto level = [this](const std::uint8_t shift) {
            return at_.faint_color_lamps
                       ? static_cast<std::uint8_t>((0xfeU >> std::min(shift + 1U, 8U)) & 0x3fU)
                       : shift;
        };
        set_color(color, level(shifts[0]), level(shifts[1]), level(shifts[2]));
        state = 2;
        return;
    }
    unsigned level = state;
    if (level >= 50U) {
        level = (0x32U - (level - 0x31U)) & 0xffU;
    } else if (shifts[3] == 1) {
        level = 0;
    }
    const auto part = [level](const std::uint8_t shift) {
        return static_cast<std::uint8_t>((shift & 31U) > 7U ? 0U : (level >> (shift & 31U)) & 0x3fU);
    };
    set_color(color, part(shifts[0]), part(shifts[1]), part(shifts[2]));
    state = static_cast<std::uint8_t>(state + 1U);
    if (state >= 100) {
        state = 5;
    }
}

std::uint32_t TableRules::score(const std::size_t player) const noexcept {
    if (player >= 4) {
        return 0;
    }
    return player == current_player() ? d(at_.score)
                                      : d(block(player) + static_cast<std::uint32_t>(at_.score - at_.player_block));
}

std::size_t TableRules::current_player() const noexcept {
    return std::min<std::size_t>(b(at_.player) == 0 ? 0U : b(at_.player) - 1U, 3);
}

std::uint8_t TableRules::balls_remaining() const noexcept {
    const unsigned total = b(at_.balls);
    const unsigned ball = b(at_.ball);
    return game_over_ || ball > total ? std::uint8_t{0} : static_cast<std::uint8_t>(total + 1U - ball);
}

void TableRules::refresh_score(const std::uint32_t value) {
    ++score_refreshes_;
    presentation_.panel_score = value;
    emit(RuleEventKind::score_refresh, at_.name, value, static_cast<std::uint32_t>(score_refreshes_));
}

std::vector<std::uint8_t> TableRules::string_at(const std::uint16_t address) const {
    std::vector<std::uint8_t> bytes;
    for (std::uint32_t at = address; bytes.size() < 64 && b(at) != 0; ++at) {
        bytes.push_back(b(at));
    }
    return bytes;
}

void TableRules::message(std::uint16_t text, std::uint16_t ax, std::uint16_t di) {
    if (options_.demo && at_.demo_hides_messages) {
        text = at_.demo_text.text;
        ax = at_.demo_text.ax;
        di = at_.demo_text.di;
    }
    message_called();
    log_message(at_.name, text, ax);
    auto bytes = string_at(text);
    const auto refusal = dmd_.start(bytes, ax, di);
    if ((ax >> 8U) <= 2 && (refusal == Ep1DmdRefusal::length || refusal == Ep1DmdRefusal::width)) {
        return; // The original drops a centred text that does not fit (EP8 cs:15DD, cs:1602).
    }
    if (refusal != Ep1DmdRefusal::none) {
        log_unsupported(at_.name, text, static_cast<std::uint32_t>(refusal));
        return;
    }
    b(at_.effect) = static_cast<std::uint8_t>(ax & 0xffU);
    w(at_.effect + 1U) = 0;
    w(at_.effect + 3U) = 1;
    describe_message(text, ax, di, std::move(bytes));
    presentation_.message->frames_remaining = dmd_.frames_remaining();
    message_accepted();
}

void TableRules::describe_message(const std::uint16_t text, const std::uint16_t ax, const std::uint16_t di,
                                  std::vector<std::uint8_t> bytes) {
    presentation_.texts.clear();
    ++presentation_.message_serial;
    presentation_.message_render_frames = 0;
    MessageRef ref;
    ref.exe_offset = static_cast<std::uint32_t>(ds_file_offset_ + text);
    ref.ds_offset = text;
    ref.mode_word = ax;
    ref.mode = b(at_.effect);
    ref.position = di;
    ref.bytes = std::move(bytes);
    ref.serial = static_cast<std::int64_t>(presentation_.message_serial);
    ref.render_frames = 0;
    ref.counter = 1;
    ref.effect_support = MessageEffectSupport::animated;
    presentation_.message = std::move(ref);
}

void TableRules::line(const std::uint16_t text, const std::uint16_t routine, const std::uint16_t di) {
    auto bytes = string_at(text);
    const auto refusal = dmd_.append(bytes, routine, di);
    if (refusal == Ep1DmdRefusal::inactive) {
        return; // Dots of a message that is over: nothing shows them.
    }
    if (refusal != Ep1DmdRefusal::none) {
        log_unsupported(at_.name, text, static_cast<std::uint32_t>(refusal));
        return;
    }
    describe_line(text, routine, di, std::move(bytes));
}

void TableRules::describe_line(const std::uint16_t text, const std::uint16_t routine, const std::uint16_t di,
                               std::vector<std::uint8_t> bytes) {
    TextRef ref;
    ref.exe_offset = static_cast<std::uint32_t>(ds_file_offset_ + text);
    ref.ds_offset = text;
    ref.position = di;
    ref.routine = routine;
    ref.bytes = std::move(bytes);
    ref.message_serial = static_cast<std::int64_t>(presentation_.message_serial);
    ref.after_renders = static_cast<std::int64_t>(presentation_.message_render_frames) + 1;
    presentation_.texts.push_back(std::move(ref));
}

void TableRules::centred_line(const std::uint16_t text, const std::uint16_t di) {
    const auto length = static_cast<unsigned>(string_at(text).size());
    const unsigned centred = length <= 29 ? (320U - 11U * length) / 2U + 1U : 0U;
    line(text, font5, static_cast<std::uint16_t>(di + centred));
}

void TableRules::number(const std::uint32_t value, const std::size_t blanks) {
    const std::uint32_t buffer = at_.number;
    std::fill_n(ds_.begin() + buffer, blanks, std::uint8_t{0x20});
    std::uint32_t remaining = value;
    std::uint32_t power = 1000000000U;
    bool significant = false;
    for (std::uint32_t index = 1; index < 10U; ++index) {
        const std::uint32_t digit = remaining / power;
        remaining %= power;
        significant = significant || digit != 0;
        if (significant) {
            b(buffer + index) = static_cast<std::uint8_t>('0' + digit);
        }
        power /= 10U;
    }
    b(buffer + 10U) = static_cast<std::uint8_t>('0' + remaining);
    b(buffer + 12U) = 0;
    log_number_text(at_.name, value, buffer);
}

void TableRules::digits(const std::uint16_t address, const std::uint16_t value) noexcept {
    const auto tens = value / 10U;
    b(address) = tens == 0 ? std::uint8_t{' '} : static_cast<std::uint8_t>('0' + tens);
    b(address + 1U) = static_cast<std::uint8_t>('0' + value % 10U);
}

std::uint32_t TableRules::bonus_screen() {
    d(at_.bonus_total) = 0;
    // Effect 100 matches no animation: the screen stays until the next message.
    message(at_.bonus_title);
    for (const auto& item : at_.bonus_lines) {
        if (w(item.count) == 0) {
            continue;
        }
        if (w(item.count) > 99) {
            w(item.count) = 99;
        }
        if (item.one_digit) {
            b(item.digits) = static_cast<std::uint8_t>('0' + w(item.count) % 10U);
        } else {
            digits(item.digits, w(item.count));
        }
        line(item.text, font5, item.di);
        d(at_.bonus_total) += w(item.count) * item.points;
    }
    more_bonus();
    if (d(at_.bonus_total) == 0) {
        message(at_.no_bonus);
        return 0;
    }
    b(at_.multiplier_digit) = static_cast<std::uint8_t>(w(at_.bonus_multiplier) + '0');
    line(at_.multiplier_line.text, font5, at_.multiplier_line.di);
    number(d(at_.bonus_total));
    line(at_.number, font5, at_.bonus_total_di);
    return d(at_.bonus_total);
}

void TableRules::clear_bonus_counts() noexcept {
    for (const auto& item : at_.bonus_lines) {
        w(item.count) = 0;
    }
}

void TableRules::redraw_panel(const bool tilted) {
    if (options_.demo) {
        message(at_.demo_text); // Instead of the panel.
        return;
    }
    if (tilted) {
        w(at_.mode) = 0; // The panel stays as it was.
        return;
    }
    b(at_.panel_ball_digit) = static_cast<std::uint8_t>('0' + std::min<unsigned>(b(at_.ball), 9));
    b(at_.panel_player_digit) = static_cast<std::uint8_t>('0' + b(at_.player));
    presentation_.status_panel = StatusPanel{string_at(at_.panel_ball), string_at(at_.panel_player)};
    refresh_score();
}

void TableRules::set_dim(const unsigned passes) {
    dim_passes_ = static_cast<std::uint8_t>(std::min(passes, 255U));
    presentation_.palette_colors.clear(); // The whole table darkens; what changes later shows.
    presentation_.palette_dim_passes = dim_passes_;
    palette_dimmed();
}

// Leaving a game also darkens colour 255, the dots; the end of a ball does not.
void TableRules::dim_text() {
    unsigned grey = full_grey();
    for (unsigned pass = 0; pass < dim_passes_ && grey != 0; ++pass) {
        grey -= (grey >> 3U) + 1U;
    }
    dmd_.set_grey(static_cast<std::uint8_t>(grey));
}

void TableRules::store_player() {
    std::copy_n(ds_.begin() + at_.player_block, at_.player_block_size, ds_.begin() + block(current_player()));
}

void TableRules::start_ball(ClassicPhysics& physics) {
    redraw_panel(false);
    d(at_.ball_start_score) = d(at_.score);
    ball_started(physics);
}

void TableRules::ball_end(ClassicPhysics& physics) {
    if (game_over_) {
        return;
    }
    if (at_.plain_ball_end) {
        plain_ball_end(physics);
        return;
    }
    set_dim(dim_passes_ + 3U);
    b(at_.between_balls) = 1;
    w(at_.scores_clock) = 150;
    const bool tilted = physics.tilted();
    ball_ended(physics);
    if (!tilted && d(at_.score) == d(at_.ball_start_score)) {
        message(at_.try_again); // The same ball, and nothing counted.
        start_ball(physics);
        return;
    }
    if (tilted) {
        tilt_penalty();
        clear_bonus_counts();
        physics.set_tilted(false);
    }
    const auto bonus = bonus_screen();
    do {
        add_score(bonus);
        w(at_.bonus_multiplier) -= 1;
    } while (from_bits16(w(at_.bonus_multiplier)) > 0);
    w(at_.bonus_multiplier) = 1;
    refresh_score();
    if (shoot_again()) {
        line(at_.shoot_again.text, font5, at_.shoot_again.di);
        b(at_.last_player) = b(at_.player);
        start_ball(physics);
        return;
    }
    if (next_player()) {
        start_ball(physics);
    } else {
        end_screens();
    }
}

bool TableRules::next_player() {
    if (at_.last_player != 0) {
        b(at_.last_player) = b(at_.player);
    }
    const std::uint8_t player = b(at_.player);
    const bool everybody = player >= b(at_.player + 1U);
    if (everybody) {
        b(at_.ball) = static_cast<std::uint8_t>(b(at_.ball) + 1U);
        if (b(at_.ball) == static_cast<std::uint8_t>(b(at_.balls) + 1U)) {
            store_player();
            emit(RuleEventKind::ball_lost, at_.name, 0);
            return false;
        }
    }
    emit(RuleEventKind::ball_lost, at_.name, balls_remaining());
    store_player();
    b(at_.player) = everybody ? std::uint8_t{1} : static_cast<std::uint8_t>(player + 1U);
    std::copy_n(ds_.begin() + block(current_player()), at_.player_block_size, ds_.begin() + at_.player_block);
    redraw_lamps();
    return true;
}

// The simulation stops here; see paused_frame.
void TableRules::end_screens() {
    final_screen_ = FinalScreen::prompt;
    final_frames_ = 1;
    continue_armed_ = false;
    view_scroll_ = static_cast<std::uint16_t>(w(at_.lowest_row) - 120U);
    publish_view();
}

// EP3 cs:259B..2784. Whatever comes next, one frame shows first.
void TableRules::plain_ball_end(ClassicPhysics& physics) {
    ball_ended(physics);
    hold_frames_ = 1;
    if (!physics.tilted() && d(at_.score) == d(at_.ball_start_score)) {
        message(at_.try_again);
    } else {
        if (physics.tilted()) {
            tilt_penalty();
            physics.set_tilted(false);
        } else {
            plain_bonus();
        }
        if (shoot_again()) {
            message(at_.shoot_again);
            b(at_.last_player) = b(at_.player);
            if (options_.players != 1) {
                hold_frames_ = 121;
            }
        } else if (!next_player()) {
            presentation_.status_panel.reset();
            end_screens();
            return;
        }
    }
    interruption_ = Interruption::ball_hold;
}

void TableRules::show_scores(const bool final) {
    message(at_.scores_title, 0x0100, final ? 0x5780 : 0x3200);
    for (std::size_t player = 0; player < options_.players; ++player) {
        const auto row = static_cast<unsigned>(player * 0x1900U); // Twenty scan lines.
        const auto text = [&](const std::uint16_t address, const std::uint16_t routine, const unsigned di) {
            line(address, routine, static_cast<std::uint16_t>(di + row));
        };
        text(at_.player_names[player], font5, final ? 0x8368 : at_.score_name_di);
        number(d(block(player) + static_cast<std::uint32_t>(at_.score - at_.player_block)));
        if (final) {
            text(at_.number, font5, 0x83d4);
        } else if (b(at_.last_player) == player + 1U) {
            text(at_.number, font8, at_.large_score_di);
        } else {
            text(at_.number, font5, at_.score_di);
        }
    }
    if (!final) {
        if (at_.go_player != 0) {
            b(at_.go_player_digit) = static_cast<std::uint8_t>('0' + b(at_.player));
        }
        line(at_.go_player != 0 ? at_.go_player
                                : static_cast<std::uint16_t>(
                                      w(at_.go_player_table + 2U * static_cast<std::uint32_t>(current_player()))),
             font5, at_.go_player_di);
    }
}

void TableRules::publish_dmd() {
    const auto& frame = dmd_.shown();
    presentation_.strict_dmd = StrictDmdFrame{frame.dots, frame.grey, frame.visible, std::nullopt};
    if (at_.text_color) {
        auto color = *at_.text_color;
        if (dmd_.shown_fading()) {
            for (std::size_t part = 0; part < color.size(); ++part) {
                color[part] = at_.fading_text[part] ? frame.grey : std::uint8_t{0};
            }
        }
        presentation_.strict_dmd->color = color;
    }
}

void TableRules::clear_message() {
    w(at_.effect + 3U) = 0;
    presentation_.message.reset();
    presentation_.texts.clear();
    dmd_.stop();
    publish_dmd();
}

// The rules may change the effect or the counter of the running message.
void TableRules::render_message(const ClassicPhysics& physics) {
    ++presentation_.message_render_frames;
    if (w(at_.effect + 3U) == 0) {
        if (presentation_.message || dmd_.shown().visible) {
            clear_message();
        }
        return;
    }
    if (!dmd_.running()) {
        w(at_.effect + 3U) = 0;
        return;
    }
    dmd_.set_effect(b(at_.effect));
    dmd_.set_counter(w(at_.effect + 3U));
    const auto tick = dmd_.tick();
    w(at_.effect + 1U) = dmd_.step();
    w(at_.effect + 3U) = dmd_.counter();
    if (tick.sound_ax) {
        play(*tick.sound_ax, physics);
    }
    if (tick.expired || !dmd_.running()) {
        clear_message();
        return;
    }
    publish_dmd();
}

void TableRules::sync(const ClassicPhysics& physics) {
    for (std::size_t player = 0; player < presentation_.scores.size(); ++player) {
        presentation_.scores[player] = score(player);
    }
    presentation_.current_player = current_player();
    presentation_.player_count = options_.players;
    presentation_.ball_number = std::min<int>(b(at_.ball), b(at_.balls));
    presentation_.tilted = physics.tilted();
    presentation_.game_over = game_over_;
    presentation_.lamp_phase = b(at_.lamps);
    std::copy_n(ds_.begin() + at_.lamps + 1, lamp_count_, presentation_.lamp_states.begin());
    presentation_.message_counter = w(at_.effect + 3U);
    presentation_.message_effect = b(at_.effect);
    if (presentation_.message) {
        auto& ref = *presentation_.message;
        ref.counter = presentation_.message_counter;
        ref.mode = presentation_.message_effect;
        ref.render_frames = static_cast<std::int64_t>(presentation_.message_render_frames);
        ref.frames_remaining = dmd_.frames_remaining();
    }
}

bool TableRules::continue_pressed(const ClassicPhysics& physics) noexcept {
    const auto input = physics.input();
    if (!input.contains(InputBit::plunger) && !input.contains(InputBit::space) && !input.contains(InputBit::enter)) {
        continue_armed_ = true;
        return false;
    }
    return continue_armed_;
}

// Two frames, then PRESS ENTER for at most 251 more. The original reads only Enter there; a
// fresh plunger press also answers, for controllers. GAME OVER and SCORES take any key.
void TableRules::paused_frame(ClassicPhysics& physics) {
    if (play_interrupted()) {
        interrupted_frame(physics);
        return;
    }
    const auto input = physics.input();
    const bool held = input.bits != 0 || input.key != InputKey::none;
    if (final_screen_ == FinalScreen::game_over && final_key_ == FinalKey::wait_release) {
        // Nothing moves until the last key is up.
        if (!held) {
            final_key_ = FinalKey::wait_press;
        }
        sync(physics);
        return;
    }
    if (final_screen_ == FinalScreen::fade || final_screen_ == FinalScreen::leaving) {
        set_dim(dim_passes_ + 1U);
    }
    screen_refreshed();
    render_message(physics);
    const unsigned frame = final_frames_++;
    const auto enter = [&](const FinalScreen screen) {
        final_screen_ = screen;
        final_frames_ = 0;
        final_key_ = FinalKey::wait_press;
    };
    switch (final_screen_) {
        case FinalScreen::none:
            break;
        case FinalScreen::prompt: {
            if (options_.demo || at_.press_enter.text == 0) {
                if (frame == 2) { // No PRESS ENTER.
                    enter(FinalScreen::fade);
                }
                break;
            }
            const bool pressed = continue_pressed(physics) || input.contains(InputBit::enter);
            if (frame == 2) {
                line(at_.press_enter.text, font5, at_.press_enter.di);
            }
            if (frame > 2 && (pressed || frame == 2 + 251)) {
                presentation_.status_panel.reset();
                enter(FinalScreen::fade);
            }
            break;
        }
        case FinalScreen::fade:
            if (options_.demo) {
                if (final_frames_ == 18) { // No GAME OVER either, straight to the menu.
                    enter(FinalScreen::none);
                    left_game_ = true;
                    finish_game(physics);
                }
                break;
            }
            if (final_frames_ == 5) {
                message(at_.game_over);
                enter(FinalScreen::game_over);
                final_key_ = held ? FinalKey::wait_release : FinalKey::wait_press;
            }
            break;
        case FinalScreen::game_over:
        case FinalScreen::scores:
            if (final_key_ == FinalKey::wait_press) {
                if (final_screen_ == FinalScreen::game_over && final_frames_ == 410) {
                    final_key_ = FinalKey::pressed;
                } else {
                    if (held) {
                        final_key_ = FinalKey::pressed;
                    }
                    break;
                }
            } else if (held) {
                break;
            }
            if (final_screen_ == FinalScreen::game_over) {
                show_scores(true);
                enter(FinalScreen::scores);
                break;
            }
            if (options_.returns_to_menu) {
                enter(FinalScreen::leaving);
                break;
            }
            // The port on its own keeps the scores until a new game.
            enter(FinalScreen::none);
            finish_game(physics);
            break;
        case FinalScreen::leaving: // The fade that GAME OVER had stopped after five passes.
            if (final_frames_ == 13) {
                enter(FinalScreen::none);
                left_game_ = true;
                finish_game(physics);
            }
            break;
    }
    sync(physics);
}

void TableRules::finish_game(ClassicPhysics& physics) {
    continue_armed_ = false;
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        auto ball = physics.balls()[index];
        ball.active = 0;
        physics.set_ball(index, ball);
    }
    game_over_ = true;
    emit(RuleEventKind::game_over, at_.name, d(at_.score));
}

void TableRules::frame_keys(ClassicPhysics& physics, const FramePoint point) {
    if (game_over_ || simulation_paused()) {
        return;
    }
    const auto key = physics.input().key;
    if (options_.demo) {
        if (point == FramePoint::before_nudge) {
            play_demo(physics);
            if (key_delay_ != 0) {
                --key_delay_; // Any key ends the demo, but not in its first frames.
            } else if (key != InputKey::none) {
                interruption_ = Interruption::quit_yes;
                interrupted_frame(physics);
            }
        } else {
            panel_and_audio_keys(physics); // Only its delay counts here.
        }
        return;
    }
    if (point == FramePoint::before_nudge && key == InputKey::tracking) {
        message(at_.tracking);
        line(at_.tracking_keys, font5, at_.tracking_keys_di);
        interruption_ = Interruption::tracking;
        interrupted_frame(physics);
    } else if (point == FramePoint::before_nudge && key == InputKey::pause) {
        open_pause(); // No frame passes until its end.
        interruption_ = Interruption::pause_held;
    } else if (point == FramePoint::after_nudge && key == InputKey::quit) {
        message(at_.quit);
        interruption_ = Interruption::quit;
        interrupted_frame(physics);
    } else if (point == FramePoint::after_nudge) {
        panel_and_audio_keys(physics);
    }
}

// The panel makes room for the banner.
void TableRules::open_pause() {
    presentation_.status_panel.reset();
    presentation_.pause_banner = true;
}

void TableRules::panel_and_audio_keys(const ClassicPhysics& physics) {
    const auto key = physics.input().key;
    if (key_delay_ != 0) {
        --key_delay_;
    } else if (key == InputKey::panel) {
        key_delay_ = 40;
        panel_wanted_ = !panel_wanted_;
        panel_hidden_by_player_ = !panel_wanted_;
        w(at_.manual_scroll) = 0;
        if (panel_wanted_) {
            panel_motion_ = 2;
            split_line_ = 0x1e0;
        } else {
            panel_motion_ = 1;
            split_line_ = static_cast<std::uint16_t>(at_.split_shown - 4U);
            --key_delay_;
        }
    }
    if (panel_motion_ == 1) {
        split_line_ = static_cast<std::uint16_t>(split_line_ + 2U);
        w(at_.lowest_row) -= 1;
        if (from_bits16(w(at_.scroll)) > 0) {
            w(at_.scroll) -= 1;
        }
        if (split_line_ >= 0x1e0) {
            split_line_ = 0x1e0;
            panel_motion_ = 0;
            w(at_.lowest_row) = at_.lowest_row_full;
        }
    } else if (panel_motion_ == 2) {
        split_line_ = static_cast<std::uint16_t>(split_line_ - 2U);
        w(at_.lowest_row) += 1;
        w(at_.scroll) += 1;
        if (split_line_ <= at_.split_shown) {
            split_line_ = at_.split_shown;
            panel_motion_ = 0;
            w(at_.lowest_row) = static_cast<std::uint16_t>(initial_ds_[at_.lowest_row] |
                                                           (initial_ds_[at_.lowest_row + 1U] << 8U));
        }
    }
    publish_view();
    if (key_delay_ != 0) {
        --key_delay_; // Twice a frame, then.
        return;
    }
    if (key == InputKey::music) {
        key_delay_ = 20;
        if (!options_.music_available) {
            message(at_.no_music, 9, at_.option_di);
            return;
        }
        music_on_ = !music_on_;
        message(music_on_ ? at_.music_on : at_.music_off, 9, at_.option_di);
    } else if (key == InputKey::sound) {
        key_delay_ = 20;
        sound_on_ = !sound_on_;
        message(sound_on_ ? at_.sound_on : at_.sound_off, 9, at_.option_di);
    }
}

// The demo's hands: hold a flipper for ten frames whenever a ball is over it, and push a
// ball that has not moved for 25 frames.
void TableRules::play_demo(ClassicPhysics& physics) {
    if (demo_hold_ != 0) {
        --demo_hold_;
    } else {
        demo_flippers_ = 0;
    }
    for (std::size_t index = 0; index < demo_x_.size(); ++index) {
        auto ball = physics.balls()[index];
        if (ball.active != 1) {
            continue;
        }
        const auto x = bits16(ball.x);
        const auto y = bits16(ball.y);
        if (x == demo_x_[index] && y == demo_y_[index]) {
            demo_still_ = static_cast<std::uint8_t>(demo_still_ + 1U);
            if (demo_still_ == 25) {
                ball.vx = wrap_add16(ball.vx, 1);
                physics.set_ball(index, ball);
            }
        } else {
            demo_x_[index] = x;
            demo_y_[index] = y;
            demo_still_ = 0;
        }
        const bool left = x >= 0x58 && x <= 0x8a;
        if (y >= 0x15e && (left || (x >= 0x94 && x <= 0xc1))) {
            demo_flippers_ |= static_cast<std::uint8_t>(left ? InputBit::left : InputBit::right);
            demo_hold_ = 10;
            break;
        }
    }
    auto input = physics.input();
    input.bits = demo_flippers_;
    physics.set_input(input);
}

void TableRules::before_plunger(ClassicPhysics& physics) {
    const auto target = view_target(physics);
    const std::uint16_t speed = w(at_.view_speed);
    if (w(at_.manual_scroll) != 0) {
        view_scroll_ = w(at_.manual_scroll);
    } else if (speed == 0) {
        view_scroll_ = target;
    } else {
        const int distance = static_cast<int>(target) - static_cast<int>(w(at_.scroll));
        const int magnitude = distance < 0 ? -distance : distance;
        const int step = magnitude == 0 ? 0 : std::max(magnitude >> speed, 1);
        w(at_.scroll) += static_cast<std::uint16_t>(distance < 0 ? -step : step);
        view_scroll_ = w(at_.scroll);
    }
    publish_view();
    if (options_.demo) {
        auto input = physics.input();
        // The plunger comes back once it is past its full charge.
        input.bits = !at_.demo_holds_plunger && physics.plunger_charge() > physics.data().plunger.maximum
                         ? std::uint8_t{0}
                         : static_cast<std::uint8_t>(InputBit::plunger);
        input.view_up = false;
        input.view_down = false;
        physics.set_input(input);
    }
}

bool TableRules::moves_view(ClassicPhysics& physics) {
    const auto input = physics.input();
    auto manual = w(at_.manual_scroll);
    if (input.view_up) {
        if (manual == 0) {
            manual = w(at_.scroll);
        }
        if (manual != 1) {
            manual -= 1;
        }
        return true;
    }
    if (input.view_down) {
        if (manual != 0 && manual < w(at_.scroll)) {
            manual += 1;
        }
        return true;
    }
    return false;
}

void TableRules::nudged() {
    // The table jumps by some rows and the view drifts back.
    const auto jump = at_.nudge_jump;
    w(at_.scroll) = static_cast<std::uint16_t>(w(at_.scroll) < jump ? jump : w(at_.scroll) - jump);
}

std::uint16_t TableRules::view_target(const ClassicPhysics& physics) const noexcept {
    std::uint16_t row = 120;
    bool in_play = false;
    for (const auto& ball : std::span(physics.balls()).first(at_.view_slots)) {
        if (ball.active != 0) {
            row = std::max(row, bits16(ball.y));
            in_play = true;
        }
    }
    if (!in_play && at_.view_rests_low) {
        row = w(at_.lowest_row);
    }
    return static_cast<std::uint16_t>(std::min<std::uint16_t>(row, w(at_.lowest_row)) - 120U);
}

void TableRules::publish_view() {
    presentation_.view = TableView{view_scroll_, split_line_};
    presentation_.demo = options_.demo;
}

void TableRules::intro_frame(ClassicPhysics& physics) {
    if (interruption_ == Interruption::intro_fade) {
        ++interruption_frames_;
        presentation_.palette_rise_passes = interruption_frames_;
        presentation_.palette_colors.clear();
        palette_raised(interruption_frames_);
        screen_refreshed();
        if (interruption_frames_ == at_.intro_passes) {
            interruption_ = Interruption::intro_scroll;
        }
        return;
    }
    // One row a frame, with the lights of the attract list.
    ++view_scroll_;
    screen_refreshed();
    screen_refreshed();
    update_lamps(at_.attract_lamps);
    if (options_.demo && physics.input().key != InputKey::none) {
        interruption_ = Interruption::quit_yes;
        interruption_frames_ = 0;
    } else if (view_scroll_ + 1U == w(at_.scroll)) {
        interruption_ = Interruption::none;
        interruption_frames_ = 0;
        begin_play();
    }
    publish_view();
}

// Two frames pass; the text moves once more and goes.
void TableRules::close_question(const ClassicPhysics& physics, const unsigned frame) {
    if (frame == 1) {
        render_message(physics);
        clear_message();
    }
}

// The quit screen's two developer keys, F1 and F9, are left out.
void TableRules::interrupted_frame(ClassicPhysics& physics) {
    const auto key = physics.input().key;
    const auto enter = [&](const Interruption next) {
        interruption_ = next;
        interruption_frames_ = 0;
    };
    switch (interruption_) {
        case Interruption::none:
            break;
        case Interruption::intro_fade:
        case Interruption::intro_scroll:
            intro_frame(physics);
            break;
        case Interruption::ball_hold:
            if (hold_frames_ != 0) {
                --hold_frames_;
                render_message(physics);
                break;
            }
            enter(Interruption::none);
            start_ball(physics);
            resume_point_ = FramePoint::before_nudge;
            break;
        case Interruption::tracking:
            screen_refreshed();
            render_message(physics);
            if (key == InputKey::sound || key == InputKey::fast || key == InputKey::instant) {
                w(at_.view_speed) = key == InputKey::sound ? 3 : key == InputKey::fast ? 2 : 0;
                w(at_.scroll) = view_target(physics);
                enter(Interruption::tracking_done);
            }
            break;
        case Interruption::pause_held:
            if (key == InputKey::pause) {
                break;
            }
            enter(Interruption::pause_idle);
            [[fallthrough]];
        case Interruption::pause_idle:
            if (key == InputKey::none) {
                break;
            }
            enter(Interruption::pause_leave);
            [[fallthrough]];
        case Interruption::pause_leave:
            if (key != InputKey::none) {
                break;
            }
            presentation_.pause_banner = false;
            redraw_panel(physics.tilted());
            enter(Interruption::none);
            resume_point_ = FramePoint::before_nudge;
            break;
        case Interruption::quit:
            screen_refreshed();
            render_message(physics);
            if (key == InputKey::add_ball) {
                add_ball_ = true; // It shows once play goes on.
            } else if (key == InputKey::yes) {
                enter(Interruption::quit_yes);
            } else if (key == InputKey::no) {
                enter(Interruption::quit_no);
            }
            break;
        case Interruption::quit_no:
        case Interruption::tracking_done:
            ++interruption_frames_;
            close_question(physics, interruption_frames_);
            if (interruption_frames_ == 3) {
                if (std::exchange(add_ball_, false)) {
                    auto ball = physics.balls()[1];
                    ball.active = 1;
                    ball.x = 100;
                    ball.y = 210;
                    ball.vx = -40;
                    ball.vy = 0;
                    physics.set_ball(1, ball);
                }
                const bool tracking = interruption_ == Interruption::tracking_done;
                enter(Interruption::none);
                if (tracking) {
                    key_delay_ = 20;
                    resume_point_ = FramePoint::before_nudge;
                } else {
                    panel_and_audio_keys(physics); // The rest of that frame.
                    resume_point_ = FramePoint::after_nudge;
                }
            }
            break;
        case Interruption::quit_yes:
            set_dim(dim_passes_ + 1U);
            screen_refreshed();
            dim_text();
            render_message(physics);
            ++interruption_frames_;
            if (interruption_frames_ == 18) {
                // The original hands every score to its menu, as after a finished game.
                enter(Interruption::none);
                left_game_ = true;
                finish_game(physics);
            }
            break;
    }
    sync(physics);
}

} // namespace epic::game
