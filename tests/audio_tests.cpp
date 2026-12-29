#include "test_framework.h"

#include "audio/command_queue.h"
#include "audio/offline.h"
#include "core/sha256.h"
#include "platform/game_audio.h"
#include "platform/viewer_options.h"
#include "synthetic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace {

using epic::audio::AudioCommand;
using epic::audio::Interpolation;
using epic::audio::MixerOptions;
using epic::audio::SfxCommand;
using epic::audio::SfxMixer;
using epic::audio::TimedAudioCommand;

MixerOptions unity(const Interpolation interpolation = Interpolation::nearest) {
    MixerOptions options;
    options.interpolation = interpolation;
    options.master_volume = 1.0F;
    options.sfx_volume = 1.0F;
    return options;
}

epic::core::ByteBuffer make_bank(const std::vector<std::vector<std::int8_t>>& bodies,
                                 const bool extra_entry_after_gap = false) {
    struct Header {
        std::uint16_t length;
        std::uint16_t paragraph;
    };
    std::vector<std::uint8_t> bytes(0x70, 0);
    std::vector<Header> headers;
    for (const auto& body : bodies) {
        while (bytes.size() % 16U != 0) {
            bytes.push_back(0);
        }
        if (body.size() + 40U > std::numeric_limits<std::uint16_t>::max()) {
            throw std::runtime_error("Synthetic SFX body is too long");
        }
        headers.push_back({static_cast<std::uint16_t>(body.size() + 40U),
                           static_cast<std::uint16_t>(bytes.size() / 16U)});
        bytes.insert(bytes.end(), 16, 0x55);
        for (const std::int8_t value : body) {
            bytes.push_back(static_cast<std::uint8_t>(value));
        }
        bytes.insert(bytes.end(), 24, 0x66);
    }
    for (std::size_t index = 0; index < headers.size(); ++index) {
        bytes[index * 4U] = static_cast<std::uint8_t>(headers[index].length & 0xffU);
        bytes[index * 4U + 1U] = static_cast<std::uint8_t>(headers[index].length >> 8U);
        bytes[index * 4U + 2U] = static_cast<std::uint8_t>(headers[index].paragraph & 0xffU);
        bytes[index * 4U + 3U] = static_cast<std::uint8_t>(headers[index].paragraph >> 8U);
    }
    if (extra_entry_after_gap) {
        const std::size_t index = headers.size() + 1U;
        bytes[index * 4U] = 100;
        bytes[index * 4U + 2U] = 7;
    }
    epic::core::ByteBuffer result(bytes.size());
    std::transform(bytes.begin(), bytes.end(), result.begin(), [](const std::uint8_t value) {
        return static_cast<std::byte>(value);
    });
    return result;
}

std::vector<std::int8_t> sine(const std::size_t count, const unsigned cycles,
                              const double amplitude = 100.0) {
    std::vector<std::int8_t> result;
    result.reserve(count);
    constexpr double pi = 3.14159265358979323846;
    for (std::size_t index = 0; index < count; ++index) {
        const double phase = 2.0 * pi * static_cast<double>(cycles) *
                             (static_cast<double>(index) + 0.5) / static_cast<double>(count);
        result.push_back(static_cast<std::int8_t>(std::lround(amplitude * std::sin(phase))));
    }
    return result;
}

std::size_t last_nonzero(const std::vector<float>& values) {
    const auto found = std::find_if(values.rbegin(), values.rend(), [](const float value) {
        return value != 0.0F;
    });
    return found == values.rend() ? 0U : static_cast<std::size_t>(values.rend() - found);
}

std::optional<std::size_t> first_nonzero(const std::vector<float>& values) {
    const auto found = std::find_if(values.begin(), values.end(), [](const float value) {
        return value != 0.0F;
    });
    if (found == values.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - values.begin());
}

std::uint64_t expected_length(const std::size_t samples, const std::int32_t rate_hz,
                              const std::uint32_t output_rate) {
    const std::uint64_t step = (static_cast<std::uint64_t>(rate_hz) << 16U) / output_rate;
    const std::uint64_t end = static_cast<std::uint64_t>(samples) << 16U;
    return (end + step - 1U) / step;
}

epic::audio::RenderedAudio render_one(const std::vector<std::vector<std::int8_t>>& samples,
                                      const std::uint32_t output_rate, const SfxCommand& command,
                                      const std::uint64_t game_frames = 60,
                                      const MixerOptions& options = unity()) {
    const std::array<TimedAudioCommand, 1> events{{{0, epic::audio::make_start_command(command)}}};
    return epic::audio::render_offline(samples, output_rate, options, events, game_frames);
}

