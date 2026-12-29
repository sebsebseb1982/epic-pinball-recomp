// Optional table-rules boundary for the deterministic classic engine.
//
// This is a small semantic C++ API, not an interpreter for lifted rule graphs.
// ClassicPhysics owns the scan and physics state; a RulesRuntime implements only
// the explicitly reconstructed table handlers. The pointer attached to
// ClassicPhysics is non-owning and must outlive the attachment.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace epic::game {

class ClassicPhysics;

// Mutable working copy passed through one sensor dispatch. ClassicPhysics
// commits layer unconditionally and x/y/vx/vy only when writeback is nonzero,
// matching gravityAndScan rather than writing directly to a ball mid-scan.
struct SensorContext {
    ClassicPhysics* physics = nullptr;
    std::size_t ball_index = 0;
    std::uint8_t value = 0;
    std::uint8_t layer = 0;
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t vx = 0;
    std::int16_t vy = 0;
    std::uint8_t writeback = 0;
    std::uint8_t lockout = 0;
    std::uint8_t cooldown = 0;
    bool tilted = false;
    // Where the scan is, from the ball's first row on: a register that some rules use by mistake.
    std::uint16_t scan_offset = 0;

    bool operator==(const SensorContext&) const = default;
};

enum class RuleEventKind : std::uint8_t {
    audio,
    audio_sweep,
    lamp,
    message,
    unsupported,
    score_refresh,
    ball_lost,
    new_game,
    game_over,
    number_text,
    audio_rate,
};

// Presentation-related events are diagnostics. They do not play audio. The
// optional PresentationState below is the only producer-to-renderer contract for
// lamps and dot-matrix messages; legacy event logs remain available for traces.
// handler must have static storage duration (all implementations use literals).
struct RuleEvent {
    RuleEventKind kind = RuleEventKind::unsupported;
    std::string_view handler{};
    std::uint32_t value = 0;
    std::uint32_t auxiliary = 0;
    std::uint32_t extra = 0;
    bool operator==(const RuleEvent&) const = default;
};

// A sound the table really starts, after its queue, delay and sweeps. RuleEvent audio
// records are only the handlers' requests, kept stable for traces.
struct SoundPlay {
    std::uint8_t sample = 0;
    std::uint8_t pan = 0; // 0 left .. 15 right.
    std::uint16_t rate_hz = 0;
    bool operator==(const SoundPlay&) const = default;
};

enum class MessageEffectSupport : std::uint8_t {
    static_only,
    unsupported,
    animated,
};

// A message is referenced by its location in the user's EXE/DS, never by text
// embedded in the port. bytes is the bounded live DS copy, including any digit
// patches made by the reconstructed handler.
struct MessageRef {
    std::uint32_t exe_offset = 0;
    std::uint32_t ds_offset = 0;
    std::uint16_t mode_word = 0; // AX: AH font/centring, AL effect.
    std::uint8_t mode = 0;       // AL.
    std::int32_t position = 0;   // DI.
    std::vector<std::uint8_t> bytes;
    std::int32_t frames_remaining = -1;
    std::int64_t serial = -1;
    std::int64_t render_frames = -1;
    std::int32_t counter = -1;
    MessageEffectSupport effect_support = MessageEffectSupport::unsupported;
    bool operator==(const MessageRef&) const = default;
};

struct TextRef {
    std::uint32_t exe_offset = 0;
    std::uint32_t ds_offset = 0;
    std::int32_t position = 0;
    std::uint32_t routine = 0;
    std::vector<std::uint8_t> bytes;
    std::int64_t message_serial = -1;
    // EP1 port-only timeline bookkeeping: the FIRST message render_frames ordinal
    // eligible to plot this line. EP1 producers stamp completed_renders + 1, so an
    // append between ticks cannot alter the last shown frame or move retroactively.
    std::int64_t after_renders = -1;
    bool operator==(const TextRef&) const = default;
};

