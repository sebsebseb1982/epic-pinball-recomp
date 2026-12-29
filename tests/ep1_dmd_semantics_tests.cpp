#include "test_framework.h"
#include "synthetic.h"

#include "core/mz_image.h"
#include "game/ep1_dmd_semantics.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <utility>

// The fixture is an independent synthetic assembler construction.  It reads
// no EP1 image and stores no extracted commercial routine or data table.
namespace {

constexpr std::uint16_t code_segment = 0x1000;
constexpr std::uint16_t data_segment = 0x0015;
constexpr std::uint16_t object_segment = 0x2623;
constexpr std::size_t header_size = 0x50;
constexpr std::size_t image_size = 0x40000;
constexpr std::uint16_t object_pointer = 0x050c;
constexpr std::int32_t font8_displacement = -0x43da;
constexpr std::int32_t font5_displacement = -0x41a2;

struct Fixture {
    epic::core::ByteBuffer image;
};

std::size_t offset(const std::uint16_t segment, const std::uint32_t address) {
    return header_size + static_cast<std::size_t>(segment) * 16U + address;
}

void put(Fixture& fixture, const std::uint16_t ip, const std::initializer_list<std::uint8_t> bytes) {
    epic::test::synthetic::set_bytes(fixture.image, offset(code_segment, ip), bytes);
}

void word(Fixture& fixture, const std::uint16_t ip, const std::uint16_t value) {
    epic::test::synthetic::set_u16(fixture.image, offset(code_segment, ip), value);
}

void segment_word(Fixture& fixture, const std::uint16_t segment, const std::uint32_t address,
                  const std::uint16_t value) {
    epic::test::synthetic::set_u16(fixture.image, offset(segment, address), value);
}

void branch(Fixture& fixture, const std::uint16_t ip, const std::uint8_t opcode,
            const std::uint16_t target) {
    const std::int32_t displacement = static_cast<std::int32_t>(target) -
                                      static_cast<std::int32_t>(ip) - 2;
    if (displacement < -128 || displacement > 127) {
        throw std::runtime_error("synthetic short branch is out of range");
    }
    put(fixture, ip, {opcode, static_cast<std::uint8_t>(displacement & 0xff)});
}

void jump(Fixture& fixture, const std::uint16_t ip, const std::uint16_t target) {
    const std::int32_t short_displacement = static_cast<std::int32_t>(target) -
                                            static_cast<std::int32_t>(ip) - 2;
    if (short_displacement >= -128 && short_displacement <= 127) {
        put(fixture, ip, {0xeb, static_cast<std::uint8_t>(short_displacement & 0xff)});
        return;
    }
    const std::int32_t near_displacement = static_cast<std::int32_t>(target) -
                                           static_cast<std::int32_t>(ip) - 3;
    put(fixture, ip, {0xe9});
    word(fixture, static_cast<std::uint16_t>(ip + 1U),
         static_cast<std::uint16_t>(near_displacement));
}

void far_call(Fixture& fixture, const std::uint16_t ip, const std::uint16_t target) {
    put(fixture, ip, {0x9a});
    word(fixture, static_cast<std::uint16_t>(ip + 1U), target);
    word(fixture, static_cast<std::uint16_t>(ip + 3U), code_segment);
}

enum class FontKind : std::uint8_t { font8, font5 };

struct FontLabels {
    std::uint16_t entry;
    std::uint16_t body;
    std::uint16_t stride;
    std::uint16_t mov_bx;
    std::uint16_t set_cl;
    std::uint16_t column;
    std::uint16_t push_bx;
    std::uint16_t push_di;
    std::uint16_t load;
    std::uint16_t shift;
    std::uint16_t jae;
    std::uint16_t store;
    std::uint16_t add_si;
    std::uint16_t row_add;
    std::uint16_t inc_bx;
    std::uint16_t dec_dl;
    std::uint16_t row_jne;
    std::uint16_t pop_di;
    std::uint16_t pop_bx;
    std::uint16_t col_add;
    std::uint16_t inc_cl;
    std::uint16_t cmp_cl;
    std::uint16_t col_jne;
    std::uint16_t after_col;
    std::uint16_t tail_pop_bx;
    std::uint16_t store_pointer;
    std::uint16_t pop_ds;
    std::uint16_t inc_outer_bx;
    std::uint16_t next_load;
    std::uint16_t next_cmp;
    std::uint16_t next_jbe;
    std::uint16_t next_sub;
    std::uint16_t next_zero;
    std::uint16_t next_jne;
    std::uint16_t term0;
    std::uint16_t term1;
    std::uint16_t term2;
    std::uint16_t ret;
};

std::uint16_t plus_ip(const std::uint16_t base, const std::uint32_t offset_value) {
    return static_cast<std::uint16_t>(static_cast<std::uint32_t>(base) + offset_value);
}

FontLabels font_labels(const std::uint16_t entry, const FontKind, const bool) {
    // Independent literal label tables from static disassembly. No production
    // label formula is shared with the validator.
    switch (entry) {
        case 0x584b:
            return FontLabels{0x584b, 0x5857, 0x5862, 0x5865, 0x5867, 0x5869, 0x586b, 0x586c,
                              0x586d, 0x5871, 0x5873, 0x5875, 0x5878, 0x587b, 0x587f, 0x5880,
                              0x5882, 0x5884, 0x5885, 0x5886, 0x5889, 0x588b, 0x588e, 0x5890,
                              0x5893, 0x5894, 0x5898, 0x5899, 0x589a, 0x589c, 0x589e, 0x58a0,
                              0x58a2, 0x58a4, 0x58a6, 0x58ab, 0x58b1, 0x58b7};
        case 0x58b8:
            return FontLabels{0x58b8, 0x58c4, 0x58cf, 0x58d4, 0x58d6, 0x58d8, 0x58da, 0x58db,
                              0x58dc, 0x58e0, 0x58e2, 0x58e4, 0x58e7, 0x58ea, 0x58ee, 0x58ef,
                              0x58f1, 0x58f3, 0x58f4, 0x58f5, 0x58f8, 0x58fa, 0x58fd, 0x58ff,
                              0x5900, 0x5901, 0x5905, 0x5906, 0x5907, 0x5909, 0x590b, 0x590d,
                              0x590f, 0x5911, 0x5913, 0x5918, 0x591e, 0x5924};
        case 0x5926:
            return FontLabels{0x5926, 0x594b, 0x5956, 0x5959, 0x595b, 0x595d, 0x595f, 0x5960,
                              0x5961, 0x5965, 0x5967, 0x5969, 0x596c, 0x596f, 0x5973, 0x5974,
                              0x5976, 0x5978, 0x5979, 0x597a, 0x597d, 0x597f, 0x5982, 0x5984,
                              0x5987, 0x5988, 0x598c, 0x598d, 0x598e, 0x5990, 0x5992, 0x5994,
                              0x5996, 0x5998, 0x599a, 0x599f, 0x59a5, 0x59ab};
        case 0x59ac:
            return FontLabels{0x59ac, 0x59d1, 0x59dc, 0x59e1, 0x59e3, 0x59e5, 0x59e7, 0x59e8,
                              0x59e9, 0x59ed, 0x59ef, 0x59f1, 0x59f4, 0x59f7, 0x59fb, 0x59fc,
                              0x59fe, 0x5a00, 0x5a01, 0x5a02, 0x5a05, 0x5a07, 0x5a0a, 0x5a0c,
                              0x5a0f, 0x5a10, 0x5a14, 0x5a15, 0x5a16, 0x5a18, 0x5a1a, 0x5a1c,
                              0x5a1e, 0x5a20, 0x5a22, 0x5a27, 0x5a2d, 0x5a33};
        default:
            throw std::invalid_argument("unknown font routine in independent fixture");
    }
}

void build_font(Fixture& fixture, const std::uint16_t entry, const FontKind kind,
                const bool append) {
    const FontLabels l = font_labels(entry, kind, append);
    const std::uint8_t rows = kind == FontKind::font8 ? 7 : 5;
    const std::uint8_t columns = kind == FontKind::font8 ? 8 : 6;
    const std::int32_t displacement = kind == FontKind::font8 ? font8_displacement
                                                               : font5_displacement;
    if (!append) {
        put(fixture, l.entry, {0x8c, 0xd8}); // mov ax,ds
        put(fixture, plus_ip(l.entry, 2), {0x8e, 0xc0}); // mov es,ax
        put(fixture, plus_ip(l.entry, 4), {0x8a, 0x07}); // mov al,[bx]
        put(fixture, plus_ip(l.entry, 6), {0x3c, 0x60});
        branch(fixture, plus_ip(l.entry, 8), 0x76, l.body);
        put(fixture, plus_ip(l.entry, 10), {0x2c, 0x20});
    } else {
        put(fixture, l.entry, {0x8c, 0xd8});
        put(fixture, plus_ip(l.entry, 2), {0x8e, 0xc0});
        put(fixture, plus_ip(l.entry, 4), {0x1e});
        put(fixture, plus_ip(l.entry, 5), {0xb8});
        word(fixture, plus_ip(l.entry, 6), object_segment);
        put(fixture, plus_ip(l.entry, 8), {0x8e, 0xd8});
        put(fixture, plus_ip(l.entry, 10), {0x8b, 0x36});
        word(fixture, plus_ip(l.entry, 12), object_pointer);
        put(fixture, plus_ip(l.entry, 14), {0xc7, 0x06});
        word(fixture, plus_ip(l.entry, 16), object_pointer);
        word(fixture, plus_ip(l.entry, 18), 0);
        put(fixture, plus_ip(l.entry, 20), {0x1f});
        put(fixture, plus_ip(l.entry, 21), {0x83, 0xfe, 0x00});
        branch(fixture, plus_ip(l.entry, 24), 0x75, plus_ip(l.entry, 0x1d));
        jump(fixture, plus_ip(l.entry, 26), l.ret);
        put(fixture, plus_ip(l.entry, 28), {0x90});
        put(fixture, plus_ip(l.entry, 0x1d), {0x8a, 0x07});
        put(fixture, plus_ip(l.entry, 0x1f), {0x3c, 0x60});
        branch(fixture, plus_ip(l.entry, 0x21), 0x76, l.body);
        put(fixture, plus_ip(l.entry, 0x23), {0x2c, 0x20});
    }

    put(fixture, l.body, {0x1e});
    put(fixture, plus_ip(l.body, 1), {0x53});
    put(fixture, plus_ip(l.body, 2), {0xb9});
    word(fixture, plus_ip(l.body, 3), object_segment);
    put(fixture, plus_ip(l.body, 5), {0x8e, 0xd9});
    put(fixture, plus_ip(l.body, 7), {0x2c, 0x20});
    put(fixture, plus_ip(l.body, 9), {0xb4, 0x00});
    if (kind == FontKind::font8) {
        put(fixture, l.stride, {0xc1, 0xe0, 0x03});
    } else {
        put(fixture, l.stride, {0xbb});
        word(fixture, plus_ip(l.stride, 1), 5);
        put(fixture, plus_ip(l.stride, 3), {0xf7, 0xe3});
    }
    put(fixture, l.mov_bx, {0x8b, 0xd8});
    put(fixture, l.set_cl, {0xb1, 0x01});
    put(fixture, l.column, {0xb2, rows});
    put(fixture, l.push_bx, {0x53});
    put(fixture, l.push_di, {0x57});
    put(fixture, l.load, {0x8a, 0x87});
    word(fixture, plus_ip(l.load, 2), static_cast<std::uint16_t>(displacement));
    put(fixture, l.shift, {0xd2, 0xe0});
    branch(fixture, l.jae, 0x73, l.row_add);
    put(fixture, l.store, {0x26, 0x89, 0x3c});
    put(fixture, l.add_si, {0x83, 0xc6, 0x02});
    put(fixture, l.row_add, {0x81, 0xc7});
    word(fixture, plus_ip(l.row_add, 2), 0x280);
    put(fixture, l.inc_bx, {0x43});
    put(fixture, l.dec_dl, {0xfe, 0xca});
    branch(fixture, l.row_jne, 0x75, l.load);
    put(fixture, l.pop_di, {0x5f});
    put(fixture, l.pop_bx, {0x5b});
    put(fixture, l.col_add, {0x83, 0xc7, 0x02});
    put(fixture, l.inc_cl, {0xfe, 0xc1});
    put(fixture, l.cmp_cl, {0x80, 0xf9, columns});
    branch(fixture, l.col_jne, 0x75, l.column);
    if (kind == FontKind::font8) {
        put(fixture, l.after_col, {0x83, 0xc7, 0x02});
    } else if (append) {
        put(fixture, l.after_col, {0x83, 0xc7, 0x01});
    } else {
        put(fixture, l.after_col, {0x47});
    }
    put(fixture, l.tail_pop_bx, {0x5b});
    put(fixture, l.store_pointer, {0x89, 0x36});
    word(fixture, plus_ip(l.store_pointer, 2), object_pointer);
    put(fixture, l.pop_ds, {0x1f});
    put(fixture, l.inc_outer_bx, {0x43});
    put(fixture, l.next_load, {0x8a, 0x07});
    put(fixture, l.next_cmp, {0x3c, 0x60});
    branch(fixture, l.next_jbe, 0x76, l.next_zero);
    put(fixture, l.next_sub, {0x2c, 0x20});
    put(fixture, l.next_zero, {0x3c, 0x00});
    branch(fixture, l.next_jne, 0x75, l.body);
    put(fixture, l.term0, {0x26, 0xc7, 0x04});
    word(fixture, plus_ip(l.term0, 3), 0);
    put(fixture, l.term1, {0x26, 0xc7, 0x44, 0x02});
    word(fixture, plus_ip(l.term1, 4), 0);
    put(fixture, l.term2, {0x26, 0xc7, 0x44, 0x04});
    word(fixture, plus_ip(l.term2, 4), 0);
    put(fixture, l.ret, {0xcb});
}

void immediate_instruction(Fixture& fixture, const std::uint16_t ip, const std::uint8_t opcode,
                           const std::uint16_t value, const std::uint8_t size) {
    put(fixture, ip, {opcode});
    if (size == 1) {
        put(fixture, static_cast<std::uint16_t>(ip + 1U),
            {static_cast<std::uint8_t>(value)});
    } else {
        word(fixture, static_cast<std::uint16_t>(ip + 1U), value);
    }
}

void modrm_immediate_instruction(Fixture& fixture, const std::uint16_t ip,
                                 const std::uint8_t opcode, const std::uint8_t modrm,
                                 const std::uint16_t value, const std::uint8_t size) {
    put(fixture, ip, {opcode, modrm});
    if (size == 1) {
        put(fixture, static_cast<std::uint16_t>(ip + 2U),
            {static_cast<std::uint8_t>(value)});
    } else {
        word(fixture, static_cast<std::uint16_t>(ip + 2U), value);
    }
}

void absolute_instruction(Fixture& fixture, const std::uint16_t ip, const std::uint8_t opcode,
                          const std::uint8_t modrm, const std::uint16_t address) {
    put(fixture, ip, {opcode, modrm});
    word(fixture, static_cast<std::uint16_t>(ip + 2U), address);
}

void absolute_immediate_instruction(Fixture& fixture, const std::uint16_t ip,
                                    const std::uint8_t opcode, const std::uint8_t modrm,
                                    const std::uint16_t address, const std::uint16_t value,
                                    const std::uint8_t size) {
    absolute_instruction(fixture, ip, opcode, modrm, address);
    if (size == 1) {
        put(fixture, static_cast<std::uint16_t>(ip + 4U),
            {static_cast<std::uint8_t>(value)});
    } else {
        word(fixture, static_cast<std::uint16_t>(ip + 4U), value);
    }
}

void displacement_instruction(Fixture& fixture, const std::uint16_t ip,
                              const std::uint8_t opcode, const std::uint8_t modrm,
                              const std::int32_t displacement) {
    put(fixture, ip, {opcode, modrm});
    word(fixture, static_cast<std::uint16_t>(ip + 2U),
         static_cast<std::uint16_t>(displacement));
}

void displacement_immediate_instruction(Fixture& fixture, const std::uint16_t ip,
                                        const std::uint8_t opcode, const std::uint8_t modrm,
                                        const std::int32_t displacement,
                                        const std::uint16_t value, const std::uint8_t size) {
    displacement_instruction(fixture, ip, opcode, modrm, displacement);
    if (size == 1) {
        put(fixture, static_cast<std::uint16_t>(ip + 4U),
            {static_cast<std::uint8_t>(value)});
    } else {
        word(fixture, static_cast<std::uint16_t>(ip + 4U), value);
    }
}

void build_dmd_message(Fixture& fixture) {
    put(fixture, 0x15de, {0x06});
    put(fixture, 0x15df, {0x60});
    modrm_immediate_instruction(fixture, 0x15e0, 0x80, 0xfc, 2, 1);
    branch(fixture, 0x15e3, 0x76, 0x15eb);
    modrm_immediate_instruction(fixture, 0x15e5, 0x80, 0xec, 3, 1);
    jump(fixture, 0x15e8, 0x1625);
    put(fixture, 0x15ea, {0x90});
    immediate_instruction(fixture, 0x15eb, 0xb9, 0, 2);
    put(fixture, 0x15ee, {0x53});
    put(fixture, 0x15ef, {0x80, 0x3f, 0x00});
    branch(fixture, 0x15f2, 0x74, 0x15ff);
    put(fixture, 0x15f4, {0x41});
    put(fixture, 0x15f5, {0x43});
    modrm_immediate_instruction(fixture, 0x15f6, 0x83, 0xf9, 0x1e, 1);
    branch(fixture, 0x15f9, 0x76, 0x15ef);
    put(fixture, 0x15fb, {0x5b});
    jump(fixture, 0x15fc, 0x1676);
    put(fixture, 0x15fe, {0x90});
    put(fixture, 0x15ff, {0x5b});
    put(fixture, 0x1600, {0x50});
    immediate_instruction(fixture, 0x1601, 0xb0, 8, 1);
    modrm_immediate_instruction(fixture, 0x1603, 0x80, 0xfc, 2, 1);
    branch(fixture, 0x1606, 0x74, 0x1611);
    immediate_instruction(fixture, 0x1608, 0xb0, 0x0b, 1);
    modrm_immediate_instruction(fixture, 0x160a, 0x80, 0xfc, 0, 1);
    branch(fixture, 0x160d, 0x74, 0x1611);
    immediate_instruction(fixture, 0x160f, 0xb0, 0x10, 1);
    put(fixture, 0x1611, {0x32, 0xe4});
    put(fixture, 0x1613, {0xf7, 0xe1});
    immediate_instruction(fixture, 0x1615, 0xb9, 0x140, 2);
    put(fixture, 0x1618, {0x2b, 0xc8});
    put(fixture, 0x161a, {0x58});
    modrm_immediate_instruction(fixture, 0x161b, 0x83, 0xf9, 0, 1);
    branch(fixture, 0x161e, 0x7c, 0x15fc);
    put(fixture, 0x1620, {0xd1, 0xe9});
    put(fixture, 0x1622, {0x41});
    put(fixture, 0x1623, {0x03, 0xf9});
    absolute_immediate_instruction(fixture, 0x1625, 0xc7, 0x06, 0x0b3b, 0, 2);
    put(fixture, 0x162b, {0xa2});
    word(fixture, 0x162c, 0x0b3a);
    absolute_instruction(fixture, 0x162e, 0x8d, 0x36, 0x10c2);
    modrm_immediate_instruction(fixture, 0x1632, 0x80, 0xfc, 2, 1);
    branch(fixture, 0x1635, 0x75, 0x163f);
    far_call(fixture, 0x1637, 0x5925);
    jump(fixture, 0x163c, 0x1654);
    put(fixture, 0x163e, {0x90});
    modrm_immediate_instruction(fixture, 0x163f, 0x80, 0xfc, 0, 1);
    branch(fixture, 0x1642, 0x74, 0x164c);
    far_call(fixture, 0x1644, 0x584b);
    jump(fixture, 0x1649, 0x1654);
    put(fixture, 0x164b, {0x90});
    far_call(fixture, 0x164c, 0x58b8);
    jump(fixture, 0x1651, 0x1654);
    put(fixture, 0x1653, {0x90});
    immediate_instruction(fixture, 0x1654, 0xb9, 0x546, 2);
    put(fixture, 0x1657, {0x8c, 0xd8});
    put(fixture, 0x1659, {0x8e, 0xc0});
    immediate_instruction(fixture, 0x165b, 0xb8, 0, 2);
    absolute_instruction(fixture, 0x165e, 0x8d, 0x3e, 0x4586);
    put(fixture, 0x1662, {0xf3, 0xab});
    absolute_immediate_instruction(fixture, 0x1664, 0xc7, 0x06, 0x0b3d, 1, 2);
    immediate_instruction(fixture, 0x166a, 0xb0, 0xff, 1);
    immediate_instruction(fixture, 0x166c, 0xba, 0x3c8, 2);
    put(fixture, 0x166f, {0xee});
    put(fixture, 0x1670, {0x42});
    immediate_instruction(fixture, 0x1671, 0xb0, 0x3f, 1);
    put(fixture, 0x1673, {0xee});
    put(fixture, 0x1674, {0xee});
    put(fixture, 0x1675, {0xee});
    put(fixture, 0x1676, {0x61});
    put(fixture, 0x1677, {0x07});
    put(fixture, 0x1678, {0xc3});
}

void build_al1(Fixture& fixture) {
    absolute_immediate_instruction(fixture, 0x3e3f, 0x80, 0x3e, 0x0b3a, 1, 1);
    branch(fixture, 0x3e44, 0x74, 0x3e49);
    jump(fixture, 0x3e46, 0x3edc);
    absolute_instruction(fixture, 0x3e49, 0xff, 0x06, 0x0b3d);
    absolute_immediate_instruction(fixture, 0x3e4d, 0x81, 0x3e, 0x0b3d, 0xc8, 2);
    branch(fixture, 0x3e53, 0x73, 0x3e58);
    jump(fixture, 0x3e55, 0x4373);
    immediate_instruction(fixture, 0x3e58, 0xbe, 0, 2);
    absolute_immediate_instruction(fixture, 0x3e5b, 0x81, 0x3e, 0x0b3d, 0xc8, 2);
    branch(fixture, 0x3e61, 0x75, 0x3e70);
    absolute_immediate_instruction(fixture, 0x3e63, 0xc6, 0x06, 0x0b3f, 0x3e, 1);
    immediate_instruction(fixture, 0x3e68, 0xb8, 0x700d, 2);
    far_call(fixture, 0x3e6b, 0x014a);
    immediate_instruction(fixture, 0x3e70, 0xb0, 0xff, 1);
    immediate_instruction(fixture, 0x3e72, 0xba, 0x3c8, 2);
    put(fixture, 0x3e75, {0xee});
    put(fixture, 0x3e76, {0x42});
    put(fixture, 0x3e77, {0xa0});
    word(fixture, 0x3e78, 0x0b3f);
    put(fixture, 0x3e7a, {0xee});
    put(fixture, 0x3e7b, {0xee});
    put(fixture, 0x3e7c, {0xee});
    absolute_instruction(fixture, 0x3e7d, 0xfe, 0x0e, 0x0b3f);
    immediate_instruction(fixture, 0x3e81, 0x3c, 1, 1);
    branch(fixture, 0x3e83, 0x77, 0x3e8b);
    absolute_immediate_instruction(fixture, 0x3e85, 0xc7, 0x06, 0x0b3d, 0xffff, 2);
    immediate_instruction(fixture, 0x3e8b, 0xbf, 0, 2);
    displacement_immediate_instruction(fixture, 0x3e8e, 0x83, 0xbd, 0x10c2, 1, 1);
    branch(fixture, 0x3e93, 0x74, 0x3ec4);
    displacement_instruction(fixture, 0x3e95, 0x8b, 0x84, 0x0b40);
    displacement_instruction(fixture, 0x3e99, 0x01, 0x85, 0x10c2);
    immediate_instruction(fixture, 0x3e9d, 0xba, 0, 2);
    displacement_instruction(fixture, 0x3ea0, 0x8b, 0x85, 0x10c2);
    immediate_instruction(fixture, 0x3ea4, 0xb9, 0x140, 2);
    put(fixture, 0x3ea7, {0xf7, 0xf1});
    modrm_immediate_instruction(fixture, 0x3ea9, 0x83, 0xfa, 7, 1);
    branch(fixture, 0x3eac, 0x72, 0x3ebe);
    modrm_immediate_instruction(fixture, 0x3eae, 0x81, 0xfa, 0x139, 2);
    branch(fixture, 0x3eb2, 0x77, 0x3ebe);
    immediate_instruction(fixture, 0x3eb4, 0x3d, 7, 2);
    branch(fixture, 0x3eb7, 0x72, 0x3ebe);
    immediate_instruction(fixture, 0x3eb9, 0x3d, 0xc4, 2);
    branch(fixture, 0x3ebc, 0x72, 0x3ec4);
    displacement_immediate_instruction(fixture, 0x3ebe, 0xc7, 0x85, 0x10c2, 1, 2);
    modrm_immediate_instruction(fixture, 0x3ec4, 0x83, 0xc7, 2, 1);
    modrm_immediate_instruction(fixture, 0x3ec7, 0x83, 0xc6, 2, 1);
    modrm_immediate_instruction(fixture, 0x3eca, 0x83, 0xfe, 0x64, 1);
    branch(fixture, 0x3ecd, 0x75, 0x3ed2);
    immediate_instruction(fixture, 0x3ecf, 0xbe, 0, 2);
    displacement_immediate_instruction(fixture, 0x3ed2, 0x83, 0xbd, 0x10c2, 0, 1);
    branch(fixture, 0x3ed7, 0x75, 0x3e8e);
    jump(fixture, 0x3ed9, 0x4373);
}

void build_al3(Fixture& fixture) {
    absolute_immediate_instruction(fixture, 0x3f60, 0x80, 0x3e, 0x0b3a, 3, 1);
    branch(fixture, 0x3f65, 0x74, 0x3f6d);
    jump(fixture, 0x3f67, 0x3ff1);
    jump(fixture, 0x3f6a, 0x3fee);
    absolute_instruction(fixture, 0x3f6d, 0x8b, 0x3e, 0x0b3b);
    absolute_instruction(fixture, 0x3f71, 0xff, 0x06, 0x0b3b);
    absolute_immediate_instruction(fixture, 0x3f75, 0x83, 0x3e, 0x0b3b, 0x22, 1);
    branch(fixture, 0x3f7a, 0x76, 0x3f85);
    absolute_immediate_instruction(fixture, 0x3f7c, 0xc7, 0x06, 0x0b3b, 0, 2);
    immediate_instruction(fixture, 0x3f82, 0xbf, 0, 2);
    put(fixture, 0x3f85, {0xd1, 0xe7});
    displacement_instruction(fixture, 0x3f87, 0x8b, 0x85, 0x0bf6);
    absolute_instruction(fixture, 0x3f8b, 0x01, 0x06, 0x10c0);
    immediate_instruction(fixture, 0x3f8f, 0xbf, 0, 2);
    displacement_instruction(fixture, 0x3f92, 0x8b, 0x8d, 0x4586);
    displacement_instruction(fixture, 0x3f96, 0x89, 0x85, 0x4586);
    modrm_immediate_instruction(fixture, 0x3f9a, 0x83, 0xc7, 0x0e, 1);
    struct GroupPair {
        std::uint16_t compare;
        std::uint16_t branch_ip;
        std::uint16_t add;
        std::uint16_t address;
    };
    static constexpr std::array<GroupPair, 7> groups{{
        {0x3f9d, 0x3fa2, 0x3fa4, 0x10b4},
        {0x3fa8, 0x3fad, 0x3faf, 0x10b6},
        {0x3fb3, 0x3fb8, 0x3fba, 0x10b8},
        {0x3fbe, 0x3fc3, 0x3fc5, 0x10ba},
        {0x3fc9, 0x3fce, 0x3fd0, 0x10bc},
        {0x3fd4, 0x3fd9, 0x3fdb, 0x10be},
        {0x3fdf, 0x3fe4, 0x3fe6, 0x10c0},
    }};
    for (const auto& group : groups) {
        displacement_immediate_instruction(fixture, group.compare, 0x83, 0xbd,
                                           group.address, 0, 1);
        branch(fixture, group.branch_ip, 0x74, 0x3fee);
        displacement_instruction(fixture, group.add, 0x01, 0x8d, group.address);
    }
    put(fixture, 0x3fea, {0x8b, 0xc1});
    jump(fixture, 0x3fec, 0x3f92);
    jump(fixture, 0x3fee, 0x4373);
}

void build_sound_interface(Fixture& fixture) {
    // A small synthetic sound stub makes the far-call target and the reviewed
    // live-rate slice coherent without copying the commercial sound routine.
    put(fixture, 0x014a, {0xfa});
    put(fixture, 0x014b, {0x60});
    put(fixture, 0x014c, {0x1e});
    put(fixture, 0x014d, {0x06});
    immediate_instruction(fixture, 0x014e, 0xb9, data_segment, 2);
    put(fixture, 0x0151, {0x8e, 0xd9});
    jump(fixture, 0x0153, 0x0197);
    put(fixture, 0x0197, {0xa1});
    word(fixture, 0x0198, 0x0adc);
    put(fixture, 0x019a, {0x26, 0x89, 0x45, 0xe5});
    put(fixture, 0x019e, {0x07, 0x1f, 0x61, 0xcb});
}

void write_required_relocations(Fixture& fixture) {
    static constexpr std::array<std::uint16_t, 11> ips{
        0x0006, 0x163a, 0x1647, 0x164f, 0x3e6e, 0x585a,
        0x58c7, 0x592c, 0x594e, 0x59b2, 0x59d4};
    auto& image = fixture.image;
    epic::test::synthetic::set_mz_sizes(image, image.size(), static_cast<std::uint16_t>(ips.size()));
    for (std::size_t index = 0; index < ips.size(); ++index) {
        epic::test::synthetic::set_u16(image, 0x1c + index * 4U, ips[index]);
        epic::test::synthetic::set_u16(image, 0x1e + index * 4U, code_segment);
    }
}

Fixture make_fixture() {
    Fixture fixture{epic::core::ByteBuffer(image_size, std::byte{0})};
    auto& image = fixture.image;
    epic::test::synthetic::set_bytes(image, 0, {0x4d, 0x5a});
    epic::test::synthetic::set_mz_sizes(image, image.size(), 0);
    epic::test::synthetic::set_u16(image, 0x08, header_size / 16U);
    epic::test::synthetic::set_u16(image, 0x14, 0);
    epic::test::synthetic::set_u16(image, 0x16, code_segment);
    epic::test::synthetic::set_u16(image, 0x18, 0x1c);
    // A coherent DS setup at the MZ entry point, independent of the real EXE.
    put(fixture, 0, {0x1e, 0xb8, 0x00, 0x00, 0x50, 0xb8,
                     static_cast<std::uint8_t>(data_segment), 0x00, 0x8e, 0xd8});
    write_required_relocations(fixture);

    // Synthetic DS contents: all tables referenced by the reviewed code are
    // present and initialized, rather than relying on sparse zero pages.
    for (std::uint32_t index = 0; index < 0x6ce0; ++index) {
        image[offset(data_segment, index)] = static_cast<std::byte>((index * 29U + 7U) & 0xffU);
    }
    for (std::uint32_t index = 0; index < 50; ++index) {
        segment_word(fixture, data_segment, 0x0b40 + index * 2U,
                     static_cast<std::uint16_t>(static_cast<int>(index * 3U) - 70));
    }
    for (std::uint32_t index = 0; index < 35; ++index) {
        segment_word(fixture, data_segment, 0x0bf6 + index * 2U,
                     static_cast<std::uint16_t>(static_cast<int>(index * 5U) - 100));
    }
    for (std::uint32_t index = 0; index < 0x546; ++index) {
        segment_word(fixture, data_segment, 0x4586 + index * 2U, 0);
    }
    segment_word(fixture, data_segment, 0x0adc, 11025);
    segment_word(fixture, data_segment, 0x10c0, 0x1234);
    segment_word(fixture, data_segment, 0x10c2, 0);
    image[offset(data_segment, 0x0b3a)] = std::byte{1};
    segment_word(fixture, data_segment, 0x0b3b, 0);
    segment_word(fixture, data_segment, 0x0b3d, 1);
    image[offset(data_segment, 0x0b3f)] = std::byte{0x3e};

    // Object segment pointer and both complete synthetic font tables.
    segment_word(fixture, object_segment, object_pointer, 0x10c2);
    for (std::uint32_t index = 0; index < 71U * 8U; ++index) {
        image[offset(object_segment, 0xbc26 + index)] =
            static_cast<std::byte>((index * 13U + 1U) & 0xffU);
    }
    for (std::uint32_t index = 0; index < 71U * 5U; ++index) {
        image[offset(object_segment, 0xbe5e + index)] =
            static_cast<std::byte>((index * 17U + 3U) & 0xffU);
    }

    build_sound_interface(fixture);
    build_dmd_message(fixture);
    build_al1(fixture);
    build_al3(fixture);
    build_font(fixture, 0x584b, FontKind::font8, false);
    build_font(fixture, 0x58b8, FontKind::font5, false);
    put(fixture, 0x5925, {0xcb});
    build_font(fixture, 0x5926, FontKind::font8, true);
    build_font(fixture, 0x59ac, FontKind::font5, true);
    return fixture;
}

struct ByteMutation {
    std::uint16_t ip;
    std::uint8_t value;
};

template <typename Mutation>
void expect_rejected(Mutation&& mutation) {
    auto fixture = make_fixture();
    mutation(fixture);
    epic::core::MzImage executable(std::move(fixture.image));
    CHECK(!epic::game::validate_ep1_dmd_semantics(executable));
}

void set_byte(Fixture& fixture, const std::uint16_t ip, const std::uint8_t value) {
    fixture.image.at(offset(code_segment, ip)) = static_cast<std::byte>(value);
}

void reject_byte(const std::uint16_t ip, const std::uint8_t value) {
    expect_rejected([ip, value](Fixture& fixture) { set_byte(fixture, ip, value); });
}

void reject_mutations(const std::initializer_list<ByteMutation> mutations) {
    for (const auto& mutation : mutations) {
        reject_byte(mutation.ip, mutation.value);
    }
}

void reject_bytes(const std::uint16_t ip, const std::initializer_list<std::uint8_t> bytes) {
    expect_rejected([ip, bytes](Fixture& fixture) {
        epic::test::synthetic::set_bytes(fixture.image, offset(code_segment, ip), bytes);
    });
}

void expect_alias(const std::uint16_t ip, const std::initializer_list<std::uint8_t> original,
                  const std::initializer_list<std::uint8_t> replacement) {
    auto fixture = make_fixture();
    const auto position = offset(code_segment, ip);
    CHECK(std::equal(original.begin(), original.end(), fixture.image.begin() + position,
                     [](const std::uint8_t left, const std::byte right) {
                         return left == std::to_integer<std::uint8_t>(right);
                     }));
    epic::test::synthetic::set_bytes(fixture.image, position, replacement);
    epic::core::MzImage executable(std::move(fixture.image));
    CHECK(epic::game::validate_ep1_dmd_semantics(executable));
}

void expect_extra_relocation(const std::uint32_t ip, const bool expected,
                             const std::uint16_t segment = code_segment) {
    auto fixture = make_fixture();
    epic::test::synthetic::set_mz_sizes(fixture.image, fixture.image.size(), 12);
    epic::test::synthetic::set_u16(fixture.image, 0x48, static_cast<std::uint16_t>(ip));
    epic::test::synthetic::set_u16(fixture.image, 0x4a, segment);
    epic::core::MzImage executable(std::move(fixture.image));
    CHECK(epic::game::validate_ep1_dmd_semantics(executable) == expected);
}

} // namespace

