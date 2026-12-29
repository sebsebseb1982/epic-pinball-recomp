#include "core/version.h"

#include "core/data_locator.h"
#include "core/format_error.h"

#include <array>
#include <cctype>
#include <stdexcept>

namespace epic::core {
namespace {

constexpr std::array<std::string_view, 13> kTableHashes = {
    "74386323e39a039e2864db852a178a7f0829a33490ced83420179f331837365f",
    "e1dda05a10b5486fb5fcb3de7ea239910f8463339d152674dc6ec0c88e8fb5df",
    "e361922d1b0dcab6e974bc189cf12ef35600f27213ed605c7205e9047c9a64c2",
    "cc7a8a888192ce4e2251266aefbce9c769b9a79493f86c6346506569c19443e3",
    "9ca3bc107f71b6680244d83efbbd48cd49f4905d028a598be26183a96224aff5",
    "8f4293af29d1bb4d4745a228d186c937a2a7f3af199434fccd1bc9080a2307b5",
    "d369f9a34d31580b1db7083cd0d268ac47f8ef0d502a3d7675c78b962d14496a",
    "6bf4afd450756c22d9577c496b2cb03593b2d59431e3acc473838fe104aaccf2",
    "c429a0415f4e10d90fdfb2ec33feea9513cfe26050e9ddfb87c873a2fc4c208b",
    "f59471b61375d720049fbd220d09809085653becb2f04cf322ddbb1f692c9a9c",
    "2cf73ea34b276fea0ac867fe5ebc02e3d542f64e02efde368dd59f45ed0e374d",
    "f57ef937218233e4953eaaf158bacbbea9c3441891eb3b414b019f794deec20b",
    "523b476df68efde7c538c0a1454020d4ed841c129c575917ab9769e89f532dbd",
};
constexpr std::string_view kLauncherHash =
    "e383de9328e0726d4cac7cb022bc6512684802fa70cf2a81b9b26ab10cae3b4c";

std::string normalized_hash(const std::string_view hash) {
    if (hash.size() != 64) {
        throw std::invalid_argument("SHA-256 must contain exactly 64 hexadecimal characters");
    }
    for (const unsigned char value : hash) {
        if (std::isxdigit(value) == 0) {
            throw std::invalid_argument("SHA-256 contains a non-hexadecimal character");
        }
    }
    return ascii_lower(hash);
}

[[noreturn]] void unknown_hash(const std::string& hash) {
    throw FormatError("Unknown executable SHA-256 " + hash +
                      "; refusing unsupported data (use --allow-unknown-hashes only for development analysis)");
}

} // namespace

std::string_view expected_table_sha256(const int table) noexcept {
    if (table < 1 || table > static_cast<int>(kTableHashes.size())) {
        return {};
    }
    return kTableHashes[static_cast<std::size_t>(table - 1)];
}

std::string_view expected_launcher_sha256() noexcept {
    return kLauncherHash;
}

VersionInfo identify_executable(const std::string_view actual_sha256,
                                const bool allow_unknown_development) {
    VersionInfo result;
    result.actual_sha256 = normalized_hash(actual_sha256);
    for (std::size_t index = 0; index < kTableHashes.size(); ++index) {
        if (result.actual_sha256 == kTableHashes[index]) {
            result.kind = ExecutableKind::table;
            result.table = static_cast<int>(index + 1);
            result.expected_sha256 = std::string(kTableHashes[index]);
            result.supported = true;
            return result;
        }
    }
    if (result.actual_sha256 == kLauncherHash) {
        result.kind = ExecutableKind::launcher;
        result.expected_sha256 = std::string(kLauncherHash);
        result.supported = true;
        return result;
    }
    if (!allow_unknown_development) {
        unknown_hash(result.actual_sha256);
    }
    result.development_override = true;
    return result;
}

VersionInfo identify_table_executable(const int expected_table, const std::string_view actual_sha256,
                                      const bool allow_unknown_development) {
    const auto expected = expected_table_sha256(expected_table);
    if (expected.empty()) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    auto result = identify_executable(actual_sha256, allow_unknown_development);
    result.expected_sha256 = std::string(expected);
    if (result.kind == ExecutableKind::table && result.table == expected_table) {
        result.supported = true;
        return result;
    }
    result.supported = false;
    if (!allow_unknown_development) {
        throw FormatError("Executable hash does not match EP" + std::to_string(expected_table) +
                          ".EXE: expected " + std::string(expected) + ", got " + result.actual_sha256);
    }
    result.development_override = true;
    return result;
}

VersionInfo identify_launcher(const std::string_view actual_sha256,
                              const bool allow_unknown_development) {
    auto result = identify_executable(actual_sha256, allow_unknown_development);
    result.expected_sha256 = std::string(kLauncherHash);
    if (result.kind == ExecutableKind::launcher) {
        result.supported = true;
        return result;
    }
    result.supported = false;
    if (!allow_unknown_development) {
        throw FormatError("Executable hash does not match PINBALL.EXE: expected " +
                          std::string(kLauncherHash) + ", got " + result.actual_sha256);
    }
    result.development_override = true;
    return result;
}

} // namespace epic::core