std::uint16_t read_u16(const std::vector<std::uint8_t>& bytes, const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes.at(offset) |
                                     static_cast<std::uint16_t>(bytes.at(offset + 1U)) << 8U);
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes, const std::size_t offset) {
    std::uint32_t value = 0;
    for (unsigned index = 0; index < 4; ++index) {
        value |= static_cast<std::uint32_t>(bytes.at(offset + index)) << (index * 8U);
    }
    return value;
}

std::string hash(const std::vector<std::uint8_t>& bytes) {
    return epic::core::sha256(std::as_bytes(std::span<const std::uint8_t>(bytes)));
}

epic::platform::ViewerOptions parse_options(const std::vector<std::string>& arguments) {
    std::vector<std::string> storage;
    storage.reserve(arguments.size() + 1U);
    storage.emplace_back("epic-pinball");
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    for (auto& argument : storage) {
        argv.push_back(argument.data());
    }
    return epic::platform::parse_viewer_arguments(static_cast<int>(argv.size()), argv.data());
}

} // namespace

TEST_CASE("audio synthetic SFX parsing preserves launcher trim and signed samples") {
    const std::vector<std::int8_t> a(60, -7);
    std::vector<std::int8_t> b(17);
    for (std::size_t index = 0; index < b.size(); ++index) {
        b[index] = static_cast<std::int8_t>(-static_cast<int>(index));
    }
    const epic::engine::SfxBank bank(make_bank({a, b}, true));
    CHECK(bank.samples().size() == 2);
    CHECK(bank.samples()[0].size == a.size());
    CHECK(bank.samples()[1].size == b.size());
    CHECK(bank.samples()[0].file_offset == (bank.samples()[0].paragraph_offset + 1U) * 16U);
    CHECK(bank.signed_samples(0).size() == a.size());
    CHECK(std::equal(bank.signed_samples(0).begin(), bank.signed_samples(0).end(), a.begin()));
    CHECK(std::equal(bank.signed_samples(1).begin(), bank.signed_samples(1).end(), b.begin()));
    CHECK(bank.signed_samples(0)[0] == -7);
    CHECK_THROWS(epic::engine::SfxBank(epic::core::ByteBuffer(10)));
}

TEST_CASE("audio resampled length pitch and zero crossings at several rates") {
    constexpr std::size_t count = 1100;
    constexpr unsigned cycles = 100;
    const std::vector<std::vector<std::int8_t>> samples{sine(count, cycles)};
    for (const std::int32_t rate : {3000, 5500, 11000, 22000, 24000}) {
        SfxCommand command;
        command.sample = 0;
        command.rate_hz = rate;
        const auto output = render_one(samples, 48000, command);
        const std::size_t length = last_nonzero(output.left);
        CHECK(length == expected_length(count, rate, 48000));
        CHECK(std::abs(static_cast<double>(length) / 48000.0 - static_cast<double>(count) / rate) <=
              2.0 / 48000.0);
        const double measured = static_cast<double>(cycles) /
                                (static_cast<double>(length) / 48000.0);
        const double expected = 1000.0 * static_cast<double>(rate) / 11000.0;
        CHECK(std::abs(measured - expected) <= expected * 0.005);
        unsigned crossings = 0;
        for (std::size_t index = 1; index < length; ++index) {
            crossings += (output.left[index - 1U] < 0.0F) != (output.left[index] < 0.0F) ? 1U : 0U;
        }
        CHECK(std::abs(static_cast<int>(crossings) - static_cast<int>(2U * cycles)) <= 2);
    }
}

TEST_CASE("audio nearest and optional linear interpolation") {
    std::vector<std::int8_t> body(400);
    for (std::size_t index = 0; index < body.size(); ++index) {
        body[index] = index % 2U == 0 ? 0 : 100;
    }
    SfxMixer mixer(std::vector<std::vector<std::int8_t>>{body}, 48000, unity());
    const auto levels = [&]() {
        mixer.stop_all();
        SfxCommand command;
        command.rate_hz = 12000;
        CHECK(mixer.start(command));
        std::vector<float> left(256);
        std::vector<float> right(256);
        mixer.render(left, right);
        std::set<int> result;
        for (const float value : left) {
            result.insert(static_cast<int>(std::lround(value * 128.0F)));
        }
        return result;
    };
    CHECK(levels() == std::set<int>({0, 100}));
    mixer.set_interpolation(Interpolation::linear);
    CHECK(mixer.interpolation() == Interpolation::linear);
    CHECK(levels().size() > 4U);
    mixer.set_interpolation(Interpolation::nearest);
    CHECK(levels() == std::set<int>({0, 100}));
}

