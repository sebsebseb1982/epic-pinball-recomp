#include "core/persistence.h"
#include "synthetic.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using epic::core::HighScoreEntry;
using epic::core::Persistence;

std::string shell_quote(const std::string& value) {
#ifdef _WIN32
    // Windows path components cannot contain double quotes.
    return "\"" + value + "\"";
#else
    std::string result = "'";
    for (const char character : value) {
        if (character == '\'') {
            result += "'\\''";
        } else {
            result.push_back(character);
        }
    }
    result.push_back('\'');
    return result;
#endif
}

void write_text(const fs::path& path, const std::string& contents = "ready") {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << contents;
    if (!output) {
        throw std::runtime_error("Cannot write process-test gate: " + path.string());
    }
}

bool wait_for_path(const fs::path& path) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (std::chrono::steady_clock::now() < deadline) {
        if (fs::exists(path)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return fs::exists(path);
}

int run_worker(const fs::path& saves, const fs::path& data, const fs::path& gate_directory,
               const std::size_t index) {
    try {
        Persistence store(saves, data);
        write_text(gate_directory / ("ready-" + std::to_string(index)));
        if (!wait_for_path(gate_directory / "start")) {
            std::cerr << "Timed out waiting for the process-test start gate\n";
            return 1;
        }
        for (unsigned item = 0; item < 2U; ++item) {
            std::string initials = "AAA";
            initials[0] = static_cast<char>('A' + index);
            initials[1] = static_cast<char>('A' + item);
            const auto score = static_cast<std::uint32_t>(1000U + index * 10U + item);
            static_cast<void>(store.add_high_score(
                1, HighScoreEntry{initials, score, static_cast<std::uint64_t>(index * 2U + item + 1U)}));
        }
        store.settings().scale = static_cast<unsigned>(index + 1U);
        store.save_settings();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Persistence worker " << index << ": " << error.what() << '\n';
        return 1;
    }
}

int run_parent(const char* executable) {
    try {
        epic::test::synthetic::TempDirectory temporary;
        const auto data = temporary.path() / "data";
        const auto saves = temporary.path() / "saves";
        fs::create_directories(data);
        Persistence initial(saves, data);
        initial.settings().scale = 1;
        initial.save_settings();
        constexpr std::size_t process_count = 3U;
        std::array<int, process_count> statuses{};
        std::array<std::thread, process_count> children;
        for (std::size_t index = 0; index < process_count; ++index) {
            std::string command = shell_quote(executable) + " --worker " + shell_quote(saves.string()) +
                                  " " + shell_quote(data.string()) + " " +
                                  shell_quote(temporary.path().string()) + " " + std::to_string(index);
#ifdef _WIN32
            command = "call " + command;
#endif
            children[index] = std::thread([&, index, command]() {
                statuses[index] = std::system(command.c_str());
            });
        }
        bool ready = true;
        for (std::size_t index = 0; index < process_count; ++index) {
            ready = wait_for_path(temporary.path() / ("ready-" + std::to_string(index))) && ready;
        }
        // Always open the gate so children cannot remain blocked after a failure.
        write_text(temporary.path() / "start", "start");
        for (unsigned iteration = 0; iteration < 20U; ++iteration) {
            Persistence reader(saves, data);
            epic::core::validate_settings(reader.settings());
            if (!reader.quarantined_files().empty()) {
                throw std::runtime_error("A valid settings generation was quarantined");
            }
        }
        for (auto& child : children) {
            child.join();
        }
        if (!ready) {
            std::cerr << "Persistence workers did not become ready\n";
            return 1;
        }
        for (const int status : statuses) {
            if (status != 0) {
                std::cerr << "Persistence worker exit status: " << status << '\n';
                return 1;
            }
        }
        Persistence reloaded(saves, data);
        if (reloaded.settings().scale < 1U || reloaded.settings().scale > process_count ||
            !reloaded.quarantined_files().empty()) {
            std::cerr << "Invalid final settings generation\n";
            return 1;
        }
        const auto& entries = reloaded.highscores().entries(1);
        if (entries.size() != process_count * 2U) {
            std::cerr << "Expected six process-written scores, got " << entries.size() << '\n';
            return 1;
        }
        for (std::size_t index = 0; index < process_count; ++index) {
            for (unsigned item = 0; item < 2U; ++item) {
                const auto score = static_cast<std::uint32_t>(1000U + index * 10U + item);
                const auto found = std::find_if(entries.begin(), entries.end(), [score](const HighScoreEntry& entry) {
                    return entry.score == score;
                });
                if (found == entries.end()) {
                    std::cerr << "Missing process-written score " << score << '\n';
                    return 1;
                }
            }
        }
        std::cout << "Three persistence processes preserved six high scores and valid settings\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Persistence process test: " << error.what() << '\n';
        return 1;
    }
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 6 && std::string(argv[1]) == "--worker") {
        const auto index = static_cast<std::size_t>(std::stoul(argv[5]));
        if (index >= 3U) {
            return 2;
        }
        return run_worker(argv[2], argv[3], argv[4], index);
    }
    if (argc != 1) {
        std::cerr << "Usage: epic-persistence-process-tests\n";
        return 2;
    }
    return run_parent(argv[0]);
}
