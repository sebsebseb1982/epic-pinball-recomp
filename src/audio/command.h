#pragma once

#include "audio/sfx_mixer.h"

#include <cstddef>
#include <cstdint>

namespace epic::audio {

enum class AudioCommandKind : std::uint8_t {
    start,
    stop,
    stop_all,
    volumes,
    interpolation,
    music_pause,
    music_resume,
    music_stop,
    music_start,
    music_volumes,
};

// Trivial payload suitable for the real-time SPSC ring. No string, pointer,
// owning container or reference-counted value crosses the audio-thread boundary.
struct AudioCommand {
    AudioCommandKind kind = AudioCommandKind::stop_all;
    SfxCommand sfx{};
    std::size_t voice = 0;
    float master_volume = 0.9F;
    float sfx_volume = 0.5F;
    float music_volume = 0.35F;
    Interpolation interpolation = Interpolation::nearest;
};

constexpr AudioCommand make_start_command(const SfxCommand& sfx) {
    AudioCommand command;
    command.kind = AudioCommandKind::start;
    command.sfx = sfx;
    return command;
}

constexpr AudioCommand make_stop_command(const std::size_t voice) {
    AudioCommand command;
    command.kind = AudioCommandKind::stop;
    command.voice = voice;
    return command;
}

constexpr AudioCommand make_stop_all_command() {
    return {};
}

constexpr AudioCommand make_volumes_command(const float master, const float sfx) {
    AudioCommand command;
    command.kind = AudioCommandKind::volumes;
    command.master_volume = master;
    command.sfx_volume = sfx;
    return command;
}

constexpr AudioCommand make_interpolation_command(const Interpolation interpolation) {
    AudioCommand command;
    command.kind = AudioCommandKind::interpolation;
    command.interpolation = interpolation;
    return command;
}

// Music transport commands are consumed only by the real-time SDL adapter.
// Stop/start gate and pause/resume the already created module; neither command
// destroys it or rewinds it. Terminal module destruction remains a control-
// thread operation after SDL has closed the device.
constexpr AudioCommand make_music_pause_command() {
    AudioCommand command;
    command.kind = AudioCommandKind::music_pause;
    return command;
}

constexpr AudioCommand make_music_resume_command() {
    AudioCommand command;
    command.kind = AudioCommandKind::music_resume;
    return command;
}

constexpr AudioCommand make_music_stop_command() {
    AudioCommand command;
    command.kind = AudioCommandKind::music_stop;
    return command;
}

constexpr AudioCommand make_music_start_command() {
    AudioCommand command;
    command.kind = AudioCommandKind::music_start;
    return command;
}

// Additional post-SFX master/music gains, matching MusicMixOptions. The SFX
// mixer's own master/sfx volumes remain independent and retain their M4a path.
constexpr AudioCommand make_music_volumes_command(const float master, const float music) {
    AudioCommand command;
    command.kind = AudioCommandKind::music_volumes;
    command.master_volume = master;
    command.music_volume = music;
    return command;
}

constexpr bool is_music_command(const AudioCommandKind kind) noexcept {
    return kind == AudioCommandKind::music_pause || kind == AudioCommandKind::music_resume ||
           kind == AudioCommandKind::music_stop || kind == AudioCommandKind::music_start ||
           kind == AudioCommandKind::music_volumes;
}

inline void apply_command(SfxMixer& mixer, const AudioCommand& command) noexcept {
    switch (command.kind) {
        case AudioCommandKind::start: static_cast<void>(mixer.start(command.sfx)); break;
        case AudioCommandKind::stop: mixer.stop(command.voice); break;
        case AudioCommandKind::stop_all: mixer.stop_all(); break;
        case AudioCommandKind::volumes:
            mixer.set_volumes(command.master_volume, command.sfx_volume);
            break;
        case AudioCommandKind::interpolation: mixer.set_interpolation(command.interpolation); break;
        // Offline rendering has no music transport. Its explicit additive music
        // path remains render_offline_with_music/mix_music_into.
        case AudioCommandKind::music_pause:
        case AudioCommandKind::music_resume:
        case AudioCommandKind::music_stop:
        case AudioCommandKind::music_start:
        case AudioCommandKind::music_volumes: break;
    }
}

} // namespace epic::audio
