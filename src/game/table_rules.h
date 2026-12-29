// The parts of the main loop that the tables after EP1 share: messages, sounds, lamps,
// view, option keys, demo, waiting screens, change of ball and of player, end of game.
//
// Unlike Ep1RulesRuntime, everything lives in a private copy of the table's data segment,
// at the original's addresses. The strings and the starting values come from the user's
// EXE; the layouts below only hold addresses and message parameters. The rules of each
// table are hand-written in their own class (ep2_rules.h and so on). EP9 to EP13 add what
// their dot panel changes in panel_rules.h.
#pragma once

#include "game/ep1_dmd_kernel.h"
#include "game/ep1_sound.h"
#include "game/rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace epic::core {
class MzImage;
}

namespace epic::engine {
struct PhysicsData;
}

namespace epic::game {

// A little-endian word or double word inside the data segment.
template <typename Value>
class DsValue {
public:
    explicit DsValue(std::uint8_t* bytes) noexcept : bytes_(bytes) {}
    DsValue(const DsValue&) = default;
    operator Value() const noexcept {
        Value value = 0;
        for (std::size_t index = sizeof(Value); index-- > 0;) {
            value = static_cast<Value>((value << 8U) | bytes_[index]);
        }
        return value;
    }
    DsValue& operator=(Value value) noexcept {
        for (std::size_t index = 0; index < sizeof(Value); ++index) {
            bytes_[index] = static_cast<std::uint8_t>(value & 0xffU);
            value = static_cast<Value>(value >> 8U);
        }
        return *this;
    }
    DsValue& operator=(const DsValue& other) noexcept { return *this = static_cast<Value>(other); }
    DsValue& operator+=(const Value value) noexcept {
        return *this = static_cast<Value>(static_cast<Value>(*this) + value);
    }
    DsValue& operator-=(const Value value) noexcept {
        return *this = static_cast<Value>(static_cast<Value>(*this) - value);
    }
    DsValue& operator|=(const Value value) noexcept {
        return *this = static_cast<Value>(static_cast<Value>(*this) | value);
    }

private:
    std::uint8_t* bytes_;
};

using DsWord = DsValue<std::uint16_t>;
using DsDword = DsValue<std::uint32_t>;

struct MessageAt {
    std::uint16_t text = 0;
    std::uint16_t ax = 0;
    std::uint16_t di = 0;
};

// One rising or falling run of notes. A nonzero counter runs it: whenever
// counter & mask == phase the rate moves by step, and a note is played until limit.
struct SoundSweep {
    std::uint16_t counter = 0;
    std::uint8_t mask = 0;
    std::uint8_t phase = 0;
    std::int16_t step = 0;
    std::uint16_t limit = 0;
    std::uint16_t step_sound = 0;
    std::uint16_t end_sound = 0;
    bool mutes_flippers = false;
    bool drops_queue = false;         // Loses every queued sound, not only the flippers'.
    std::uint16_t echo_sound = 0;     // Each step also plays this one, at 22,000 Hz less the rate.
    std::uint16_t cleared_at_end = 0; // Instead of end_sound, which then plays again and again.
};

struct BonusLine {
    std::uint16_t count = 0;
    std::uint32_t points = 0;
    std::uint16_t text = 0;
    std::uint16_t digits = 0;
    std::uint16_t di = 0;
    bool one_digit = false; // The units overwrite the tens (EP7 cs:4350), a bug.
};

struct TableLayout {
    int table = 0;
    std::string_view name;
    std::size_t ds_size = 0;

    // Code addresses whose operands give the lamp order, its length and the fonts.
    std::uint16_t lamp_order_code = 0;
    std::uint16_t font_segment_code = 0;
    std::uint16_t font8_code = 0;
    std::uint16_t font5_code = 0;

