#include "test_framework.h"
#include "synthetic.h"

#include "core/mz_image.h"
#include "game/ep1_rules.h"
#include "game/ep1_dmd_data.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

constexpr std::uint16_t code_segment = 0x3223;
constexpr std::uint16_t data_segment = 0x0015;
constexpr std::uint16_t object_segment = 0x2623;
constexpr std::size_t header_size = 0x40;

std::size_t offset(const std::uint16_t segment, const std::uint16_t address) {
    return header_size + static_cast<std::size_t>(segment) * 16U + address;
}

struct Fixture {
    epic::core::ByteBuffer image;
    std::vector<std::uint8_t> ds;
};

void code(Fixture& fixture, const std::uint16_t ip, const std::initializer_list<std::uint8_t> bytes) {
    epic::test::synthetic::set_bytes(fixture.image, offset(code_segment, ip), bytes);
}

void ds16(Fixture& fixture, const std::uint32_t address, const std::uint16_t value) {
    fixture.ds.at(address) = static_cast<std::uint8_t>(value & 0xffU);
    fixture.ds.at(address + 1U) = static_cast<std::uint8_t>(value >> 8U);
}

Fixture make_fixture() {
    Fixture fixture{epic::core::ByteBuffer(0x40000, std::byte{0}),
                    std::vector<std::uint8_t>(0x6ce0, 0)};
    auto& image = fixture.image;
    epic::test::synthetic::set_bytes(image, 0, {0x4d, 0x5a});
    epic::test::synthetic::set_mz_sizes(image, image.size(), 0);
    epic::test::synthetic::set_u16(image, 0x08, 4);
    epic::test::synthetic::set_u16(image, 0x14, 0);
    epic::test::synthetic::set_u16(image, 0x16, code_segment);
    epic::test::synthetic::set_u16(image, 0x18, 0x1c);
    epic::test::synthetic::set_bytes(image, offset(code_segment, 0),
                                     {0x1e, 0xb8, 0x00, 0x00, 0x50, 0xb8, 0x15, 0x00, 0x8e, 0xd8});

    code(fixture, 0x1625, {0xc7, 0x06, 0x3b, 0x0b, 0x00, 0x00});
    code(fixture, 0x162b, {0xa2, 0x3a, 0x0b});
    code(fixture, 0x162e, {0x8d, 0x36, 0xc2, 0x10});
    code(fixture, 0x1654, {0xb9, 0x46, 0x05});
    code(fixture, 0x165e, {0x8d, 0x3e, 0x86, 0x45});
    code(fixture, 0x1664, {0xc7, 0x06, 0x3d, 0x0b, 0x01, 0x00});
    code(fixture, 0x166c, {0xba, 0xc8, 0x03});
    code(fixture, 0x1671, {0xb0, 0x3f});

    code(fixture, 0x3e3f, {0x80, 0x3e, 0x3a, 0x0b, 0x01});
    code(fixture, 0x3e49, {0xff, 0x06, 0x3d, 0x0b});
    code(fixture, 0x3e4d, {0x81, 0x3e, 0x3d, 0x0b, 0xc8, 0x00});
    code(fixture, 0x3e63, {0xc6, 0x06, 0x3f, 0x0b, 0x3e});
    code(fixture, 0x3e68, {0xb8, 0x0d, 0x70});
    code(fixture, 0x3e85, {0xc7, 0x06, 0x3d, 0x0b, 0xff, 0xff});
    code(fixture, 0x3e95, {0x8b, 0x84, 0x40, 0x0b});
    code(fixture, 0x3ea4, {0xb9, 0x40, 0x01});
    code(fixture, 0x3ea7, {0xf7, 0xf1});
    code(fixture, 0x3ea9, {0x83, 0xfa, 0x07});
    code(fixture, 0x3eae, {0x81, 0xfa, 0x39, 0x01});
    code(fixture, 0x3eb4, {0x3d, 0x07, 0x00});
    code(fixture, 0x3eb9, {0x3d, 0xc4, 0x00});
    code(fixture, 0x3eca, {0x83, 0xfe, 0x64});

    code(fixture, 0x3f60, {0x80, 0x3e, 0x3a, 0x0b, 0x03});
    code(fixture, 0x3f6d, {0x8b, 0x3e, 0x3b, 0x0b});
    code(fixture, 0x3f75, {0x83, 0x3e, 0x3b, 0x0b, 0x22});
    code(fixture, 0x3f87, {0x8b, 0x85, 0xf6, 0x0b});
    code(fixture, 0x3f8b, {0x01, 0x06, 0xc0, 0x10});
    code(fixture, 0x3f92, {0x8b, 0x8d, 0x86, 0x45});
    code(fixture, 0x3f96, {0x89, 0x85, 0x86, 0x45});
    code(fixture, 0x3f9a, {0x83, 0xc7, 0x0e});
    code(fixture, 0x3f9d, {0x83, 0xbd, 0xb4, 0x10, 0x00});

    code(fixture, 0x592b, {0xb8, 0x23, 0x26});
    code(fixture, 0x5930, {0x8b, 0x36, 0x0c, 0x05});
    code(fixture, 0x5934, {0xc7, 0x06, 0x0c, 0x05, 0x00, 0x00});
    code(fixture, 0x5956, {0xc1, 0xe0, 0x03});
    code(fixture, 0x5961, {0x8a, 0x87, 0x26, 0xbc});
    code(fixture, 0x59b1, {0xb8, 0x23, 0x26});
    code(fixture, 0x59b6, {0x8b, 0x36, 0x0c, 0x05});
    code(fixture, 0x59dc, {0xbb, 0x05, 0x00});
    code(fixture, 0x59e9, {0x8a, 0x87, 0x5e, 0xbe});
    code(fixture, 0x0197, {0xa1, 0xdc, 0x0a});

    for (std::size_t index = 0; index < epic::game::Ep1DmdDataLayout::velocity_capacity; ++index) {
        ds16(fixture, 0x0b40U + static_cast<std::uint32_t>(index * 2U),
             static_cast<std::uint16_t>(static_cast<int>(index * 3U) - 70));
    }
    for (std::size_t index = 0; index < epic::game::Ep1DmdDataLayout::wave_capacity; ++index) {
        ds16(fixture, 0x0bf6U + static_cast<std::uint32_t>(index * 2U),
             static_cast<std::uint16_t>(static_cast<int>(index * 5U) - 100));
    }
    code(fixture, 0x480d, {0x2e, 0x8a, 0x8f, 0x00, 0x50, 0x00, 0x00, 0x00,
                           0x00, 0x00, 0x00, 0x00, 0x80, 0x3c, 0x3e});
    for (std::size_t slot = 0; slot < 256; ++slot) {
        image[offset(code_segment, static_cast<std::uint16_t>(0x5000U + slot))] =
            static_cast<std::byte>(slot >= 1U && slot <= 62U ? slot : 0U);
    }

    ds16(fixture, 0x10c0, 0x7d64);
    ds16(fixture, 0x0adc, 11000);
    fixture.ds[0x0b3a] = 1;
    ds16(fixture, 0x0b3b, 2);
    ds16(fixture, 0x0b3d, 3);
    fixture.ds[0x0b3f] = 4;
    fixture.ds[0x5ab0] = 0xff;
    epic::test::synthetic::set_u16(image, offset(object_segment, 0x050c), 0x1234);
    // Sparse data-signature fixture, not a complete routine validator. Keep the
    // external DS vector and the image's DS contents coherent for this data test.
    std::transform(fixture.ds.begin(), fixture.ds.end(), image.begin() + offset(data_segment, 0),
                   [](const std::uint8_t value) { return static_cast<std::byte>(value); });
    return fixture;
}

