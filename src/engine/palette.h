// Palette scans adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/extract.py).
#pragma once

#include "core/mz_image.h"
#include "core/pcx.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace epic::engine {

enum class PaletteMethod { fade_code, preview_match };

std::string_view to_string(PaletteMethod method) noexcept;

struct Palette {
    std::array<std::uint8_t, 768> colors{}; // Original 8-bit RGB, not VGA 6-bit values.
    std::size_t file_offset = 0;
    double preview_match = 0.0; // Fraction of the first 600 bytes matching the preview palette.
    PaletteMethod method = PaletteMethod::fade_code;
};

// EP1..8 require the unique fade-routine signature. EP9..13 require the
// preview-match method. No cross-method silent fallback is performed.
// Adapted from GPL-3.0-or-later Epic Pinball HD tools/extract.py:
// https://github.com/tmm22/epic-pinball-hd
Palette find_ingame_palette(const core::MzImage& executable, const core::PcxImage& preview,
                            int table);

} // namespace epic::engine
