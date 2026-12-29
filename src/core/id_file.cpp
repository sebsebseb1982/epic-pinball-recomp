// IDn.DAT name handling adapted from the GPL-3.0-or-later Epic Pinball HD
// import code: https://github.com/tmm22/epic-pinball-hd
// app/Sources/PinballImport/TablePipeline.swift (reference copy supplied with this task).

#include "core/id_file.h"

#include "core/format_error.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace epic::core {

std::string parse_table_name(const std::span<const std::byte> data) {
    if (data.size() != 20) {
        throw FormatError("IDn.DAT must be exactly 20 bytes; got " + std::to_string(data.size()));
    }
    std::size_t end = 0;
    while (end < data.size() && data[end] != std::byte{0} && data[end] != std::byte{0x1a}) {
        const auto value = std::to_integer<unsigned char>(data[end]);
        if (value < 0x20 || value > 0x7e) {
            throw FormatError("IDn.DAT name contains a non-printable ASCII byte");
        }
        ++end;
    }
    if (end == data.size()) {
        throw FormatError("IDn.DAT name is not terminated by 0x1A or NUL");
    }
    for (std::size_t index = end; index < data.size(); ++index) {
        if (data[index] != std::byte{0} && data[index] != std::byte{0x1a}) {
            throw FormatError("IDn.DAT contains data after its terminator");
        }
    }

    std::size_t begin = 0;
    while (begin < end && data[begin] == std::byte{0x20}) {
        ++begin;
    }
    while (end > begin && data[end - 1] == std::byte{0x20}) {
        --end;
    }
    if (begin == end) {
        throw FormatError("IDn.DAT contains an empty table name");
    }
    std::string result;
    result.reserve(end - begin);
    for (std::size_t index = begin; index < end; ++index) {
        result.push_back(static_cast<char>(std::to_integer<unsigned char>(data[index])));
    }
    return result;
}

} // namespace epic::core
