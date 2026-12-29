// Adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/extract.py).

#include "engine/palette.h"

#include "core/binary_reader.h"
#include "core/format_error.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace epic::engine {
namespace {

constexpr std::size_t kPaletteBytes = 768;
constexpr std::size_t kMatchBytes = 600;
constexpr double kMinimumPreviewMatch = 0.50;

std::uint8_t byte_at(const std::span<const std::byte> data, const std::size_t offset) {
    return std::to_integer<std::uint8_t>(data[offset]);
}

std::uint16_t u16_at(const std::span<const std::byte> data, const std::size_t offset) {
    return static_cast<std::uint16_t>(byte_at(data, offset)) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(byte_at(data, offset + 1)) << 8U);
}

double match_score(const std::span<const std::byte> data, const std::size_t offset,
                   const core::PcxImage& preview, const std::size_t stride) {
    std::size_t matches = 0;
    std::size_t comparisons = 0;
    for (std::size_t index = 0; index < kMatchBytes; index += stride) {
        const auto expected = static_cast<std::byte>(preview.palette[index]);
        matches += data[offset + index] == expected ? 1U : 0U;
        ++comparisons;
    }
    return comparisons == 0 ? 0.0 : static_cast<double>(matches) / static_cast<double>(comparisons);
}

Palette read_palette(const core::MzImage& executable, const core::PcxImage& preview,
                     const std::size_t offset, const PaletteMethod method) {
    core::require_range(executable.image_end(), offset, kPaletteBytes, "In-game palette");
    Palette result;
    result.file_offset = offset;
    result.method = method;
    result.preview_match = match_score(executable.file_bytes(), offset, preview, 1);
    for (std::size_t index = 0; index < kPaletteBytes; ++index) {
        result.colors[index] = byte_at(executable.file_bytes(), offset + index);
    }
    return result;
}

Palette find_fade_palette(const core::MzImage& executable, const core::PcxImage& preview) {
    const auto data = executable.file_bytes();
    const std::size_t begin = executable.image_off(executable.entry_cs());
    const std::size_t end = executable.image_end();
    const std::uint16_t data_segment = executable.data_segment();
    std::vector<std::size_t> candidates;

    // 8D 3E work16; B9 00 03; B0 00; F3 AA; 8D 36 palette16
    for (std::size_t at = begin; at + 15 <= end; ++at) {
        if (byte_at(data, at) != 0x8d || byte_at(data, at + 1) != 0x3e ||
            byte_at(data, at + 4) != 0xb9 || byte_at(data, at + 5) != 0x00 ||
            byte_at(data, at + 6) != 0x03 || byte_at(data, at + 7) != 0xb0 ||
            byte_at(data, at + 8) != 0x00 || byte_at(data, at + 9) != 0xf3 ||
            byte_at(data, at + 10) != 0xaa || byte_at(data, at + 11) != 0x8d ||
            byte_at(data, at + 12) != 0x36) {
            continue;
        }
        const std::uint16_t palette_offset = u16_at(data, at + 13);
        const std::size_t file_offset = executable.image_off(data_segment, palette_offset);
        core::require_range(end, file_offset, kPaletteBytes, "Fade-signature palette");
        if (std::find(candidates.begin(), candidates.end(), file_offset) == candidates.end()) {
            candidates.push_back(file_offset);
        }
    }
    if (candidates.size() != 1) {
        throw core::FormatError("Expected one valid fade-signature palette, found " +
                                std::to_string(candidates.size()));
    }
    return read_palette(executable, preview, candidates.front(), PaletteMethod::fade_code);
}

Palette find_preview_palette(const core::MzImage& executable, const core::PcxImage& preview) {
    if (!preview.has_palette) {
        throw core::FormatError("Preview PCX has no trailing 256-colour palette");
    }
    const auto data = executable.file_bytes();
    if (executable.image_end() < kMatchBytes) {
        throw core::FormatError("Executable is too small for preview palette matching");
    }

    std::size_t best_offset = 0;
    double best_coarse_score = -1.0;
    // Same 60 probes at strides of 10 as extract.py. Iteration is ascending,
    // so an exact tie deterministically keeps the lowest file offset.
    for (std::size_t offset = 0; offset + kMatchBytes <= executable.image_end(); ++offset) {
        const double score = match_score(data, offset, preview, 10);
        if (score > best_coarse_score) {
            best_coarse_score = score;
            best_offset = offset;
            if (score == 1.0) {
                break;
            }
        }
    }

    Palette result = read_palette(executable, preview, best_offset, PaletteMethod::preview_match);
    if (result.preview_match < kMinimumPreviewMatch) {
        throw core::FormatError("Preview palette match score " + std::to_string(result.preview_match) +
                                " is below the required " + std::to_string(kMinimumPreviewMatch) +
                                "; refusing an ambiguous palette");
    }
    return result;
}

} // namespace

std::string_view to_string(const PaletteMethod method) noexcept {
    switch (method) {
    case PaletteMethod::fade_code:
        return "fade-code";
    case PaletteMethod::preview_match:
        return "preview-match";
    }
    return "unknown";
}

Palette find_ingame_palette(const core::MzImage& executable, const core::PcxImage& preview,
                            const int table) {
    if (table < 1 || table > 13) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    if (!preview.has_palette) {
        throw core::FormatError("Preview PCX has no trailing 256-colour palette");
    }
    if (table <= 8) {
        return find_fade_palette(executable, preview);
    }
    return find_preview_palette(executable, preview);
}

} // namespace epic::engine
