#pragma once

#include "core/binary_reader.h"

#include <cstddef>
#include <span>
#include <string>

namespace epic::core {

// END.PIN: a PC text screen of 80x25 characters, each followed by its colours. Returns it as
// UTF-8 text with ANSI colours, for a terminal.
std::string text_screen(std::span<const std::byte> file);

} // namespace epic::core