TEST_CASE("audio round robin replacement stop and invalid starts") {
    std::vector<std::vector<std::int8_t>> samples(7, std::vector<std::int8_t>(5000, 10));
    samples[6].clear();
    SfxMixer mixer(samples, 48000, unity());
    for (std::int32_t sample = 0; sample < 5; ++sample) {
        SfxCommand command;
        command.sample = sample;
        CHECK(mixer.start(command));
    }
    CHECK(mixer.round_robin() == 1U);
    CHECK(mixer.voices()[0].sample == 3 && mixer.voices()[1].sample == 4 &&
          mixer.voices()[2].sample == 1 && mixer.voices()[3].sample == 2);
    CHECK(mixer.voices()[1].started_serial == 5U);
    CHECK(std::count_if(mixer.voices().begin(), mixer.voices().end(), [](const auto& voice) {
              return voice.active;
          }) == 4);
    mixer.stop(2);
    CHECK(!mixer.voices()[2].active);
    mixer.stop_all();
    CHECK(std::none_of(mixer.voices().begin(), mixer.voices().end(), [](const auto& voice) {
        return voice.active;
    }));
    for (const SfxCommand& command : {SfxCommand{99, 11000, 0, 0, -1},
                                      SfxCommand{0, 0, 0, 0, -1},
                                      SfxCommand{0, -1, 0, 0, -1},
                                      SfxCommand{6, 11000, 0, 0, -1}}) {
        CHECK(!mixer.start(command));
        CHECK(mixer.round_robin() == 1U);
    }
    CHECK(mixer.start(SfxCommand{}));
    CHECK(mixer.round_robin() == 2U && mixer.voices()[2].active);
    mixer.stop(99);
    CHECK(mixer.voices()[2].active);
}

TEST_CASE("audio estimated pan volumes and hard clipping") {
    const std::vector<std::vector<std::int8_t>> samples(4, std::vector<std::int8_t>(500, 64));
    SfxCommand left_command;
    left_command.pan = 0;
    const auto left = render_one(samples, 48000, left_command, 6);
    CHECK(last_nonzero(left.left) > 0U && last_nonzero(left.right) == 0U);
    SfxCommand right_command;
    right_command.pan = 15;
    const auto right = render_one(samples, 48000, right_command, 6);
    CHECK(last_nonzero(right.left) == 0U && last_nonzero(right.right) > 0U);
    const auto centre = render_one(samples, 48000, SfxCommand{}, 6);
    CHECK(std::abs(centre.left[10] - 0.5F) < 0.000001F);
    CHECK(std::abs(centre.right[10] - 0.5F) < 0.000001F);

    SfxMixer mixer(std::vector<std::vector<std::int8_t>>(4, std::vector<std::int8_t>(100, 127)),
                   11000, unity());
    for (int index = 0; index < 4; ++index) {
        CHECK(mixer.start(SfxCommand{}));
    }
    std::array<float, 1> left_sample{};
    std::array<float, 1> right_sample{};
    mixer.render(left_sample, right_sample);
    CHECK(left_sample[0] == 1.0F && right_sample[0] == 1.0F);
    mixer.set_volumes(0.5F, 0.5F);
    mixer.render(left_sample, right_sample);
    CHECK(left_sample[0] > 0.99F && left_sample[0] < 1.0F);
    mixer.set_volumes(std::numeric_limits<float>::quiet_NaN(), 1.0F);
    mixer.render(left_sample, right_sample);
    CHECK(left_sample[0] == 0.0F && right_sample[0] == 0.0F);
}

