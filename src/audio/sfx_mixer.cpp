#include "audio/sfx_mixer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace epic::audio {
namespace {

std::uint64_t rational_sample(const std::uint64_t frame, const std::uint32_t output_rate,
                              const bool round_up) {
    if (output_rate == 0 ||
        output_rate > std::numeric_limits<std::uint32_t>::max() / game_frame_rate_denominator) {
        throw std::invalid_argument("Invalid audio output rate");
    }
    constexpr std::uint64_t divisor = game_frame_rate_numerator;
    const std::uint64_t scaled_rate = static_cast<std::uint64_t>(output_rate) *
                                      game_frame_rate_denominator;
    const std::uint64_t whole = frame / divisor;
    const std::uint64_t remainder = frame % divisor;
    if (whole != 0 && scaled_rate > std::numeric_limits<std::uint64_t>::max() / whole) {
        throw std::overflow_error("Audio frame-to-sample conversion overflow");
    }
    const std::uint64_t base = whole * scaled_rate;
    // remainder < 2997 and scaled_rate <= UINT32_MAX, so this product is
    // bounded well below UINT64_MAX even for the largest accepted rate.
    const std::uint64_t fractional = remainder * scaled_rate;
    const std::uint64_t fraction = fractional / divisor;
    if (base > std::numeric_limits<std::uint64_t>::max() - fraction) {
        throw std::overflow_error("Audio frame-to-sample conversion overflow");
    }
    std::uint64_t result = base + fraction;
    if (round_up && fractional % divisor != 0) {
        if (result == std::numeric_limits<std::uint64_t>::max()) {
            throw std::overflow_error("Audio sample-count conversion overflow");
        }
        ++result;
    }
    return result;
}

float nonnegative_finite(const float value) noexcept {
    return std::isfinite(value) && value > 0.0F ? value : 0.0F;
}

} // namespace

std::uint64_t frame_to_sample(const std::uint64_t frame, const std::uint32_t output_rate) {
    return rational_sample(frame, output_rate, false);
}

std::uint64_t game_frames_to_samples(const std::uint64_t frames, const std::uint32_t output_rate) {
    return rational_sample(frames, output_rate, true);
}

int pan_for_ball_x(const std::int32_t ball_x) noexcept {
    const auto x = static_cast<std::uint16_t>(ball_x);
    return static_cast<int>(std::min<std::uint32_t>(static_cast<std::uint32_t>(x) / 20U, 15U));
}

SfxMixer::SfxMixer(const engine::SfxBank& bank, const std::uint32_t output_rate,
                   const MixerOptions options) {
    prepare(output_rate, options);
    for (std::size_t index = 0; index < bank.samples().size(); ++index) {
        append_sample(bank.signed_samples(index));
    }
}

SfxMixer::SfxMixer(const std::vector<std::vector<std::int8_t>>& samples,
                   const std::uint32_t output_rate, const MixerOptions options) {
    prepare(output_rate, options);
    for (const auto& sample : samples) {
        append_sample(sample);
    }
}

void SfxMixer::prepare(const std::uint32_t output_rate, const MixerOptions options) {
    if (output_rate == 0) {
        throw std::invalid_argument("Audio output rate must be positive");
    }
    output_rate_ = output_rate;
    options_.interpolation = options.interpolation;
    set_volumes(options.master_volume, options.sfx_volume);
    next_tick_ = frame_to_sample(1, output_rate_);
}

void SfxMixer::append_sample(const std::span<const std::int8_t> sample) {
    if (sample.size() > std::numeric_limits<std::size_t>::max() - pcm_.size()) {
        throw std::overflow_error("SFX bank is too large");
    }
    sample_offsets_.push_back(pcm_.size());
    sample_lengths_.push_back(sample.size());
    pcm_.reserve(pcm_.size() + sample.size());
    for (const std::int8_t value : sample) {
        // Signed 8-bit PCM uses the classic full-scale divisor 128. Division
        // by a power of two is exact in float for every int8_t input.
        pcm_.push_back(static_cast<float>(value) / 128.0F);
    }
}

std::uint64_t SfxMixer::step_for_rate(const std::int32_t rate) const noexcept {
    if (rate <= 0) {
        return 0;
    }
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(rate)) << 16U) /
           static_cast<std::uint64_t>(output_rate_);
}