template <typename Mutation>
void check_rejected(Mutation&& mutation) {
    auto fixture = make_fixture();
    mutation(fixture);
    epic::core::MzImage executable(std::move(fixture.image));
    CHECK(!epic::game::decode_ep1_dmd_data_layout(executable, fixture.ds).has_value());
}

void check_same_legacy(const epic::game::Ep1PresentationData& left,
                       const epic::game::Ep1PresentationData& right) {
    CHECK(left.data_segment == right.data_segment);
    CHECK(left.data_segment_file_offset == right.data_segment_file_offset);
    CHECK(left.lamp_order == right.lamp_order);
    CHECK(left.lamp_phase_limit == right.lamp_phase_limit);
    CHECK(left.lamp_order_valid == right.lamp_order_valid);
    for (std::size_t index = 0; index < left.message_effects.size(); ++index) {
        CHECK(left.message_effects[index].decoded == right.message_effects[index].decoded);
        CHECK(left.message_effects[index].end_count == right.message_effects[index].end_count);
        CHECK(left.message_effects[index].fade_frames == right.message_effects[index].fade_frames);
    }
}

} // namespace

TEST_CASE("DMD data layout decodes signatures tables and initial values") {
    auto fixture = make_fixture();
    epic::core::MzImage executable(std::move(fixture.image));
    const auto layout = epic::game::decode_ep1_dmd_data_layout(executable, fixture.ds);
    CHECK(layout.has_value());
    if (!layout) {
        return;
    }
    CHECK(layout->list == 0x10c2 && layout->scratch == 0x10c0 && layout->effect == 0x0b3a &&
          layout->step == 0x0b3b && layout->counter == 0x0b3d && layout->fade == 0x0b3f);
    CHECK(layout->velocity == 0x0b40 && layout->wave == 0x0bf6 && layout->delay == 0x4586 &&
          layout->sound_rate == 0x0adc);
    CHECK(layout->velocity_words == 50 && layout->wave_words == 35 && layout->delay_words == 0x546 &&
          layout->delay_group_stride == 14);
    CHECK(layout->append_object_segment == 0x2623 && layout->append_object_line_pointer == 0x050c &&
          layout->append_font8 == 0xbc26 && layout->append_font5 == 0xbe5e);
    CHECK(layout->append_font8_stride == 8 && layout->append_font5_stride == 5);
    CHECK(layout->initial_effect == 1 && layout->initial_step == 2 && layout->initial_counter == 3 &&
          layout->initial_fade == 4 && layout->initial_scratch == 0x7d64 &&
          layout->initial_sound_rate == 11000 && layout->initial_append_object_line_pointer == 0x1234);
    CHECK(layout->velocity_values[0] == -70 && layout->velocity_values[1] == -67 &&
          layout->velocity_values[49] == 77);
    CHECK(layout->wave_values[0] == -100 && layout->wave_values[1] == -95 &&
          layout->wave_values[34] == 70);
}

