// Audio structures adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/sfx.py and docs/formats/audio.md).
#pragma once

#include "core/binary_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace epic::engine {

struct SfxSampleInfo {
    std::size_t index = 0;
    std::uint16_t stored_length = 0;
    std::uint16_t paragraph_offset = 0;
    std::size_t raw_file_offset = 0;
    std::size_t file_offset = 0;
    std::size_t size = 0;
};

// SFXn.PIN launcher view. The launcher reads at most 25 four-byte entries and
// stops at the first zero paragraph. Only its trimmed sample range is exposed:
// file_offset=(paragraph+1)*16 and size=stored_length-40. The stored raw range
// can extend beyond EOF and is never accessed.
class SfxBank {
public:
    static constexpr std::size_t launcher_entry_limit = 25;
    static constexpr std::size_t launcher_header_size = launcher_entry_limit * 4;

    explicit SfxBank(core::ByteBuffer data);

    const std::vector<SfxSampleInfo>& samples() const noexcept { return samples_; }
    std::span<const std::int8_t> signed_samples(std::size_t index) const;
    std::span<const std::byte> sample_bytes(std::size_t index) const;
    std::size_t header_size() const noexcept { return header_size_; }
    std::size_t table_entry_count() const noexcept { return table_entry_count_; }
    bool launcher_entry_limit_reached() const noexcept { return launcher_entry_limit_reached_; }

private:
    core::ByteBuffer data_;
    std::vector<SfxSampleInfo> samples_;
    std::size_t header_size_ = 0;
    std::size_t table_entry_count_ = 0;
    bool launcher_entry_limit_reached_ = false;
};

struct PsmChunk {
    std::array<char, 4> id{};
    std::size_t chunk_offset = 0;
    std::size_t payload_offset = 0;
    std::size_t payload_size = 0;
};

// Structural PSM reader only: 'PSM ', declared size, 'FILE', then bounded
// fourcc/u32-size chunks. Pattern and sample playback are intentionally not
// implemented in this formats-only stage.
class PsmFile {
public:
    explicit PsmFile(core::ByteBuffer data);

    std::span<const std::byte> file_bytes() const noexcept { return data_; }
    const std::vector<PsmChunk>& chunks() const noexcept { return chunks_; }
    std::span<const std::byte> payload(std::size_t chunk_index) const;
    std::vector<std::size_t> find_chunks(std::string_view fourcc) const;
    std::uint32_t declared_payload_size() const noexcept { return declared_payload_size_; }

private:
    core::ByteBuffer data_;
    std::vector<PsmChunk> chunks_;
    std::uint32_t declared_payload_size_ = 0;
};

} // namespace epic::engine
