#include "platform/game_audio.h"

namespace epic::platform {

audio::AudioCommand sound_play_command(const game::SoundPlay& play) noexcept {
    audio::SfxCommand sfx;
    sfx.sample = play.sample;
    sfx.rate_hz = play.rate_hz;
    sfx.pan = play.pan;
    return audio::make_start_command(sfx);
}

audio::MixerOptions mixer_options_for(const ViewerOptions& options) {
    audio::MixerOptions result;
    result.master_volume = static_cast<float>(options.master_volume) / 100.0F;
    // The rules of the original cycle start no sound while they are off, and S turns them on.
    const bool audible = options.sfx_enabled || (options.game && options.original_ball_cycle());
    result.sfx_volume = audible ? static_cast<float>(options.sfx_volume) / 100.0F : 0.0F;
    result.interpolation = options.linear_interpolation ? audio::Interpolation::linear
                                                        : audio::Interpolation::nearest;
    return result;
}

audio::MusicMixOptions music_options_for(const ViewerOptions& options) {
    audio::MusicMixOptions result;
    result.music_gain = static_cast<float>(options.music_volume) / 100.0F;
    // Keep the established default exactly 1.0 and apply a user master
    // adjustment relative to the traditional 90% mixer default.
    result.master_gain = options.master_volume == 0U
                             ? 0.0F
                             : static_cast<float>(options.master_volume) / 90.0F;
    return result;
}

} // namespace epic::platform