    // Dot-matrix effects.
    std::uint16_t effect = 0; // Then its step (+1), its counter (+3) and its fade (+5).
    std::uint16_t scratch = 0;
    std::uint16_t velocity = 0;
    std::uint16_t wave = 0;
    std::uint16_t shake = 0;
    std::uint16_t sway = 0;
    std::uint16_t palette = 0; // 768 bytes, 8 bits per component.
    Ep1DmdTiming effect_timing;
    // The dots of a new message (EP4 cs:16C5); all white when absent. While they fade they
    // are grey, or keep the components of fading_text.
    std::optional<std::array<std::uint8_t, 3>> text_color;
    std::array<bool, 3> fading_text{true, true, true};

    std::uint16_t score = 0;
    std::uint16_t player_block = 0;
    std::uint16_t player_block_size = 0;
    std::uint16_t player_block_pointers = 0;
    std::uint16_t player = 0; // One-based, then the number of players.
    std::uint16_t ball = 0;
    std::uint16_t balls = 0;
    std::uint16_t last_player = 0;
    std::uint16_t scores_clock = 0;
    std::uint16_t between_balls = 0;
    std::uint16_t ball_start_score = 0;
    std::uint16_t score_dirty = 0;
    std::uint16_t lamps = 0; // The phase; the first slot follows.
    std::uint16_t attract_lamps = 0;
    std::uint16_t lane_lamps = 0; // Shown while the ball waits on the plunger (EP9 cs:1249).
    // From this slot on, lamps are palette colours that glow and fade (EP3 cs:3B5A), the
    // first one being color_lamps. Zero when the table has none.
    std::uint8_t first_color_lamp = 0;
    std::uint8_t color_lamps = 0;
    bool faint_color_lamps = false; // State 0xfe halves the shifted light (EP5 cs:325E).
    std::uint16_t show_lists = 0; // Three lists, zero when the table has none.
    std::uint16_t show_index = 0;
    std::uint16_t show_frames = 0;
    std::uint16_t flash_slot = 0; // One-based, then its frames.
    std::uint16_t flash_count = 1;  // As many slots side by side,
    std::uint16_t flash_frames = 1; // and how far their frames are.

    std::uint16_t queue = 0; // Then its delay (+2).
    std::uint16_t rate = 0;
    std::uint16_t now = 0;
    bool now_drops_queue = true;
    std::array<SoundSweep, 4> sweeps{};

    std::uint16_t hint = 0; // Then its frames (+2) and the text table (+4).
    std::uint16_t hint_limit = 0;
    std::uint16_t hint_frames = 280;
    std::uint16_t hint_ax = 6;
    std::uint16_t hint_di = 0x5f00;
    std::uint16_t hint_second_di = 0x7800;
    bool sensors_need_ball_pixels = false;
    std::uint16_t lane_rng = 0;
    std::uint16_t skill_lane = 0;
    std::uint16_t mode = 0;
    std::uint16_t mode_seconds = 0;
    std::uint16_t mode_frames = 0; // Just after the seconds when absent.

    std::uint16_t scroll = 0;
    std::uint16_t view_speed = 0;
    std::uint16_t manual_scroll = 0;
    std::uint16_t lowest_row = 0;
    std::uint16_t split_shown = 0x1b9; // Video line of the score panel, then without it.
    std::uint16_t lowest_row_full = 279; // The lowest ball row the view centres without a panel.
    std::uint16_t nudge_jump = 10;       // Rows.
    std::size_t view_slots = 5;          // The balls the view follows.
    bool view_rests_low = false;         // Without a ball: the bottom of the table, not the top.
    std::uint8_t intro_passes = 17;      // Of the palette, from black.

    std::uint16_t number = 0; // The shared ten-character number.
    std::uint16_t bonus_total = 0;
    std::uint16_t bonus_multiplier = 0;