TEST_CASE("DMD semantics accepts a complete independent synthetic MZ fixture") {
    auto fixture = make_fixture();
    epic::core::MzImage executable(std::move(fixture.image));
    CHECK(executable.entry_cs() == code_segment);
    CHECK(epic::game::validate_ep1_dmd_semantics(executable));
}

TEST_CASE("DMD semantics accepts documented equivalent operand encodings") {
    expect_alias(0x1623, {0x03, 0xf9}, {0x01, 0xcf}); // add di,cx
    expect_alias(0x5865, {0x8b, 0xd8}, {0x89, 0xc3}); // mov bx,ax
    expect_alias(0x3eb4, {0x3d, 0x07, 0x00}, {0x83, 0xf8, 0x07}); // cmp ax,7
    expect_alias(0x3fea, {0x8b, 0xc1}, {0x89, 0xc8}); // mov ax,cx
}

TEST_CASE("DMD semantics rejects unsupported rep prefixes") {
    reject_bytes(0x15ea, {0xf3, 0x90}); // rep nop
    reject_bytes(0x166f, {0xf3, 0xee}); // rep out
    reject_bytes(0x1662, {0xf3, 0xf3}); // repeated rep prefix
    reject_bytes(0x15ea, {0xf3, 0xb9}); // rep before MOV, not STOSW
    reject_bytes(0x5875, {0x26, 0x26}); // repeated ES override
    reject_bytes(0x5875, {0x26, 0x2e}); // conflicting ES then CS override
    reject_bytes(0x1662, {0xf3, 0x26, 0xab}); // F3 then ES before STOSW
    reject_bytes(0x1662, {0x26, 0xf3, 0xab}); // ES then F3 before STOSW
}

