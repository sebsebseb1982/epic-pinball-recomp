// PCX decoding adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/pcx.py).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace epic::core {

struct PcxImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels; // Row-major palette indices, without row padding.
    std::array<std::uint8_t, 768> palette{}; // 256 8-bit RGB triplets.
    bool has_palette = false;
    std::size_t rle_end = 0; // Absolute input offset just after the RLE stream.
    std::size_t palette_offset = 0; // Offset of the 0x0C marker when has_palette is true.
};

// Bounded ZSoft PCX v5, RLE, 8bpp, one-plane decoder used by EPn.DAT.
// Adapted from GPL-3.0-or-later Epic Pinball HD tools/pcx.py:
// https://github.com/tmm22/epic-pinball-hd
PcxImage decode_pcx(std::span<const std::byte> data,
                    std::size_t maximum_decoded_bytes = 64U * 1024U * 1024U);

} // namespace epic::core
