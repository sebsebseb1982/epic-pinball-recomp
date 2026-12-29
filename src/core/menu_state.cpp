#include "core/menu_state.h"

#include "core/format_error.h"

#include <algorithm>

namespace epic::core {
namespace {

// Offsets from cs:6222.
constexpr std::size_t music_volume_byte = 4;
constexpr std::size_t sound_volume_byte = 6;
constexpr std::size_t pc_speed_byte = 7;
constexpr std::size_t music_byte = 9;
constexpr std::size_t first_table_byte = 10;

unsigned value(const std::byte byte) { return std::to_integer<unsigned>(byte); }

} // namespace

MenuHighScores::MenuHighScores(const std::span<const std::byte> file) {
    if (file.size() != file_size) {
        throw FormatError("HISCORE.PIN must have 1000 bytes");
    }
    BinaryReader reader(file);
    for (auto& table : tables_) {
        for (auto& entry : table) {
            for (auto& character : entry.initials) {
                character = static_cast<char>(reader.read_u8());
            }
            entry.score = reader.read_u32_le();
        }
    }
}

ByteBuffer MenuHighScores::file() const {
    ByteBuffer result;
    result.reserve(file_size);
    for (const auto& table : tables_) {
        for (const auto& entry : table) {
            for (const auto character : entry.initials) {
                result.push_back(static_cast<std::byte>(character));
            }
            for (unsigned shift = 0; shift < 32; shift += 8) {
                result.push_back(static_cast<std::byte>(entry.score >> shift));
            }
        }
    }
    return result;
}

bool MenuHighScores::insert(const std::size_t table, const std::uint32_t score) {
    auto& list = tables_.at(table);
    const auto place = std::find_if(list.begin(), list.end(),
                                    [&](const MenuHighScore& entry) { return entry.score <= score; });
    if (place == list.end()) {
        return false;
    }
    std::move_backward(place, list.end() - 1, list.end());
    // The fourth byte stays that of the entry which was there before.
    place->initials[0] = place->initials[1] = place->initials[2] = '?';
    place->score = score;
    return true;
}

MenuConfig::MenuConfig(const std::span<const std::byte> file) {
    if (file.size() != file_size) {
        throw FormatError("CONFIG.PIN must have 110 bytes");
    }
    std::copy(file.begin(), file.end(), bytes_.begin());
    music_volume = std::min(value(bytes_[music_volume_byte]), maximum_volume);
    sound_volume = std::min(value(bytes_[sound_volume_byte]), maximum_volume);
    slow_pc = (value(bytes_[pc_speed_byte]) & 1U) != 0;
    music = value(bytes_[music_byte]) != 0;
}

ByteBuffer MenuConfig::file() const {
    ByteBuffer result(bytes_.begin(), bytes_.end());
    result[music_volume_byte] = static_cast<std::byte>(music_volume);
    result[sound_volume_byte] = static_cast<std::byte>(sound_volume);
    result[pc_speed_byte] = static_cast<std::byte>(slow_pc ? 1 : 0);
    result[music_byte] = static_cast<std::byte>(music ? 1 : 0);
    return result;
}

MenuConfig::Table MenuConfig::table(const std::size_t index) const {
    const auto bytes = checked_subspan(bytes_, first_table_byte + 4 * index, 4, "CONFIG.PIN table");
    return {value(bytes[0]) != 0, static_cast<std::uint8_t>(bytes[1]), static_cast<std::uint8_t>(bytes[2]),
            value(bytes[3]) != 0};
}

void MenuConfig::set_table(const std::size_t index, const Table& table) {
    const std::size_t at = first_table_byte + 4 * index;
    static_cast<void>(checked_subspan(bytes_, at, 4, "CONFIG.PIN table"));
    bytes_[at] = static_cast<std::byte>(table.sound ? 1 : 0);
    bytes_[at + 1] = static_cast<std::byte>(table.balls);
    bytes_[at + 2] = static_cast<std::byte>(table.angle);
    bytes_[at + 3] = static_cast<std::byte>(table.music ? 1 : 0);
}

} // namespace epic::core