// Last frame plotted by a table's strict dot-matrix kernel. When engaged it is the
// only DMD source for renderers; MessageRef/TextRef remain descriptive metadata.
struct StrictDmdFrame {
    std::vector<std::uint16_t> dots; // Window offsets y*320+x, in plot order.
    std::uint8_t grey = 0;           // VGA DAC index 255, 6-bit.
    bool visible = false;
    // The three components instead of grey, for the tables with coloured dots.
    std::optional<std::array<std::uint8_t, 3>> color;
    bool operator==(const StrictDmdFrame&) const = default;
};

// The dot panel of EP9 to EP13, below the table: a first row, then 29 of the ground colour,
// and one palette index per dot. Index 255 is red while a message uses it.
struct DotPanel {
    std::vector<std::uint16_t> dots; // y*320+x inside the panel, in drawing order.
    std::vector<std::uint8_t> colors;
    std::uint8_t first_row = 0;
    std::uint8_t ground = 0;
    std::optional<std::uint8_t> red; // 6-bit DAC level; otherwise the palette's own colour.
    bool visible = false;            // Black until the first message.
    bool operator==(const DotPanel&) const = default;
};

// The score-panel text a table redraws at ball changes: a colour byte, then font8
// cells from the live DS, digits included.
struct StatusPanel {
    std::vector<std::uint8_t> ball;
    std::vector<std::uint8_t> player;
    bool operator==(const StatusPanel&) const = default;
};

// What the original shows of the 320x400 table: the first row of the window and the
// video line (two per row, 480 in all) where the score panel starts.
struct TableView {
    std::uint16_t scroll = 0;
    std::uint16_t split_line = 0x1b9;
    bool operator==(const TableView&) const = default;
};

// One colour the table changes by itself, in 6-bit DAC components.
struct PaletteColor {
    std::uint8_t index = 0;
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    bool operator==(const PaletteColor&) const = default;
};

struct LampDraw {
    std::uint8_t slot = 0;
    std::uint8_t sprite = 0; // 1 a, 2 b.
    bool operator==(const LampDraw&) const = default;
};

struct LampWrite {
    std::string_view handler{}; // Static storage duration, as for RuleEvent.
    std::uint32_t slot = 0;
    std::uint8_t state = 0;
    bool operator==(const LampWrite&) const = default;
};

// One of the score's big digits, 0 to 9 or 10 for a blank one, drawn on the playfield.
struct PlayfieldDigit {
    std::uint16_t x = 0;
    std::uint16_t y = 0;
    std::uint8_t glyph = 10;
    bool operator==(const PlayfieldDigit&) const = default;
};

// Additive snapshot shared by rules (producer) and platform renderers
// (consumers). A null RulesRuntime::presentation() means that this slice has no
// presentation fields, preserving physics-only and M3a compatibility paths.
struct PresentationState {
    std::array<std::uint32_t, 4> scores{};
    std::size_t current_player = 0;
    std::size_t player_count = 1;
    int ball_number = 1;
    bool tilted = false;
    bool game_over = false;
    std::vector<bool> lamps; // True only when lampSprites[i] == 1 (record a).
    std::vector<std::uint8_t> lamp_states;
    std::uint8_t lamp_phase = 1;
    std::vector<LampWrite> lamp_writes; // Exact handler ops, distinct from lamp_update draws.
    std::vector<std::uint8_t> lamp_sprites; // 0 never drawn, 1 a, 2 b.
    std::vector<LampDraw> lamp_draws;       // Actual lamp_update order this frame.
    // The frame each animated object of the table shows, by sprite sequence; the empty
    // value leaves the playfield as it is.
    std::vector<std::optional<std::uint8_t>> animations;
    std::optional<bool> centre_shown; // EP8's six centre pictures, one way or the other.
    std::vector<PlayfieldDigit> playfield_digits; // They stay until others replace them.
    std::uint64_t lamp_update_serial = 0;   // Incremented once per lamp_update call.
    std::optional<MessageRef> message;
    // EP1 append-ordered immutable byte snapshots for the current message serial.
    // Persistent across platform renders/frame_start; cleared on accepted message
    // replacement, expiry and rules reset. Renderer calls never consume this history.
    std::vector<TextRef> texts;
    // Engaged only by the EP1 strict-DMD kernel; absent from legacy traces.
    std::optional<StrictDmdFrame> strict_dmd;
    std::optional<DotPanel> dot_panel; // Instead of strict_dmd and of the score strip.
    // Original ball cycle only. Each pass removes (v>>3)+1 from every nonzero 6-bit
    // DAC component; zero is the full palette.
    std::uint8_t palette_dim_passes = 0;
    // Fade-in passes shown so far, each adding ((target-v)>>3)+1. Seventeen end the intro
    // just short of the full palette, which the first launch then loads.
    std::optional<std::uint8_t> palette_rise_passes;
    std::uint8_t palette_rise_shift = 3; // 4 from EP9 on.
    std::vector<PaletteColor> palette_colors; // Over the palette, faded or not.
    std::optional<StatusPanel> status_panel;
    std::optional<std::uint32_t> panel_score; // What the panel shows until the next refresh.
    std::optional<TableView> view; // Original ball cycle only.
    bool demo = false;             // The demo has no score panel at all.
    bool pause_banner = false; // EP1 cs:0DD8, over the cleared score panel.
    std::vector<RuleEvent> audio_events; // Diagnostic only; no playback claim.
    // Kept even after message expiry so timeout/serial traces remain explicit.
    std::uint64_t message_serial = 0;
    std::uint64_t message_render_frames = 0;
    std::uint16_t message_counter = 0;
    std::uint8_t message_effect = 0;
    bool operator==(const PresentationState&) const = default;
};

