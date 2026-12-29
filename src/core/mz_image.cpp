// Adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/epexe.py and PinballImport/MZImage.swift).

#include "core/mz_image.h"

#include "core/format_error.h"

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace epic::core {
namespace {

std::uint16_t u16_at(const std::span<const std::byte> data, const std::size_t offset) {
    BinaryReader reader(data);
    reader.seek(offset);
    return reader.read_u16_le();
}

std::size_t checked_image_offset(const std::size_t header_size, const std::uint32_t segment,
                                 const std::uint32_t offset, const std::size_t image_end,
                                 const char* description) {
    const std::uint64_t relative = static_cast<std::uint64_t>(segment) * 16U + offset;
    const std::uint64_t absolute = static_cast<std::uint64_t>(header_size) + relative;
    if (absolute > image_end || absolute > std::numeric_limits<std::size_t>::max()) {
        throw FormatError(std::string(description) + ": seg:off address lies outside the MZ load image");
    }
    return static_cast<std::size_t>(absolute);
}

} // namespace

MzImage::MzImage(ByteBuffer data) : data_(std::move(data)) {
    BinaryReader header(data_);
    if (header.remaining() < 0x1c || header.read_u16_le() != 0x5a4d) {
        throw FormatError("Not an MZ executable (truncated header or missing MZ signature)");
    }
    const std::uint16_t last_page = header.read_u16_le();
    const std::uint16_t page_count = header.read_u16_le();
    const std::uint16_t relocation_count = header.read_u16_le();
    const std::uint16_t header_paragraphs = header.read_u16_le();
    header.skip(2); // minimum extra paragraphs
    header.skip(2); // maximum extra paragraphs
    initial_ss_ = header.read_u16_le();
    initial_sp_ = header.read_u16_le();
    header.skip(2); // checksum
    entry_ip_ = header.read_u16_le();
    entry_cs_ = header.read_u16_le();
    const std::uint16_t relocation_offset = header.read_u16_le();
    header.skip(2); // overlay number

    if (page_count == 0 || last_page >= 512 || header_paragraphs == 0) {
        throw FormatError("Invalid MZ page count, last-page size, or header size");
    }
    header_size_ = static_cast<std::size_t>(header_paragraphs) * 16U;
    if (header_size_ < 0x1c) {
        throw FormatError("MZ header is smaller than its fixed fields");
    }
    const std::uint64_t declared_size = static_cast<std::uint64_t>(page_count) * 512U -
                                        (last_page == 0 ? 0U : 512U - last_page);
    if (declared_size > data_.size() || declared_size > std::numeric_limits<std::size_t>::max()) {
        throw FormatError("Truncated MZ load image: header declares " + std::to_string(declared_size) +
                          " bytes, file has " + std::to_string(data_.size()));
    }
    image_end_ = static_cast<std::size_t>(declared_size);
    if (header_size_ > image_end_) {
        throw FormatError("MZ header extends past the declared load image");
    }

    const std::size_t relocation_bytes = static_cast<std::size_t>(relocation_count) * 4U;
    require_range(header_size_, relocation_offset, relocation_bytes, "MZ relocation table");
    if (relocation_offset < 0x1c) {
        throw FormatError("MZ relocation table overlaps the fixed header");
    }
    relocations_.reserve(relocation_count);
    for (std::size_t index = 0; index < relocation_count; ++index) {
        const std::size_t record = static_cast<std::size_t>(relocation_offset) + index * 4U;
        const std::uint16_t offset = u16_at(data_, record);
        const std::uint16_t segment = u16_at(data_, record + 2);
        const std::size_t target = checked_image_offset(header_size_, segment, offset, image_end_,
                                                        "MZ relocation target");
        require_range(image_end_, target, 2, "MZ relocation target");
        const std::uint16_t value = u16_at(data_, target);
        relocations_.push_back({segment, offset, target, value});
        ++segment_references_[value];
    }

    static_cast<void>(checked_image_offset(header_size_, entry_cs_, entry_ip_, image_end_,
                                           "MZ entry point"));
    if (image_off(entry_cs_, entry_ip_) == image_end_) {
        throw FormatError("MZ entry point has no executable byte");
    }
}

std::span<const std::byte> MzImage::load_image() const noexcept {
    return std::span<const std::byte>(data_).subspan(header_size_, image_end_ - header_size_);
}

std::size_t MzImage::image_off(const std::uint16_t segment, const std::uint16_t offset) const {
    return checked_image_offset(header_size_, segment, offset, image_end_, "MZ image_off");
}

std::span<const std::byte> MzImage::bytes(const std::uint16_t segment, const std::uint16_t offset,
                                          const std::size_t count) const {
    const std::size_t position = image_off(segment, offset);
    require_range(image_end_, position, count, "MZ segment read");
    return std::span<const std::byte>(data_).subspan(position, count);
}

std::uint16_t MzImage::read_u16(const std::size_t file_offset) const {
    require_range(image_end_, file_offset, 2, "MZ u16 read");
    return u16_at(data_, file_offset);
}

PlayfieldSegments MzImage::find_playfield_segments() const {
    std::vector<PlayfieldSegments> chains;
    for (const auto& [segment, count] : segment_references_) {
        static_cast<void>(count);
        if (segment >= playfield_half_paragraphs &&
            segment_references_.contains(static_cast<std::uint16_t>(segment - playfield_half_paragraphs))) {
            continue;
        }
        const std::uint32_t bottom = static_cast<std::uint32_t>(segment) + playfield_half_paragraphs;
        const std::uint32_t after = bottom + playfield_half_paragraphs;
        if (after > std::numeric_limits<std::uint16_t>::max()) {
            continue;
        }
        if (segment_references_.contains(static_cast<std::uint16_t>(bottom)) &&
            segment_references_.contains(static_cast<std::uint16_t>(after))) {
            chains.push_back({segment, static_cast<std::uint16_t>(bottom),
                              static_cast<std::uint16_t>(after)});
        }
    }
    if (chains.size() != 1) {
        throw FormatError("Expected exactly one three-segment playfield chain spaced by 0xFA0 paragraphs; found " +
                          std::to_string(chains.size()));
    }
    return chains.front();
}

PlayfieldImage MzImage::extract_playfield() const {
    const auto segments = find_playfield_segments();
    const std::size_t start = image_off(segments.top);
    constexpr std::size_t size = playfield_half_size * 2U;
    require_range(image_end_, start, size, "320x400 playfield");
    if (image_off(segments.bottom) != start + playfield_half_size) {
        throw FormatError("Playfield segment chain is not contiguous in the load image");
    }

    PlayfieldImage result;
    result.segments = segments;
    result.file_offset = start;
    result.pixels.reserve(size);
    for (const std::byte value : std::span<const std::byte>(data_).subspan(start, size)) {
        result.pixels.push_back(std::to_integer<std::uint8_t>(value));
    }
    return result;
}

std::uint16_t MzImage::data_segment() const {
    const std::size_t entry = image_off(entry_cs_, entry_ip_);
    const auto code = checked_subspan(data_, entry, std::min<std::size_t>(32, image_end_ - entry),
                                      "MZ entry sequence");
    // push ds; mov ax,0; push ax; mov ax,DS; mov ds,ax
    if (code.size() < 10 || code[0] != std::byte{0x1e} || code[1] != std::byte{0xb8} ||
        code[2] != std::byte{0} || code[3] != std::byte{0} || code[4] != std::byte{0x50} ||
        code[5] != std::byte{0xb8} || code[8] != std::byte{0x8e} || code[9] != std::byte{0xd8}) {
        throw FormatError("Could not find the expected DS setup sequence at the MZ entry point");
    }
    const std::uint16_t segment = u16_at(code, 6);
    if (image_off(segment) == image_end_) {
        throw FormatError("MZ data segment starts at the end of the load image");
    }
    return segment;
}

} // namespace epic::core