    MessageAt prompt;
    std::uint8_t prompt_counter = 50; // How far in its life it starts.
    std::uint8_t prompt_lamp = 0;
    MessageAt launch; // Of a new ball only.
    // The older tables have no bonus screen, no prompt at the end and no pause between two
    // balls: the last message shows for one frame more and the next ball is ready.
    bool plain_ball_end = false;
    MessageAt try_again;
    MessageAt shoot_again; // Appended line, but a message of its own with plain_ball_end.
    MessageAt press_enter; // Appended line.
    MessageAt game_over;
    MessageAt tilt;
    MessageAt quit;
    MessageAt tracking;
    std::uint16_t tracking_keys = 0;
    std::uint16_t tracking_keys_di = 0xaf27;
    std::uint16_t option_di = 0xe740; // Of the music and sound messages.
    std::uint16_t music_on = 0;
    std::uint16_t music_off = 0;
    std::uint16_t no_music = 0;
    std::uint16_t sound_on = 0;
    std::uint16_t sound_off = 0;
    std::uint16_t scores_title = 0;
    std::array<std::uint16_t, 4> player_names{};
    std::uint16_t go_player_table = 0; // One text per player, or a single one with a digit.
    std::uint16_t go_player = 0;
    std::uint16_t go_player_digit = 0;
    std::uint16_t go_player_di = 0xe79e;
    std::uint16_t score_name_di = 0x5de2; // The waiting screen's first row: the name, the
    std::uint16_t score_di = 0x5e5a;      // score, and the larger one of the last player.
    std::uint16_t large_score_di = 0;
    MessageAt demo_text;
    bool demo_hides_messages = false; // All of them say DEMO (EP6 cs:15AF).
    bool demo_holds_plunger = false; // The demo never lets it go (EP3 cs:0916), a bug.
    std::uint16_t panel_ball = 0;
    std::uint16_t panel_ball_digit = 0;
    std::uint16_t panel_player = 0;
    std::uint16_t panel_player_digit = 0;

    MessageAt bonus_title;
    MessageAt no_bonus;
    MessageAt multiplier_line;
    std::uint16_t multiplier_digit = 0;
    std::uint16_t bonus_total_di = 0;
    std::span<const BonusLine> bonus_lines;
};

class TableRules : public RulesRuntime {
public:
    static constexpr std::uint16_t font8 = Ep1DmdKernel::append_font8_routine;
    static constexpr std::uint16_t font5 = Ep1DmdKernel::append_font5_routine;

    void set_options(const GameOptions& options);
    const GameOptions& options() const noexcept { return options_; }
    const TableLayout& layout() const noexcept { return at_; }
    int table() const noexcept override { return at_.table; }
    bool sensors_need_ball_pixels() const noexcept override { return at_.sensors_need_ball_pixels; }

