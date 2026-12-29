#include "audio/offline.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace epic::audio {
namespace {

template <typename Samples>
RenderedAudio render_impl(const Samples& samples, const std::uint32_t output_rate,
                          const MixerOptions options,
                          const std::span<const TimedAudioCommand> event_span,
                          const std::uint64_t game_frames) {
    const std::uint64_t total64 = game_frames_to_samples(game_frames, output_rate);
    if (total64 > std::numeric_limits<std::size_t>::max()) {
        throw std::overflow_error("Offline audio is too large for this host");
    }
    const auto total = static_cast<std::size_t>(total64);
    std::vector<TimedAudioCommand> events(event_span.begin(), event_span.end());
    std::stable_sort(events.begin(), events.end(), [](const auto& left, const auto& right) {
        return left.frame < right.frame;
    });

    SfxMixer mixer(samples, output_rate, options);
    RenderedAudio result;
    result.sample_rate = output_rate;
    result.left.resize(total);
    result.right.resize(total);
    std::size_t position = 0;
    std::size_t event_index = 0;
    while (position < total) {
        while (event_index < events.size() &&
               frame_to_sample(events[event_index].frame, output_rate) <= position) {
            apply_command(mixer, events[event_index].command);
            ++event_index;
        }
        std::uint64_t end = total;
        if (event_index < events.size()) {
            end = std::min<std::uint64_t>(
                total, frame_to_sample(events[event_index].frame, output_rate));
        }
        if (end <= position) {
            end = static_cast<std::uint64_t>(position) + 1U;
        }
        const auto count = static_cast<std::size_t>(end - position);
        mixer.render(std::span<float>(result.left).subspan(position, count),
                     std::span<float>(result.right).subspan(position, count));
        position += count;
    }
    return result;
}

void append_u16(std::vector<std::uint8_t>& output, const std::uint16_t value) {
    output.push_back(static_cast<std::uint8_t>(value & 0xffU));
    output.push_back(static_cast<std::uint8_t>(value >> 8U));
}

void append_u32(std::vector<std::uint8_t>& output, const std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        output.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

void append_fourcc(std::vector<std::uint8_t>& output, const char value[5]) {
    output.insert(output.end(), value, value + 4);
}

std::uint16_t pcm16(const float sample) {
    const float scaled = std::clamp(sample * 32767.0F, -32768.0F, 32767.0F);
    const long rounded = std::lround(scaled);
    const auto clipped = static_cast<std::int32_t>(std::clamp<long>(rounded, -32768, 32767));
    return static_cast<std::uint16_t>(static_cast<std::int16_t>(clipped));
}

} // namespace

RenderedAudio render_offline(const engine::SfxBank& bank, const std::uint32_t output_rate,
                             const MixerOptions options,
                             const std::span<const TimedAudioCommand> events,
                             const std::uint64_t game_frames) {
    return render_impl(bank, output_rate, options, events, game_frames);
}

RenderedAudio render_offline(const std::vector<std::vector<std::int8_t>>& samples,
                             const std::uint32_t output_rate, const MixerOptions options,
                             const std::span<const TimedAudioCommand> events,
                             const std::uint64_t game_frames) {
    return render_impl(samples, output_rate, options, events, game_frames);
}

namespace {

float mix_gain(const float value) noexcept {
    return std::isfinite(value) && value > 0.0F ? value : 0.0F;
}

float clip_mix(const float value) noexcept {
    // A NaN must not escape into the WAV converter.  Infinities clip naturally.
    return std::isnan(value) ? 0.0F : std::clamp(value, -1.0F, 1.0F);
}

float mixed_sample(const float sfx, const float music, const float sfx_gain,
                   const float music_gain, const float master_gain) noexcept {
    return clip_mix((sfx * sfx_gain + music * music_gain) * master_gain);
}

} // namespace

void mix_music_into(RenderedAudio& audio, PsmMusic* music, const MusicMixOptions options) {
    // Keep this branch completely untouched for the M4a compatibility path.
    if (music == nullptr) {
        return;
    }
    if (audio.left.size() != audio.right.size()) {
        throw std::invalid_argument("Offline stereo buffers must have equal lengths");
    }
    if (audio.sample_rate != music->output_rate()) {
        throw std::invalid_argument("PSM and SFX offline sample rates differ");
    }
    if (audio.left.empty()) {
        return;
    }

    const float music_gain = mix_gain(options.music_gain);
    const float sfx_gain = mix_gain(options.sfx_gain);
    const float master_gain = mix_gain(options.master_gain);
    const std::size_t block = std::min(music->block_capacity(), audio.left.size());
    std::vector<float> music_left(block);
    std::vector<float> music_right(block);
    std::size_t position = 0;
    bool music_ended = false;
    while (position < audio.left.size()) {
        const std::size_t count = std::min(block, audio.left.size() - position);
        std::size_t produced = 0;
        if (!music_ended) {
            produced = music->render(std::span<float>(music_left).first(count),
                                     std::span<float>(music_right).first(count));
        } else {
            std::fill_n(music_left.begin(), count, 0.0F);
            std::fill_n(music_right.begin(), count, 0.0F);
        }
        for (std::size_t index = 0; index < count; ++index) {
            const std::size_t output = position + index;
            audio.left[output] = mixed_sample(audio.left[output], music_left[index],
                                               sfx_gain, music_gain, master_gain);
            audio.right[output] = mixed_sample(audio.right[output], music_right[index],
                                                sfx_gain, music_gain, master_gain);
        }
        position += count;
        if (produced < count) {
            music_ended = true;
        }
    }
}

template <typename Samples>
RenderedAudio render_with_music_impl(const Samples& samples, const std::uint32_t output_rate,
                                     const MixerOptions options,
                                     const std::span<const TimedAudioCommand> events,
                                     const std::uint64_t game_frames, PsmMusic* music,
                                     const MusicMixOptions music_options) {
    RenderedAudio result = render_impl(samples, output_rate, options, events, game_frames);
    mix_music_into(result, music, music_options);
    return result;
}

RenderedAudio render_offline_with_music(
    const engine::SfxBank& bank, const std::uint32_t output_rate, const MixerOptions options,
    const std::span<const TimedAudioCommand> events, const std::uint64_t game_frames,
    PsmMusic* music, const MusicMixOptions music_options) {
    return render_with_music_impl(bank, output_rate, options, events, game_frames,
                                  music, music_options);
}

RenderedAudio render_offline_with_music(
    const std::vector<std::vector<std::int8_t>>& samples, const std::uint32_t output_rate,
    const MixerOptions options, const std::span<const TimedAudioCommand> events,
    const std::uint64_t game_frames, PsmMusic* music, const MusicMixOptions music_options) {
    return render_with_music_impl(samples, output_rate, options, events, game_frames,
                                  music, music_options);
}

std::vector<std::uint8_t> wav_bytes(const RenderedAudio& audio) {
    if (audio.sample_rate == 0 || audio.left.size() != audio.right.size()) {
        throw std::invalid_argument("Invalid stereo render for WAV output");
    }
    if (audio.sample_rate > std::numeric_limits<std::uint32_t>::max() / 4U ||
        audio.left.size() > (std::numeric_limits<std::uint32_t>::max() - 36U) / 4U) {
        throw std::overflow_error("WAV output exceeds RIFF 32-bit sizes");
    }
    const auto data_size = static_cast<std::uint32_t>(audio.left.size() * 4U);
    const std::size_t total_size = 44U + static_cast<std::size_t>(data_size);
    std::vector<std::uint8_t> output;
    output.reserve(total_size);
    append_fourcc(output, "RIFF");
    append_u32(output, 36U + data_size);
    append_fourcc(output, "WAVE");
    append_fourcc(output, "fmt ");
    append_u32(output, 16);
    append_u16(output, 1); // PCM
    append_u16(output, 2); // stereo
    append_u32(output, audio.sample_rate);
    append_u32(output, audio.sample_rate * 4U);
    append_u16(output, 4);
    append_u16(output, 16);
    append_fourcc(output, "data");
    append_u32(output, data_size);
    for (std::size_t index = 0; index < audio.left.size(); ++index) {
        append_u16(output, pcm16(audio.left[index]));
        append_u16(output, pcm16(audio.right[index]));
    }
    return output;
}

void write_wav(const std::filesystem::path& path, const RenderedAudio& audio) {
    const auto bytes = wav_bytes(audio);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("Cannot open WAV for writing: " + path.string());
    }
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    output.close();
    if (!output) {
        throw std::runtime_error("Failed to finish WAV: " + path.string());
    }
}

} // namespace epic::audio
