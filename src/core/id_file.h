// IDn.DAT handling adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (PinballImport/TablePipeline.swift).
#pragma once

#include <cstddef>
#include <span>
#include <string>

namespace epic::core {

// IDn.DAT is exactly 20 bytes: a printable, space-padded name terminated by
// DOS EOF (0x1A). A NUL terminator is also accepted for imported copies.
std::string parse_table_name(std::span<const std::byte> data);

} // namespace epic::core