    void reset() final;
    void new_game(ClassicPhysics& physics) final;
    void frame_start(ClassicPhysics& physics) override;
    void frame_timers(ClassicPhysics& physics) override;
    void frame_counters(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    void before_plunger(ClassicPhysics& physics) override;
    bool moves_view(ClassicPhysics& physics) override;
    void nudged() override;
    void before_gravity(ClassicPhysics& physics) override;
    void after_gravity(ClassicPhysics& physics) override;
    void flipper_leaves_rest(bool left) override;
    void plunger_released(ClassicPhysics& physics) override;
    void tilt_started() override;
    bool simulation_paused() const noexcept override {
        return final_screen_ != FinalScreen::none || play_interrupted();
    }
    void paused_frame(ClassicPhysics& physics) override;
    void frame_keys(ClassicPhysics& physics, FramePoint point) override;
    std::optional<FramePoint> take_resume_point() noexcept override {
        return std::exchange(resume_point_, std::nullopt);
    }
    bool play_interrupted() const noexcept override { return interruption_ != Interruption::none; }
    bool left_game() const noexcept override { return left_game_; }
    void wall_contact(std::size_t hits, std::int16_t vy) override;
    void serve_drained(ClassicPhysics& physics) override;
    void serve_delay(ClassicPhysics& physics, std::uint8_t remaining) override;
    bool serve_when_empty_each_frame() const noexcept override { return true; }
    std::optional<std::uint16_t> variable(std::uint16_t address) const noexcept override;
    void clear_variable(std::uint16_t address) noexcept override { b(address) = 0; }
    void set_variable(std::uint16_t address, std::uint16_t value) noexcept override { w(address) = value; }

    std::uint32_t score(std::size_t player) const noexcept override;
    std::size_t current_player() const noexcept override;
    std::size_t player_count() const noexcept override { return options_.players; }
    std::uint8_t balls_remaining() const noexcept override;
    int ball_number() const noexcept override { return b(at_.ball); }
    bool music_on() const noexcept override {
        return music_on_ && interruption_ != Interruption::intro_fade;
    }
    bool game_over() const noexcept override { return game_over_; }
    std::uint64_t score_refreshes() const noexcept override { return score_refreshes_; }
    const PresentationState* presentation() const noexcept override { return &presentation_; }

    // The live data segment. Tests compare and patch it; nothing else writes to it.
    std::span<std::uint8_t> data_segment() noexcept { return ds_; }
    std::size_t lamp_count() const noexcept { return lamp_count_; }

protected:
    // The layout must outlive the object: every table keeps its own as a constant.
    TableRules(const TableLayout& layout, const engine::PhysicsData& data, const core::MzImage& executable);

    // What each table adds.
    virtual void ball_ended(ClassicPhysics& physics) = 0; // Resets at the very start of the ball end.
    virtual void tilt_penalty() {}               // Besides the bonus counters.
    virtual bool shoot_again() { return false; } // Consumes the flag.
    virtual void ball_started(ClassicPhysics& physics) = 0;
    virtual void play_began() {} // Of a new game, with its first ball.
    virtual void left_lane(ClassicPhysics& physics) { static_cast<void>(physics); } // On every launch.
    virtual void flippers_pressed() {} // Either key, once until both are up.
    virtual void before_scan(ClassicPhysics& physics) { static_cast<void>(physics); }
    virtual void plain_bonus() {} // Adds it all, with plain_ball_end.
    virtual void message_called() {} // Even when the text does not fit.
    virtual void message_accepted() {}
    virtual void more_bonus() {} // Lines after the counted ones, added to the total.
    virtual void ball_end(ClassicPhysics& physics);
    virtual void screen_refreshed() {} // Every frame outside play too (EP8 cs:0240).
    // For colours the rules move inside the palette the fades work on, after each pass.
    virtual void palette_raised(std::uint8_t pass) { static_cast<void>(pass); } // From one on.
    virtual void palette_dimmed() {}

    std::vector<std::uint8_t>& ds() noexcept { return ds_; }
    std::uint8_t& b(const std::uint32_t address) noexcept { return ds_[address & 0xffffU]; }
    std::uint8_t b(const std::uint32_t address) const noexcept { return ds_[address & 0xffffU]; }
    DsWord w(const std::uint32_t address) noexcept { return DsWord(ds_.data() + (address & 0xffffU)); }
    std::uint16_t w(const std::uint32_t address) const noexcept { return read<std::uint16_t>(address); }
    DsDword d(const std::uint32_t address) noexcept { return DsDword(ds_.data() + (address & 0xffffU)); }
    std::uint32_t d(const std::uint32_t address) const noexcept { return read<std::uint32_t>(address); }

    void lamp(std::size_t slot, std::uint8_t state);
    void lamps(std::initializer_list<std::uint8_t> slots, std::uint8_t state);
    // The slot is lit now and settles as unlit after some frames.
    void flash(std::uint8_t slot, std::uint8_t frames, std::uint16_t index = 0);
    void redraw_lamps();
    void add_score(std::uint32_t points) noexcept { d(at_.score) += points; }
    void refresh_score() { refresh_score(d(at_.score)); }
    virtual void refresh_score(std::uint32_t value);
    void award(std::uint32_t points) {
        add_score(points);
        refresh_score();
    }
    virtual void message(std::uint16_t text, std::uint16_t ax, std::uint16_t di);
    void message(const MessageAt& at) { message(at.text, at.ax, at.di); }
    virtual void line(std::uint16_t text, std::uint16_t routine, std::uint16_t di);
    // A second font5 line centred like the first.
    void centred_line(std::uint16_t text, std::uint16_t di);
    // Formats value in the shared buffer after blanking its first characters.
    void number(std::uint32_t value, std::size_t blanks = 10);
    void digits(std::uint16_t address, std::uint16_t value) noexcept; // Two, the first may be blank.
    void sound(const std::uint16_t ax) noexcept { w(at_.queue) = ax; }
    void sound_now(const std::uint16_t ax, const std::uint16_t rate) noexcept {
        w(at_.rate) = rate;
        w(at_.now) = ax;
    }
    void sweep(std::size_t index, std::uint16_t rate, std::uint16_t step_sound, std::uint16_t end_sound = 0) noexcept;
    std::uint32_t bonus_screen();
    // One second of the timed mode: false when nothing changed.
    enum class ModeTick : std::uint8_t { none, second, over };
    ModeTick mode_second() noexcept;
    void clear_mode() noexcept;
    bool running() const noexcept { return !game_over_; }
    void set_animation(std::size_t sequence, std::uint8_t frame);
    void set_color(std::uint8_t index, std::uint8_t red, std::uint8_t green, std::uint8_t blue);
    // The last digits of value, side by side on the playfield.
    void playfield_number(std::uint16_t x, std::uint16_t y, std::uint32_t value, std::size_t count);
    void start_show(const std::uint16_t list, const std::uint16_t frames) noexcept {
        w(at_.show_index) = list;
        w(at_.show_frames) = frames;
    }
    void show_next_hint();
    void waiting_screens();
    void sounds(const ClassicPhysics& physics);
    // The flipper keys turn four lane lights; the skill lane keeps blinking.
    void lane_change(std::uint16_t lanes, std::uint8_t first_lamp);
    PresentationState& shown() noexcept { return presentation_; }
    bool next_player(); // False when the game is over.
    void end_screens();
    virtual void start_ball(ClassicPhysics& physics);
    void show_scores(bool final);
    virtual void redraw_panel(bool tilted);
    void clear_bonus_counts() noexcept;
    void darken(const unsigned passes) { set_dim(dim_passes_ + passes); }

    const TableLayout& at_;

    // What the dot panel of the later tables does differently.
    virtual void memory_reset() {} // The data segment has its first values again.
    virtual void begin_play();
    virtual void render_message(const ClassicPhysics& physics);
    virtual void intro_frame(ClassicPhysics& physics);
    virtual void publish_dmd();
    virtual void dim_text();
    virtual void hint_due() {}
    virtual void open_pause();
    virtual void close_question(const ClassicPhysics& physics, unsigned frame);
    virtual void publish_view();

    std::vector<std::uint8_t> string_at(std::uint16_t address) const;
    void play(std::uint16_t ax, const ClassicPhysics& physics);
    void store_player();
    void update_lamps(std::uint32_t phase_address);
    void sync(const ClassicPhysics& physics);
    void finish_game(ClassicPhysics& physics);
    void set_dim(unsigned passes);
    // The descriptions renderers and tools read; the dots are drawn apart.
    void describe_message(std::uint16_t text, std::uint16_t ax, std::uint16_t di, std::vector<std::uint8_t> bytes);
    void describe_line(std::uint16_t text, std::uint16_t routine, std::uint16_t di, std::vector<std::uint8_t> bytes);
    std::uint32_t mode_frames() const noexcept {
        return at_.mode_frames != 0 ? at_.mode_frames : at_.mode_seconds + 2U;
    }
    const Ep1DmdKernelData& dmd_data() const noexcept { return dmd_data_; }
    std::uint32_t player_score(const std::size_t player) const noexcept { // As stored at the end of a turn.
        return d(block(player) + static_cast<std::uint32_t>(at_.score - at_.player_block));
    }

    PresentationState presentation_{};
    std::uint64_t score_refreshes_ = 0;
    bool left_game_ = false;
    bool panel_wanted_ = true;
    bool panel_hidden_by_player_ = false;
    std::uint8_t panel_motion_ = 0; // One hides it, two shows it.
    std::uint16_t split_line_ = 0;
    std::uint8_t dim_passes_ = 0;
    std::uint16_t view_scroll_ = 0;
    enum class FinalScreen : std::uint8_t { none, prompt, fade, game_over, scores, leaving };
    FinalScreen final_screen_ = FinalScreen::none;
    enum class Interruption : std::uint8_t {
        none, pause_held, pause_idle, pause_leave, quit, quit_no, quit_yes, tracking, tracking_done,
        intro_fade, intro_scroll, ball_hold,
    };
    Interruption interruption_ = Interruption::none;
    std::uint8_t interruption_frames_ = 0;
    std::uint8_t hold_frames_ = 0;

private:
    template <typename Value>
    Value read(const std::uint32_t address) const noexcept {
        Value value = 0;
        for (std::size_t index = sizeof(Value); index-- > 0;) {
            value = static_cast<Value>((value << 8U) | ds_[(address & 0xffffU) + index]);
        }
        return value;
    }
    std::uint16_t block(std::size_t player) const noexcept {
        return w(at_.player_block_pointers + 2U * static_cast<std::uint32_t>(player));
    }
    void plain_ball_end(ClassicPhysics& physics);
    void update_color_lamp(std::uint8_t& state, std::size_t index);
    void update_lamp_flash();
    void clear_message();
    bool continue_pressed(const ClassicPhysics& physics) noexcept;
    void interrupted_frame(ClassicPhysics& physics);
    void play_demo(ClassicPhysics& physics);
    void panel_and_audio_keys(const ClassicPhysics& physics);
    std::uint16_t view_target(const ClassicPhysics& physics) const noexcept;
    std::uint8_t full_grey() const noexcept { return static_cast<std::uint8_t>(b(at_.palette + 765U) >> 2U); }

    std::vector<std::uint8_t> initial_ds_;
    std::vector<std::uint8_t> ds_; // 64 KiB and two spare bytes, so that no read can leave it.
    std::size_t ds_file_offset_ = 0;
    std::array<std::uint8_t, 256> lamp_order_{};
    std::uint8_t lamp_phase_limit_ = 0;
    std::vector<std::array<std::uint8_t, 4>> color_shifts_; // Red, green, blue, fades out only.
    std::size_t lamp_count_ = 0;
    Ep1DmdKernelData dmd_data_;
    Ep1DmdKernel dmd_;
    GameOptions options_{};
    bool game_over_ = false;
    bool flippers_held_ = false;
    bool sound_on_ = true;
    bool music_on_ = true;
    std::uint8_t key_delay_ = 20; // Shared by the option keys.
    std::uint8_t demo_hold_ = 0;
    std::uint8_t demo_still_ = 0;
    std::array<std::uint16_t, 3> demo_x_{};
    std::array<std::uint16_t, 3> demo_y_{};
    std::uint8_t demo_flippers_ = 0;
    bool bonus_visible_ = false;
    bool continue_armed_ = false;
    std::uint16_t final_frames_ = 0;
    enum class FinalKey : std::uint8_t { wait_release, wait_press, pressed };
    FinalKey final_key_ = FinalKey::wait_press;
    std::optional<FramePoint> resume_point_;
    bool add_ball_ = false;
};

// The rules of a table after EP1, or null when they are not written yet.
std::unique_ptr<TableRules> make_table_rules(const engine::PhysicsData& data, const core::MzImage& executable);
bool table_rules_available(int table) noexcept;
// EP1 has its own runtime; the other tables come from make_table_rules.
bool game_rules_available(int table) noexcept;

} // namespace epic::game
