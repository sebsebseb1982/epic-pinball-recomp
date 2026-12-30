#include "audio/sdl_audio.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace epic::audio {
namespace {

float mix_gain(const float value) noexcept {
    return std::isfinite(value) && value > 0.0F ? value : 0.0F;
}

float clip_mix(const float value) noexcept {
    // Match the established offline additive-music path, including NaN handling.
    return std::isnan(value) ? 0.0F : std::clamp(value, -1.0F, 1.0F);
}

float mixed_sample(const float sfx, const float music, const float sfx_gain,
                   const float music_gain, const float master_gain) noexcept {
    return clip_mix((sfx * sfx_gain + music * music_gain) * master_gain);
}

} // namespace

SdlSfxAudio::SdlSfxAudio(const core::DataDirectory& data, const int bank,
                         const std::uint32_t output_rate, const MixerOptions options,
                         const bool music_enabled, const MusicMixOptions music_options,
                         const std::optional<int> song)
    : music_options_(music_options) {
    if (bank < 0 || bank > 13) {
        throw std::invalid_argument("SFX bank must be in 0..13");
    }
    // All potentially allocating work is completed before the device exists.
    const engine::SfxBank loaded(data.read("SFX" + std::to_string(bank) + ".PIN"));
    mixer_ = std::make_unique<SfxMixer>(loaded, output_rate, options);
    if (music_enabled) {
        music_bytes_ = data.read("SONG" + std::to_string(song.value_or(bank)) + ".PSM");
        PsmMusicOptions psm_options;
        psm_options.sample_rate = output_rate;
        psm_options.block_frames = callback_capacity_frames;
        music_ = std::make_unique<PsmMusic>(std::span<const std::byte>(music_bytes_), psm_options);
        if (music_->output_rate() != mixer_->output_rate()) {
            throw std::invalid_argument("PSM and SFX real-time sample rates differ");
        }
        music_left_.resize(callback_capacity_frames);
        music_right_.resize(callback_capacity_frames);
    }
    music_options_.music_gain = mix_gain(music_options_.music_gain);
    music_options_.sfx_gain = mix_gain(music_options_.sfx_gain);
    music_options_.master_gain = mix_gain(music_options_.master_gain);
    left_.resize(callback_capacity_frames);
    right_.resize(callback_capacity_frames);
    interleaved_.resize(callback_capacity_frames * 2U);
    music_paused_.store(music_ != nullptr && music_->paused(), std::memory_order_relaxed);
}

SdlSfxAudio::~SdlSfxAudio() {
    stop();
    // SDL_CloseAudioDevice has waited for the callback. Only now may libopenmpt
    // module destruction and its owned storage run on this control thread.
    music_.reset();
}

std::uint32_t SdlSfxAudio::output_rate() const noexcept {
    return mixer_ == nullptr ? 0 : mixer_->output_rate();
}

void SdlSfxAudio::start() {
    if (device_ != 0 || audio_subsystem_initialized_) {
        throw std::logic_error("SDL SFX audio is already started");
    }
    if (mixer_->output_rate() > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("SDL audio output rate exceeds the SDL int range");
    }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        throw std::runtime_error(std::string("SDL_InitSubSystem(audio): ") + SDL_GetError());
    }
    audio_subsystem_initialized_ = true;

    SDL_AudioSpec desired{};
    desired.freq = static_cast<int>(mixer_->output_rate());
    desired.format = AUDIO_F32SYS;
    desired.channels = 2;
    desired.samples = 1024;
    desired.callback = &SdlSfxAudio::audio_callback;
    desired.userdata = this;
    SDL_AudioSpec obtained{};
    device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (device_ == 0) {
        const std::string message = std::string("SDL_OpenAudioDevice: ") + SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_subsystem_initialized_ = false;
        throw std::runtime_error(message);
    }
    if (obtained.freq != desired.freq || obtained.format != desired.format ||
        obtained.channels != desired.channels) {
        const std::string message = "SDL audio device did not provide the requested float stereo format/rate";
        SDL_CloseAudioDevice(device_);
        device_ = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_subsystem_initialized_ = false;
        throw std::runtime_error(message);
    }
    const char* const driver = SDL_GetCurrentAudioDriver();
    std::cout << "Sound: " << (driver != nullptr ? driver : "?") << ", " << obtained.freq << " Hz, "
              << obtained.samples << " samples" << std::endl;
    SDL_PauseAudioDevice(device_, 0);
}

void SdlSfxAudio::stop() noexcept {
    if (device_ != 0) {
        // SDL closes the device only after its callback has stopped running.
        SDL_CloseAudioDevice(device_);
        device_ = 0;
    }
    if (audio_subsystem_initialized_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_subsystem_initialized_ = false;
    }
}

