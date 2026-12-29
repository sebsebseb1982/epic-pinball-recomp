#include "test_framework.h"

#include "audio/sdl_audio.h"
#include "core/data_locator.h"
#include "psm_synthetic.h"
#include "synthetic.h"

#include <SDL.h>

#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>

namespace {

class SdlSession {
public:
    SdlSession() {
        SDL_SetMainReady();
        if (SDL_Init(0) != 0) {
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~SdlSession() { SDL_Quit(); }
};

template <typename Predicate>
bool wait_until(Predicate&& predicate, const unsigned attempts = 2500) {
    for (unsigned attempt = 0; attempt < attempts; ++attempt) {
        if (predicate()) {
            return true;
        }
        SDL_Delay(2);
    }
    return predicate();
}

void write_fixture(const epic::test::synthetic::TempDirectory& temporary, const bool with_music) {
    const auto bank = epic::test::synthetic::make_sfx();
    epic::test::synthetic::write_file(temporary.path() / "SFX1.PIN", bank);
    if (with_music) {
        const auto psm = epic::test::psm_fixtures::make_synthetic_psm();
        epic::test::synthetic::write_file(temporary.path() / "SONG1.PSM",
                                          std::span<const std::byte>(psm));
    }
}

epic::audio::MixerOptions unity_mixer() {
    epic::audio::MixerOptions options;
    options.master_volume = 1.0F;
    options.sfx_volume = 1.0F;
    return options;
}

void print_callback_cost(const std::string& name, const epic::audio::SdlSfxAudio& audio) {
    const auto callbacks = audio.callback_count();
    const double average = callbacks == 0
                               ? 0.0
                               : static_cast<double>(audio.callback_total_ns()) /
                                     static_cast<double>(callbacks);
    std::cout << "[RT] " << name << " callbacks=" << callbacks
              << " frames=" << audio.rendered_frames()
              << " nonzero=" << audio.nonzero_frames()
              << " music_frames=" << audio.music_rendered_frames()
              << " avg_ns=" << average << " max_ns=" << audio.callback_max_ns()
              << " (observational only; no deadline/glitch-free claim)\n";
}

} // namespace

TEST_CASE("audio SDL dummy device renders preallocated callback blocks") {
    epic::test::synthetic::TempDirectory temporary;
    write_fixture(temporary, false);
    const epic::core::DataDirectory data(temporary.path());
    SdlSession session;
    epic::audio::SdlSfxAudio audio(data, 1, 48000, unity_mixer());
    CHECK(!audio.has_music());
    epic::audio::SfxCommand command;
    command.sample = 0;
    command.rate_hz = 11000;
    CHECK(audio.submit(epic::audio::make_start_command(command)));
    audio.start();
    CHECK(wait_until([&]() { return audio.rendered_frames() != 0 && audio.nonzero_frames() != 0; }));
    audio.stop();
    CHECK(audio.callback_count() > 0U);
    CHECK(audio.rendered_frames() > 0U);
    CHECK(audio.nonzero_frames() > 0U);
    CHECK(audio.music_rendered_frames() == 0U);
    CHECK(audio.callback_errors() == 0U);
    CHECK(audio.dropped_commands() == 0U);
    CHECK(!audio.running());
    print_callback_cost("M4a SFX-only compatibility", audio);
}

TEST_CASE("audio SDL dummy mixes nonzero PSM and pause resume preserves position") {
    epic::test::synthetic::TempDirectory temporary;
    write_fixture(temporary, true);
    const epic::core::DataDirectory data(temporary.path());
    SdlSession session;
    epic::audio::MusicMixOptions mix;
    mix.master_gain = 1.0F;
    mix.sfx_gain = 1.0F;
    mix.music_gain = 1.0F;
    epic::audio::SdlSfxAudio audio(data, 1, 48000, unity_mixer(), true, mix);
    CHECK(audio.has_music());
    audio.start();
    CHECK(wait_until([&]() {
        return audio.music_rendered_frames() != 0 && audio.nonzero_frames() != 0;
    }));

    CHECK(audio.submit(epic::audio::make_music_pause_command()));
    CHECK(wait_until([&]() { return audio.music_paused(); }));
    const double paused_position = audio.music_position_seconds();
    const std::uint64_t paused_frames = audio.music_rendered_frames();
    SDL_Delay(40);
    CHECK(audio.music_position_seconds() == paused_position);
    CHECK(audio.music_rendered_frames() == paused_frames);

    CHECK(audio.submit(epic::audio::make_music_resume_command()));
    CHECK(wait_until([&]() {
        return !audio.music_paused() && audio.music_rendered_frames() > paused_frames;
    }));
    CHECK(audio.music_position_seconds() >= paused_position);
    audio.stop();
    CHECK(audio.callback_count() > 0U);
    CHECK(audio.rendered_frames() > 0U);
    CHECK(audio.nonzero_frames() > 0U);
    CHECK(audio.music_rendered_frames() > paused_frames);
    CHECK(audio.callback_errors() == 0U);
    CHECK(audio.dropped_commands() == 0U);
    print_callback_cost("PSM pause/resume", audio);
}

TEST_CASE("audio SDL dummy music stop start is serialized without module destruction") {
    epic::test::synthetic::TempDirectory temporary;
    write_fixture(temporary, true);
    const epic::core::DataDirectory data(temporary.path());
    SdlSession session;
    epic::audio::SdlSfxAudio audio(data, 1, 48000, unity_mixer(), true);
    audio.start();
    CHECK(wait_until([&]() { return audio.music_rendered_frames() != 0; }));

    CHECK(audio.submit(epic::audio::make_music_stop_command()));
    CHECK(wait_until([&]() { return audio.music_output_stopped(); }));
    const double stopped_position = audio.music_position_seconds();
    const std::uint64_t stopped_frames = audio.music_rendered_frames();
    SDL_Delay(40);
    CHECK(audio.music_position_seconds() == stopped_position);
    CHECK(audio.music_rendered_frames() == stopped_frames);

    // Resume is distinct from start and cannot accidentally unlatch transport stop.
    CHECK(audio.submit(epic::audio::make_music_resume_command()));
    SDL_Delay(40);
    CHECK(audio.music_output_stopped());
    CHECK(audio.music_rendered_frames() == stopped_frames);
    CHECK(audio.submit(epic::audio::make_music_start_command()));
    CHECK(wait_until([&]() {
        return !audio.music_output_stopped() && audio.music_rendered_frames() > stopped_frames;
    }));
    CHECK(audio.has_music());

    // A second stop/start cycle and a device restart exercise teardown ordering
    // without destroying or recreating the module in the audio callback.
    CHECK(audio.submit(epic::audio::make_music_stop_command()));
    CHECK(wait_until([&]() { return audio.music_output_stopped(); }));
    const std::uint64_t second_stopped = audio.music_rendered_frames();
    CHECK(audio.submit(epic::audio::make_music_start_command()));
    CHECK(wait_until([&]() {
        return !audio.music_output_stopped() && audio.music_rendered_frames() > second_stopped;
    }));
    audio.stop();
    const std::uint64_t before_restart = audio.music_rendered_frames();
    audio.start();
    CHECK(wait_until([&]() { return audio.music_rendered_frames() > before_restart; }));
    audio.stop();
    CHECK(audio.callback_errors() == 0U);
    CHECK(audio.dropped_commands() == 0U);
    CHECK(!audio.running());
    print_callback_cost("PSM stop/start and device restart", audio);
}
