#pragma once

#include "audio/command_queue.h"
#include "audio/offline.h"
#include "audio/psm_music.h"
#include "core/data_locator.h"

#include <SDL.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace epic::audio {

// SDL2 real-time adapter for the same SfxMixer used offline, with optional
// additive PsmMusic. The constructor reads/converts the bank, optionally reads
// and creates the PSM module, and allocates every voice and callback buffer.
// start opens the device only after all that control-thread work is complete.
// stop closes the device and waits for its callback; the destructor destroys
// the module only afterwards. submit is control-thread/SPSC-producer only.
class SdlSfxAudio {
public:
    static constexpr std::size_t callback_capacity_frames = 4096;

    SdlSfxAudio(const core::DataDirectory& data, int bank,
                std::uint32_t output_rate = 48000, MixerOptions options = {},
                bool music_enabled = false, MusicMixOptions music_options = {},
                std::optional<int> song = std::nullopt); // By default the bank's number.
    ~SdlSfxAudio();

    SdlSfxAudio(const SdlSfxAudio&) = delete;
    SdlSfxAudio& operator=(const SdlSfxAudio&) = delete;

    void start();
    void stop() noexcept;
    bool submit(const AudioCommand& command) noexcept { return queue_.push(command); }

    bool running() const noexcept { return device_ != 0; }
    bool has_music() const noexcept { return music_ != nullptr; }
    std::uint32_t output_rate() const noexcept;
    std::uint64_t dropped_commands() const noexcept { return queue_.dropped(); }
    std::uint64_t callback_count() const noexcept { return callbacks_.load(std::memory_order_relaxed); }
    std::uint64_t rendered_frames() const noexcept {
        return rendered_frames_.load(std::memory_order_relaxed);
    }
    std::uint64_t nonzero_frames() const noexcept {
        return nonzero_frames_.load(std::memory_order_relaxed);
    }
    std::uint64_t callback_errors() const noexcept { return errors_.load(std::memory_order_relaxed); }

    // Diagnostic mirrors are updated by the serialized callback. They avoid
    // calling libopenmpt concurrently from the control thread in dummy tests.
    std::uint64_t music_rendered_frames() const noexcept {
        return music_rendered_frames_.load(std::memory_order_relaxed);
    }
    double music_position_seconds() const noexcept {
        return music_position_seconds_.load(std::memory_order_acquire);
    }
    bool music_paused() const noexcept { return music_paused_.load(std::memory_order_acquire); }
    bool music_output_stopped() const noexcept {
        return music_output_stopped_state_.load(std::memory_order_acquire);
    }

    // Observational timing only: these measurements are not a deadline or a
    // glitch-free/hard-real-time guarantee.
    std::uint64_t callback_total_ns() const noexcept {
        return callback_total_ns_.load(std::memory_order_relaxed);
    }
    std::uint64_t callback_max_ns() const noexcept {
        return callback_max_ns_.load(std::memory_order_relaxed);
    }

private:
    static void SDLCALL audio_callback(void* userdata, Uint8* stream, int length) noexcept;
    void render_callback(Uint8* stream, int length) noexcept;
    void apply_music_command(const AudioCommand& command) noexcept;

    std::unique_ptr<SfxMixer> mixer_;
    // Kept alive for the module's entire lifetime, including repeated device
    // start/stop cycles. Both are destroyed on the control thread after stop().
    core::ByteBuffer music_bytes_;
    std::unique_ptr<PsmMusic> music_;
    MusicMixOptions music_options_{};
    SpscCommandQueue<> queue_;
    // Preallocated before SDL_OpenAudioDevice; never resized in the callback.
    std::vector<float> left_;
    std::vector<float> right_;
    std::vector<float> music_left_;
    std::vector<float> music_right_;
    std::vector<float> interleaved_;
    SDL_AudioDeviceID device_ = 0;
    bool audio_subsystem_initialized_ = false;
    bool music_output_stopped_ = false; // Audio-callback thread only.
    std::atomic<std::uint64_t> callbacks_{0};
    std::atomic<std::uint64_t> rendered_frames_{0};
    std::atomic<std::uint64_t> nonzero_frames_{0};
    std::atomic<std::uint64_t> errors_{0};
    std::atomic<std::uint64_t> music_rendered_frames_{0};
    std::atomic<double> music_position_seconds_{0.0};
    std::atomic<bool> music_paused_{false};
    std::atomic<bool> music_output_stopped_state_{false};
    std::atomic<std::uint64_t> callback_total_ns_{0};
    std::atomic<std::uint64_t> callback_max_ns_{0};
};

} // namespace epic::audio