TEST_CASE("DMD semantics rejects different-length equivalent encodings") {
    reject_bytes(0x15f4, {0xff, 0xc1}); // two-byte inc cx shifts the next expected IP
}

TEST_CASE("DMD semantics rejects each missing required relocation") {
    for (std::size_t index = 0; index < 11U; ++index) {
        expect_rejected([index](Fixture& fixture) {
            epic::test::synthetic::set_u16(fixture.image, 0x1c + index * 4U, 0x5000U);
        });
    }
}

TEST_CASE("DMD semantics relocation footprint includes endpoints and both bytes") {
    for (const std::uint32_t ip : {0x0000U, 0x0009U, 0x0197U, 0x019dU, 0x15deU, 0x1678U,
                                   0x584bU, 0x5925U, 0x3e3fU, 0x3edbU, 0x3f60U, 0x3ff0U,
                                   0x5926U, 0x5a33U, 0x0196U, 0x15ddU, 0x584aU, 0x3e3eU,
                                   0x3f5fU}) {
        expect_extra_relocation(ip, false);
    }
    for (const std::uint32_t ip : {0x000aU, 0x019eU, 0x1679U, 0x3edcU, 0x3ff1U,
                                   0x5a34U, 0x5000U}) {
        expect_extra_relocation(ip, true);
    }
}

