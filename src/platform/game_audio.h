#pragma once

#include "audio/command.h"
#include "audio/offline.h"
#include "game/rules.h"
#include "platform/viewer_options.h"

#include <cstdint>
#include <span>

namespace epic::platform {

struct GameAudioStats {
    std::uint64_t received = 0;
    std::uint64_t submitted = 0;
    std::uint64_t dropped = 0;

    void add(const GameAudioStats& other) noexcept {
        received += other.received;
        submitted += other.submitted;
        dropped += other.dropped;
    }
};

// The gains of the real-time mixers for the chosen switches and volumes.
audio::MixerOptions mixer_options_for(const ViewerOptions& options);
audio::MusicMixOptions music_options_for(const ViewerOptions& options);

// The rules already resolved the queue, delay, sweeps, live rate and pan.
audio::AudioCommand sound_play_command(const game::SoundPlay& play) noexcept;

template <typename Sink>
GameAudioStats submit_sound_plays(const std::span<const game::SoundPlay> plays, Sink&& sink) {
    GameAudioStats stats;
    for (const auto& play : plays) {
        ++stats.received;
        if (sink(sound_play_command(play))) {
            ++stats.submitted;
        } else {
            ++stats.dropped;
        }
    }
    return stats;
}

} // namespace epic::platform
