#pragma once

#include "core/binary_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace epic::core {

// HISCORE.PIN: 25 tables of five entries, best first: three initials, a filler byte and the
// score. A new score has the initials "???" until the table's page asks for them.
struct MenuHighScore {
    std::array<char, 4> initials{};
    std::uint32_t score = 0;

    bool unnamed() const noexcept { return initials[0] == '?' && initials[1] == '?' && initials[2] == '?'; }
    bool operator==(const MenuHighScore&) const = default;
};

class MenuHighScores {
public:
    static constexpr std::size_t tables = 25;
    static constexpr std::size_t entries = 5;
    static constexpr std::size_t file_size = tables * entries * 8;

    explicit MenuHighScores(std::span<const std::byte> file);
    ByteBuffer file() const;

    std::array<MenuHighScore, entries>& table(std::size_t index) { return tables_.at(index); }
    const std::array<MenuHighScore, entries>& table(std::size_t index) const { return tables_.at(index); }
    // cs:3E8B..3F58: above the equal scores, and nothing if below the fifth.
    bool insert(std::size_t table, std::uint32_t score);

private:
    std::array<std::array<MenuHighScore, entries>, tables> tables_{};
};

// CONFIG.PIN. The bytes that the menu does not use are kept as they are.
class MenuConfig {
public:
    static constexpr std::size_t file_size = 110;
    static constexpr unsigned maximum_volume = 6;

    struct Table {
        bool sound = true;
        std::uint8_t balls = 5;
        std::uint8_t angle = 1; // 0 low, 1 normal, 2 high.
        bool music = true;
    };

    explicit MenuConfig(std::span<const std::byte> file);
    ByteBuffer file() const;

    Table table(std::size_t index) const;
    void set_table(std::size_t index, const Table& table);

    unsigned music_volume = 4; // 0..6.
    unsigned sound_volume = 4;
    bool music = true;
    bool slow_pc = false; // Only changes how the original tables draw.

private:
    std::array<std::byte, file_size> bytes_{};
};

} // namespace epic::core