TEST_CASE("DMD semantics rejects a relocation overlapping code base") {
    expect_extra_relocation(0x000fU, false, code_segment - 1U); // second byte is entry 0000
    expect_extra_relocation(0x000eU, true, code_segment - 1U);  // wholly before code_base
}

TEST_CASE("DMD semantics validates entry DS and required relocation records") {
    expect_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_mz_sizes(fixture.image, fixture.image.size(), 0);
    }); // missing every required relocation
    expect_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, 0x1c, 0x0008);
    }); // moved entry-DS relocation
    expect_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, 0x20, 0x0006);
        epic::test::synthetic::set_u16(fixture.image, 0x22, code_segment);
    }); // duplicated entry-DS record and missing far-call record
    expect_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_u16(fixture.image, 0x1e, code_segment + 1U);
    }); // wrong relocation segment/target
    expect_rejected([](Fixture& fixture) {
        set_byte(fixture, 0x0006, 0x16);
    }); // wrong entry DS immediate and relocation initial value
    expect_rejected([](Fixture& fixture) {
        epic::test::synthetic::set_mz_sizes(fixture.image, fixture.image.size(), 12);
        epic::test::synthetic::set_u16(fixture.image, 0x48, 0x1600);
        epic::test::synthetic::set_u16(fixture.image, 0x4a, code_segment);
    }); // unexpected additional relocation inside a reviewed range
}

