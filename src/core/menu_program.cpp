#include "core/menu_program.h"

#include "core/format_error.h"

#include <utility>

namespace epic::core {
namespace {

constexpr std::size_t code_start = 0x400;            // The MZ header.
constexpr std::size_t data_start = 0x400 + 0x82b0;   // Segment 082B.

} // namespace

MenuProgram::MenuProgram(ByteBuffer executable) : executable_(std::move(executable)) {
    if (executable_.size() < data_start || executable_[0] != std::byte{'M'} || executable_[1] != std::byte{'Z'} ||
        text(0x0000) != "EPIC MEGAGAMES" || text(0x0120) != "BEGIN" || text(0x02d5) != "PLAY GAME" ||
        text(0x025f) != "SLOW PC") {
        throw FormatError("PINBALL.EXE is not the known version of the original menu");
    }
    for (std::size_t index = 0; index < pulse_.size(); ++index) {
        pulse_[index] = std::to_integer<std::uint8_t>(code(0x6c65, pulse_.size())[index]);
    }
    BinaryReader words(data(0x072a, 2 * scatter_.size()));
    for (auto& value : scatter_) {
        value = words.read_u16_le();
    }
    for (std::size_t index = 0; index < water_.size(); ++index) {
        water_[index] = std::to_integer<std::uint8_t>(data(0x0498, water_.size())[index]);
    }
    for (std::size_t offset = 0x2851; farewell_.empty() || farewell_.back() != 0xff; ++offset) {
        farewell_.push_back(std::to_integer<std::uint8_t>(code(offset, 1)[0]));
    }
}

std::span<const std::byte> MenuProgram::code(const std::size_t offset, const std::size_t size) const {
    return checked_subspan(executable_, code_start + offset, size, "PINBALL.EXE table");
}

std::span<const std::byte> MenuProgram::data(const std::size_t offset, const std::size_t size) const {
    return checked_subspan(executable_, data_start + offset, size, "PINBALL.EXE data");
}

std::string MenuProgram::text(const std::uint16_t offset) const {
    std::string result;
    for (std::size_t at = offset;; ++at) {
        const auto character = std::to_integer<char>(data(at, 1)[0]);
        if (character == '\0') {
            return result;
        }
        result.push_back(character);
    }
}

char MenuProgram::key_character(const std::uint8_t scan_code) const {
    if (scan_code == 0 || scan_code > 0x39) {
        throw FormatError("This key has no character in the original menu");
    }
    return std::to_integer<char>(code(0x1d6b + scan_code - 1U, 1)[0]);
}

std::span<const std::byte> MenuProgram::default_high_scores() const {
    return code(0x6581, high_score_bytes);
}

std::span<const std::byte> MenuProgram::default_config() const {
    return code(0x6222, config_bytes);
}

} // namespace epic::core
