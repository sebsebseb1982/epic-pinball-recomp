#include "audio/psm_music.h"
#include "core/data_locator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct Stereo {
    std::vector<float> left;
    std::vector<float> right;
};

Stereo render(epic::audio::PsmMusic& music, const std::size_t frames) {
    Stereo result{std::vector<float>(frames), std::vector<float>(frames)};
    std::size_t position = 0;
    while (position < frames) {
        const std::size_t count = std::min<std::size_t>(257, frames - position);
        const std::size_t produced = music.render(
            std::span<float>(result.left).subspan(position, count),
            std::span<float>(result.right).subspan(position, count));
        position += produced;
        if (produced < count) {
            break;
        }
    }
    result.left.resize(position);
    result.right.resize(position);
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

} // namespace

int main() {
    const char* environment = std::getenv("EPIC_PINBALL_DATA");
    const std::filesystem::path root = environment != nullptr && *environment != '\0'
                                           ? std::filesystem::path(environment)
                                           : std::filesystem::path(EPIC_SOURCE_DATA_DIR);
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) {
        std::cout << "SKIP: no real PSM data directory\n";
        return 77;
    }

    try {
        const epic::core::DataDirectory data(root);
        for (int index = 0; index <= 13; ++index) {
            const std::string filename = "SONG" + std::to_string(index) + ".PSM";
            if (data.find(filename) == nullptr) {
                std::cout << "SKIP: " << filename << " is absent\n";
                return 77;
            }
        }

        for (int index = 0; index <= 13; ++index) {
            const std::string filename = "SONG" + std::to_string(index) + ".PSM";
            // DataDirectory::read is read-only; no module is copied into the
            // repository or into a package by this test.
            const auto bytes = data.read(filename);
            epic::audio::PsmMusicOptions options;
            options.sample_rate = 48000;
            options.block_frames = 128;
            options.interpolation_filter_length = 0;
            epic::audio::PsmMusic music(std::span<const std::byte>(bytes), options);
            const auto& metadata = music.metadata();
            const std::int32_t expected_channels = (index == 0 || index == 13) ? 8 : 4;
            expect(metadata.type == "psm", filename + " was not identified as PSM");
            expect(metadata.channels == expected_channels,
                   filename + " channel count mismatch: " + std::to_string(metadata.channels));
            expect(metadata.orders > 0, filename + " has no orders");
            expect(metadata.subsongs == 1, filename + " does not have exactly one subsong");
            expect(std::isfinite(metadata.duration_seconds) && metadata.duration_seconds > 0.0,
                   filename + " has invalid duration");
            expect(music.repeat_count() == -1, filename + " repeat is not infinite");
            const auto queried = music.query_metadata();
            expect(queried.type == metadata.type && queried.title == metadata.title &&
                       queried.subsong_name == metadata.subsong_name &&
                       queried.channels == metadata.channels && queried.orders == metadata.orders &&
                       queried.subsongs == metadata.subsongs &&
                       queried.duration_seconds == metadata.duration_seconds,
                   filename + " metadata/string copy mismatch");

            const auto initial = render(music, 48000);
            expect(initial.left.size() == 48000U, filename + " ended despite infinite repeat");
            expect(nonzero_finite(initial), filename + " produced silence or non-finite PCM");

            const double paused_position = music.position_seconds();
            const std::uint64_t paused_frames = music.rendered_frames();
            music.pause();
            std::vector<float> paused_left(511, 2.0F);
            std::vector<float> paused_right(511, 2.0F);
            expect(music.render(paused_left, paused_right) == 0U,
                   filename + " rendered while paused");
            expect(music.position_seconds() == paused_position &&
                       music.rendered_frames() == paused_frames,
                   filename + " pause changed position");
            expect(std::all_of(paused_left.begin(), paused_left.end(),
                               [](const float value) { return value == 0.0F; }) &&
                       std::all_of(paused_right.begin(), paused_right.end(),
                                   [](const float value) { return value == 0.0F; }),
                   filename + " pause did not output silence");
            music.resume();
            const auto resumed = render(music, 1024);
            expect(resumed.left.size() == 1024U && nonzero_finite(resumed),
                   filename + " did not resume nonzero rendering");

            // Seek close to the estimated end to exercise the actual repeat
            // boundary without rendering every minute of every commercial
            // module.  The synthetic tests independently check sample-exact
            // looping and pause/resume continuity.
            const double seek = std::max(0.0, metadata.duration_seconds - 0.05);
            music.seek_seconds(seek);
            const auto looped = render(music, 9600);
            expect(looped.left.size() == 9600U,
                   filename + " reached an end instead of repeating infinitely");

            std::cout << "[PASS] " << filename << " channels=" << metadata.channels
                      << " orders=" << metadata.orders << " subsongs=" << metadata.subsongs
                      << " duration_seconds=" << std::setprecision(12) << metadata.duration_seconds
                      << " nonzero_frames=" << initial.left.size()
                      << " repeat=-1 pause_resume=preserved loop_frames=" << looped.left.size()
                      << '\n';
            music.stop();
            expect(music.stopped(), filename + " was not destroyed after stop");
        }
        std::cout << "Real PSM validation passed: 14 modules, read-only metadata/render/repeat/pause checks\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Real PSM validation failed: " << exception.what() << '\n';
        return 1;
    }
}