TEST_CASE("DMD semantics rejects the reviewed mutation sentinels") {
    reject_mutations({
        {0x1662, 0x90}, // rep stosw delay clear
        {0x1673, 0x90}, // first DAC colour write
        {0x3e5f, 0xc9}, // second counter comparison immediate
        {0x3e82, 0x02}, // fade terminal comparison
        {0x3e90, 0xc3}, // live-list address
        {0x3f86, 0xe0}, // D1 E7 shift destination
        {0x3faa, 0xb7}, // delay compare address
        {0x594e, 0x24}, // append object segment
        {0x59e0, 0xe0}, // append MUL operand
        {0x5870, 0xbd}, // primary font displacement
    });
}

TEST_CASE("DMD semantics rejects dmd_message control list delay and DAC mutations") {
    reject_mutations({
        {0x15e2, 0x03}, // AH font comparison
        {0x15f8, 0x1f}, // thirty-character scan bound
        {0x1614, 0xe0}, // centring MUL operand
        {0x1627, 0x3c}, // step control address
        {0x1630, 0xc3}, // primary list address
        {0x1638, 0x26}, // AH=2 far-call target
        {0x1655, 0x47}, // delay word count
        {0x1660, 0x87}, // delay buffer address
        {0x1668, 0x02}, // counter initialization
        {0x166d, 0xc9}, // DAC index port
        {0x1672, 0x3e}, // DAC colour immediate
        {0x1678, 0xcb}, // near return changed to far return
    });
}

