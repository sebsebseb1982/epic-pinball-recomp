// SFX launcher trimming and PSM chunk layout adapted from the GPL-3.0-or-later
// Epic Pinball HD format analysis:
// https://github.com/tmm22/epic-pinball-hd
// tools/sfx.py and docs/formats/audio.md (reference copies supplied with this task).

#include "engine/audio.h"

#include "core/format_error.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace epic::engine {
namespace {

std::uint16_t u16(const std::span<const std::byte> data, const std::size_t offset) {
    core::require_range(data.size(), offset, 2, "Audio u16");
    return static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data[offset])) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data[offset + 1])) << 8U);
}

std::uint32_t u32(const std::span<const std::byte> data, const std::size_t offset) {
    core::require_range(data.size(), offset, 4, "Audio u32");
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[offset + index])) << (index * 8U);
    }
    return value;
}

void require_fourcc(const std::span<const std::byte> data, const std::size_t offset,
                    const std::string_view expected, const std::string_view description) {
    core::require_range(data.size(), offset, 4, description);
    for (std::size_t index = 0; index < 4; ++index) {
        if (std::to_integer<char>(data[offset + index]) != expected[index]) {
            throw core::FormatError(std::string(description) + ": expected '" + std::string(expected) + "'");
        }
    }
}

} // namespace

SfxBank::SfxBank(core::ByteBuffer data) : data_(std::move(data)) {
    const auto bytes = std::span<const std::byte>(data_);
    core::require_range(bytes.size(), 0, 4, "SFX header");
    header_size_ = static_cast<std::size_t>(u16(bytes, 2)) * 16U;
    if (header_size_ < launcher_header_size) {
        throw core::FormatError("SFX header is smaller than the launcher's 25-entry read");
    }
    core::require_range(bytes.size(), 0, header_size_, "SFX entry table");
    table_entry_count_ = header_size_ / 4U;
    const std::size_t count = std::min(table_entry_count_, launcher_entry_limit);
    for (std::size_t index = 0; index < count; ++index) {
        const std::uint16_t length = u16(bytes, index * 4U);
        const std::uint16_t paragraph = u16(bytes, index * 4U + 2U);
        if (paragraph == 0) {
            return;
        }
        if (length < 40) {
            throw core::FormatError("SFX entry " + std::to_string(index) +
                                    " is shorter than the launcher's 40-byte trim");
        }
        const std::size_t raw_offset = static_cast<std::size_t>(paragraph) * 16U;
        const std::size_t sample_offset = static_cast<std::size_t>(paragraph + 1U) * 16U;
        const std::size_t sample_size = static_cast<std::size_t>(length) - 40U;
        core::require_range(bytes.size(), sample_offset, sample_size,
                            "SFX launcher sample " + std::to_string(index));
        samples_.push_back({index, length, paragraph, raw_offset, sample_offset, sample_size});
    }
    launcher_entry_limit_reached_ = count == launcher_entry_limit;
}

std::span<const std::byte> SfxBank::sample_bytes(const std::size_t index) const {
    if (index >= samples_.size()) {
        throw std::out_of_range("SFX sample index out of range");
    }
    const auto& sample = samples_[index];
    return std::span<const std::byte>(data_).subspan(sample.file_offset, sample.size);
}

std::span<const std::int8_t> SfxBank::signed_samples(const std::size_t index) const {
    const auto bytes = sample_bytes(index);
    return {reinterpret_cast<const std::int8_t*>(bytes.data()), bytes.size()};
}

PsmFile::PsmFile(core::ByteBuffer data) : data_(std::move(data)) {
    const auto bytes = std::span<const std::byte>(data_);
    core::require_range(bytes.size(), 0, 12, "PSM header");
    require_fourcc(bytes, 0, "PSM ", "PSM signature");
    require_fourcc(bytes, 8, "FILE", "PSM form type");
    declared_payload_size_ = u32(bytes, 4);
    if (static_cast<std::uint64_t>(declared_payload_size_) + 12U != bytes.size()) {
        throw core::FormatError("PSM declared size does not match the file size");
    }

    std::size_t position = 12;
    while (position < bytes.size()) {
        core::require_range(bytes.size(), position, 8, "PSM chunk header");
        if (chunks_.size() >= 65536) {
            throw core::FormatError("PSM chunk-count limit exceeded");
        }
        PsmChunk chunk;
        chunk.chunk_offset = position;
        for (std::size_t index = 0; index < 4; ++index) {
            const auto value = std::to_integer<unsigned char>(bytes[position + index]);
            if (value < 0x20 || value > 0x7e) {
                throw core::FormatError("PSM chunk identifier is not printable ASCII");
            }
            chunk.id[index] = static_cast<char>(value);
        }
        chunk.payload_size = u32(bytes, position + 4);
        chunk.payload_offset = position + 8;
        core::require_range(bytes.size(), chunk.payload_offset, chunk.payload_size, "PSM chunk payload");
        chunks_.push_back(chunk);
        position = chunk.payload_offset + chunk.payload_size;
    }
}

std::span<const std::byte> PsmFile::payload(const std::size_t chunk_index) const {
    if (chunk_index >= chunks_.size()) {
        throw std::out_of_range("PSM chunk index out of range");
    }
    const auto& chunk = chunks_[chunk_index];
    return std::span<const std::byte>(data_).subspan(chunk.payload_offset, chunk.payload_size);
}

std::vector<std::size_t> PsmFile::find_chunks(const std::string_view fourcc) const {
    if (fourcc.size() != 4) {
        throw std::invalid_argument("PSM chunk identifier must contain four characters");
    }
    std::vector<std::size_t> result;
    for (std::size_t index = 0; index < chunks_.size(); ++index) {
        if (std::string_view(chunks_[index].id.data(), 4) == fourcc) {
            result.push_back(index);
        }
    }
    return result;
}

} // namespace epic::engine