bool SfxMixer::start(const SfxCommand& command) noexcept {
    if (command.sample < 0 || static_cast<std::size_t>(command.sample) >= sample_offsets_.size() ||
        command.rate_hz <= 0) {
        return false;
    }
    const auto index = static_cast<std::size_t>(command.sample);
    if (sample_lengths_[index] == 0) {
        return false;
    }

    round_robin_ = (round_robin_ + 1U) % voice_count;
    VoiceState voice;
    voice.active = true;
    voice.sample = command.sample;
    voice.sample_offset = sample_offsets_[index];
    voice.sample_length = sample_lengths_[index];
    voice.rate_hz = command.rate_hz;
    voice.step = step_for_rate(command.rate_hz);
    voice.sweep_per_frame = command.sweep_per_frame;
    voice.sweep_frames_left = std::max(command.sweep_frames, 0);
    voice.started_serial = ++start_serial_;
    if (command.pan >= 0) {
        const int pan = std::clamp(command.pan, 0, 15);
        const float x = static_cast<float>(pan) / 15.0F;
        // Estimated balance law [L]: full centre gain on the nearer channel,
        // linear attenuation to zero at the opposite extreme. The actual MASI
        // pan/balance curve has not been measured.
        voice.gain_left = std::min(1.0F, 2.0F * (1.0F - x));
        voice.gain_right = std::min(1.0F, 2.0F * x);
    }
    voices_[round_robin_] = voice;
    return true;
}

void SfxMixer::stop(const std::size_t voice) noexcept {
    if (voice < voices_.size()) {
        voices_[voice].active = false;
    }
}

void SfxMixer::stop_all() noexcept {
    for (auto& voice : voices_) {
        voice.active = false;
    }
}

void SfxMixer::set_volumes(const float master, const float sfx) noexcept {
    options_.master_volume = nonnegative_finite(master);
    options_.sfx_volume = nonnegative_finite(sfx);
}

void SfxMixer::advance_frame_tick() {
    ++frame_index_;
    next_tick_ = frame_to_sample(frame_index_ + 1U, output_rate_);
    for (auto& voice : voices_) {
        if (!voice.active || voice.sweep_frames_left <= 0) {
            continue;
        }
        const std::int64_t changed = static_cast<std::int64_t>(voice.rate_hz) +
                                     static_cast<std::int64_t>(voice.sweep_per_frame);
        voice.rate_hz = static_cast<std::int32_t>(
            std::clamp<std::int64_t>(changed, 1, std::numeric_limits<std::int32_t>::max()));
        voice.step = step_for_rate(voice.rate_hz);
        --voice.sweep_frames_left;
    }
}

void SfxMixer::render_segment(const std::size_t frames, const std::span<float> left,
                              const std::span<float> right) noexcept {
    std::fill_n(left.begin(), frames, 0.0F);
    std::fill_n(right.begin(), frames, 0.0F);
    const bool linear = options_.interpolation == Interpolation::linear;
    for (auto& voice : voices_) {
        if (!voice.active) {
            continue;
        }
        const std::uint64_t end = static_cast<std::uint64_t>(voice.sample_length) << 16U;
        std::uint64_t position = voice.position;
        std::size_t index = 0;
        while (index < frames && position < end) {
            const auto source = static_cast<std::size_t>(position >> 16U);
            if (source >= voice.sample_length) {
                break;
            }
            float value = pcm_[voice.sample_offset + source];
            if (linear && source + 1U < voice.sample_length) {
                const float fraction = static_cast<float>(position & 0xffffU) * (1.0F / 65536.0F);
                const float next = pcm_[voice.sample_offset + source + 1U];
                value += (next - value) * fraction;
            }
            left[index] += value * voice.gain_left * options_.sfx_volume;
            right[index] += value * voice.gain_right * options_.sfx_volume;
            if (std::numeric_limits<std::uint64_t>::max() - position < voice.step) {
                position = end;
            } else {
                position += voice.step;
            }
            ++index;
        }
        voice.position = position;
        if (position >= end) {
            voice.active = false;
        }
    }
    for (std::size_t index = 0; index < frames; ++index) {
        left[index] = std::clamp(left[index] * options_.master_volume, -1.0F, 1.0F);
        right[index] = std::clamp(right[index] * options_.master_volume, -1.0F, 1.0F);
    }
}

void SfxMixer::render(const std::span<float> left, const std::span<float> right) {
    if (left.size() != right.size()) {
        throw std::invalid_argument("Stereo render spans must have equal lengths");
    }
    if (left.empty()) {
        return;
    }

    std::size_t done = 0;
    while (done < left.size()) {
        while (sample_clock_ >= next_tick_) {
            advance_frame_tick();
        }
        const std::uint64_t until_tick = next_tick_ - sample_clock_;
        const auto remaining = static_cast<std::uint64_t>(left.size() - done);
        const auto count = static_cast<std::size_t>(std::min(remaining, until_tick));
        if (count == 0) {
            continue;
        }
        render_segment(count, left.subspan(done, count), right.subspan(done, count));
        done += count;
        sample_clock_ += count;
        // A tick at the exact end of this block belongs before the next block
        // or before an offline event scheduled at that same sample position.
        while (sample_clock_ >= next_tick_) {
            advance_frame_tick();
        }
    }
}

} // namespace epic::audio