TEST_CASE("DMD semantics rejects primary font body and call mutations") {
    reject_mutations({
        {0x585a, 0x24}, // primary font8 object segment
        {0x5864, 0x04}, // primary font8 stride
        {0x586f, 0x27}, // primary font8 displacement low byte
        {0x5873, 0x72}, // primary font8 row branch condition
        {0x5875, 0x2e}, // primary font8 ES list store
        {0x587d, 0x81}, // primary font8 row displacement
        {0x58a6, 0x2e}, // primary font8 terminator segment
        {0x58b7, 0xc3}, // primary font8 return
        {0x58c7, 0x24}, // primary font5 object segment
        {0x58d0, 0x06}, // primary font5 stride
        {0x58d3, 0xe1}, // primary font5 MUL operand
        {0x58de, 0x5f}, // primary font5 displacement
        {0x58fc, 0x07}, // primary font5 column bound
        {0x58ff, 0x4f}, // primary font5 character advance
        {0x5903, 0x0d}, // primary font5 object pointer
        {0x5913, 0x2e}, // primary font5 terminator segment
        {0x5924, 0xc3}, // primary font5 return
        {0x5925, 0xc3}, // AH=2 no-op far return
    });
}

TEST_CASE("DMD semantics rejects AL1 timing fade sound velocity and kill mutations") {
    reject_mutations({
        {0x3e43, 0x02}, // effect selector
        {0x3e51, 0xc9}, // first counter comparison
        {0x3e5f, 0xc9}, // second counter comparison
        {0x3e67, 0x3f}, // fade initialization
        {0x3e69, 0x0e}, // sound AX immediate
        {0x3e6c, 0x4b}, // sound far-call target
        {0x3e78, 0x3e}, // fade read address
        {0x3e7f, 0x3e}, // fade decrement address
        {0x3e82, 0x02}, // fade terminal comparison
        {0x3e90, 0xc3}, // dead-dot list address
        {0x3e97, 0x41}, // velocity table address
        {0x3ea8, 0xf0}, // division operand
        {0x3eab, 0x08}, // low X kill bound
        {0x3eb0, 0x3a}, // high X kill bound
        {0x3eb6, 0x08}, // low Y kill bound
        {0x3ebb, 0xc5}, // high Y kill bound
        {0x3ecc, 0x65}, // velocity cycle byte count
        {0x3ed4, 0xc3}, // list terminator address
        {0x3eda, 0x96}, // final effect join
    });
}

