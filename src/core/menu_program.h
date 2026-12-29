#pragma once

#include "core/binary_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace epic::core {

// The texts and small tables of the original menu, read from the user's PINBALL.EXE.
// The program itself is never run. Offsets are those of the one known version, which the
// constructor recognizes by several of its texts.
class MenuProgram {
public:
    static constexpr std::size_t high_score_bytes = 1000;
    static constexpr std::size_t config_bytes = 110;

    explicit MenuProgram(ByteBuffer executable);

    std::string text(std::uint16_t offset) const; // DS offset, up to the zero.

    // cs:1D6B: the character of each key, from code 1 to code 0x39.
    char key_character(std::uint8_t scan_code) const;
    const std::array<std::uint8_t, 4>& pulse() const noexcept { return pulse_; }          // cs:6C65.
    const std::array<std::uint16_t, 50>& scatter() const noexcept { return scatter_; }    // DS:072A.
    const std::array<std::uint8_t, 192>& water() const noexcept { return water_; }        // DS:0498.
    std::span<const std::byte> default_high_scores() const;                               // cs:6581.
    std::span<const std::byte> default_config() const;                                    // cs:6222.
    // cs:2851: 0..3 a colour, 4 a line of sixteen letters, FF the end.
    const std::vector<std::uint8_t>& farewell() const noexcept { return farewell_; }

private:
    std::span<const std::byte> code(std::size_t offset, std::size_t size) const;
    std::span<const std::byte> data(std::size_t offset, std::size_t size) const;

    ByteBuffer executable_;
    std::array<std::uint8_t, 4> pulse_{};
    std::array<std::uint16_t, 50> scatter_{};
    std::array<std::uint8_t, 192> water_{};
    std::vector<std::uint8_t> farewell_;
};

} // namespace epic::core
