#pragma once

#include "audio/command.h"
#include "audio/psm_music.h"
#include "engine/audio.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace epic::audio {

struct TimedAudioCommand {
    std::uint64_t frame = 0;
    AudioCommand command{};
};

struct RenderedAudio {
    std::uint32_t sample_rate = 0;
    std::vector<float> left;
    std::vector<float> right;

    std::size_t frame_count() const noexcept { return left.size(); }
    bool operator==(const RenderedAudio&) const = default;
};

// Fresh mixer per call: identical bank, options, events and game-frame count
// produce identical float and WAV bytes. Events are stably ordered by frame and
// applied at floor(frame * output_rate / 59.94), before the sample at that
// position. A sweep tick at the same position is applied first by SfxMixer.
RenderedAudio render_offline(const engine::SfxBank& bank, std::uint32_t output_rate,
                             MixerOptions options,
                             std::span<const TimedAudioCommand> events,
                             std::uint64_t game_frames);
RenderedAudio render_offline(const std::vector<std::vector<std::int8_t>>& samples,
                             std::uint32_t output_rate, MixerOptions options,
                             std::span<const TimedAudioCommand> events,
                             std::uint64_t game_frames);

// Additional gains for the additive offline music path.  The SFX render keeps
// its existing MixerOptions and is not reimplemented here.  music_gain is an
// estimate, not a measured MASI balance.  Non-finite/negative gains become 0.
struct MusicMixOptions {
    float music_gain = 0.35F;
    float sfx_gain = 1.0F;
    float master_gain = 1.0F;
};

// Add PSM music to an existing deterministic SFX render, then apply gains and
// hard clipping.  A null music pointer is the compatibility path: it returns
// the original render_offline result untouched and ignores music gains.  The
// module itself is created/destroyed by the caller on the control thread.
RenderedAudio render_offline_with_music(
    const engine::SfxBank& bank, std::uint32_t output_rate, MixerOptions options,
    std::span<const TimedAudioCommand> events, std::uint64_t game_frames,
    PsmMusic* music, MusicMixOptions music_options = {});
RenderedAudio render_offline_with_music(
    const std::vector<std::vector<std::int8_t>>& samples, std::uint32_t output_rate,
    MixerOptions options, std::span<const TimedAudioCommand> events,
    std::uint64_t game_frames, PsmMusic* music, MusicMixOptions music_options = {});

// Mix into an already rendered buffer.  This is also useful for deterministic
// gain/clipping tests; nullptr leaves every float byte unchanged.
void mix_music_into(RenderedAudio& audio, PsmMusic* music,
                    MusicMixOptions options = {});

// Canonical 44-byte-header, little-endian PCM 16-bit stereo WAV. Float samples
// are hard-clipped and rounded like the reference player: round(sample*32767),
// then clamped to int16. No additional chunks are introduced.
std::vector<std::uint8_t> wav_bytes(const RenderedAudio& audio);
void write_wav(const std::filesystem::path& path, const RenderedAudio& audio);

} // namespace epic::audio