TEST_CASE("DMD semantics rejects AL3 step wave scratch stride and every delay pair") {
    reject_mutations({
        {0x3f64, 0x04}, // effect selector
        {0x3f6f, 0x3c}, // step load address
        {0x3f73, 0x3c}, // step increment address
        {0x3f79, 0x23}, // wave index bound
        {0x3f80, 0x01}, // step reset value
        {0x3f86, 0xe0}, // D1 E7 shift
        {0x3f89, 0xf7}, // wave table address
        {0x3f8d, 0xc1}, // scratch address
        {0x3f94, 0x87}, // delay read address
        {0x3f98, 0x87}, // delay write address
        {0x3f9c, 0x0f}, // group stride
        {0x3f9f, 0xb5}, // delay pair 0 compare
        {0x3fa6, 0xb5}, // delay pair 0 add
        {0x3faa, 0xb7}, // delay pair 1 compare
        {0x3fb1, 0xb7}, // delay pair 1 add
        {0x3fb5, 0xb9}, // delay pair 2 compare
        {0x3fbc, 0xb9}, // delay pair 2 add
        {0x3fc0, 0xbb}, // delay pair 3 compare
        {0x3fc7, 0xbb}, // delay pair 3 add
        {0x3fcb, 0xbd}, // delay pair 4 compare
        {0x3fd2, 0xbd}, // delay pair 4 add
        {0x3fd6, 0xbf}, // delay pair 5 compare
        {0x3fdd, 0xbf}, // delay pair 5 add
        {0x3fe1, 0xc1}, // delay pair 6 compare
        {0x3fe8, 0xc1}, // delay pair 6 add
        {0x3feb, 0xc0}, // delay loop AX/CX move
        {0x3fed, 0xa5}, // delay loop branch
        {0x3fef, 0x83}, // terminal effect join
    });
}

