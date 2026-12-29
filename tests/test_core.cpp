#include "test_framework.h"
#include "synthetic.h"

#include "core/binary_reader.h"
#include "core/data_locator.h"
#include "core/format_error.h"
#include "core/id_file.h"
#include "core/mz_image.h"
#include "core/sha256.h"
#include "core/version.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using epic::core::ByteBuffer;
using epic::core::FormatError;
using epic::test::synthetic::set_bytes;
using epic::test::synthetic::set_u16;

TEST_CASE("BinaryReader reads little-endian values and checks every boundary") {
    const ByteBuffer data{std::byte{0x78}, std::byte{0x56}, std::byte{0x34}, std::byte{0x12},
                          std::byte{0xef}, std::byte{0xbe}, std::byte{0xad}, std::byte{0xde}};
    epic::core::BinaryReader reader(data);
    CHECK(reader.read_u16_le() == 0x5678);
    CHECK(reader.read_u32_le() == 0xbeef1234);
    CHECK(reader.read_u16_le() == 0xdead);
    CHECK(reader.empty());
    CHECK_THROWS_AS(reader.read_u8(), FormatError);
    CHECK_THROWS_AS(reader.seek(9), FormatError);
    reader.seek(1);
    CHECK(reader.position() == 1);
    CHECK(reader.read_bytes(2).size() == 2);
    CHECK_THROWS_AS(reader.skip(6), FormatError);

    epic::core::BinaryReader wide(data);
    CHECK(wide.read_u64_le() == 0xdeadbeef12345678ULL);
}

