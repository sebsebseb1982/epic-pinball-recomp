#include "core/data_locator.h"
#include "core/mz_image.h"
#include "core/sha256.h"
#include "core/version.h"
#include "game/ep1_dmd_semantics.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

#ifndef EPIC_TEST_DATA_DIR
#define EPIC_TEST_DATA_DIR "."
#endif

namespace {

bool required_offset(const std::uint16_t ip) {
    static constexpr std::array<std::uint16_t, 11> offsets{
        0x0006, 0x163a, 0x1647, 0x164f, 0x3e6e, 0x585a,
        0x58c7, 0x592c, 0x594e, 0x59b2, 0x59d4};
    return std::find(offsets.begin(), offsets.end(), ip) != offsets.end();
}

} // namespace

int main(const int argc, char* argv[]) {
    std::filesystem::path root = EPIC_TEST_DATA_DIR;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--data" && index + 1 < argc) {
            root = argv[++index];
        } else {
            std::cerr << "Usage: epic-dmd-semantics-real-data-tests [--data DIRECTORY]\n";
            return 64;
        }
    }
    std::error_code error;
    if (!std::filesystem::is_directory(root, error) || error) {
        std::cout << "SKIP: legal EP1 data directory is absent\n";
        return 77;
    }

    try {
        const epic::core::DataDirectory data(root);
        const auto* executable_path = data.find("EP1.EXE");
        if (executable_path == nullptr) {
            std::cout << "SKIP: EP1.EXE is absent\n";
            return 77;
        }
        const auto expected_hash = epic::core::expected_table_sha256(1);
        const auto actual_hash = epic::core::sha256_file(*executable_path);
        if (actual_hash != expected_hash) {
            std::cerr << "Unsupported EP1.EXE SHA-256: " << actual_hash << '\n';
            return 2;
        }

        epic::core::MzImage executable(data.read("EP1.EXE"));
        if (executable.entry_cs() != 0x3223U || executable.data_segment() != 0x0015U) {
            std::cerr << "Unexpected EP1 entry CS/DS\n";
            return 3;
        }
        const std::size_t code_base = executable.image_off(executable.entry_cs(), 0);
        std::size_t reviewed_relocations = 0;
        for (const auto& relocation : executable.relocations()) {
            if (required_offset(relocation.offset) &&
                relocation.target_file_offset == code_base + relocation.offset) {
                ++reviewed_relocations;
            }
        }
        if (reviewed_relocations != 11U) {
            std::cerr << "Expected 11 reviewed relocations, found " << reviewed_relocations << '\n';
            return 4;
        }
        if (!epic::game::validate_ep1_dmd_semantics(executable)) {
            std::cerr << "DMD semantic validation failed\n";
            return 5;
        }
        std::cout << "[PASS] real EP1 DMD semantics, entry DS and 11 reviewed relocations; SHA-256 "
                  << actual_hash << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Real DMD semantic test error: " << error.what() << '\n';
        return 6;
    }
}