void SDLCALL SdlSfxAudio::audio_callback(void* userdata, Uint8* stream, const int length) noexcept {
    auto& self = *static_cast<SdlSfxAudio*>(userdata);
    const auto began = std::chrono::steady_clock::now();
    self.render_callback(stream, length);
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             std::chrono::steady_clock::now() - began)
                             .count();
    if (elapsed > 0) {
        const auto duration = static_cast<std::uint64_t>(elapsed);
        self.callback_total_ns_.fetch_add(duration, std::memory_order_relaxed);
        auto maximum = self.callback_max_ns_.load(std::memory_order_relaxed);
        while (maximum < duration &&
               !self.callback_max_ns_.compare_exchange_weak(maximum, duration,
                                                             std::memory_order_relaxed)) {
        }
    }
}

void SdlSfxAudio::apply_music_command(const AudioCommand& command) noexcept {
    if (music_ == nullptr) {
        return;
    }
    switch (command.kind) {
        case AudioCommandKind::music_pause:
            music_->pause();
            break;
        case AudioCommandKind::music_resume:
            if (!music_output_stopped_) {
                music_->resume();
            }
            break;
        case AudioCommandKind::music_stop:
            // Transport stop is not PsmMusic::stop(): the module stays alive and
            // its position is preserved, and no destruction occurs in callback.
            music_output_stopped_ = true;
            music_->pause();
            break;
        case AudioCommandKind::music_start:
            music_output_stopped_ = false;
            music_->resume();
            break;
        case AudioCommandKind::music_volumes:
            music_options_.master_gain = mix_gain(command.master_volume);
            music_options_.music_gain = mix_gain(command.music_volume);
            break;
        default:
            break;
    }
}

void SdlSfxAudio::render_callback(Uint8* stream, const int length) noexcept {
    callbacks_.fetch_add(1, std::memory_order_relaxed);
    if (length <= 0) {
        return;
    }
    std::memset(stream, 0, static_cast<std::size_t>(length));
    try {
        AudioCommand command;
        while (queue_.pop(command)) {
            if (is_music_command(command.kind)) {
                apply_music_command(command);
            } else {
                apply_command(*mixer_, command);
            }
        }

        const std::size_t total_frames = static_cast<std::size_t>(length) / (2U * sizeof(float));
        std::uint64_t nonzero = 0;
        std::uint64_t music_frames = 0;
        std::size_t done = 0;
        while (done < total_frames) {
            const std::size_t count = std::min(callback_capacity_frames, total_frames - done);
            mixer_->render(std::span<float>(left_).first(count), std::span<float>(right_).first(count));
            if (music_ != nullptr) {
                std::size_t produced = 0;
                if (!music_output_stopped_) {
                    produced = music_->render(std::span<float>(music_left_).first(count),
                                              std::span<float>(music_right_).first(count));
                } else {
                    std::fill_n(music_left_.begin(), count, 0.0F);
                    std::fill_n(music_right_.begin(), count, 0.0F);
                }
                music_frames += produced;
                for (std::size_t index = 0; index < count; ++index) {
                    left_[index] = mixed_sample(left_[index], music_left_[index],
                                                music_options_.sfx_gain, music_options_.music_gain,
                                                music_options_.master_gain);
                    right_[index] = mixed_sample(right_[index], music_right_[index],
                                                 music_options_.sfx_gain, music_options_.music_gain,
                                                 music_options_.master_gain);
                }
            }
            for (std::size_t index = 0; index < count; ++index) {
                interleaved_[index * 2U] = left_[index];
                interleaved_[index * 2U + 1U] = right_[index];
                nonzero += (left_[index] != 0.0F || right_[index] != 0.0F) ? 1U : 0U;
            }
            std::memcpy(stream + done * 2U * sizeof(float), interleaved_.data(),
                        count * 2U * sizeof(float));
            done += count;
        }
        rendered_frames_.fetch_add(total_frames, std::memory_order_relaxed);
        nonzero_frames_.fetch_add(nonzero, std::memory_order_relaxed);
        music_rendered_frames_.fetch_add(music_frames, std::memory_order_relaxed);
        if (music_ != nullptr) {
            // Numeric position only: no metadata, strings, module creation or
            // destruction is touched in the callback. Release the position
            // before the transport mirrors used by control-thread tests.
            music_position_seconds_.store(music_->position_seconds(), std::memory_order_release);
            music_paused_.store(music_->paused(), std::memory_order_release);
            music_output_stopped_state_.store(music_output_stopped_, std::memory_order_release);
        }
    } catch (...) {
        // No exception may cross SDL's C callback. Keep the callback allocation
        // free and fail silent; diagnostics are inspected after device close.
        errors_.fetch_add(1, std::memory_order_relaxed);
        std::memset(stream, 0, static_cast<std::size_t>(length));
    }
}

} // namespace epic::audio