TEST_CASE("audio offline event and stop timing uses exact game-frame samples") {
    const std::vector<std::vector<std::int8_t>> samples(2, std::vector<std::int8_t>(10000, 64));
    const std::array<TimedAudioCommand, 1> delayed{{{30, epic::audio::make_start_command(SfxCommand{})}}};
    const auto output = epic::audio::render_offline(samples, 48000, unity(), delayed, 60);
    CHECK(first_nonzero(output.left) == epic::audio::frame_to_sample(30, 48000));

    const std::array<TimedAudioCommand, 2> stopped{{
        {0, epic::audio::make_start_command(SfxCommand{})},
        {10, epic::audio::make_stop_all_command()},
    }};
    const auto stopped_output = epic::audio::render_offline(samples, 48000, unity(), stopped, 60);
    CHECK(last_nonzero(stopped_output.left) == epic::audio::frame_to_sample(10, 48000));

    const std::array<TimedAudioCommand, 2> start_then_stop{{
        {1, epic::audio::make_start_command(SfxCommand{})},
        {1, epic::audio::make_stop_all_command()},
    }};
    const std::array<TimedAudioCommand, 2> stop_then_start{{
        {1, epic::audio::make_stop_all_command()},
        {1, epic::audio::make_start_command(SfxCommand{})},
    }};
    CHECK(last_nonzero(epic::audio::render_offline(samples, 48000, unity(), start_then_stop, 3).left) == 0U);
    CHECK(last_nonzero(epic::audio::render_offline(samples, 48000, unity(), stop_then_start, 3).left) > 0U);
    for (const std::uint32_t rate : {8000U, 11025U, 48000U}) {
        for (const std::uint64_t frame : {0U, 1U, 30U, 2997U}) {
            const std::uint64_t product = frame * rate * 50U;
            CHECK(epic::audio::frame_to_sample(frame, rate) == product / 2997U);
            CHECK(epic::audio::game_frames_to_samples(frame, rate) == (product + 2996U) / 2997U);
        }
    }
}

TEST_CASE("audio sweep changes rate at exact frame ticks") {
    const std::vector<std::vector<std::int8_t>> samples{
        std::vector<std::int8_t>(11000, 50)};
    for (const std::uint32_t output_rate : {8000U, 48000U}) {
        SfxCommand command;
        command.rate_hz = 11000;
        command.sweep_per_frame = 1000;
        command.sweep_frames = 10;
        const auto output = render_one(samples, output_rate, command, 90);
        std::uint64_t position = 0;
        std::uint64_t frame = 0;
        std::int32_t rate = 11000;
        std::uint64_t index = 0;
        std::uint64_t next_tick = epic::audio::frame_to_sample(1, output_rate);
        const std::uint64_t end = static_cast<std::uint64_t>(samples[0].size()) << 16U;
        while (position < end) {
            position += (static_cast<std::uint64_t>(rate) << 16U) / output_rate;
            ++index;
            while (index >= next_tick) {
                ++frame;
                next_tick = epic::audio::frame_to_sample(frame + 1U, output_rate);
                if (frame <= 10U) {
                    rate += 1000;
                }
            }
        }
        CHECK(last_nonzero(output.left) == index);
        CHECK(index < expected_length(samples[0].size(), 11000, output_rate));
    }
}

TEST_CASE("audio WAV header PCM conversion and repeated render hashes") {
    epic::audio::RenderedAudio known;
    known.sample_rate = 48000;
    known.left = {0.0F, 0.5F, -1.0F, 2.0F};
    known.right = {0.0F, -0.5F, 1.0F, -2.0F};
    const auto bytes = epic::audio::wav_bytes(known);
    CHECK(bytes.size() == 44U + 16U);
    CHECK(std::string(bytes.begin(), bytes.begin() + 4) == "RIFF");
    CHECK(std::string(bytes.begin() + 8, bytes.begin() + 12) == "WAVE");
    CHECK(std::string(bytes.begin() + 12, bytes.begin() + 16) == "fmt ");
    CHECK(std::string(bytes.begin() + 36, bytes.begin() + 40) == "data");
    CHECK(read_u32(bytes, 4) == 36U + 16U && read_u32(bytes, 40) == 16U);
    CHECK(read_u16(bytes, 20) == 1U && read_u16(bytes, 22) == 2U);
    CHECK(read_u32(bytes, 24) == 48000U && read_u32(bytes, 28) == 192000U);
    CHECK(read_u16(bytes, 32) == 4U && read_u16(bytes, 34) == 16U);
    CHECK(read_u16(bytes, 48) == 16384U && read_u16(bytes, 50) == static_cast<std::uint16_t>(-16384));
    CHECK(read_u16(bytes, 52) == static_cast<std::uint16_t>(-32767) && read_u16(bytes, 54) == 32767U);
    CHECK(read_u16(bytes, 56) == 32767U && read_u16(bytes, 58) == static_cast<std::uint16_t>(-32768));

    const std::vector<std::vector<std::int8_t>> samples{sine(1100, 100)};
    const std::array<TimedAudioCommand, 2> events{{
        {0, epic::audio::make_start_command(SfxCommand{})},
        {20, epic::audio::make_start_command(SfxCommand{0, 22000, 0, 0, 15})},
    }};
    const auto first = epic::audio::render_offline(samples, 48000, unity(), events, 60);
    const auto second = epic::audio::render_offline(samples, 48000, unity(), events, 60);
    CHECK(first == second);
    const auto first_wav = epic::audio::wav_bytes(first);
    const auto second_wav = epic::audio::wav_bytes(second);
    CHECK(first_wav == second_wav);
    CHECK(hash(first_wav) == hash(second_wav));
    std::cout << "[INFO] repeated synthetic WAV SHA-256 " << hash(first_wav) << '\n';
}

