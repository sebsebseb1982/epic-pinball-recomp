#include "game/rules.h"

#include "game/classic_physics.h"

#include <utility>

namespace epic::game {

void RulesRuntime::reset() {
    pending_events_.clear();
}

void RulesRuntime::new_game(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::frame_start(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::frame_timers(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::frame_counters(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::before_plunger(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

bool RulesRuntime::moves_view(ClassicPhysics& physics) {
    static_cast<void>(physics);
    return false;
}

void RulesRuntime::nudged() {}

int RulesRuntime::ball_number() const noexcept {
    const unsigned remaining = balls_remaining();
    return remaining == 0 ? 3 : (remaining <= 3 ? static_cast<int>(4U - remaining) : 0);
}

bool RulesRuntime::music_on() const noexcept {
    return true;
}

void RulesRuntime::before_gravity(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::after_gravity(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

bool RulesRuntime::dispatch_sensor(SensorContext& context) {
    static_cast<void>(context);
    return false;
}

void RulesRuntime::kicker(ClassicPhysics& physics, const std::size_t ball_index,
                          const std::uint8_t contact) {
    static_cast<void>(physics);
    static_cast<void>(ball_index);
    static_cast<void>(contact);
}

void RulesRuntime::ball_lost(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::drain(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    static_cast<void>(physics);
    static_cast<void>(slot);
}

void RulesRuntime::serve_drained(ClassicPhysics& physics) {
    ball_lost(physics);
}

void RulesRuntime::serve_delay(ClassicPhysics& physics, const std::uint8_t remaining) {
    static_cast<void>(physics);
    static_cast<void>(remaining);
}

bool RulesRuntime::serve_when_empty_each_frame() const noexcept {
    return false;
}

std::optional<std::uint16_t> RulesRuntime::variable(const std::uint16_t address) const noexcept {
    static_cast<void>(address);
    return std::nullopt;
}

void RulesRuntime::clear_variable(const std::uint16_t address) noexcept { static_cast<void>(address); }

void RulesRuntime::set_variable(const std::uint16_t address, const std::uint16_t value) noexcept {
    static_cast<void>(address);
    static_cast<void>(value);
}

bool RulesRuntime::sensors_need_ball_pixels() const noexcept { return false; }

int RulesRuntime::table() const noexcept { return 0; }

std::uint32_t RulesRuntime::score(const std::size_t player) const noexcept {
    static_cast<void>(player);
    return 0;
}

std::size_t RulesRuntime::player_count() const noexcept {
    return 1;
}

std::size_t RulesRuntime::current_player() const noexcept {
    return 0;
}

std::uint8_t RulesRuntime::balls_remaining() const noexcept {
    return 0;
}

bool RulesRuntime::game_over() const noexcept {
    return false;
}

std::uint64_t RulesRuntime::score_refreshes() const noexcept {
    return 0;
}

const PresentationState* RulesRuntime::presentation() const noexcept {
    return nullptr;
}

int RulesRuntime::always_fires_value() const noexcept {
    return -1;
}

std::vector<RuleEvent> RulesRuntime::take_events() {
    return std::exchange(pending_events_, {});
}

std::vector<SoundPlay> RulesRuntime::take_sound_plays() {
    return std::exchange(pending_sound_plays_, {});
}

void RulesRuntime::flipper_leaves_rest(const bool left) {
    static_cast<void>(left);
}

void RulesRuntime::plunger_released(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::tilt_started() {}

bool RulesRuntime::simulation_paused() const noexcept {
    return false;
}

void RulesRuntime::paused_frame(ClassicPhysics& physics) {
    static_cast<void>(physics);
}

void RulesRuntime::frame_keys(ClassicPhysics& physics, const FramePoint point) {
    static_cast<void>(physics);
    static_cast<void>(point);
}

std::optional<FramePoint> RulesRuntime::take_resume_point() noexcept {
    return std::nullopt;
}

bool RulesRuntime::play_interrupted() const noexcept {
    return false;
}

bool RulesRuntime::left_game() const noexcept {
    return false;
}

void RulesRuntime::wall_contact(const std::size_t hits, const std::int16_t vy) {
    static_cast<void>(hits);
    static_cast<void>(vy);
}

void RulesRuntime::balls_touched() {}

void RulesRuntime::emit(const RuleEventKind kind, const std::string_view handler,
                        const std::uint32_t value, const std::uint32_t auxiliary,
                        const std::uint32_t extra) {
    pending_events_.push_back({kind, handler, value, auxiliary, extra});
}

void RulesRuntime::log_audio(const std::string_view handler, const std::uint32_t id,
                             const std::uint32_t rate) {
    emit(RuleEventKind::audio, handler, id, rate);
}

void RulesRuntime::log_audio_rate(const std::string_view handler, const std::uint32_t rate) {
    emit(RuleEventKind::audio_rate, handler, rate);
}

void RulesRuntime::log_audio_sweep(const std::string_view handler, const std::uint32_t step_id,
                                   const std::uint32_t end_id, const std::uint32_t rate) {
    emit(RuleEventKind::audio_sweep, handler, step_id, end_id, rate);
}

void RulesRuntime::log_lamp(const std::string_view handler, const std::uint32_t slot,
                            const std::uint32_t state) {
    emit(RuleEventKind::lamp, handler, slot, state);
}

void RulesRuntime::log_message(const std::string_view handler, const std::uint32_t ds,
                               const std::uint32_t mode) {
    emit(RuleEventKind::message, handler, ds, mode);
}

void RulesRuntime::log_number_text(const std::string_view handler, const std::uint32_t value,
                                   const std::uint32_t buffer) {
    emit(RuleEventKind::number_text, handler, value, buffer);
}

void RulesRuntime::log_unsupported(const std::string_view handler, const std::uint32_t value,
                                   const std::uint32_t detail) {
    emit(RuleEventKind::unsupported, handler, value, detail);
}

} // namespace epic::game
