#pragma once

#include "engine/audio.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace epic::audio {

// The deterministic game clock used by ClassicPhysics. Sample positions are
// calculated with integer arithmetic: floor(frame * output_rate * 50 / 2997).
inline constexpr std::uint32_t game_frame_rate_numerator = 2997;
inline constexpr std::uint32_t game_frame_rate_denominator = 50;
inline constexpr std::int32_t default_sfx_rate_hz = 11000;
inline constexpr std::size_t voice_count = 4;

std::uint64_t frame_to_sample(std::uint64_t frame, std::uint32_t output_rate);
// Ceiling of the same rational duration, so every requested game frame is
// covered by the offline output. Zero game frames produce zero sample frames.
std::uint64_t game_frames_to_samples(std::uint64_t frames, std::uint32_t output_rate);

// EP1's fallback pan is min(ball_x / 20, 15), using the ball's unsigned 16-bit
// x coordinate. This position is classic input semantics; the stereo gain law
// below is an estimate, not a measured MASI balance law.
int pan_for_ball_x(std::int32_t ball_x) noexcept;

enum class Interpolation : std::uint8_t {
    nearest,
    linear,
};

struct MixerOptions {
    Interpolation interpolation = Interpolation::nearest;
    float master_volume = 0.9F;
    float sfx_volume = 0.5F;
};

struct SfxCommand {
    std::int32_t sample = 0;
    std::int32_t rate_hz = default_sfx_rate_hz;
    // Optional continuous pitch sweep support. Original table sweeps are
    // retrigger trains and should be scheduled as separate start commands.
    std::int32_t sweep_per_frame = 0;
    std::int32_t sweep_frames = 0;
    // -1 = centred (both gains 1); 0..15 = estimated stereo balance law.
    std::int32_t pan = -1;
};

struct VoiceState {
    bool active = false;
    std::int32_t sample = -1;
    std::size_t sample_offset = 0;
    std::size_t sample_length = 0;
    std::uint64_t position = 0; // 16.16 source-sample position.
    std::uint64_t step = 0;     // 16.16 source samples per output frame.
    std::int32_t rate_hz = 0;
    std::int32_t sweep_per_frame = 0;
    std::int32_t sweep_frames_left = 0;
    float gain_left = 1.0F;
    float gain_right = 1.0F;
    std::uint64_t started_serial = 0;
};

// SDL-independent four-voice SFX mixer. All sample storage, voice objects and
// scratch-free render state are created by the constructors. start/stop/render
// do not allocate, which also makes render suitable for an audio callback when
// its spans refer to preallocated buffers.
class SfxMixer {
public:
    SfxMixer(const engine::SfxBank& bank, std::uint32_t output_rate,
             MixerOptions options = {});
    SfxMixer(const std::vector<std::vector<std::int8_t>>& samples, std::uint32_t output_rate,
             MixerOptions options = {});

    SfxMixer(const SfxMixer&) = delete;
    SfxMixer& operator=(const SfxMixer&) = delete;

    // Valid starts select voices 1, 2, 3, 0, ... and replace the previous
    // occupant. Thus a fifth concurrent effect replaces the oldest. Invalid
    // sample ids, empty samples and non-positive rates consume no voice.
    bool start(const SfxCommand& command) noexcept;
    void stop(std::size_t voice) noexcept;
    void stop_all() noexcept;

    void set_volumes(float master, float sfx) noexcept;
    void set_interpolation(Interpolation interpolation) noexcept { options_.interpolation = interpolation; }

    // Overwrites both spans with mixed, master-scaled and hard-clipped float
    // stereo samples. Sweeps advance at exact integer game-frame sample ticks.
    void render(std::span<float> left, std::span<float> right);

    std::uint32_t output_rate() const noexcept { return output_rate_; }
    std::size_t sample_count() const noexcept { return sample_offsets_.size(); }
    std::size_t round_robin() const noexcept { return round_robin_; }
    std::uint64_t sample_clock() const noexcept { return sample_clock_; }
    std::uint64_t frame_index() const noexcept { return frame_index_; }
    Interpolation interpolation() const noexcept { return options_.interpolation; }
    float master_volume() const noexcept { return options_.master_volume; }
    float sfx_volume() const noexcept { return options_.sfx_volume; }
    const std::array<VoiceState, voice_count>& voices() const noexcept { return voices_; }
    const VoiceState& voice(std::size_t index) const { return voices_.at(index); }

private:
    void prepare(std::uint32_t output_rate, MixerOptions options);
    void append_sample(std::span<const std::int8_t> sample);
    std::uint64_t step_for_rate(std::int32_t rate) const noexcept;
    void advance_frame_tick();
    void render_segment(std::size_t frames, std::span<float> left, std::span<float> right) noexcept;

    std::uint32_t output_rate_ = 0;
    MixerOptions options_{};
    std::vector<float> pcm_;
    std::vector<std::size_t> sample_offsets_;
    std::vector<std::size_t> sample_lengths_;
    std::array<VoiceState, voice_count> voices_{};
    std::size_t round_robin_ = 0;
    std::uint64_t start_serial_ = 0;
    std::uint64_t sample_clock_ = 0;
    std::uint64_t frame_index_ = 0;
    std::uint64_t next_tick_ = 0;
};

} // namespace epic::audio