TEST_CASE("DMD semantics rejects append DS pointer geometry and terminator mutations") {
    reject_mutations({
        {0x592c, 0x24}, // append font8 entry object segment
        {0x592f, 0xd9}, // append font8 entry DS load
        {0x5932, 0x0d}, // append font8 pointer load
        {0x5936, 0x0d}, // append font8 pointer clear
        {0x593a, 0x07}, // append font8 DS restore
        {0x594e, 0x24}, // append font8 body object segment
        {0x5958, 0x04}, // append font8 stride
        {0x5963, 0x27}, // append font8 displacement
        {0x5969, 0x2e}, // append font8 ES list store
        {0x598a, 0x0d}, // append font8 pointer store
        {0x599a, 0x2e}, // append font8 terminator
        {0x59ab, 0xc3}, // append font8 return
        {0x59b2, 0x24}, // append font5 entry object segment
        {0x59b5, 0xd9}, // append font5 entry DS load
        {0x59b8, 0x0d}, // append font5 pointer load
        {0x59bc, 0x0d}, // append font5 pointer clear
        {0x59d4, 0x24}, // append font5 body object segment
        {0x59dd, 0x06}, // append font5 stride
        {0x59e0, 0xe0}, // append font5 MUL operand
        {0x59eb, 0x5f}, // append font5 displacement
        {0x5a0e, 0x02}, // append font5 character advance
        {0x5a12, 0x0d}, // append font5 pointer store
        {0x5a22, 0x2e}, // append font5 terminator
        {0x5a33, 0xc3}, // append font5 return
    });
}

TEST_CASE("DMD semantics rejects common-mode primary and append geometry drift") {
    expect_rejected([](Fixture& fixture) {
        // Both font8 displacements move together: equality alone would not
        // detect this, so the reviewed semantic constant must also fail.
        set_byte(fixture, 0x586f, 0x27);
        set_byte(fixture, 0x5963, 0x27);
    });
    expect_rejected([](Fixture& fixture) {
        set_byte(fixture, 0x58de, 0x5f);
        set_byte(fixture, 0x59eb, 0x5f);
    });
    expect_rejected([](Fixture& fixture) {
        static constexpr std::array<std::uint16_t, 6> loads{
            0x585a, 0x58c7, 0x594e, 0x59d4, 0x592c, 0x59b2};
        for (const auto ip : loads) {
            set_byte(fixture, ip, 0x24);
        }
    });
}

TEST_CASE("DMD semantics rejects unsupported instructions and contains truncated reads") {
    reject_byte(0x15de, 0x0f);
    auto fixture = make_fixture();
    fixture.image.resize(offset(code_segment, 0x5a00));
    epic::test::synthetic::set_mz_sizes(fixture.image, fixture.image.size(), 11);
    bool threw = false;
    bool result = true;
    try {
        epic::core::MzImage executable(std::move(fixture.image));
        result = epic::game::validate_ep1_dmd_semantics(executable);
    } catch (...) {
        threw = true;
    }
    CHECK(!threw);
    CHECK(!result);
}

TEST_CASE("DMD semantics covers every reviewed byte against single-bit mutations") {
    struct ReviewedRange {
        std::uint16_t first;
        std::uint16_t last;
    };
    static constexpr std::array<ReviewedRange, 8> ranges{{
        {0x15de, 0x1678},
        {0x584b, 0x58b7},
        {0x58b8, 0x5924},
        {0x5925, 0x5925},
        {0x3e3f, 0x3edb},
        {0x3f60, 0x3ff0},
        {0x5926, 0x5a33},
        {0x0197, 0x019d},
    }};
    static constexpr std::array<std::byte, 8> masks{
        std::byte{0x01}, std::byte{0x02}, std::byte{0x04}, std::byte{0x08},
        std::byte{0x10}, std::byte{0x20}, std::byte{0x40}, std::byte{0x80}};
    for (const auto& range : ranges) {
        for (std::uint32_t ip = range.first; ip <= range.last; ++ip) {
            for (const auto mask : masks) {
                auto fixture = make_fixture();
                auto& value = fixture.image.at(offset(code_segment, ip));
                value ^= mask;
                epic::core::MzImage executable(std::move(fixture.image));
                if (epic::game::validate_ep1_dmd_semantics(executable)) {
                    throw epic::test::TestFailure("accepted single-bit mutation at cs:" +
                                                  std::to_string(ip) + " mask " +
                                                  std::to_string(std::to_integer<unsigned>(mask)));
                }
            }
        }
    }
}