// The command line PINBALL.EXE gives a table (EP1 cs:0000..00CA).
struct GameOptions {
    std::size_t players = 1; // 1..4.
    unsigned balls = 3;      // 1..9.
    int gravity = 0;         // -1..1, added to the table's gravity.
    bool demo = false;       // One player, played by the table until a key is pressed.
    bool sound = true;
    bool music = true;
    bool music_available = true; // False without a sound device.
    // Not an original option: the fade-in and the scroll down the table before each game.
    bool intro = false;
    // Started by the menu: after its scores a finished game fades out and leaves, as the
    // original always does. Otherwise the scores stay until a new game.
    bool returns_to_menu = false;
    bool operator==(const GameOptions&) const = default;
};

// Where the original's main loop reads the keys that stop it: P before the nudges
// (EP1 cs:0DCB), Escape and Q after them (cs:0E8A). T goes with P; Enter, M and S with Q.
enum class FramePoint : std::uint8_t { before_nudge, after_nudge };

class RulesRuntime {
public:
    virtual ~RulesRuntime() = default;

    virtual void reset();
    virtual void new_game(ClassicPhysics& physics);
    virtual void frame_start(ClassicPhysics& physics);
    // EP1 cs:06E2..0711: after extra-gravity decay, before frame counters.
    virtual void frame_timers(ClassicPhysics& physics);
    // EP1 cs:09DC..0A17: RNG and frame counters after frame_timers.
    virtual void frame_counters(ClassicPhysics& physics);
    // EP1 cs:0A0D..0A14: after the lockout/cooldown decrements, before the drain test.
    virtual void mode_timer(ClassicPhysics& physics);
    // EP1 cs:0A9A: the view follows the balls, after the drain test, before the plunger.
    virtual void before_plunger(ClassicPhysics& physics);
    // EP1 cs:0B03: true when the player moves the view, which holds the plunger still.
    virtual bool moves_view(ClassicPhysics& physics);
    // EP1 cs:0E37: a nudge was accepted.
    virtual void nudged();
    virtual void before_gravity(ClassicPhysics& physics);
    virtual void after_gravity(ClassicPhysics& physics);
    virtual bool dispatch_sensor(SensorContext& context);
    virtual void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact);
    virtual void tilted_kicker() {} // A kicker touched by a tilted ball does not kick.
    // Physics-step moments that only make noise. Nothing is recorded in traces.
    virtual void flipper_leaves_rest(bool left);
    virtual void plunger_released(ClassicPhysics& physics);
    virtual void tilt_started();
    // While true a frame only runs frame_start and paused_frame: no ball, flipper,
    // timer or lamp moves, as in the original's blocking end-of-game loop.
    virtual bool simulation_paused() const noexcept;
    virtual void paused_frame(ClassicPhysics& physics);
    // A pause opened here stops the frame half-way. When it ends, resume_point names
    // the place (once) and the rest of that same frame runs; empty means nothing is left.
    virtual void frame_keys(ClassicPhysics& physics, FramePoint point);
    virtual std::optional<FramePoint> take_resume_point() noexcept;
    // The pause or quit screen is up: the view does not move either.
    virtual bool play_interrupted() const noexcept;
    // The player confirmed the quit screen. game_over() is true as well.
    virtual bool left_game() const noexcept;
    // Before each collision response: probe hits and vertical speed of the ball.
    virtual void wall_contact(std::size_t hits, std::int16_t vy);
    virtual void balls_touched(); // Two balls are close enough to collide (EP3 cs:16BC).
    virtual void ball_lost(ClassicPhysics& physics);
    virtual void drain(ClassicPhysics& physics);
    // One ball just left through the bottom; drain follows once every slot was tested.
    virtual void slot_drained(ClassicPhysics& physics, std::size_t slot);
    virtual void serve_drained(ClassicPhysics& physics);
    virtual void serve_delay(ClassicPhysics& physics, std::uint8_t remaining);
    // Original EP1 drain evaluates its decoded empty threshold every frame.
    // Default false retains the simplified new-drain-only transition.
    virtual bool serve_when_empty_each_frame() const noexcept;

    // Words of the table's memory that the physics also reads or clears (gravity terms, the
    // flag cleared when a ball moves to slot 0). Empty leaves them to the physics.
    virtual std::optional<std::uint16_t> variable(std::uint16_t address) const noexcept;
    virtual void clear_variable(std::uint16_t address) noexcept; // One byte.
    // The upper flippers tell the rules about a kick (EP4 cs:1CE8).
    virtual void set_variable(std::uint16_t address, std::uint16_t value) noexcept;

    virtual std::uint32_t score(std::size_t player) const noexcept;
    virtual std::size_t current_player() const noexcept;
    virtual std::size_t player_count() const noexcept;
    virtual std::uint8_t balls_remaining() const noexcept;
    virtual int ball_number() const noexcept; // One-based, zero when unknown.
    virtual bool music_on() const noexcept;
    virtual bool game_over() const noexcept;
    virtual std::uint64_t score_refreshes() const noexcept;
    // Null unless the runtime explicitly produces the additive M3b state.
    virtual const PresentationState* presentation() const noexcept;
    // -1 means that no colour bypasses sensor lockout. EP1 returns 0xFE.
    virtual int always_fires_value() const noexcept;
    // True when a sensor pixel only counts under the ball's drawing (EP2 cs:184F): the pixel
    // of the ball there or the next one must not be transparent.
    virtual bool sensors_need_ball_pixels() const noexcept;
    // The table these rules belong to. Zero is accepted by EP1 only (synthetic tests).
    virtual int table() const noexcept;

    std::vector<RuleEvent> take_events();
    std::vector<SoundPlay> take_sound_plays();

protected:
    void play_sound(const SoundPlay& play) { pending_sound_plays_.push_back(play); }
    void emit(RuleEventKind kind, std::string_view handler,
              std::uint32_t value = 0, std::uint32_t auxiliary = 0, std::uint32_t extra = 0);
    void log_audio(std::string_view handler, std::uint32_t id, std::uint32_t rate = 0);
    void log_audio_rate(std::string_view handler, std::uint32_t rate);
    void log_audio_sweep(std::string_view handler, std::uint32_t step_id,
                         std::uint32_t end_id, std::uint32_t rate);
    void log_lamp(std::string_view handler, std::uint32_t slot, std::uint32_t state);
    void log_message(std::string_view handler, std::uint32_t ds, std::uint32_t mode = 0);
    void log_number_text(std::string_view handler, std::uint32_t value, std::uint32_t buffer);
    void log_unsupported(std::string_view handler, std::uint32_t value, std::uint32_t detail = 0);

private:
    std::vector<RuleEvent> pending_events_;
    std::vector<SoundPlay> pending_sound_plays_;
};

} // namespace epic::game
