#include "test_framework.h"

#include "platform/viewer_options.h"

#include <string>
#include <vector>

namespace {

epic::platform::ViewerOptions parse(const std::vector<std::string>& arguments) {
    std::vector<std::string> storage;
    storage.emplace_back("epic-pinball");
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    for (auto& argument : storage) {
        argv.push_back(argument.data());
    }
    return epic::platform::parse_viewer_arguments(static_cast<int>(argv.size()), argv.data());
}

} // namespace

TEST_CASE("PSM CLI no-music is independent from mute and play stays explicit") {
    const auto game = parse({"--data", "data", "--table", "1", "--game", "--frames", "1",
                             "--wav", "out.wav"});
    CHECK(game.audio_enabled && game.music_enabled);
    const auto no_music = parse({"--data", "data", "--table", "1", "--game", "--frames", "1",
                                 "--wav", "out.wav", "--no-music"});
    CHECK(no_music.audio_enabled && !no_music.music_enabled);
    const auto muted = parse({"--data", "data", "--table", "1", "--game", "--mute", "--no-music"});
    CHECK(!muted.audio_enabled && !muted.music_enabled);
    const auto play = parse({"--data", "data", "--table", "1", "--play", "--headless",
                             "--frames", "1", "--wav", "out.wav"});
    CHECK(play.play && play.audio_enabled && play.music_enabled);
    CHECK_THROWS(parse({"--data", "data", "--table", "1", "--game", "--no-music", "--no-music"}));
}
