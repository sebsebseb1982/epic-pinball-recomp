#include "test_framework.h"

#include "audio/offline.h"
#include "audio/psm_music.h"
#include "core/sha256.h"
#include "psm_synthetic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace psm_fixtures = epic::test::psm_fixtures;
using epic::audio::MusicMixOptions;
using epic::audio::PsmMusic;
using epic::audio::PsmMusicOptions;
using Bytes = std::vector<std::byte>;

std::span<const std::byte> bytes(const Bytes& value) {
    return std::span<const std::byte>(value);
}

PsmMusicOptions options(const std::int32_t interpolation = 0,
                        const std::size_t block = 64) {
    PsmMusicOptions result;
    result.sample_rate = 48000;
    result.block_frames = block;
    result.interpolation_filter_length = interpolation;
    return result;
}

std::unique_ptr<PsmMusic> make_music(const Bytes& fixture,
                                     const PsmMusicOptions settings = options()) {
    return std::make_unique<PsmMusic>(bytes(fixture), settings);
}

struct Stereo {
    std::vector<float> left;
    std::vector<float> right;
};

Stereo render(PsmMusic& music, const std::size_t frames, const std::size_t chunk = 377) {
    Stereo result{std::vector<float>(frames), std::vector<float>(frames)};
    std::size_t position = 0;
    while (position < frames) {
        const std::size_t count = std::min(chunk, frames - position);
        const std::size_t produced = music.render(
            std::span<float>(result.left).subspan(position, count),
            std::span<float>(result.right).subspan(position, count));
        position += produced;
        if (produced < count) {
            break;
        }
    }
    if (position != frames) {
        result.left.resize(position);
        result.right.resize(position);
    }
    return result;
}

bool nonzero_finite(const Stereo& value) {
    bool nonzero = false;
    for (std::size_t index = 0; index < value.left.size(); ++index) {
        if (!std::isfinite(value.left[index]) || !std::isfinite(value.right[index])) {
            return false;
        }
        nonzero = nonzero || value.left[index] != 0.0F || value.right[index] != 0.0F;
    }
    return nonzero;
}

std::string hash(const std::vector<std::uint8_t>& value) {
    return epic::core::sha256(std::as_bytes(std::span<const std::uint8_t>(value)));
}

} // namespace

TEST_CASE("PSM synthetic new and PSM16 metadata nonzero infinite render and string ownership") {
    for (const auto& fixture : {psm_fixtures::make_synthetic_psm(),
                                psm_fixtures::make_synthetic_psm16()}) {
        auto music = make_music(fixture, options(0, 32));
        const auto& metadata = music->metadata();
        CHECK(metadata.type == "psm");
        CHECK(metadata.channels == 1);
        CHECK(metadata.orders == 1);
        CHECK(metadata.subsongs == 1);
        CHECK(std::isfinite(metadata.duration_seconds) && metadata.duration_seconds > 0.0);
        CHECK(music->repeat_count() == -1);
        CHECK(music->interpolation_filter_length() == 0);
        // Re-querying exercises every returned string's copy/free path while
        // the cached metadata remains independent of libopenmpt allocations.
        for (unsigned iteration = 0; iteration < 8; ++iteration) {
            const auto queried = music->query_metadata();
            CHECK(queried.type == metadata.type);
            CHECK(queried.title == metadata.title);
            CHECK(queried.subsong_name == metadata.subsong_name);
            CHECK(queried.channels == metadata.channels);
            CHECK(queried.orders == metadata.orders);
            CHECK(queried.subsongs == metadata.subsongs);
            CHECK(queried.duration_seconds == metadata.duration_seconds);
        }
        const auto rendered = render(*music, 48000, 251);
        CHECK(rendered.left.size() == 48000U);
        CHECK(nonzero_finite(rendered));
        CHECK(music->rendered_frames() == 48000U);
        CHECK(music->position_seconds() > 0.0);
        music->stop();
        CHECK(music->stopped());
        std::array<float, 8> left{};
        std::array<float, 8> right{};
        left.fill(4.0F);
        right.fill(4.0F);
        CHECK(music->render(left, right) == 0U);
        CHECK(std::all_of(left.begin(), left.end(), [](const float value) { return value == 0.0F; }));
        CHECK(std::all_of(right.begin(), right.end(), [](const float value) { return value == 0.0F; }));
    }
}

TEST_CASE("PSM classic and default interpolation are explicit and deterministic") {
    const auto fixture = psm_fixtures::make_synthetic_psm();
    for (const std::int32_t interpolation : {0, 1}) {
        auto first = make_music(fixture, options(interpolation, 17));
        auto second = make_music(fixture, options(interpolation, 17));
        CHECK(first->interpolation_filter_length() == interpolation);
        CHECK(first->repeat_count() == -1 && second->repeat_count() == -1);
        const auto a = render(*first, 8192, 113);
        const auto b = render(*second, 8192, 113);
        CHECK(a.left == b.left && a.right == b.right);
        CHECK(nonzero_finite(a));
    }
}