TEST_CASE("SHA-256 matches standard vectors and incremental file hashing") {
    CHECK(epic::core::sha256(std::string_view("")) ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(epic::core::sha256(std::string_view("abc")) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(epic::core::sha256(std::string_view("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    epic::core::Sha256 incremental;
    incremental.update(std::as_bytes(std::span<const char>("a", 1)));
    incremental.update(std::as_bytes(std::span<const char>("bc", 2)));
    CHECK(epic::core::hex_encode(incremental.finish()) == epic::core::sha256(std::string_view("abc")));

    epic::test::synthetic::TempDirectory temporary;
    const auto path = temporary.path() / "abc.bin";
    const std::string_view contents("abc");
    epic::test::synthetic::write_file(path, std::as_bytes(std::span<const char>(contents)));
    CHECK(epic::core::sha256_file(path) == epic::core::sha256(contents));
}

TEST_CASE("DataDirectory is case-insensitive and rejects unsafe paths") {
    epic::test::synthetic::TempDirectory temporary;
    const ByteBuffer bytes{std::byte{1}, std::byte{2}, std::byte{3}};
    epic::test::synthetic::write_file(temporary.path() / "EP1.EXE", bytes);
    const epic::core::DataDirectory data(temporary.path());
    CHECK(data.find("ep1.exe") != nullptr);
    CHECK(data.find("Ep1.ExE") != nullptr);
    CHECK(data.find("missing.exe") == nullptr);
    CHECK(data.read("ep1.EXE") == bytes);
    CHECK_THROWS_AS(data.require("missing.exe"), FormatError);
    CHECK_THROWS_AS(data.read("ep1.exe", 2), FormatError);
    CHECK_THROWS_AS(data.find("../EP1.EXE"), std::invalid_argument);
    CHECK_THROWS_AS(data.find("subdir\\EP1.EXE"), std::invalid_argument);
    CHECK_THROWS_AS(data.find(""), std::invalid_argument);
    CHECK_THROWS_AS(data.find((temporary.path() / "EP1.EXE").string()), std::invalid_argument);
    CHECK_THROWS_AS(epic::core::DataDirectory(temporary.path() / "missing"), FormatError);

#ifndef _WIN32
    epic::test::synthetic::write_file(temporary.path() / "ep1.exe", bytes);
    CHECK_THROWS_AS(epic::core::DataDirectory(temporary.path()), FormatError);
#endif
}

TEST_CASE("Version identification is strict and development override is explicit") {
    std::set<std::string_view> hashes;
    for (int table = 1; table <= 13; ++table) {
        const auto hash = epic::core::expected_table_sha256(table);
        CHECK(hash.size() == 64);
        hashes.insert(hash);
    }
    CHECK(hashes.size() == 13);
    CHECK(epic::core::expected_table_sha256(0).empty());
    CHECK(epic::core::expected_table_sha256(14).empty());

    const auto first = epic::core::identify_table_executable(1, epic::core::expected_table_sha256(1));
    CHECK(first.supported);
    CHECK(first.kind == epic::core::ExecutableKind::table);
    CHECK(first.table == 1);
    CHECK(!first.development_override);

    std::string uppercase(epic::core::expected_table_sha256(2));
    std::transform(uppercase.begin(), uppercase.end(), uppercase.begin(), [](const unsigned char value) {
        return value >= 'a' && value <= 'f' ? static_cast<char>(value - ('a' - 'A')) : static_cast<char>(value);
    });
    CHECK(epic::core::identify_table_executable(2, uppercase).supported);
    CHECK(epic::core::identify_launcher(epic::core::expected_launcher_sha256()).supported);

    const std::string unknown(64, '0');
    CHECK_THROWS_AS(epic::core::identify_executable(unknown), FormatError);
    const auto analysis = epic::core::identify_executable(unknown, true);
    CHECK(!analysis.supported);
    CHECK(analysis.development_override);
    CHECK(analysis.kind == epic::core::ExecutableKind::unknown);
    CHECK_THROWS_AS(epic::core::identify_table_executable(2, epic::core::expected_table_sha256(1)),
                    FormatError);
    const auto mismatch = epic::core::identify_table_executable(2, epic::core::expected_table_sha256(1), true);
    CHECK(!mismatch.supported);
    CHECK(mismatch.development_override);
    CHECK(mismatch.table == 1);
    CHECK(mismatch.expected_sha256 == std::string(epic::core::expected_table_sha256(2)));
    CHECK_THROWS_AS(epic::core::identify_executable("xyz"), std::invalid_argument);
}

TEST_CASE("MZ parser exposes header entry relocations and DS sequence") {
    epic::core::MzImage executable(epic::test::synthetic::make_mz());
    CHECK(executable.header_size() == 0x40);
    CHECK(executable.image_end() == 0x400);
    CHECK(executable.entry_cs() == 1);
    CHECK(executable.entry_ip() == 0);
    CHECK(executable.relocations().size() == 1);
    CHECK(executable.relocations()[0].segment == 2);
    CHECK(executable.relocations()[0].target_file_offset == 0x60);
    CHECK(executable.relocations()[0].initial_value == 0x1234);
    CHECK(executable.image_off(2) == 0x60);
    CHECK(executable.read_u16(0x60) == 0x1234);
    CHECK(executable.data_segment() == 2);
    CHECK(executable.load_image().size() == 0x400 - 0x40);
    CHECK_THROWS_AS(executable.image_off(0xffff), FormatError);
    CHECK_THROWS_AS(executable.bytes(2, 0, 0xffff), FormatError);
}

TEST_CASE("MZ parser rejects truncated headers images and relocation ranges") {
    CHECK_THROWS_AS(epic::core::MzImage(ByteBuffer(10)), FormatError);
    auto wrong_magic = epic::test::synthetic::make_mz();
    wrong_magic[0] = std::byte{0};
    CHECK_THROWS_AS(epic::core::MzImage(std::move(wrong_magic)), FormatError);
    auto truncated = epic::test::synthetic::make_mz();
    truncated.pop_back();
    CHECK_THROWS_AS(epic::core::MzImage(std::move(truncated)), FormatError);
    auto bad_relocation = epic::test::synthetic::make_mz();
    set_u16(bad_relocation, 0x1e, 0xffff);
    CHECK_THROWS_AS(epic::core::MzImage(std::move(bad_relocation)), FormatError);
    auto bad_table = epic::test::synthetic::make_mz();
    set_u16(bad_table, 0x18, 0x3e);
    CHECK_THROWS_AS(epic::core::MzImage(std::move(bad_table)), FormatError);
    auto missing_ds = epic::test::synthetic::make_mz();
    set_bytes(missing_ds, 0x50, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    epic::core::MzImage executable(std::move(missing_ds));
    CHECK_THROWS_AS(executable.data_segment(), FormatError);
    auto end_ds = epic::test::synthetic::make_mz();
    set_u16(end_ds, 0x56, 0x3c); // 0x40 + 0x3c*16 == image_end (0x400)
    epic::core::MzImage end_executable(std::move(end_ds));
    CHECK_THROWS_AS(end_executable.data_segment(), FormatError);
}

TEST_CASE("MZ playfield chain is unique contiguous and bounded") {
    epic::core::MzImage executable(epic::test::synthetic::make_playfield_mz());
    const auto segments = executable.find_playfield_segments();
    CHECK(segments.top == 0x20);
    CHECK(segments.bottom == 0xfc0);
    CHECK(segments.after == 0x1f60);
    CHECK(executable.data_segment() == 1);
    const auto playfield = executable.extract_playfield();
    CHECK(playfield.file_offset == 0x240);
    CHECK(playfield.pixels.size() == 128000);
    CHECK(playfield.pixels.front() == 0);
    CHECK(playfield.pixels[1] == 1);
    CHECK(playfield.pixels.back() == static_cast<std::uint8_t>(127999U % 251U));

    auto broken = epic::test::synthetic::make_playfield_mz();
    set_u16(broken, 0x50, 0x21);
    epic::core::MzImage broken_executable(std::move(broken));
    CHECK_THROWS_AS(broken_executable.find_playfield_segments(), FormatError);
}

TEST_CASE("IDn.DAT names are exactly 20 bytes trimmed and terminated") {
    ByteBuffer id(20, std::byte{0x20});
    set_bytes(id, 2, {'T', 'E', 'S', 'T'});
    id[19] = std::byte{0x1a};
    CHECK(epic::core::parse_table_name(id) == "TEST");
    CHECK_THROWS_AS(epic::core::parse_table_name(std::span<const std::byte>(id).first(19)), FormatError);

    auto unterminated = id;
    unterminated[19] = std::byte{0x20};
    CHECK_THROWS_AS(epic::core::parse_table_name(unterminated), FormatError);
    auto non_printable = id;
    non_printable[2] = std::byte{1};
    CHECK_THROWS_AS(epic::core::parse_table_name(non_printable), FormatError);
    auto trailing = id;
    trailing[18] = std::byte{0x1a};
    trailing[19] = std::byte{'X'};
    CHECK_THROWS_AS(epic::core::parse_table_name(trailing), FormatError);
    auto empty = id;
    std::fill(empty.begin(), empty.end(), std::byte{0x20});
    empty[19] = std::byte{0x1a};
    CHECK_THROWS_AS(epic::core::parse_table_name(empty), FormatError);
}

} // namespace