TEST_CASE("audio SPSC queue preserves order and reports overflow") {
    epic::audio::SpscCommandQueue<4> queue;
    for (std::int32_t sample = 0; sample < 5; ++sample) {
        const bool inserted = queue.push(epic::audio::make_start_command(SfxCommand{sample}));
        CHECK(inserted == (sample < 4));
    }
    CHECK(queue.dropped() == 1U);
    for (std::int32_t sample = 0; sample < 4; ++sample) {
        AudioCommand command;
        CHECK(queue.pop(command));
        CHECK(command.kind == epic::audio::AudioCommandKind::start && command.sfx.sample == sample);
    }
    AudioCommand command;
    CHECK(!queue.pop(command));
    CHECK(queue.push(epic::audio::make_start_command(SfxCommand{9})));
    CHECK(queue.pop(command) && command.sfx.sample == 9);
}

TEST_CASE("audio sound plays map to mixer commands and count drops") {
    const std::array<epic::game::SoundPlay, 3> plays{{{7, 2, 5000}, {10, 0, 22000}, {0, 15, 11000}}};
    std::vector<AudioCommand> submitted;
    const auto stats = epic::platform::submit_sound_plays(plays, [&](const AudioCommand& command) {
        submitted.push_back(command);
        return submitted.size() != 3U;
    });
    CHECK(stats.received == 3U && stats.submitted == 2U && stats.dropped == 1U);
    for (std::size_t index = 0; index < plays.size(); ++index) {
        CHECK(submitted[index].kind == epic::audio::AudioCommandKind::start &&
              submitted[index].sfx.sample == plays[index].sample &&
              submitted[index].sfx.pan == plays[index].pan &&
              submitted[index].sfx.rate_hz == plays[index].rate_hz);
    }
}

TEST_CASE("audio CLI wav mute aliases and output guards") {
    const auto game = parse_options({"--data", "data", "--table", "1", "--game", "--frames", "1",
                                     "--wav", "out.wav"});
    CHECK(game.game_scripted() && game.wav == "out.wav" && game.audio_enabled);
    const auto play = parse_options({"--data", "data", "--table", "1", "--play", "--headless",
                                     "--frames", "1", "--wav", "out.wav"});
    CHECK(play.play && play.headless && play.wav == "out.wav");
    CHECK(!parse_options({"--data", "data", "--table", "1", "--game", "--mute"}).audio_enabled);
    CHECK(!parse_options({"--data", "data", "--table", "1", "--game", "--no-audio"}).audio_enabled);
    CHECK_THROWS(parse_options({"--data", "data", "--table", "1", "--game", "--mute", "--no-audio"}));
    CHECK_THROWS(parse_options({"--data", "data", "--table", "1", "--game", "--frames", "1",
                                "--wav", "out.wav", "--mute"}));
    CHECK_THROWS(parse_options({"--data", "data", "--table", "1", "--play", "--frames", "1",
                                "--wav", "out.wav"}));
    CHECK_THROWS(parse_options({"--data", "data", "--table", "1", "--game", "--frames", "1",
                                "--wav", "data/out.wav"}));
    CHECK_THROWS(parse_options({"--data", "data", "--table", "1", "--game", "--frames", "1",
                                "--trace", "same.wav", "--wav", "same.wav"}));
    CHECK_THROWS(parse_options({"--data", "data", "--table", "1", "--game", "--frames", "1",
                                "--wav", "out.bin"}));
}