TEST_CASE("DMD data layout rejects signature and immediate mismatches") {
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x3e95)] = std::byte{0};
    });
    check_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, offset(code_segment, 0x1655), 0x545);
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x3ecc)] = std::byte{98};
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x3f79)] = std::byte{33};
    });
    check_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, offset(code_segment, 0x592c), 0x2624);
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x5958)] = std::byte{4};
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x3ecc)] = std::byte{0};
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x3ecc)] = std::byte{1};
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x3f79)] = std::byte{0xff};
    });
    check_rejected([](Fixture& fixture) {
        fixture.image[offset(code_segment, 0x5958)] = std::byte{8};
    });
    check_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, offset(code_segment, 0x59dd), 0);
    });
    check_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, offset(code_segment, 0x59dd), 0x0100);
    });
}

TEST_CASE("DMD data layout checks exact delay boundary and defaults to absent") {
    auto exact = make_fixture();
    exact.ds.resize(0x5012);
    epic::core::MzImage exact_executable(std::move(exact.image));
    CHECK(epic::game::decode_ep1_dmd_data_layout(exact_executable, exact.ds).has_value());

    auto short_ds = make_fixture();
    short_ds.ds.resize(0x5011);
    epic::core::MzImage short_executable(std::move(short_ds.image));
    CHECK(!epic::game::decode_ep1_dmd_data_layout(short_executable, short_ds.ds).has_value());

    epic::game::Ep1PresentationData legacy;
    CHECK(!legacy.dmd_data_layout.has_value());
}

TEST_CASE("DMD data decoder contains truncated code reads without throwing") {
    auto fixture = make_fixture();
    fixture.image.resize(offset(code_segment, 0x59e9));
    epic::test::synthetic::set_mz_sizes(fixture.image, fixture.image.size(), 0);
    bool threw = false;
    std::optional<epic::game::Ep1DmdDataLayout> layout;
    try {
        epic::core::MzImage executable(std::move(fixture.image));
        layout = epic::game::decode_ep1_dmd_data_layout(executable, fixture.ds);
    } catch (...) {
        threw = true;
    }
    CHECK(!layout.has_value());
    CHECK(!threw);
}

TEST_CASE("DMD data mismatch leaves legacy presentation fields unchanged") {
    auto baseline = make_fixture();
    epic::core::MzImage baseline_executable(std::move(baseline.image));
    const auto baseline_data = epic::game::Ep1PresentationData::from_executable(baseline_executable);
    CHECK(baseline_data.dmd_data_layout.has_value());

    auto mutated = make_fixture();
    mutated.image[offset(code_segment, 0x3e95)] = std::byte{0};
    epic::core::MzImage mutated_executable(std::move(mutated.image));
    const auto mutated_data = epic::game::Ep1PresentationData::from_executable(mutated_executable);
    CHECK(!mutated_data.dmd_data_layout.has_value());
    check_same_legacy(baseline_data, mutated_data);
}