TEST_CASE("PSM pause resume preserves position and subsequent samples") {
    const auto fixture = psm_fixtures::make_synthetic_psm();
    auto music = make_music(fixture, options(1, 32));
    auto control = make_music(fixture, options(1, 32));
    const auto first = render(*music, 257, 257);
    const auto first_control = render(*control, 257, 257);
    CHECK(first.left == first_control.left && first.right == first_control.right);
    const double position = music->position_seconds();
    const std::uint64_t frames = music->rendered_frames();
    music->pause();
    CHECK(music->paused());
    std::array<float, 113> paused_left{};
    std::array<float, 113> paused_right{};
    paused_left.fill(3.0F);
    paused_right.fill(3.0F);
    CHECK(music->render(paused_left, paused_right) == 0U);
    CHECK(music->position_seconds() == position);
    CHECK(music->rendered_frames() == frames);
    CHECK(std::all_of(paused_left.begin(), paused_left.end(), [](const float value) { return value == 0.0F; }));
    CHECK(std::all_of(paused_right.begin(), paused_right.end(), [](const float value) { return value == 0.0F; }));
    music->resume();
    CHECK(!music->paused());
    const auto next = render(*music, 257, 257);
    const auto next_control = render(*control, 257, 257);
    CHECK(next.left == next_control.left && next.right == next_control.right);
    CHECK(music->position_seconds() == control->position_seconds());
}

TEST_CASE("PSM offline mix is deterministic and null or zero music preserves M4a bytes") {
    const std::vector<std::vector<std::int8_t>> samples{
        std::vector<std::int8_t>(2000, 64), std::vector<std::int8_t>(1700, -32)};
    const std::array<epic::audio::TimedAudioCommand, 2> events{{
        {0, epic::audio::make_start_command(epic::audio::SfxCommand{0})},
        {4, epic::audio::make_start_command(epic::audio::SfxCommand{1})},
    }};
    const auto legacy = epic::audio::render_offline(samples, 48000, epic::audio::MixerOptions{},
                                                     events, 30);
    const auto legacy_repeated = epic::audio::render_offline(
        samples, 48000, epic::audio::MixerOptions{}, events, 30);
    CHECK(legacy == legacy_repeated);
    const auto legacy_wav = epic::audio::wav_bytes(legacy);
    CHECK(hash(legacy_wav) == hash(epic::audio::wav_bytes(legacy_repeated)));

    const auto null_mix = epic::audio::render_offline_with_music(
        samples, 48000, epic::audio::MixerOptions{}, events, 30, nullptr,
        MusicMixOptions{99.0F, 99.0F, 99.0F});
    CHECK(null_mix == legacy);
    CHECK(epic::audio::wav_bytes(null_mix) == legacy_wav);

    const auto fixture = psm_fixtures::make_synthetic_psm();
    auto first_music = make_music(fixture, options(0, 64));
    auto second_music = make_music(fixture, options(0, 64));
    const auto first = epic::audio::render_offline_with_music(
        samples, 48000, epic::audio::MixerOptions{}, events, 30, first_music.get());
    const auto second = epic::audio::render_offline_with_music(
        samples, 48000, epic::audio::MixerOptions{}, events, 30, second_music.get());
    CHECK(first == second);
    CHECK(first.left != legacy.left || first.right != legacy.right);
    const auto first_wav = epic::audio::wav_bytes(first);
    CHECK(first_wav == epic::audio::wav_bytes(second));
    std::cout << "[INFO] synthetic SFX+PSM WAV SHA-256 " << hash(first_wav) << '\n';

    auto zero_music = make_music(fixture, options(0, 64));
    MusicMixOptions zero;
    zero.music_gain = 0.0F;
    const auto zero_mix = epic::audio::render_offline_with_music(
        samples, 48000, epic::audio::MixerOptions{}, events, 30, zero_music.get(), zero);
    CHECK(zero_mix == legacy);
    CHECK(epic::audio::wav_bytes(zero_mix) == legacy_wav);
}

TEST_CASE("PSM offline gains hard clip and null mix leaves floats untouched") {
    const auto fixture = psm_fixtures::make_synthetic_psm();
    auto music = make_music(fixture, options(0, 32));
    epic::audio::RenderedAudio audio;
    audio.sample_rate = 48000;
    audio.left.assign(256, 0.75F);
    audio.right.assign(256, -0.75F);
    const auto original = audio;
    epic::audio::mix_music_into(audio, nullptr, MusicMixOptions{50.0F, 50.0F, 50.0F});
    CHECK(audio == original);
    MusicMixOptions loud;
    loud.music_gain = 100.0F;
    loud.sfx_gain = 100.0F;
    loud.master_gain = 100.0F;
    epic::audio::mix_music_into(audio, music.get(), loud);
    bool clipped = false;
    for (std::size_t index = 0; index < audio.left.size(); ++index) {
        CHECK(std::isfinite(audio.left[index]) && std::isfinite(audio.right[index]));
        CHECK(std::abs(audio.left[index]) <= 1.0F && std::abs(audio.right[index]) <= 1.0F);
        clipped = clipped || std::abs(audio.left[index]) == 1.0F ||
                  std::abs(audio.right[index]) == 1.0F;
    }
    CHECK(clipped);
    MusicMixOptions silent;
    silent.music_gain = 0.0F;
    silent.sfx_gain = 0.0F;
    silent.master_gain = 0.0F;
    epic::audio::mix_music_into(audio, music.get(), silent);
    CHECK(std::all_of(audio.left.begin(), audio.left.end(), [](const float value) { return value == 0.0F; }));
    CHECK(std::all_of(audio.right.begin(), audio.right.end(), [](const float value) { return value == 0.0F; }));
}

TEST_CASE("PSM invalid inputs fail without retaining a module") {
    CHECK_THROWS(epic::audio::PsmMusic(std::span<const std::byte>(), options()));
    const Bytes invalid(32, std::byte{0x55});
    CHECK_THROWS(epic::audio::PsmMusic(bytes(invalid), options()));
    const auto fixture = psm_fixtures::make_synthetic_psm();
    auto music = make_music(fixture);
    music->stop();
    CHECK_THROWS(music->query_metadata());
    CHECK_THROWS(music->seek_seconds(0.0));
}
