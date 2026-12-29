#include "engine/physics_data.h"

#include "core/format_error.h"

#include <algorithm>
#include <array>
#include <bit>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

namespace epic::engine {
namespace {

constexpr std::uint16_t no_offset = 0xffffU;

std::string hex_value(const std::uint32_t value) {
    std::ostringstream output;
    output << "0x" << std::hex << value;
    return output.str();
}

std::uint8_t u8_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    core::require_range(bytes.size(), offset, 1, "physics u8 read");
    return std::to_integer<std::uint8_t>(bytes[offset]);
}

std::uint16_t u16_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    core::require_range(bytes.size(), offset, 2, "physics u16 read");
    return static_cast<std::uint16_t>(u8_at(bytes, offset)) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(u8_at(bytes, offset + 1)) << 8U);
}

std::int16_t s16_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    return std::bit_cast<std::int16_t>(u16_at(bytes, offset));
}

std::string table_prefix(const int table) {
    return "EP" + std::to_string(table) + " physics: ";
}

class ExeReader {
public:
    ExeReader(const core::MzImage& executable, const int table, const std::uint16_t code_segment,
              const std::uint16_t data_segment)
        : executable_(executable), table_(table), code_segment_(code_segment), data_segment_(data_segment) {}

    std::size_t code_size() const {
        const std::size_t base = executable_.image_off(code_segment_);
        return std::min<std::size_t>(0x10000U, executable_.image_end() - base);
    }

    std::span<const std::byte> code(const std::uint32_t ip, const std::size_t count) const {
        core::require_range(code_size(), ip, count, table_prefix(table_) + "code read");
        return executable_.bytes(code_segment_, static_cast<std::uint16_t>(ip), count);
    }

    std::span<const std::byte> ds(const std::uint32_t offset, const std::size_t count) const {
        core::require_range(0x10000U, offset, count, table_prefix(table_) + "DS read");
        return executable_.bytes(data_segment_, static_cast<std::uint16_t>(offset), count);
    }

    std::uint8_t code_u8(const std::uint32_t ip) const { return u8_at(code(ip, 1), 0); }
    std::int8_t code_s8(const std::uint32_t ip) const { return std::bit_cast<std::int8_t>(code_u8(ip)); }
    std::uint16_t code_u16(const std::uint32_t ip) const { return u16_at(code(ip, 2), 0); }
    std::int16_t code_s16(const std::uint32_t ip) const { return s16_at(code(ip, 2), 0); }
    std::uint8_t ds_u8(const std::uint32_t offset) const { return u8_at(ds(offset, 1), 0); }
    std::uint16_t ds_u16(const std::uint32_t offset) const { return u16_at(ds(offset, 2), 0); }
    std::int16_t ds_s16(const std::uint32_t offset) const { return s16_at(ds(offset, 2), 0); }

    void expect_code(const std::uint32_t ip, const std::initializer_list<int> expected) const {
        const auto bytes = code(ip, expected.size());
        std::size_t index = 0;
        for (const int value : expected) {
            if (value >= 0 && u8_at(bytes, index) != static_cast<std::uint8_t>(value)) {
                throw core::FormatError(table_prefix(table_) + "signature mismatch at cs:" +
                                        hex_value(ip + static_cast<std::uint32_t>(index)) + ": expected " +
                                        hex_value(static_cast<std::uint8_t>(value)) + ", got " +
                                        hex_value(u8_at(bytes, index)));
            }
            ++index;
        }
    }

    std::vector<std::uint16_t> find_code(const std::initializer_list<int> pattern) const {
        const std::vector<int> expected(pattern);
        if (expected.empty() || expected.size() > code_size()) {
            return {};
        }
        const auto bytes = code(0, code_size());
        std::vector<std::uint16_t> matches;
        for (std::size_t ip = 0; ip + expected.size() <= bytes.size(); ++ip) {
            bool match = true;
            for (std::size_t index = 0; index < expected.size(); ++index) {
                if (expected[index] >= 0 &&
                    u8_at(bytes, ip + index) != static_cast<std::uint8_t>(expected[index])) {
                    match = false;
                    break;
                }
            }
            if (match) {
                matches.push_back(static_cast<std::uint16_t>(ip));
            }
        }
        return matches;
    }

private:
    const core::MzImage& executable_;
    int table_;
    std::uint16_t code_segment_;
    std::uint16_t data_segment_;
};

void require_data(const bool condition, const std::string& message) {
    if (!condition) {
        throw core::FormatError("Invalid physics data: " + message);
    }
}

std::uint8_t checked_u8(const std::uint32_t value, const std::string& field) {
    require_data(value <= 0xffU, field + " exceeds one byte");
    return static_cast<std::uint8_t>(value);
}

void mark_loaded(PhysicsData& data, const std::string& field) {
    if (!data.has_loaded_data(field)) {
        data.loaded_data.push_back(field);
    }
}

void add_provenance(PhysicsData& data, const std::string& field, const std::uint32_t offset) {
    data.provenance.push_back(field + "=" + hex_value(offset));
}

// Minimal 16-bit x86 decoder for the instruction forms reached by the wall and
// occlusion classification walks. Unsupported forms fail closed: a LUT is never
// guessed from a partial decode. This mirrors the small symbolic interpreter in
// tools/collision.py, not execution of the original program.
enum class Reg : std::uint8_t {
    al = 0, cl, dl, bl, ah, ch, dh, bh,
    ax, cx, dx, bx, sp, bp, si, di,
    es, cs, ss, ds, fs, gs,
    none,
};

enum class Segment : std::uint8_t { none, es, cs, ss, ds, fs, gs };
enum class OperandKind : std::uint8_t { reg, imm, mem };

struct Operand {
    OperandKind kind = OperandKind::imm;
    std::uint8_t size = 0;
    Reg reg = Reg::none;
    std::int32_t imm = 0;
    Segment segment = Segment::none;
    Reg base = Reg::none;
    Reg index = Reg::none;
    std::int32_t disp = 0;
};

enum class Mnemonic : std::uint8_t {
    add,
    cmp,
    other,
    inc,
    dec,
    push,
    pop,
    jcc,
    jmp,
    call,
    lcall,
    ret,
    mov,
    lea,
    nop,
    mul,
    rep_movsb,
};

struct Instruction {
    std::uint32_t address = 0;
    std::uint8_t size = 0;
    Mnemonic mnemonic = Mnemonic::other;
    std::array<Operand, 2> operands{};
    std::size_t operand_count = 0;
    std::uint8_t written_mask = 0;
    std::uint8_t condition = 0;
    bool keep_flags = false;
};

constexpr std::array<Reg, 8> reg8{Reg::al, Reg::cl, Reg::dl, Reg::bl,
                                  Reg::ah, Reg::ch, Reg::dh, Reg::bh};
constexpr std::array<Reg, 8> reg16{Reg::ax, Reg::cx, Reg::dx, Reg::bx,
                                   Reg::sp, Reg::bp, Reg::si, Reg::di};
constexpr std::array<Reg, 6> segment_regs{Reg::es, Reg::cs, Reg::ss, Reg::ds, Reg::fs, Reg::gs};

std::uint8_t reg_bit(const Reg reg) {
    const auto value = static_cast<unsigned>(reg);
    if (value <= static_cast<unsigned>(Reg::bh)) {
        return static_cast<std::uint8_t>(1U << value);
    }
    if (reg >= Reg::ax && reg <= Reg::bx) {
        const unsigned low = static_cast<unsigned>(reg) - static_cast<unsigned>(Reg::ax);
        // Hardware r8 order is AL,CL,DL,BL,AH,CH,DH,BH.
        const unsigned low_index = low;
        const unsigned high_index = low + 4U;
        return static_cast<std::uint8_t>((1U << low_index) | (1U << high_index));
    }
    return 0;
}

struct Cursor {
    std::span<const std::byte> bytes;
    std::size_t position = 0;
    bool ok = true;

    std::uint8_t u8() {
        if (position >= bytes.size()) {
            ok = false;
            return 0;
        }
        return std::to_integer<std::uint8_t>(bytes[position++]);
    }
    std::int8_t s8() { return std::bit_cast<std::int8_t>(u8()); }
    std::uint16_t u16() {
        const std::uint16_t low = u8();
        const std::uint16_t high = u8();
        return static_cast<std::uint16_t>(low | static_cast<std::uint16_t>(high << 8U));
    }
    std::int16_t s16() { return std::bit_cast<std::int16_t>(u16()); }
};

struct ModRM {
    std::uint8_t mod = 0;
    std::uint8_t reg = 0;
    std::uint8_t rm = 0;
    bool memory = false;
    Operand mem{};
};

ModRM read_modrm(Cursor& cursor, const Segment segment) {
    ModRM result;
    const std::uint8_t value = cursor.u8();
    result.mod = static_cast<std::uint8_t>(value >> 6U);
    result.reg = static_cast<std::uint8_t>((value >> 3U) & 7U);
    result.rm = static_cast<std::uint8_t>(value & 7U);
    if (result.mod == 3) {
        return result;
    }
    static constexpr std::array<Reg, 8> bases{Reg::bx, Reg::bx, Reg::bp, Reg::bp,
                                              Reg::si, Reg::di, Reg::bp, Reg::bx};
    static constexpr std::array<Reg, 8> indices{Reg::si, Reg::di, Reg::si, Reg::di,
                                                Reg::none, Reg::none, Reg::none, Reg::none};
    result.memory = true;
    result.mem.kind = OperandKind::mem;
    result.mem.segment = segment;
    result.mem.base = bases[result.rm];
    result.mem.index = indices[result.rm];
    if (result.mod == 0 && result.rm == 6) {
        result.mem.base = Reg::none;
        result.mem.index = Reg::none;
        result.mem.disp = cursor.u16();
    } else if (result.mod == 1) {
        result.mem.disp = cursor.s8();
    } else if (result.mod == 2) {
        result.mem.disp = cursor.s16();
    }
    return result;
}

Operand reg_operand(const Reg reg, const std::uint8_t size) {
    Operand result;
    result.kind = OperandKind::reg;
    result.reg = reg;
    result.size = size;
    return result;
}

Operand imm_operand(const std::int32_t value, const std::uint8_t size) {
    Operand result;
    result.kind = OperandKind::imm;
    result.imm = value;
    result.size = size;
    return result;
}

Operand mem_operand(Operand operand, const std::uint8_t size) {
    operand.kind = OperandKind::mem;
    operand.size = size;
    return operand;
}

Operand rm_operand16(const ModRM& modrm) {
    return modrm.memory ? mem_operand(modrm.mem, 2) : reg_operand(reg16[modrm.rm], 2);
}

void set_operand(Instruction& instruction, const Operand& operand) {
    if (instruction.operand_count < instruction.operands.size()) {
        instruction.operands[instruction.operand_count++] = operand;
    } else {
        instruction.operand_count = instruction.operands.size() + 1U;
    }
}

std::optional<Instruction> decode_instruction(const ExeReader& reader, const std::uint32_t ip) {
    if (ip >= reader.code_size()) {
        return std::nullopt;
    }
    std::span<const std::byte> bytes;
    try {
        bytes = reader.code(ip, std::min<std::size_t>(15, reader.code_size() - ip));
    } catch (const core::FormatError&) {
        return std::nullopt;
    }
    Cursor cursor{bytes};
    Segment segment = Segment::none;
    std::uint8_t rep = 0;
    std::uint8_t op = 0;
    for (unsigned prefix = 0; prefix < 15; ++prefix) {
        op = cursor.u8();
        switch (op) {
            case 0x26: segment = Segment::es; continue;
            case 0x2e: segment = Segment::cs; continue;
            case 0x36: segment = Segment::ss; continue;
            case 0x3e: segment = Segment::ds; continue;
            case 0x64: segment = Segment::fs; continue;
            case 0x65: segment = Segment::gs; continue;
            case 0xf2:
            case 0xf3: rep = op; continue;
            case 0x66:
            case 0x67:
            case 0xf0: return std::nullopt;
            default: break;
        }
        break;
    }
    if (!cursor.ok) {
        return std::nullopt;
    }

    Instruction result;
    result.address = ip;
    const auto finish = [&]() -> std::optional<Instruction> {
        if (!cursor.ok || result.operand_count > 2 || cursor.position == 0 || cursor.position > 15) {
            return std::nullopt;
        }
        result.size = static_cast<std::uint8_t>(cursor.position);
        return result;
    };
    const auto relative = [&](const std::int32_t displacement) {
        return static_cast<std::int32_t>((ip + cursor.position + displacement) & 0xffffU);
    };
    const auto alu_mnemonic = [](const std::uint8_t operation) {
        if (operation == 0) return Mnemonic::add;
        if (operation == 7) return Mnemonic::cmp;
        return Mnemonic::other;
    };

    if (op <= 0x3d && (op & 7U) < 6U) {
        const std::uint8_t operation = static_cast<std::uint8_t>(op >> 3U);
        const std::uint8_t form = static_cast<std::uint8_t>(op & 7U);
        result.mnemonic = alu_mnemonic(operation);
        if (form < 4) {
            const std::uint8_t size = (form & 1U) == 0 ? 1 : 2;
            const ModRM modrm = read_modrm(cursor, segment);
            const Operand rm = modrm.memory ? mem_operand(modrm.mem, size)
                                            : reg_operand(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm], size);
            const Operand reg = reg_operand(size == 1 ? reg8[modrm.reg] : reg16[modrm.reg], size);
            if (form < 2) {
                set_operand(result, rm);
                set_operand(result, reg);
                if (operation != 7 && !modrm.memory) result.written_mask |= reg_bit(rm.reg);
            } else {
                set_operand(result, reg);
                set_operand(result, rm);
                if (operation != 7) result.written_mask |= reg_bit(reg.reg);
            }
        } else {
            const std::uint8_t size = form == 4 ? 1 : 2;
            const Reg reg = form == 4 ? Reg::al : Reg::ax;
            set_operand(result, reg_operand(reg, size));
            set_operand(result, imm_operand(form == 4 ? cursor.u8() : cursor.u16(), size));
            if (operation != 7) result.written_mask |= reg_bit(reg);
        }
        return finish();
    }

    if (op >= 0x40 && op <= 0x4f) {
        result.mnemonic = op < 0x48 ? Mnemonic::inc : Mnemonic::dec;
        const Reg reg = reg16[op & 7U];
        set_operand(result, reg_operand(reg, 2));
        result.written_mask = reg_bit(reg);
        return finish();
    }
    if (op >= 0x50 && op <= 0x5f) {
        result.mnemonic = op < 0x58 ? Mnemonic::push : Mnemonic::pop;
        result.keep_flags = true;
        const Reg reg = reg16[op & 7U];
        set_operand(result, reg_operand(reg, 2));
        if (result.mnemonic == Mnemonic::pop) result.written_mask = reg_bit(reg);
        return finish();
    }
    if (op >= 0x70 && op <= 0x7f) {
        const std::uint8_t condition = static_cast<std::uint8_t>(op & 0x0fU);
        const std::int8_t displacement = cursor.s8();
        if (condition == 0 || condition == 1 || condition == 8 || condition == 9 ||
            condition == 10 || condition == 11) {
            return std::nullopt;
        }
        result.mnemonic = Mnemonic::jcc;
        result.condition = condition;
        set_operand(result, imm_operand(relative(displacement), 2));
        return finish();
    }
    if (op >= 0x80 && op <= 0x83) {
        const ModRM modrm = read_modrm(cursor, segment);
        const std::uint8_t size = (op == 0x80 || op == 0x82) ? 1 : 2;
        std::int32_t immediate = 0;
        if (op == 0x81) immediate = cursor.u16();
        else if (op == 0x83) immediate = cursor.s8();
        else immediate = cursor.u8();
        const std::uint8_t operation = modrm.reg;
        result.mnemonic = alu_mnemonic(operation);
        const Operand rm = modrm.memory ? mem_operand(modrm.mem, size)
                                        : reg_operand(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm], size);
        set_operand(result, rm);
        set_operand(result, imm_operand(immediate, size));
        if (operation != 7 && !modrm.memory) result.written_mask |= reg_bit(rm.reg);
        return finish();
    }
    if (op == 0x84 || op == 0x85 || op == 0x86 || op == 0x87) {
        const std::uint8_t size = (op & 1U) == 0 ? 1 : 2;
        const ModRM modrm = read_modrm(cursor, segment);
        const Operand rm = modrm.memory ? mem_operand(modrm.mem, size)
                                        : reg_operand(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm], size);
        const Operand reg = reg_operand(size == 1 ? reg8[modrm.reg] : reg16[modrm.reg], size);
        result.mnemonic = Mnemonic::other;
        set_operand(result, rm);
        set_operand(result, reg);
        if (op >= 0x86) {
            if (!modrm.memory) result.written_mask |= reg_bit(rm.reg);
            result.written_mask |= reg_bit(reg.reg);
        }
        return finish();
    }
    if (op >= 0x88 && op <= 0x8b) {
        const std::uint8_t size = (op & 1U) == 0 ? 1 : 2;
        const ModRM modrm = read_modrm(cursor, segment);
        const Operand rm = modrm.memory ? mem_operand(modrm.mem, size)
                                        : reg_operand(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm], size);
        const Operand reg = reg_operand(size == 1 ? reg8[modrm.reg] : reg16[modrm.reg], size);
        result.mnemonic = Mnemonic::mov;
        if (op <= 0x89) {
            set_operand(result, rm);
            set_operand(result, reg);
            if (!modrm.memory) result.written_mask |= reg_bit(rm.reg);
        } else {
            set_operand(result, reg);
            set_operand(result, rm);
            result.written_mask |= reg_bit(reg.reg);
        }
        return finish();
    }
    if (op == 0x8c || op == 0x8e) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg >= 6) return std::nullopt;
        result.mnemonic = Mnemonic::mov;
        const Operand rm = rm_operand16(modrm);
        const Operand sreg = reg_operand(segment_regs[modrm.reg], 2);
        if (op == 0x8c) {
            set_operand(result, rm);
            set_operand(result, sreg);
            if (!modrm.memory) result.written_mask |= reg_bit(rm.reg);
        } else {
            set_operand(result, sreg);
            set_operand(result, rm);
        }
        return finish();
    }
    if (op == 0x8d) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (!modrm.memory) return std::nullopt;
        result.mnemonic = Mnemonic::lea;
        result.keep_flags = true;
        const Operand reg = reg_operand(reg16[modrm.reg], 2);
        set_operand(result, reg);
        set_operand(result, mem_operand(modrm.mem, 2));
        result.written_mask = reg_bit(reg.reg);
        return finish();
    }
    if (op == 0x90) {
        result.mnemonic = Mnemonic::nop;
        result.keep_flags = true;
        return finish();
    }
    if (op == 0x9a) {
        const std::uint16_t offset = cursor.u16();
        const std::uint16_t segment_value = cursor.u16();
        result.mnemonic = Mnemonic::lcall;
        set_operand(result, imm_operand(segment_value, 2));
        set_operand(result, imm_operand(offset, 4));
        return finish();
    }
    if (op == 0x9c || op == 0x9d) {
        result.mnemonic = op == 0x9c ? Mnemonic::push : Mnemonic::pop;
        result.keep_flags = true;
        return finish();
    }
    if (op >= 0xa0 && op <= 0xa3) {
        Operand mem;
        mem.kind = OperandKind::mem;
        mem.segment = segment;
        mem.disp = cursor.u16();
        const std::uint8_t size = (op & 1U) == 0 ? 1 : 2;
        mem.size = size;
        const Reg reg = size == 1 ? Reg::al : Reg::ax;
        result.mnemonic = Mnemonic::mov;
        if (op < 0xa2) {
            set_operand(result, reg_operand(reg, size));
            set_operand(result, mem);
            result.written_mask = reg_bit(reg);
        } else {
            set_operand(result, mem);
            set_operand(result, reg_operand(reg, size));
        }
        return finish();
    }
    if (op == 0xa4 || op == 0xa5) {
        result.mnemonic = rep == 0xf3 && op == 0xa4 ? Mnemonic::rep_movsb : Mnemonic::other;
        if (rep != 0) result.written_mask = reg_bit(Reg::cx);
        return finish();
    }
    if (op >= 0xb0 && op <= 0xbf) {
        const bool byte = op < 0xb8;
        const Reg reg = byte ? reg8[op & 7U] : reg16[op & 7U];
        const std::uint8_t size = byte ? 1 : 2;
        result.mnemonic = Mnemonic::mov;
        set_operand(result, reg_operand(reg, size));
        set_operand(result, imm_operand(byte ? cursor.u8() : cursor.u16(), size));
        result.written_mask = reg_bit(reg);
        return finish();
    }
    if (op == 0xc2 || op == 0xc3 || op == 0xca || op == 0xcb) {
        if (op == 0xc2 || op == 0xca) static_cast<void>(cursor.u16());
        result.mnemonic = Mnemonic::ret;
        return finish();
    }
    if (op == 0xc6 || op == 0xc7) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg != 0) return std::nullopt;
        const std::uint8_t size = op == 0xc6 ? 1 : 2;
        const Operand rm = modrm.memory ? mem_operand(modrm.mem, size)
                                        : reg_operand(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm], size);
        result.mnemonic = Mnemonic::mov;
        set_operand(result, rm);
        set_operand(result, imm_operand(size == 1 ? cursor.u8() : cursor.u16(), size));
        if (!modrm.memory) result.written_mask |= reg_bit(rm.reg);
        return finish();
    }
    if (op == 0xe8 || op == 0xe9 || op == 0xeb) {
        const std::int32_t displacement = op == 0xeb ? cursor.s8() : cursor.s16();
        result.mnemonic = op == 0xe8 ? Mnemonic::call : Mnemonic::jmp;
        set_operand(result, imm_operand(relative(displacement), 2));
        return finish();
    }
    if (op == 0xf6 || op == 0xf7) {
        const ModRM modrm = read_modrm(cursor, segment);
        const std::uint8_t size = op == 0xf6 ? 1 : 2;
        const Operand rm = modrm.memory ? mem_operand(modrm.mem, size)
                                        : reg_operand(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm], size);
        set_operand(result, rm);
        if (modrm.reg <= 1) {
            set_operand(result, imm_operand(size == 1 ? cursor.u8() : cursor.u16(), size));
            result.mnemonic = Mnemonic::other;
        } else {
            result.mnemonic = modrm.reg == 4 ? Mnemonic::mul : Mnemonic::other;
            if (modrm.reg == 2 || modrm.reg == 3) {
                if (!modrm.memory) result.written_mask |= reg_bit(rm.reg);
            } else if (modrm.reg == 4 || modrm.reg == 5) {
                result.written_mask |= reg_bit(Reg::ax);
                if (size == 2) result.written_mask |= reg_bit(Reg::dx);
            } else {
                result.written_mask |= reg_bit(Reg::ax);
                if (size == 1) result.written_mask |= reg_bit(Reg::ah);
                else result.written_mask |= reg_bit(Reg::dx);
            }
        }
        return finish();
    }
    return std::nullopt;
}

class CodeView {
public:
    explicit CodeView(const ExeReader& reader) : reader_(reader) {}

    const Instruction* at(const std::uint32_t ip) const {
        const auto found = cache_.find(ip);
        if (found != cache_.end()) {
            return found->second ? &*found->second : nullptr;
        }
        const auto inserted = cache_.emplace(ip, decode_instruction(reader_, ip));
        return inserted.first->second ? &*inserted.first->second : nullptr;
    }

private:
    const ExeReader& reader_;
    mutable std::map<std::uint32_t, std::optional<Instruction>> cache_;
};

struct Flags {
    bool cf = false;
    bool zf = false;
    bool lt = false;
};

using RegisterState = std::array<std::optional<std::int32_t>, 8>;
using KnownMemory = std::map<std::int32_t, std::uint8_t>;

std::optional<std::int32_t> register_value(const RegisterState& registers, const Reg reg) {
    const auto value = static_cast<unsigned>(reg);
    if (value <= static_cast<unsigned>(Reg::bh)) {
        return registers[value];
    }
    if (reg >= Reg::ax && reg <= Reg::bx) {
        const unsigned index = value - static_cast<unsigned>(Reg::ax);
        const auto low = registers[index];
        const auto high = registers[index + 4U];
        if (!low || !high) return std::nullopt;
        return (*low & 0xff) | ((*high & 0xff) << 8U);
    }
    return std::nullopt;
}

void set_register_value(RegisterState& registers, const Reg reg,
                        const std::optional<std::int32_t> value) {
    const auto index = static_cast<unsigned>(reg);
    if (index <= static_cast<unsigned>(Reg::bh)) {
        registers[index] = value ? std::optional<std::int32_t>(*value & 0xff) : std::nullopt;
        return;
    }
    if (reg >= Reg::ax && reg <= Reg::bx) {
        const unsigned low = index - static_cast<unsigned>(Reg::ax);
        registers[low] = value ? std::optional<std::int32_t>(*value & 0xff) : std::nullopt;
        registers[low + 4U] = value ? std::optional<std::int32_t>((*value >> 8U) & 0xff) : std::nullopt;
    }
}

std::optional<std::int32_t> operand_value(const Operand& operand, const RegisterState& registers,
                                          const std::uint8_t pixel, const KnownMemory& known) {
    if (operand.kind == OperandKind::imm) {
        return operand.imm & 0xffff;
    }
    if (operand.kind == OperandKind::reg) {
        return register_value(registers, operand.reg);
    }
    if (operand.size == 1 && operand.segment == Segment::es) {
        return pixel;
    }
    if (operand.size == 1 && operand.base == Reg::none && operand.index == Reg::none) {
        const auto found = known.find(operand.disp);
        if (found != known.end()) return found->second;
    }
    if (operand.size == 1 && operand.base == Reg::di) {
        const auto found = known.find(operand.disp);
        if (found != known.end()) return found->second;
    }
    return std::nullopt;
}

Flags compare_flags(const std::int32_t left, const std::int32_t right, const unsigned bits) {
    const std::int32_t mask = bits == 8 ? 0xff : 0xffff;
    const std::int32_t a = left & mask;
    const std::int32_t b = right & mask;
    const std::int32_t sign = bits == 8 ? 0x80 : 0x8000;
    const std::int32_t modulus = bits == 8 ? 0x100 : 0x10000;
    const std::int32_t signed_a = (a & sign) ? a - modulus : a;
    const std::int32_t signed_b = (b & sign) ? b - modulus : b;
    return {a < b, a == b, signed_a < signed_b};
}

bool condition_taken(const std::uint8_t condition, const Flags& flags) {
    switch (condition) {
        case 2: return flags.cf;
        case 3: return !flags.cf;
        case 4: return flags.zf;
        case 5: return !flags.zf;
        case 6: return flags.cf || flags.zf;
        case 7: return !(flags.cf || flags.zf);
        case 12: return flags.lt;
        case 13: return !flags.lt;
        case 14: return flags.lt || flags.zf;
        case 15: return !(flags.lt || flags.zf);
        default: return false;
    }
}

enum class SymTerminal : std::uint8_t { hit, miss, next, over, ret, indirect, bad_code, lost };

struct SymEvent {
    enum class Kind : std::uint8_t { call, set } kind = Kind::call;
    std::int64_t a = -1;
    std::int64_t b = 0;

    bool operator<(const SymEvent& other) const {
        return std::tie(kind, a, b) < std::tie(other.kind, other.a, other.b);
    }
    bool operator==(const SymEvent&) const = default;
};

struct SymOutcome {
    SymTerminal terminal = SymTerminal::bad_code;
    std::vector<SymEvent> events;

    bool operator<(const SymOutcome& other) const {
        return std::tie(terminal, events) < std::tie(other.terminal, other.events);
    }
};

struct SymState {
    std::uint32_t ip = 0;
    RegisterState registers{};
    std::optional<Flags> flags;
    std::vector<SymEvent> events;
    unsigned steps = 0;
};

std::set<SymOutcome> symbolic_run(const CodeView& code, const std::uint32_t start,
                                  const std::uint8_t pixel, const KnownMemory& known,
                                  const std::map<std::uint32_t, SymTerminal>& terminals) {
    std::set<SymOutcome> outcomes;
    std::vector<SymState> stack;
    SymState initial;
    initial.ip = start;
    stack.push_back(std::move(initial));
    const auto record = [&outcomes](const SymTerminal terminal, const std::vector<SymEvent>& events) {
        outcomes.insert(SymOutcome{terminal, events});
    };
    while (!stack.empty()) {
        SymState state = std::move(stack.back());
        stack.pop_back();
        while (true) {
            if (const auto terminal = terminals.find(state.ip); terminal != terminals.end()) {
                record(terminal->second, state.events);
                break;
            }
            if (state.steps > 300) {
                record(SymTerminal::lost, state.events);
                break;
            }
            const Instruction* instruction = code.at(state.ip);
            if (instruction == nullptr) {
                record(SymTerminal::bad_code, state.events);
                break;
            }
            ++state.steps;
            const std::uint32_t next = state.ip + instruction->size;
            const auto& operands = instruction->operands;
            const auto value = [&](const std::size_t index) {
                return operand_value(operands[index], state.registers, pixel, known);
            };
            if (instruction->mnemonic == Mnemonic::cmp) {
                const auto left = value(0);
                const auto right = value(1);
                state.flags = left && right
                                  ? std::optional<Flags>(compare_flags(*left, *right, operands[0].size * 8U))
                                  : std::nullopt;
                state.ip = next;
                continue;
            }
            if (instruction->mnemonic == Mnemonic::jcc) {
                const std::uint32_t target = static_cast<std::uint32_t>(operands[0].imm);
                if (state.flags) {
                    state.ip = condition_taken(instruction->condition, *state.flags) ? target : next;
                } else {
                    SymState branch = state;
                    branch.ip = target;
                    branch.flags.reset();
                    stack.push_back(std::move(branch));
                    state.ip = next;
                    state.flags.reset();
                }
                if (stack.size() > 65536 || outcomes.size() > 4096) {
                    throw core::FormatError("Symbolic collision walk exceeded its bounded path count");
                }
                continue;
            }
            if (instruction->mnemonic == Mnemonic::jmp) {
                if (operands[0].kind == OperandKind::imm) {
                    state.ip = static_cast<std::uint32_t>(operands[0].imm);
                    continue;
                }
                record(SymTerminal::indirect, state.events);
                break;
            }
            if (instruction->mnemonic == Mnemonic::ret) {
                record(SymTerminal::ret, state.events);
                break;
            }
            if (instruction->mnemonic == Mnemonic::call || instruction->mnemonic == Mnemonic::lcall) {
                std::int64_t target = -1;
                if (instruction->operand_count != 0 &&
                    operands[instruction->operand_count - 1U].kind == OperandKind::imm) {
                    target = operands[instruction->operand_count - 1U].imm;
                }
                state.events.push_back(SymEvent{SymEvent::Kind::call, target, 0});
                state.ip = next;
                continue;
            }
            if (instruction->mnemonic == Mnemonic::mov && instruction->operand_count == 2 &&
                operands[0].kind == OperandKind::mem && operands[0].size == 1 &&
                operands[1].kind == OperandKind::imm) {
                if (operands[0].segment != Segment::es) {
                    state.events.push_back(SymEvent{SymEvent::Kind::set, operands[0].disp,
                                                    operands[1].imm & 0xff});
                }
                state.ip = next;
                continue;
            }
            if (instruction->mnemonic == Mnemonic::mov && instruction->operand_count == 2 &&
                operands[0].kind == OperandKind::reg) {
                set_register_value(state.registers, operands[0].reg, value(1));
                state.ip = next;
                continue;
            }
            for (unsigned index = 0; index < 8; ++index) {
                if ((instruction->written_mask & (1U << index)) != 0) {
                    state.registers[index].reset();
                }
            }
            if (!instruction->keep_flags) {
                state.flags.reset();
            }
            state.ip = next;
        }
        if (stack.size() > 65536 || outcomes.size() > 4096) {
            throw core::FormatError("Symbolic collision walk exceeded its bounded path count");
        }
    }
    return outcomes;
}

WallClass classify_wall(const std::set<SymOutcome>& input) {
    std::set<SymOutcome> filtered;
    for (const auto& outcome : input) {
        if (outcome.terminal == SymTerminal::hit || outcome.terminal == SymTerminal::miss) {
            filtered.insert(outcome);
        }
    }
    const auto& outcomes = filtered.empty() ? input : filtered;
    std::size_t hits = 0;
    bool calls = false;
    bool sets = false;
    for (const auto& outcome : outcomes) {
        hits += outcome.terminal == SymTerminal::hit ? 1U : 0U;
        for (const auto& event : outcome.events) {
            calls = calls || event.kind == SymEvent::Kind::call;
            sets = sets || event.kind == SymEvent::Kind::set;
        }
    }
    const bool all_hit = hits == outcomes.size();
    if (sets && hits != 0) return WallClass::flipper;
    if (calls) return all_hit ? WallClass::active : WallClass::active_conditional;
    if (all_hit) return WallClass::wall;
    if (hits != 0) return WallClass::wall_conditional;
    return WallClass::empty;
}

OcclusionClass classify_occlusion(const std::set<SymOutcome>& input) {
    std::set<SymOutcome> outcomes;
    for (const auto& outcome : input) {
        if (outcome.terminal == SymTerminal::next || outcome.terminal == SymTerminal::over) {
            outcomes.insert(outcome);
        }
    }
    bool calls_present = false;
    for (const auto& outcome : outcomes) {
        if (outcome.terminal == SymTerminal::over) return OcclusionClass::occludes;
        for (const auto& event : outcome.events) {
            calls_present = calls_present || event.kind == SymEvent::Kind::call;
        }
    }
    if (!calls_present) return OcclusionClass::front;
    for (const auto& outcome : outcomes) {
        const bool has_call = std::any_of(outcome.events.begin(), outcome.events.end(), [](const SymEvent& event) {
            return event.kind == SymEvent::Kind::call;
        });
        if (!has_call) return OcclusionClass::sensor_conditional;
    }
    return OcclusionClass::sensor;
}

std::array<WallClass, 256> wall_lut(const CodeView& code, const std::uint32_t start,
                                    const std::uint32_t hit, const std::uint32_t miss,
                                    const KnownMemory& known) {
    std::array<WallClass, 256> result{};
    const std::map<std::uint32_t, SymTerminal> terminals{{hit, SymTerminal::hit},
                                                         {miss, SymTerminal::miss}};
    for (unsigned value = 0; value < 256; ++value) {
        result[value] = classify_wall(symbolic_run(code, start, static_cast<std::uint8_t>(value), known, terminals));
    }
    return result;
}

std::array<OcclusionClass, 256> occlusion_lut(const CodeView& code, const std::uint32_t start,
                                              const std::uint32_t next, const std::uint32_t store,
                                              const KnownMemory& known) {
    std::array<OcclusionClass, 256> result{};
    std::map<std::uint32_t, SymTerminal> terminals{{next, SymTerminal::next}};
    if (store != no_offset) terminals.emplace(store, SymTerminal::over);
    for (unsigned value = 0; value < 256; ++value) {
        result[value] = classify_occlusion(
            symbolic_run(code, start, static_cast<std::uint8_t>(value), known, terminals));
    }
    return result;
}

struct BallVariableMetadata {
    std::uint16_t x = 0;
    std::uint16_t y = 0;
    std::uint16_t vx = 0;
    std::uint16_t vy = 0;
    std::uint16_t active = 0;
};

struct WallMetadata {
    std::uint16_t start_ip = 0;
    std::uint16_t sample_ip = 0;
    std::uint16_t hit_ip = 0;
    std::uint16_t miss_ip = 0;
    std::uint16_t ring_table = 0;
    std::uint16_t level_variable = 0;
    std::uint16_t ball_x_variable = 0;
    std::uint16_t ball_y_variable = 0;
    std::uint16_t segment_variable = 0;
};

struct OcclusionMetadata {
    std::uint16_t start_ip = 0;
    std::uint16_t pixel_load_ip = 0;
    std::uint16_t next_pixel_ip = 0;
    std::uint16_t store_ip = no_offset;
    std::uint16_t level_variable = 0;
    std::uint16_t sprite = 0;
    std::uint16_t sprite_table = no_offset;
    std::uint16_t sprite_copy = 0;
    std::uint16_t sprite_bytes = 0;
};

struct FlipperMetadata {
    std::uint16_t draw_ip = 0;
    std::uint16_t pointer_table = 0;
    std::uint16_t segment_variable = 0;
    std::uint8_t half = 0;
    std::uint8_t group = 0;
};

struct GroupMetadata {
    bool left = true;
    std::uint16_t angle_variable = 0;
    std::uint16_t drawn_variable = 0;
    std::uint16_t moving_variable = 0;
    std::uint16_t rest_ip = 0;
};

struct TableMetadata {
    int table = 0;
    std::uint16_t code_segment = 0;
    std::uint16_t data_segment = 0;
    core::PlayfieldSegments playfield_segments{};
    std::uint16_t top_segment_variable = 0;
    std::uint16_t bottom_segment_variable = 0;
    std::size_t substitution_count = 0;

    std::uint16_t params_ip = 0;
    std::uint16_t params_ds = 0;
    std::uint16_t integration_ip = 0;
    std::uint16_t y_reset_ip = 0;
    std::uint16_t collision_limit_ip = 0;
    std::uint16_t gravity_ip = 0;
    std::uint16_t gravity_end_ip = no_offset;
    std::uint16_t gravity_decay_ip = no_offset;
    std::uint16_t flipper_contact_ip = 0;
    std::uint16_t kicker_path_ip = 0;
    std::uint16_t kicker_hit_ip = 0;
    std::uint16_t flipper_side_ip = 0;
    std::uint16_t vy_zero_side_ip = 0;
    std::uint16_t vy_zero_top_ip = 0;
    std::uint16_t top_kick_right_ip = 0;
    std::uint16_t top_kick_left_ip = 0;
    std::uint16_t flipper_side_gate_ip = no_offset;
    std::uint16_t flipper_top_gate_ip = no_offset;
    std::uint16_t nudge_impulse_ip = 0;
    std::uint16_t flipper_erase_ip = 0;
    std::uint16_t plunger_ip = no_offset;
    std::uint16_t launch_ip = no_offset;
    std::uint16_t lane_ip = no_offset;
    std::uint16_t serve_ip = no_offset;
    std::uint16_t drain_ip = 0;
    std::uint16_t drain_loop_ip = no_offset;
    std::uint16_t drain_serve_check_ip = no_offset;
    std::uint16_t drain_transfer_ip = no_offset;
    std::uint16_t drain_transfer_clear_ip = no_offset;
    std::uint16_t drain_inactive_clear_ip = no_offset;
    std::uint16_t kicker_layer_gate_ip = no_offset;
    std::uint16_t kicker_constant_store_ip = no_offset;
    std::uint16_t nudge_ip = 0;
    std::uint16_t nudge_lane_ip = no_offset;
    std::uint16_t tilt_ip = 0;
    std::uint16_t ball_ball_ip = 0;

    BallVariableMetadata ball_variables;
    WallMetadata wall;
    OcclusionMetadata occlusion;
    std::uint16_t normal_ip = 0;
    std::uint16_t normal_ds = 0;
    std::uint16_t pushout_ip = 0;
    std::uint16_t pushout_ds = 0;
    std::vector<FlipperMetadata> flippers;
    std::vector<GroupMetadata> groups;
    std::vector<std::uint16_t> wall_thresholds;
    std::vector<std::uint16_t> occlusion_thresholds;
    bool serve_layer_explicit = false;

    std::vector<std::string> required_unvalidated_features;
    std::vector<PhysicsDataLimitation> common_unavailable;
};

const std::array<TableMetadata, 13>& all_table_metadata() {
    static const auto tables = [] {
        std::array<TableMetadata, 13> result{};
        {
            auto& m = result[0];
            m.table = 1;
            m.code_segment = 0x3223;
            m.data_segment = 0x15;
            m.playfield_segments = core::PlayfieldSegments{0x6e3, 0x1683, 0x2623};
            m.top_segment_variable = 0x6c10;
            m.bottom_segment_variable = 0x6c12;
            m.substitution_count = 2;
            m.params_ip = 0x146c;
            m.params_ds = 0x6781;
            m.integration_ip = 0x175b;
            m.y_reset_ip = 0x1813;
            m.collision_limit_ip = 0x1826;
            m.gravity_ip = 0x11ae;
            m.gravity_end_ip = 0x122b;
            m.gravity_decay_ip = 0x06e2;
            m.flipper_contact_ip = 0x1876;
            m.kicker_path_ip = 0x18a1;
            m.kicker_hit_ip = 0x19c1;
            m.flipper_side_ip = 0x1afb;
            m.vy_zero_side_ip = 0x1b2c;
            m.vy_zero_top_ip = 0x1b6e;
            m.top_kick_right_ip = 0x1b82;
            m.top_kick_left_ip = 0x1ba7;
            m.flipper_side_gate_ip = no_offset;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1d06;
            m.flipper_erase_ip = 0x3d3b;
            m.plunger_ip = 0xb5b;
            m.lane_ip = 0xaab;
            m.serve_ip = 0xa77;
            m.drain_ip = 0xa3e;
            m.drain_loop_ip = 0xa31;
            m.drain_serve_check_ip = 0xa72;
            m.nudge_ip = 0xe32;
            m.nudge_lane_ip = 0xe1c;
            m.tilt_ip = 0xe64;
            m.ball_ball_ip = 0x1dc3;
            m.normal_ip = 0x1bcc;
            m.normal_ds = 0x589c;
            m.pushout_ip = 0x1b4a;
            m.pushout_ds = 0x5964;
            m.ball_variables = {0x6a46, 0x6a52, 0x6a00, 0x6a0c, 0x6a3a};
            m.wall = {0x184a, 0x1863, 0x18ab, 0x18bf, 0x6c6c, 0x6772, 0x6a46, 0x6a52, 0x6c10};
            m.occlusion = {0x167d, 0x16cb, 0x16f2, 0x16f0, 0x677e, 0x6b36, no_offset, 0x6a5e, 0xd6};
            m.flippers = {{0x3d56, 0x5ae1, 0x6c12, 1, 0}, {0x3df4, 0x5af7, 0x6c12, 1, 1}};
            m.groups = {{true, 0x6cd2, 0x6cd6, 0x676f, 0x3cf5}, {false, 0x6cd4, 0x6cd8, 0x6770, 0x3d8d}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {};
            m.common_unavailable = {};
        }
        {
            auto& m = result[1];
            m.table = 2;
            m.code_segment = 0x3310;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x664, 0x1604, 0x25a4};
            m.top_segment_variable = 0x6496;
            m.bottom_segment_variable = 0x6498;
            m.substitution_count = 2;
            m.params_ip = 0x15df;
            m.params_ds = 0x5577;
            m.integration_ip = 0x18c9;
            m.y_reset_ip = 0x1981;
            m.collision_limit_ip = 0x1994;
            m.gravity_ip = 0x132a;
            m.gravity_end_ip = 0x13a3;
            m.flipper_contact_ip = 0x19e4;
            m.kicker_path_ip = 0x1a0f;
            m.kicker_hit_ip = 0x1b47;
            m.flipper_side_ip = 0x1c9a;
            m.vy_zero_side_ip = 0x1ccb;
            m.vy_zero_top_ip = 0x1d0d;
            m.top_kick_right_ip = 0x1d21;
            m.top_kick_left_ip = 0x1d46;
            m.flipper_side_gate_ip = no_offset;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1ea5;
            m.flipper_erase_ip = 0x3de3;
            m.plunger_ip = 0xc5a;
            m.lane_ip = 0xbbb;
            m.serve_ip = 0xad8;
            m.drain_ip = 0xa4e;
            m.drain_loop_ip = 0xa41;
            m.drain_serve_check_ip = 0xad3;
            m.drain_transfer_ip = 0xa63;
            m.drain_transfer_clear_ip = 0xaa3;
            m.drain_inactive_clear_ip = 0xac5;
            m.kicker_layer_gate_ip = 0x1b47;
            m.kicker_constant_store_ip = 0x1bd3;
            m.nudge_ip = 0xf16;
            m.nudge_lane_ip = 0xf00;
            m.tilt_ip = 0xf48;
            m.ball_ball_ip = 0x1f62;
            m.normal_ip = 0x1d6b;
            m.normal_ds = 0x5072;
            m.pushout_ip = 0x1ce9;
            m.pushout_ds = 0x513a;
            m.ball_variables = {0x62cc, 0x62d8, 0x6286, 0x6292, 0x62c0};
            m.wall = {0x19b8, 0x19d1, 0x1a31, 0x1a45, 0x64f2, 0x5568, 0x62cc, 0x62d8, 0x6496};
            m.occlusion = {0x17ed, 0x183b, 0x1860, 0x185e, 0x5574, 0x63bc, no_offset, 0x62e4, 0xd6};
            m.flippers = {{0x3dfe, 0x57f6, 0x6498, 1, 0}, {0x3e9c, 0x580c, 0x6498, 1, 1}};
            m.groups = {{true, 0x6558, 0x655c, 0x5566, 0x3d9d}, {false, 0x655a, 0x655e, 0x5567, 0x3e35}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = true;
            // The bounded EP2 physics paths below are sandbox_validated. Sensor
            // sprite masking and every table rule remain explicitly outside it.
            m.required_unvalidated_features = {"sensors.sprite_mask", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[2];
            m.table = 3;
            m.code_segment = 0x30e2;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x5ef, 0x158f, 0x252f};
            m.top_segment_variable = 0x5d17;
            m.bottom_segment_variable = 0x5d19;
            m.substitution_count = 2;
            m.params_ip = 0x11ef;
            m.params_ds = 0x4de5;
            m.integration_ip = 0x14db;
            m.y_reset_ip = 0x1593;
            m.collision_limit_ip = 0x15a6;
            m.gravity_ip = 0xf44;
            m.flipper_contact_ip = 0x15f6;
            m.kicker_path_ip = 0x1621;
            m.kicker_hit_ip = 0x1753;
            m.flipper_side_ip = 0x187a;
            m.vy_zero_side_ip = 0x18ab;
            m.vy_zero_top_ip = 0x18ed;
            m.top_kick_right_ip = 0x1901;
            m.top_kick_left_ip = 0x1926;
            m.flipper_side_gate_ip = no_offset;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1a8a;
            m.flipper_erase_ip = 0x2f01;
            m.plunger_ip = 0x92d;
            m.lane_ip = 0x88e;
            m.serve_ip = 0x7a9;
            m.drain_ip = 0x770;
            m.drain_loop_ip = 0x763;
            m.drain_serve_check_ip = 0x7a4;
            m.nudge_ip = 0xb88;
            m.nudge_lane_ip = 0xb72;
            m.tilt_ip = 0xbba;
            m.ball_ball_ip = 0x1b47;
            m.normal_ip = 0x194b;
            m.normal_ds = 0x4985;
            m.pushout_ip = 0x18c9;
            m.pushout_ds = 0x4a4d;
            m.ball_variables = {0x5b43, 0x5b4f, 0x5afa, 0x5b06, 0x5b37};
            m.wall = {0x15ca, 0x15e3, 0x162b, 0x163f, 0x5d7a, 0x4dd6, 0x5b43, 0x5b4f, 0x5d17};
            m.occlusion = {0x13fd, 0x144b, 0x1472, 0x1470, 0x4de2, 0x5c33, no_offset, 0x5b5b, 0xd6};
            m.flippers = {{0x2f1c, 0x5064, 0x5d19, 1, 0}, {0x2fba, 0x507a, 0x5d19, 1, 1}};
            m.groups = {{true, 0x5de0, 0x5de4, 0x4dd3, 0x2ebb}, {false, 0x5de2, 0x5de6, 0x4dd4, 0x2f53}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"drain.captive_slot_and_slot_count", "gravity.slot_bonus", "nudge_impulse.skip_slots", "plunger.lane_layer_test", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[3];
            m.table = 4;
            m.code_segment = 0x304f;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x6e2, 0x1682, 0x2622};
            m.top_segment_variable = 0x6c71;
            m.bottom_segment_variable = 0x6c73;
            m.substitution_count = 2;
            m.params_ip = 0x14ca;
            m.params_ds = 0x5974;
            m.integration_ip = 0x17be;
            m.y_reset_ip = 0x1876;
            m.collision_limit_ip = 0x1889;
            m.gravity_ip = 0x120b;
            m.flipper_contact_ip = 0x18d9;
            m.kicker_path_ip = 0x1904;
            m.kicker_hit_ip = 0x1a24;
            m.flipper_side_ip = 0x1bab;
            m.vy_zero_side_ip = 0x1bdc;
            m.vy_zero_top_ip = 0x1c29;
            m.top_kick_right_ip = 0x1c3d;
            m.top_kick_left_ip = 0x1c98;
            m.flipper_side_gate_ip = 0x1b94;
            m.flipper_top_gate_ip = 0x1c17;
            m.nudge_impulse_ip = 0x1e2b;
            m.flipper_erase_ip = 0x37ea;
            m.plunger_ip = 0xc74;
            m.lane_ip = 0xbd2;
            m.serve_ip = 0xae8;
            m.drain_ip = 0xa6f;
            m.drain_loop_ip = 0xa62;
            m.drain_serve_check_ip = 0xae3;
            m.nudge_ip = 0xf4c;
            m.nudge_lane_ip = 0xf36;
            m.tilt_ip = 0xf7e;
            m.ball_ball_ip = 0x1ee8;
            m.normal_ip = 0x1cf1;
            m.normal_ds = 0x5538;
            m.pushout_ip = 0x1bfa;
            m.pushout_ds = 0x5600;
            m.ball_variables = {0x6aa7, 0x6ab3, 0x6a61, 0x6a6d, 0x6a9b};
            m.wall = {0x18ad, 0x18c6, 0x190e, 0x1922, 0x6ccd, 0x5965, 0x6aa7, 0x6ab3, 0x6c71};
            m.occlusion = {0x16dc, 0x172a, 0x1755, 0x1753, 0x5971, 0x6b97, no_offset, 0x6abf, 0xd6};
            m.flippers = {{0x381c, 0x5c49, 0x6c73, 1, 0}, {0x3837, 0x5c75, 0x6c73, 1, 0}, {0x38d1, 0x5c5f, 0x6c73, 1, 1}, {0x3907, 0x5c8b, 0x6c71, 0, 1}};
            m.groups = {{true, 0x6d33, 0x6d37, 0x5963, 0x379e}, {false, 0x6d35, 0x6d39, 0x5964, 0x386a}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"flipper_kick.side_and_top_gates", "flipper_kick.upper_kick", "flipper_kick.upper_kick.rule_timer", "drain.transfer", "drain.clear_layer", "plunger.lane_layer_test", "flippers.shared_angle_groups", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[4];
            m.table = 5;
            m.code_segment = 0x2e2c;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x550, 0x14f0, 0x2490};
            m.top_segment_variable = 0x5321;
            m.bottom_segment_variable = 0x5323;
            m.substitution_count = 2;
            m.params_ip = 0xc53;
            m.params_ds = 0x43f4;
            m.integration_ip = 0x12d4;
            m.y_reset_ip = 0x138c;
            m.collision_limit_ip = 0x139f;
            m.gravity_ip = 0xdea;
            m.flipper_contact_ip = 0x13ef;
            m.kicker_path_ip = 0x141a;
            m.kicker_hit_ip = 0x1524;
            m.flipper_side_ip = 0x1697;
            m.vy_zero_side_ip = 0x16c8;
            m.vy_zero_top_ip = 0x170a;
            m.top_kick_right_ip = 0x171e;
            m.top_kick_left_ip = 0x1743;
            m.flipper_side_gate_ip = no_offset;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x18a2;
            m.flipper_erase_ip = 0x2524;
            m.plunger_ip = 0x8b5;
            m.lane_ip = 0x824;
            m.serve_ip = 0x742;
            m.drain_ip = 0x729;
            m.nudge_ip = 0xab2;
            m.nudge_lane_ip = 0xa9c;
            m.tilt_ip = 0xae4;
            m.ball_ball_ip = 0x195f;
            m.normal_ip = 0x1768;
            m.normal_ds = 0x4012;
            m.pushout_ip = 0x16e6;
            m.pushout_ds = 0x40da;
            m.ball_variables = {0x514d, 0x5159, 0x5104, 0x5110, 0x5141};
            m.wall = {0x13c3, 0x13dc, 0x142a, 0x143e, 0x5385, 0x43e5, 0x514d, 0x5159, 0x5321};
            m.occlusion = {0x1201, 0x124f, 0x126b, 0x1269, 0x43f1, 0x523d, no_offset, 0x5165, 0xd6};
            m.flippers = {{0x253b, 0x466e, 0x5323, 1, 0}, {0x25d1, 0x4684, 0x5323, 1, 1}};
            m.groups = {{true, 0x53eb, 0x53ef, 0x43e2, 0x24de}, {false, 0x53ed, 0x53f1, 0x43e3, 0x256e}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"integration.min_x_set", "serve.vx", "kicker.cooldown_is_sensor_lockout", "kicker.call_path", "plunger.lane_layer_test", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[5];
            m.table = 6;
            m.code_segment = 0x33bb;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x6d6, 0x1676, 0x2616};
            m.top_segment_variable = 0x6b6d;
            m.bottom_segment_variable = 0x6b6f;
            m.substitution_count = 2;
            m.params_ip = 0x1459;
            m.params_ds = 0x5c50;
            m.integration_ip = 0x1738;
            m.y_reset_ip = 0x17f0;
            m.collision_limit_ip = 0x1803;
            m.gravity_ip = 0x121b;
            m.flipper_contact_ip = 0x1853;
            m.kicker_path_ip = 0x187e;
            m.kicker_hit_ip = 0x1982;
            m.flipper_side_ip = 0x1aba;
            m.vy_zero_side_ip = 0x1aeb;
            m.vy_zero_top_ip = 0x1b2d;
            m.top_kick_right_ip = 0x1b41;
            m.top_kick_left_ip = 0x1b66;
            m.flipper_side_gate_ip = no_offset;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1cc5;
            m.flipper_erase_ip = 0x33fd;
            m.plunger_ip = 0xb6e;
            m.lane_ip = 0xadc;
            m.serve_ip = 0x9f8;
            m.drain_ip = 0x9df;
            m.nudge_ip = 0xe65;
            m.nudge_lane_ip = 0xe4f;
            m.tilt_ip = 0xe97;
            m.ball_ball_ip = 0x1d82;
            m.normal_ip = 0x1b8b;
            m.normal_ds = 0x578d;
            m.pushout_ip = 0x1b09;
            m.pushout_ds = 0x5855;
            m.ball_variables = {0x69a3, 0x69af, 0x695a, 0x6966, 0x6997};
            m.wall = {0x1827, 0x1840, 0x1888, 0x189c, 0x6c0c, 0x5c41, 0x69a3, 0x69af, 0x6b6d};
            m.occlusion = {0x1665, 0x16b3, 0x16cf, 0x16cd, 0x5c4d, 0x6a93, no_offset, 0x69bb, 0xd6};
            m.flippers = {{0x3414, 0x5eca, 0x6b6f, 1, 0}, {0x34aa, 0x5ee0, 0x6b6f, 1, 1}};
            m.groups = {{true, 0x6c72, 0x6c76, 0x5c3e, 0x33b7}, {false, 0x6c74, 0x6c78, 0x5c3f, 0x3447}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"gates.lane_exit_one_way", "gates.dynamic_collision_buffer", "serve.vx", "kicker.cooldown_is_sensor_lockout", "kicker.tilt_behavior", "plunger.lane_layer_test", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[6];
            m.table = 7;
            m.code_segment = 0x30c4;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x662, 0x1602, 0x25a2};
            m.top_segment_variable = 0x6475;
            m.bottom_segment_variable = 0x6477;
            m.substitution_count = 0;
            m.params_ip = 0x14bb;
            m.params_ds = 0x5548;
            m.integration_ip = 0x17bd;
            m.y_reset_ip = 0x1875;
            m.collision_limit_ip = 0x1888;
            m.gravity_ip = 0x1101;
            m.gravity_end_ip = 0x117a;
            m.flipper_contact_ip = 0x18d8;
            m.kicker_path_ip = 0x1903;
            m.kicker_hit_ip = 0x1a23;
            m.flipper_side_ip = 0x1bc2;
            m.vy_zero_side_ip = 0x1bf3;
            m.vy_zero_top_ip = 0x1c35;
            m.top_kick_right_ip = 0x1c49;
            m.top_kick_left_ip = 0x1c6e;
            m.flipper_side_gate_ip = no_offset;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1dcd;
            m.flipper_erase_ip = 0x3acc;
            m.plunger_ip = 0xadc;
            m.lane_ip = 0xa3d;
            m.serve_ip = 0xa04;
            m.drain_ip = 0x9cb;
            m.drain_loop_ip = 0x09be;
            m.drain_serve_check_ip = 0x09ff;
            m.nudge_ip = 0xda6;
            m.nudge_lane_ip = 0xd90;
            m.tilt_ip = 0xdd8;
            m.ball_ball_ip = 0x1e8a;
            m.normal_ip = 0x1c93;
            m.normal_ds = 0x5102;
            m.pushout_ip = 0x1c11;
            m.pushout_ds = 0x51ca;
            m.ball_variables = {0x629d, 0x62a9, 0x6257, 0x6263, 0x6291};
            m.wall = {0x18ac, 0x18c5, 0x190d, 0x1921, 0x64d1, 0x5539, 0x629d, 0x62a9, 0x6475};
            m.occlusion = {0x16df, 0x172d, 0x1754, 0x1752, 0x5545, 0x638f, no_offset, 0x62b5, 0xd6};
            m.flippers = {{0x3ae7, 0x57c7, 0x6477, 1, 0}, {0x3b85, 0x57dd, 0x6477, 1, 1}};
            m.groups = {{true, 0x6537, 0x653b, 0x5536, 0x3a86}, {false, 0x6539, 0x653d, 0x5537, 0x3b1e}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = true;
            m.required_unvalidated_features = {
                "serve.layer_override", "plunger.lane_layer_test", "plunger.charge_and_release",
                "sensors.always_fires", "classic.main_loop.and.drain_serve",
                "drain.rule_side_effects.50EE_50F0_50F6", "kicker.active_surfaces",
                "flipper_contact.and_kick", "ball_ball", "nudge.and_tilt", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[7];
            m.table = 8;
            m.code_segment = 0x353a;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x73f, 0x16df, 0x267f};
            m.top_segment_variable = 0x723b;
            m.bottom_segment_variable = 0x723d;
            m.substitution_count = 0;
            m.params_ip = 0x1456;
            m.params_ds = 0x5f53;
            m.integration_ip = 0x175b;
            m.y_reset_ip = 0x1821;
            m.collision_limit_ip = 0x1834;
            m.gravity_ip = 0x1134;
            m.flipper_contact_ip = 0x1880;
            m.kicker_path_ip = 0x18ab;
            m.kicker_hit_ip = 0x19be;
            m.flipper_side_ip = 0x1bea;
            m.vy_zero_side_ip = 0x1c1b;
            m.vy_zero_top_ip = 0x1c68;
            m.top_kick_right_ip = 0x1c7c;
            m.top_kick_left_ip = 0x1cd7;
            m.flipper_side_gate_ip = 0x1bd3;
            m.flipper_top_gate_ip = 0x1c56;
            m.nudge_impulse_ip = 0x1e6a;
            m.flipper_erase_ip = 0x3b15;
            m.plunger_ip = no_offset;
            m.launch_ip = 0x0b62;
            m.lane_ip = no_offset;
            m.serve_ip = no_offset;
            m.drain_ip = 0xa3a;
            m.nudge_ip = 0xe61;
            m.nudge_lane_ip = no_offset;
            m.tilt_ip = 0xe93;
            m.ball_ball_ip = 0x1f27;
            m.normal_ip = 0x1d30;
            m.normal_ds = 0x5af0;
            m.pushout_ip = 0x1c39;
            m.pushout_ds = 0x5bb8;
            m.ball_variables = {0x6d00, 0x6d0c, 0x6cba, 0x6cc6, 0x6cf4};
            m.wall = {0x1858, 0x1872, 0x18b5, 0x18c9, 0x7297, 0x5f44, 0x6d00, 0x6d0c, 0x723b};
            m.occlusion = {0x1679, 0x16cb, 0x16f2, 0x16f0, 0x5f50, 0x6dfc, 0x6df0, 0x6d18, 0xd6};
            m.flippers = {{0x3b30, 0x622a, 0x723d, 1, 0}, {0x3bce, 0x6240, 0x723d, 1, 1}};
            m.groups = {{true, 0x72fd, 0x7301, 0x5f42, 0x3ac9}, {false, 0x72ff, 0x7303, 0x5f43, 0x3b67}};
            m.wall_thresholds = {0x4a7};
            m.occlusion_thresholds = {0x4a6, 0x4a9};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"plunger.launch_flag", "plunger.no_lane", "serve.absent", "drain.slot_order_and_effects", "drain.no_automatic_serve", "nudge.no_lane_and_active_slot_gate", "integration.max_x", "wall.dynamic_thresholds", "occlusion.dynamic_thresholds", "kicker.kick_override", "main_loop.magnet", "main_loop.transport", "main_loop.toy_shapes", "ball.dynamic_sprite_table", "flipper_kick.side_and_top_gates", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {{"plunger.charge", "EP8 uses a launch-flag block rather than the common charge routine"}, {"plunger.lane", "EP8 has no plunger lane guard"}, {"plunger.launch", "the EP8 launch block is identified but its release and rule effects are not decoded"}, {"serve", "EP8 has no common post-drain serve routine"}, {"nudge.lane", "EP8 nudge has no lane test"}};
        }
        {
            auto& m = result[8];
            m.table = 9;
            m.code_segment = 0x309a;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x52a, 0x14ca, 0x246a};
            m.top_segment_variable = 0x50f4;
            m.bottom_segment_variable = 0x50f6;
            m.substitution_count = 2;
            m.params_ip = 0x15dc;
            m.params_ds = 0x41a3;
            m.integration_ip = 0x18ca;
            m.y_reset_ip = 0x1982;
            m.collision_limit_ip = 0x1995;
            m.gravity_ip = 0x1327;
            m.gravity_decay_ip = 0x0545;
            m.flipper_contact_ip = 0x19e5;
            m.kicker_path_ip = 0x1a10;
            m.kicker_hit_ip = 0x1b30;
            m.flipper_side_ip = 0x1c57;
            m.vy_zero_side_ip = 0x1c88;
            m.vy_zero_top_ip = 0x1ccd;
            m.top_kick_right_ip = 0x1ce1;
            m.top_kick_left_ip = 0x1d06;
            m.flipper_side_gate_ip = 0x1c40;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1e65;
            m.flipper_erase_ip = 0x3588;
            m.plunger_ip = 0xd16;
            m.lane_ip = 0xc74;
            m.serve_ip = 0xb8a;
            m.drain_ip = 0xb65;
            m.nudge_ip = 0xff7;
            m.nudge_lane_ip = 0xfe1;
            m.tilt_ip = 0x1029;
            m.ball_ball_ip = 0x1f22;
            m.normal_ip = 0x1d2b;
            m.normal_ds = 0x3c6b;
            m.pushout_ip = 0x1ca6;
            m.pushout_ds = 0x3d33;
            m.ball_variables = {0x4efa, 0x4f06, 0x4eb4, 0x4ec0, 0x4eee};
            m.wall = {0x19b9, 0x19d2, 0x1a1a, 0x1a2e, 0x5150, 0x4194, 0x4efa, 0x4f06, 0x50f4};
            m.occlusion = {0x17f3, 0x1841, 0x1861, 0x185f, 0x41a0, 0x5002, no_offset, 0x4f12, 0xd6};
            m.flippers = {{0x35a3, 0x4424, 0x50f6, 1, 0}, {0x3641, 0x443a, 0x50f6, 1, 1}};
            m.groups = {{true, 0x51b6, 0x51ba, 0x4192, 0x353c}, {false, 0x51b8, 0x51bc, 0x4193, 0x35da}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"gates.lane_exit_one_way", "gates.lane_diverter_timer", "gates.dynamic_collision_buffer", "gravity.slots", "gravity.extra_decay", "gravity.multiple_terms", "sensors.lockout_per_ball", "flipper_kick.side_gate", "kicker.cooldown_before_tilt", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[9];
            m.table = 10;
            m.code_segment = 0x31a4;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x49a, 0x143a, 0x23da};
            m.top_segment_variable = 0x47e7;
            m.bottom_segment_variable = 0x47e9;
            m.substitution_count = 2;
            m.params_ip = 0x140a;
            m.params_ds = 0x38a0;
            m.integration_ip = 0x16f8;
            m.y_reset_ip = 0x17b0;
            m.collision_limit_ip = 0x17c3;
            m.gravity_ip = 0x1159;
            m.gravity_decay_ip = 0x0566;
            m.flipper_contact_ip = 0x1813;
            m.kicker_path_ip = 0x183e;
            m.kicker_hit_ip = 0x195e;
            m.flipper_side_ip = 0x1aef;
            m.vy_zero_side_ip = 0x1b20;
            m.vy_zero_top_ip = 0x1b65;
            m.top_kick_right_ip = 0x1b79;
            m.top_kick_left_ip = 0x1b9e;
            m.flipper_side_gate_ip = 0x1ad8;
            m.flipper_top_gate_ip = no_offset;
            m.nudge_impulse_ip = 0x1cfd;
            m.flipper_erase_ip = 0x37e7;
            m.plunger_ip = 0xb92;
            m.lane_ip = 0xaf0;
            m.serve_ip = 0xa06;
            m.drain_ip = 0x98b;
            m.nudge_ip = 0xe48;
            m.nudge_lane_ip = 0xe32;
            m.tilt_ip = 0xe7a;
            m.ball_ball_ip = 0x1dba;
            m.normal_ip = 0x1bc3;
            m.normal_ds = 0x3390;
            m.pushout_ip = 0x1b3e;
            m.pushout_ds = 0x3458;
            m.ball_variables = {0x461d, 0x4629, 0x45d7, 0x45e3, 0x4611};
            m.wall = {0x17e7, 0x1800, 0x1848, 0x185c, 0x4843, 0x3891, 0x461d, 0x4629, 0x47e7};
            m.occlusion = {0x1621, 0x166f, 0x168f, 0x168d, 0x389d, 0x470d, no_offset, 0x4635, 0xd6};
            m.flippers = {{0x3802, 0x3b1f, 0x47e9, 1, 0}, {0x38a0, 0x3b35, 0x47e9, 1, 1}};
            m.groups = {{true, 0x48a9, 0x48ad, 0x388f, 0x379b}, {false, 0x48ab, 0x48af, 0x3890, 0x3839}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"sensors.lockout_per_ball", "gravity.slots", "gravity.extra_decay", "flipper_kick.side_gate", "kicker.cooldown_before_tilt", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[10];
            m.table = 11;
            m.code_segment = 0x2d1d;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x4e7, 0x1487, 0x2427};
            m.top_segment_variable = 0x4cc0;
            m.bottom_segment_variable = 0x4cc2;
            m.substitution_count = 2;
            m.params_ip = 0x1478;
            m.params_ds = 0x376b;
            m.integration_ip = 0x1769;
            m.y_reset_ip = 0x1821;
            m.collision_limit_ip = 0x1834;
            m.gravity_ip = 0x11c7;
            m.gravity_decay_ip = 0x0540;
            m.flipper_contact_ip = 0x1884;
            m.kicker_path_ip = 0x18af;
            m.kicker_hit_ip = 0x19cf;
            m.flipper_side_ip = 0x1aee;
            m.vy_zero_side_ip = 0x1b1f;
            m.vy_zero_top_ip = 0x1b6c;
            m.top_kick_right_ip = 0x1b80;
            m.top_kick_left_ip = 0x1bd3;
            m.flipper_side_gate_ip = 0x1ad7;
            m.flipper_top_gate_ip = 0x1b5a;
            m.nudge_impulse_ip = 0x1d66;
            m.flipper_erase_ip = 0x37d8;
            m.plunger_ip = 0xba7;
            m.lane_ip = 0xb05;
            m.serve_ip = 0xa1b;
            m.drain_ip = 0x9d9;
            m.nudge_ip = 0xea5;
            m.nudge_lane_ip = 0xe8f;
            m.tilt_ip = 0xed7;
            m.ball_ball_ip = 0x1e23;
            m.normal_ip = 0x1c2c;
            m.normal_ds = 0x32dd;
            m.pushout_ip = 0x1b3d;
            m.pushout_ds = 0x33a5;
            m.ball_variables = {0x4adc, 0x4ae8, 0x4a96, 0x4aa2, 0x4ad0};
            m.wall = {0x1858, 0x1871, 0x18b9, 0x18cd, 0x4d1c, 0x375c, 0x4adc, 0x4ae8, 0x4cc0};
            m.occlusion = {0x1692, 0x16e0, 0x1700, 0x16fe, 0x3768, 0x4bd9, no_offset, 0x4af4, 0xd6};
            m.flippers = {{0x37f8, 0x3a42, 0x4cc2, 1, 0}, {0x38a0, 0x3a58, 0x4cc2, 1, 1}};
            m.groups = {{true, 0x4d82, 0x4d86, 0x375a, 0x378c}, {false, 0x4d84, 0x4d88, 0x375b, 0x3834}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"sensors.lockout_per_ball", "gravity.slots", "gravity.extra_decay", "flipper_kick.side_and_top_gates", "flipper_kick.upper_kick", "flipper_kick.upper_kick.unreachable", "flippers.second_row_outlines", "kicker.kick_override", "kicker.kick_override.unreachable", "kicker.cooldown_before_tilt", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[11];
            m.table = 12;
            m.code_segment = 0x2e82;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x505, 0x14a5, 0x2445};
            m.top_segment_variable = 0x4ea3;
            m.bottom_segment_variable = 0x4ea5;
            m.substitution_count = 2;
            m.params_ip = 0x1361;
            m.params_ds = 0x372e;
            m.integration_ip = 0x1652;
            m.y_reset_ip = 0x170a;
            m.collision_limit_ip = 0x171d;
            m.gravity_ip = 0x10b0;
            m.gravity_decay_ip = 0x04cc;
            m.flipper_contact_ip = 0x176d;
            m.kicker_path_ip = 0x1798;
            m.kicker_hit_ip = 0x18b8;
            m.flipper_side_ip = 0x19da;
            m.vy_zero_side_ip = 0x1a0b;
            m.vy_zero_top_ip = 0x1a58;
            m.top_kick_right_ip = 0x1a6c;
            m.top_kick_left_ip = 0x1abf;
            m.flipper_side_gate_ip = 0x19c3;
            m.flipper_top_gate_ip = 0x1a46;
            m.nudge_impulse_ip = 0x1c52;
            m.flipper_erase_ip = 0x3806;
            m.plunger_ip = 0xa97;
            m.lane_ip = 0x9f5;
            m.serve_ip = 0x90b;
            m.drain_ip = 0x8c9;
            m.nudge_ip = 0xd8e;
            m.nudge_lane_ip = 0xd78;
            m.tilt_ip = 0xdc0;
            m.ball_ball_ip = 0x1d0f;
            m.normal_ip = 0x1b18;
            m.normal_ds = 0x3259;
            m.pushout_ip = 0x1a29;
            m.pushout_ds = 0x3321;
            m.ball_variables = {0x4cdd, 0x4ce9, 0x4c97, 0x4ca3, 0x4cd1};
            m.wall = {0x1741, 0x175a, 0x17a2, 0x17b6, 0x4eff, 0x371f, 0x4cdd, 0x4ce9, 0x4ea3};
            m.occlusion = {0x157b, 0x15c9, 0x15e9, 0x15e7, 0x372b, 0x4dcb, no_offset, 0x4cf5, 0xd6};
            m.flippers = {{0x3826, 0x3a05, 0x4ea5, 1, 0}, {0x38ce, 0x3a1b, 0x4ea5, 1, 1}, {0x3912, 0x3a31, 0x4ea3, 0, 1}};
            m.groups = {{true, 0x4f65, 0x4f69, 0x371d, 0x37ba}, {false, 0x4f67, 0x4f6b, 0x371e, 0x3862}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            m.required_unvalidated_features = {"sensors.lockout_per_ball", "gravity.slots", "gravity.extra_decay", "flipper_kick.side_and_top_gates", "flipper_kick.upper_kick", "flipper_kick.upper_kick.reachable", "flippers.second_row_outlines", "flippers.extra_outline", "kicker.kick_override", "kicker.kick_override.unreachable", "kicker.cooldown_before_tilt", "classic.main_loop.and.drain_serve", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        {
            auto& m = result[12];
            m.table = 13;
            m.code_segment = 0x2b43;
            m.data_segment = 0xe;
            m.playfield_segments = core::PlayfieldSegments{0x507, 0x14a7, 0x2447};
            m.top_segment_variable = 0x4ec6;
            m.bottom_segment_variable = 0x4ec8;
            m.substitution_count = 2;
            m.params_ip = 0x1302;
            m.params_ds = 0x3767;
            m.integration_ip = 0x15f3;
            m.y_reset_ip = 0x16ab;
            m.collision_limit_ip = 0x16be;
            m.gravity_ip = 0x1051;
            m.gravity_end_ip = 0x10dd;
            m.gravity_decay_ip = 0x04c9;
            m.flipper_contact_ip = 0x170e;
            m.kicker_path_ip = 0x1739;
            m.kicker_hit_ip = 0x1859;
            m.flipper_side_ip = 0x1986;
            m.vy_zero_side_ip = 0x19b7;
            m.vy_zero_top_ip = 0x1a04;
            m.top_kick_right_ip = 0x1a18;
            m.top_kick_left_ip = 0x1a6b;
            m.flipper_side_gate_ip = 0x196f;
            m.flipper_top_gate_ip = 0x19f2;
            m.nudge_impulse_ip = 0x1bfe;
            m.flipper_erase_ip = 0x34d9;
            m.plunger_ip = 0xa69;
            m.lane_ip = 0x9c7;
            m.serve_ip = 0x8dd;
            m.drain_ip = 0x89b;
            m.drain_loop_ip = 0x88e;
            m.drain_serve_check_ip = 0x8d8;
            m.nudge_ip = 0xd2f;
            m.nudge_lane_ip = 0xd19;
            m.tilt_ip = 0xd61;
            m.ball_ball_ip = 0x1cbb;
            m.normal_ip = 0x1ac4;
            m.normal_ds = 0x329d;
            m.pushout_ip = 0x19d5;
            m.pushout_ds = 0x3365;
            m.ball_variables = {0x4d00, 0x4d0c, 0x4cba, 0x4cc6, 0x4cf4};
            m.wall = {0x16e2, 0x16fb, 0x1743, 0x1757, 0x4f22, 0x3758, 0x4d00, 0x4d0c, 0x4ec6};
            m.occlusion = {0x151c, 0x156a, 0x158a, 0x1588, 0x3764, 0x4dee, no_offset, 0x4d18, 0xd6};
            m.flippers = {{0x34f9, 0x3a3e, 0x4ec8, 1, 0}, {0x35a1, 0x3a54, 0x4ec8, 1, 1}};
            m.groups = {{true, 0x4f88, 0x4f8c, 0x3756, 0x348d}, {false, 0x4f8a, 0x4f8e, 0x3757, 0x3535}};
            m.wall_thresholds = {};
            m.occlusion_thresholds = {};
            m.serve_layer_explicit = false;
            // Gravity slots/terms/decay, the charged plunger, standard five-slot
            // drain/serve and two-row outlines are implemented below. Sensor
            // lockout/dispatch/rules and the statically unreachable gate/override
            // branches remain outside this bounded validation scope.
            m.required_unvalidated_features = {"sensors.lockout_per_ball", "flipper_kick.side_and_top_gates", "flipper_kick.upper_kick", "flipper_kick.upper_kick.unreachable", "kicker.kick_override", "kicker.kick_override.unreachable", "kicker.cooldown_before_tilt", "classic.main_loop.other_effects", "sensors.and.table_rules"};
            m.common_unavailable = {};
        }
        return result;
    }();
    return tables;
}

const TableMetadata& metadata_for(const int table) {
    if (table < 1 || table > 13) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    return all_table_metadata()[static_cast<std::size_t>(table - 1)];
}

} // namespace

const char* physics_validation_level_name(const PhysicsValidationLevel level) noexcept {
    switch (level) {
        case PhysicsValidationLevel::ep1_validated: return "ep1_validated";
        case PhysicsValidationLevel::data_only: return "data_only";
        case PhysicsValidationLevel::sandbox_validated: return "sandbox_validated";
    }
    return "unknown";
}

PhysicsCapabilities physics_capabilities_for_table(const int table) {
    const auto& metadata = metadata_for(table);
    PhysicsCapabilities result;
    if (table == 1) {
        result.level = PhysicsValidationLevel::ep1_validated;
        result.validated_table = 1;
    } else if (table == 2 || table == 7 || table == 13) {
        result.level = PhysicsValidationLevel::sandbox_validated;
        result.validated_table = table;
        if (table == 13) {
            result.validated_scope =
                "EP13 limited sandbox: gravity slots 0..2 and auxiliary terms/decay; plunger; "
                "collision y/drain/serve; two-row outlines. Sensors/table rules and unreachable "
                "gates are not validated";
        } else if (table == 7) {
            result.validated_scope = std::string(ep7_flat_wall_scope);
        }
    } else {
        result.level = PhysicsValidationLevel::data_only;
        result.validated_table = 0;
    }
    result.required_unvalidated_features = metadata.required_unvalidated_features;
    result.unavailable_data = metadata.common_unavailable;
    return result;
}

bool PhysicsData::has_loaded_data(const std::string_view field) const noexcept {
    return std::find(loaded_data.begin(), loaded_data.end(), field) != loaded_data.end();
}

void validate_physics_data(const PhysicsData& data) {
    require_data(data.table >= 1 && data.table <= 13, "table number must be in 1..13");
    require_data(data.capabilities.level == PhysicsValidationLevel::ep1_validated ||
                     data.capabilities.level == PhysicsValidationLevel::data_only ||
                     data.capabilities.level == PhysicsValidationLevel::sandbox_validated,
                 "unknown physics validation level");
    require_data(data.capabilities.validated_table >= 0 && data.capabilities.validated_table <= 13,
                 "validated table must be zero or in 1..13");
    require_data(data.capabilities.level != PhysicsValidationLevel::ep1_validated ||
                     (data.table == 1 && data.capabilities.validated_table == 1),
                 "ep1_validated is reserved for validated table 1");
    require_data(data.capabilities.level != PhysicsValidationLevel::sandbox_validated ||
                     data.capabilities.validated_table == data.table,
                 "sandbox_validated capabilities must name the validated table");
    require_data(data.capabilities.level != PhysicsValidationLevel::sandbox_validated ||
                     data.table == 2 || data.table == 7 || data.table == 13,
                 "sandbox_validated execution is limited to EP2 and the bounded EP7/EP13 scopes");
    require_data(data.table != 13 || data.capabilities.level != PhysicsValidationLevel::sandbox_validated ||
                     !data.capabilities.validated_scope.empty(),
                 "EP13 sandbox_validated capabilities must state their limited scope");
    require_data(data.table != 7 || data.capabilities.level != PhysicsValidationLevel::sandbox_validated ||
                     std::string_view(data.capabilities.validated_scope) == ep7_flat_wall_scope,
                 "EP7 sandbox_validated capabilities must state the exact M2f flat-wall scope");
    require_data(data.table != 7 || data.capabilities.level != PhysicsValidationLevel::sandbox_validated ||
                     !data.loaded_data.empty(),
                 "EP7 has no legacy fixture path: explicit loaded-data provenance is required");

    std::set<std::string> loaded;
    for (const auto& field : data.loaded_data) {
        require_data(!field.empty(), "empty loaded-data field name");
        require_data(loaded.insert(field).second, "duplicate loaded-data field: " + field);
    }
    for (const auto& feature : data.capabilities.required_unvalidated_features) {
        require_data(!feature.empty(), "empty required-unvalidated feature name");
    }
    for (const auto& limitation : data.capabilities.unavailable_data) {
        require_data(!limitation.feature.empty() && !limitation.reason.empty(),
                     "unavailable data needs a field and a reason");
        require_data(loaded.find(limitation.feature) == loaded.end(),
                     "field is both loaded and unavailable: " + limitation.feature);
    }

    // Empty loaded_data is the legacy synthetic/EP1 fixture form. Real loads
    // are explicit, so default member values can never make an unread field
    // look available accidentally.
    const bool legacy_fixture = data.loaded_data.empty();
    const auto available = [&](const std::string_view field) {
        return legacy_fixture || data.has_loaded_data(field);
    };

    if (available("playfield")) {
        require_data(data.initial_collision_buffer.size() == physics_playfield_size,
                     "collision buffer must contain 128000 bytes");
        for (const auto& substitution : data.initial_substitutions) {
            require_data(substitution.half <= 1 && substitution.low <= substitution.high,
                         "invalid initial collision substitution");
        }
    }
    if (available("integration")) {
        const auto& integration = data.integration;
        require_data(integration.x_positive_cap >= 0 && integration.x_negative_cap >= 0 &&
                         integration.y_positive_cap >= 0 && integration.y_negative_cap >= 0 &&
                         integration.x_positive_cap <= 32767 && integration.x_negative_cap <= 32767 &&
                         integration.y_positive_cap <= 32767 && integration.y_negative_cap <= 32767,
                     "integration caps are out of range");
        require_data(integration.accumulator_clamp_positive >= 0 &&
                         integration.accumulator_clamp_negative <= 0,
                     "accumulator clamps have invalid signs");
        require_data(!integration.has_maximum_x || integration.maximum_x != 0,
                     "maximum x is present but zero");
    }
    if (available("gravity")) {
        require_data(data.gravity_terms.size() <= 8, "too many gravity terms");
        require_data(data.gravity_slots >= 1 && data.gravity_slots <= physics_ball_slot_count,
                     "gravity slot count is outside 1..5");
        require_data(!data.has_gravity_slot_bonus || data.gravity_slot_bonus_slot < physics_ball_slot_count,
                     "gravity slot bonus index is out of range");
        if (data.capabilities.level == PhysicsValidationLevel::sandbox_validated) {
            for (const auto& term : data.gravity_terms) {
                const auto variable = std::find_if(data.rule_variables.begin(), data.rule_variables.end(),
                                                   [&](const RuleVariableData& candidate) {
                                                       return candidate.address == term.variable;
                                                   });
                require_data(variable != data.rule_variables.end() && variable->size == 2,
                             "sandbox gravity term has no bounded two-byte auxiliary variable");
            }
        }
    }
    if (available("timing")) {
        require_data(data.steps_per_frame >= 1 && data.steps_per_frame <= 16,
                     "steps per frame are outside 1..16");
        require_data(data.pit_step_divisor != 0, "PIT divisor must not be zero");
        require_data(data.frame_rate_numerator != 0 && data.frame_rate_denominator != 0,
                     "invalid integer frame rate");
        if (data.capabilities.level == PhysicsValidationLevel::ep1_validated) {
            require_data(data.steps_per_frame == 3,
                         "the ep1_validated scenario scope requires exactly 3 steps per frame");
        }
    }
    if (available("ball")) {
        require_data(data.ball.width != 0 && data.ball.height != 0 && data.ball.width <= 64 &&
                         data.ball.height <= 64,
                     "ball dimensions are outside the bounded 64x64 limit");
        const std::size_t ball_pixels = static_cast<std::size_t>(data.ball.width) * data.ball.height;
        require_data(data.ball.pixels.size() == ball_pixels,
                     "ball pixel count does not match its dimensions");
    }
    if (available("flippers")) {
        require_data(data.flipper_groups.size() >= 1 && data.flipper_groups.size() <= 16,
                     "flipper group count is outside 1..16");
        require_data(data.flippers.size() >= 1 && data.flippers.size() <= 32,
                     "flipper outline count is outside 1..32");
        std::size_t outline_values = 0;
        for (const auto& group : data.flipper_groups) {
            require_data(group.rest_angle >= 0 && group.rest_angle < 10 && group.initial_angle >= 0 &&
                             group.initial_angle < 10 && group.initial_drawn >= 0 && group.initial_drawn < 10,
                         "flipper angles must be in 0..9");
        }
        for (const auto& flipper : data.flippers) {
            require_data(flipper.group < data.flipper_groups.size(), "flipper group index is out of range");
            require_data(flipper.half <= 1, "flipper outline half must be 0 or 1");
            for (const auto& outline : flipper.outlines) {
                require_data(outline.size() <= 4096, "a flipper outline exceeds 4096 pixels");
                outline_values += outline.size();
                require_data(outline_values <= 1000000, "total flipper outline data is too large");
                if (available("playfield")) {
                    for (const std::uint32_t offset : outline) {
                        require_data(offset < data.initial_collision_buffer.size(),
                                     "flipper outline offset lies outside the collision buffer");
                    }
                }
            }
        }
        const auto valid_group = [&data](const std::size_t index) {
            return index < data.flipper_groups.size();
        };
        require_data(valid_group(data.flipper_map.contact1_moving) &&
                         valid_group(data.flipper_map.contact2_moving) &&
                         valid_group(data.flipper_map.contact1_angle) &&
                         valid_group(data.flipper_map.contact2_angle),
                     "flipper map index is out of range");
    }
    if (available("flipper_kick")) {
        const auto& ranges = data.flipper_kick.ranges;
        require_data(ranges.low <= ranges.side_max && ranges.side_max <= ranges.top_max &&
                         ranges.top_max < physics_probe_count && ranges.side_index < physics_probe_count &&
                         ranges.tip_index < physics_probe_count,
                     "flipper kick ranges are invalid");
    }
    if (available("nudge_impulse")) {
        require_data(data.nudge_impulse.vy_shift < 8, "nudge shift must be in 0..7");
        require_data(data.nudge_impulse.direction_min <= data.nudge_impulse.direction_max,
                     "nudge direction range is invalid");
    }
    if (available("ball_ball")) {
        require_data(data.ball_ball.divisor != 0, "ball-ball divisor must not be zero");
    }
    if (available("ball_slots")) {
        for (const auto& ball : data.initial_balls) {
            require_data(ball.active <= 1 && ball.layer <= 1,
                         "initial ball active/layer values must be in 0..1");
        }
    }
    if (data.capabilities.level != PhysicsValidationLevel::data_only && available("drain")) {
        require_data(data.drain.slots >= 1 && data.drain.slots <= physics_ball_slot_count,
                     "drain slot count is outside 1..5");
        require_data(!data.drain.serve_when_empty_present ||
                         (data.drain.serve_when_empty >= 1 && data.drain.serve_when_empty <= data.drain.slots),
                     "drain serve threshold is outside the slot count");
        if (data.drain.transfer.available) {
            const auto& transfer = data.drain.transfer;
            require_data(transfer.to_slot < data.drain.slots &&
                             transfer.from_slots[0] < data.drain.slots &&
                             transfer.from_slots[1] < data.drain.slots &&
                             transfer.from_slots[0] != transfer.from_slots[1] &&
                             transfer.from_slots[0] != transfer.to_slot &&
                             transfer.from_slots[1] != transfer.to_slot,
                         "drain transfer slot indices are invalid");
            require_data(transfer.source_active_after == 0,
                         "the bounded drain transfer requires an inactive source");
            require_data(!transfer.has_rule_variable || transfer.rule_variable != 0,
                         "drain transfer rule variable address must be nonzero");
        }
    }
    require_data(data.rule_variables.size() <= physics_max_rule_variables,
                 "too many auxiliary rule variables");
    std::set<std::uint16_t> rule_addresses;
    for (const auto& variable : data.rule_variables) {
        require_data(variable.size == 1 || variable.size == 2,
                     "auxiliary rule variable size must be one or two bytes");
        require_data(variable.size != 1 || variable.initial <= 0xffU,
                     "one-byte auxiliary rule variable initial value is out of range");
        require_data(rule_addresses.insert(variable.address).second,
                     "duplicate auxiliary rule variable address");
    }
    require_data(data.kicker_path.windows.size() <= 8, "too many kicker windows");
    if (available("wall_luts")) {
        for (const auto& level : data.wall_classes) {
            for (const auto value : level) {
                require_data(static_cast<std::uint8_t>(value) <= static_cast<std::uint8_t>(WallClass::flipper),
                             "invalid wall class");
            }
        }
    }
    if (available("occlusion_luts")) {
        for (const auto& level : data.occlusion_classes) {
            for (const auto value : level) {
                require_data(static_cast<std::uint8_t>(value) <=
                                 static_cast<std::uint8_t>(OcclusionClass::sensor_conditional),
                             "invalid occlusion class");
            }
        }
    }
    if (available("plunger.charge")) {
        require_data(data.plunger.charge_available && data.plunger.kind == PlungerKind::charge &&
                         data.plunger.step != 0 && data.plunger.maximum != 0,
                     "charged plunger data is incomplete");
    }
    if (available("plunger.lane")) {
        require_data(data.plunger.lane_available &&
                         (legacy_fixture || data.plunger.lane_layer_test_known),
                     "plunger lane data or layer-test provenance is incomplete");
    }
    if (available("serve")) {
        require_data(data.serve.available, "serve data is marked unavailable");
    }
    if (data.serve.has_layer_override) {
        require_data(data.serve.layer <= 1, "serve layer override must be 0 or 1");
    }
    if (available("nudge.lane")) {
        require_data(data.nudge.lane_available, "nudge lane data is marked unavailable");
    }

    // Explicit zero/availability checks prevent an unsupported variation from
    // silently retaining the legacy EP1 default member values.
    if (!data.plunger.charge_available) {
        require_data(data.plunger.step == 0 && data.plunger.maximum == 0 &&
                         data.plunger.charge_variable == 0,
                     "unavailable plunger charge retained nonzero defaults");
    }
    if (!data.plunger.lane_available) {
        require_data(data.plunger.lane_minimum_x == 0 && data.plunger.lane_minimum_y == 0,
                     "unavailable plunger lane retained nonzero defaults");
    }
    if (!data.serve.available) {
        require_data(data.serve.x == 0 && data.serve.y == 0 && data.serve.vx == 0 && data.serve.vy == 0 &&
                         data.serve.delay == 0 && data.serve.delay_variable == 0 &&
                         data.serve.active_variable == 0 && !data.serve.has_layer_override,
                     "unavailable serve data retained EP1 defaults");
    }
    if (!data.nudge.lane_available) {
        require_data(data.nudge.lane_minimum_x == 0 && data.nudge.lane_maximum_y == 0,
                     "unavailable nudge lane retained EP1 defaults");
    }

    if (data.capabilities.level == PhysicsValidationLevel::ep1_validated && !legacy_fixture) {
        static constexpr std::array<std::string_view, 24> required{
            "playfield", "probe_ring", "normals", "pushout", "parameters", "integration",
            "gravity", "timing", "wall_luts", "occlusion_luts", "flippers", "flipper_contact",
            "flipper_kick", "nudge_impulse", "kicker", "ball", "ball_slots", "plunger.charge",
            "plunger.lane", "serve", "drain", "nudge", "nudge.lane", "ball_ball"};
        for (const auto field : required) {
            require_data(data.has_loaded_data(field),
                         "ep1_validated data is missing required field: " + std::string(field));
        }
        require_data(data.has_loaded_data("provenance"), "ep1_validated data has no provenance");
        require_data(data.capabilities.unavailable_data.empty(),
                     "ep1_validated data cannot have unavailable required fields");
    }
    if (data.capabilities.level == PhysicsValidationLevel::sandbox_validated && !legacy_fixture) {
        static constexpr std::array<std::string_view, 27> common{
            "playfield", "probe_ring", "normals", "pushout", "parameters", "integration",
            "gravity", "timing", "wall_luts", "occlusion_luts", "flippers", "flipper_contact",
            "flipper_kick", "nudge_impulse", "kicker", "ball", "ball_slots", "plunger.charge",
            "plunger.lane", "plunger.lane_layer_test", "serve", "drain", "drain.slots",
            "drain.serve_when_empty", "nudge", "nudge.lane", "ball_ball"};
        for (const auto field : common) {
            require_data(data.has_loaded_data(field),
                         "sandbox_validated data is missing required field: " + std::string(field));
        }
        if (data.table == 2) {
            static constexpr std::array<std::string_view, 5> ep2{
                "serve.layer", "drain.transfer", "drain.rule_variables", "kicker.requires_layer0",
                "kicker.kick_constant_when_y_at_least"};
            for (const auto field : ep2) {
                require_data(data.has_loaded_data(field),
                             "EP2 sandbox data is missing required field: " + std::string(field));
            }
            require_data(data.drain.transfer.available && data.kicker_path.available &&
                             data.serve.has_layer_override,
                         "EP2 sandbox table-specific paths are incomplete");
            require_data(!data.drain.transfer.has_rule_variable || !data.rule_variables.empty(),
                         "EP2 drain rule variable has no bounded auxiliary storage");
        } else if (data.table == 13) {
            static constexpr std::array<std::string_view, 4> ep13{
                "gravity.slots", "gravity.extra_decay", "gravity.rule_variables",
                "flippers.second_row_outlines"};
            for (const auto field : ep13) {
                require_data(data.has_loaded_data(field),
                             "EP13 sandbox data is missing required field: " + std::string(field));
            }
            require_data(data.kicker_path.available && !data.drain.transfer.available,
                         "EP13 bounded kicker/standard-drain paths are incomplete");
        } else if (data.table == 7) {
            static constexpr std::array<std::string_view, 2> ep7{"gravity.slots", "serve.layer"};
            for (const auto field : ep7) {
                require_data(data.has_loaded_data(field),
                             "EP7 sandbox data is missing required field: " + std::string(field));
            }
            require_data(data.gravity_slots == 5 && !data.gravity_extra_decay &&
                             data.gravity_terms.empty() && !data.has_extra_gravity &&
                             !data.has_gravity_slot_bonus && data.rule_variables.empty(),
                         "EP7 M2f requires five decoded gravity slots and no terms/decay/rule variables");
            require_data(data.integration.collision_y_limit == 384 && data.drain_y == 399,
                         "EP7 M2f collision/drain boundaries are not 384/399");
            require_data(data.drain.slots == 5 && data.drain.serve_when_empty_present &&
                             data.drain.serve_when_empty == 5 && !data.drain.transfer.available,
                         "EP7 M2f requires decoded standard drain metadata without transfer");
            require_data(data.serve.has_layer_override && data.serve.layer == 0 &&
                             !data.serve.skip_ball_lost_fade,
                         "EP7 M2f requires the decoded layer-0 serve marker without implicit fade behavior");
            require_data(data.plunger.lane_layer_test_known && data.plunger.lane_layer_test &&
                             data.plunger.step == 12 && data.plunger.maximum == 700 &&
                             data.plunger.add_while_equal,
                         "EP7 M2f plunger metadata does not match the decoded lane/charge signature");
        } else {
            require_data(false, "sandbox_validated table has no reviewed validation branch");
        }
        require_data(data.has_loaded_data("provenance"), "sandbox_validated data has no provenance");
        require_data(data.capabilities.unavailable_data.empty(),
                     "sandbox_validated data cannot have unavailable required fields");
    }

    if (data.capabilities.level == PhysicsValidationLevel::sandbox_validated && data.table == 13) {
        require_data(data.gravity_slots == 3 && data.gravity_extra_decay && data.has_extra_gravity,
                     "EP13 sandbox requires three gravity slots and decoded extra decay");
        require_data(data.integration.collision_y_limit == 381 && data.drain_y == 399,
                     "EP13 sandbox collision/drain boundaries are not 381/399");
        require_data(data.drain.slots == 5 && data.drain.serve_when_empty_present &&
                         data.drain.serve_when_empty == 5 && !data.drain.transfer.available,
                     "EP13 sandbox requires standard five-slot drain/serve without EP2 transfer");
        require_data(data.plunger.step == 20 && data.plunger.maximum == 800 &&
                         !data.plunger.add_while_equal,
                     "EP13 sandbox requires step 20, maximum 800 and the jae comparison");
        if (available("flippers")) {
            for (const auto& flipper : data.flippers) {
                require_data(flipper.has_second_row && flipper.second_row == 320,
                             "EP13 sandbox flipper outline is missing its second row at +320");
            }
        }
    }
}

namespace {

void reset_real_data(PhysicsData& data, const int table) {
    data = PhysicsData{};
    data.table = table;
    data.capabilities = physics_capabilities_for_table(table);
    data.loaded_data.clear();
    data.provenance.clear();
    data.source_sha256.clear();
    data.code_segment = 0;
    data.data_segment = 0;
    data.initial_collision_buffer.clear();
    data.initial_substitutions.clear();
    data.probe_offsets.fill(0);
    data.normals.fill(Int16Pair{});
    data.pushout.fill(Int16Pair{});
    data.parameters.fill(0);

    data.integration.x_positive_cap = 0;
    data.integration.x_negative_cap = 0;
    data.integration.y_positive_cap = 0;
    data.integration.y_negative_cap = 0;
    data.integration.accumulator_clamp_positive = 0;
    data.integration.accumulator_clamp_negative = 0;
    data.integration.minimum_x = 0;
    data.integration.minimum_x_set = 0;
    data.integration.minimum_y = 0;
    data.integration.y_reset = 0;
    data.integration.collision_y_limit = 0;
    data.integration.has_maximum_x = false;
    data.integration.maximum_x = 0;

    data.gravity_cutoff = 0;
    data.gravity_slots = physics_ball_slot_count;
    data.scan_last_row = 0x190;
    data.sensor_lockout_per_ball = false;
    data.has_extra_gravity = false;
    data.extra_gravity_variable = 0;
    data.extra_gravity_initial = 0;
    data.gravity_extra_decay = false;
    data.gravity_terms.clear();
    data.has_gravity_slot_bonus = false;
    data.gravity_slot_bonus_slot = 0;
    data.gravity_slot_bonus = 0;
    data.kicker_cooldown_frames = 0;
    data.kicker_tilt_disables = false;
    data.kicker_cooldown_set_when_tilted = false;
    data.kicker_cooldown_is_sensor_lockout = false;
    data.kicker_cooldown_variable = 0;
    data.kicker_tilt_variable = 0;
    data.kicker_path = KickerPathData{};
    data.kicker_hit = KickerHitData{};
    data.flipper_contact_split_x = 0;
    data.flipper_kick.ranges = FlipperKickData::Ranges{0, 0, 0, 0, 0};
    data.flipper_kick.vy_zero_side = 0;
    data.flipper_kick.vy_zero_top = 0;
    data.flipper_kick.fx.fill(0);
    data.flipper_kick.fy.fill(0);
    data.flipper_kick.has_side_min_y = false;
    data.flipper_kick.side_min_y = 0;
    data.flipper_kick.has_top_min_y = false;
    data.flipper_kick.top_min_y = 0;
    data.flipper_kick.upper_split_x = 0;
    data.flipper_kick.upper_left = {};
    data.flipper_kick.upper_right = {};
    data.nudge_impulse = NudgeImpulseData{0, 0, 0, 0, 0};

    data.flipper_groups.clear();
    data.flippers.clear();
    data.flipper_map = FlipperMap{};
    data.flipper_erase_value = 0;
    data.plunger.step = 0;
    data.plunger.maximum = 0;
    data.plunger.add_while_equal = false;
    data.plunger.lane_minimum_x = 0;
    data.plunger.lane_minimum_y = 0;
    data.plunger.charge_variable = 0;
    data.plunger.kind = PlungerKind::charge;
    data.plunger.charge_available = true;
    data.plunger.lane_available = true;
    data.plunger.lane_layer_test = false;
    data.plunger.lane_layer_test_known = false;
    data.serve.x = 0;
    data.serve.y = 0;
    data.serve.vx = 0;
    data.serve.vy = 0;
    data.serve.delay = 0;
    data.serve.delay_variable = 0;
    data.serve.active_variable = 0;
    data.serve.available = true;
    data.serve.has_layer_override = false;
    data.serve.layer = 0;
    // EP7 serve/fade is outside M2f; do not inherit the generic sandbox default.
    data.serve.skip_ball_lost_fade =
        data.capabilities.level == PhysicsValidationLevel::sandbox_validated && table != 7;
    data.drain_y = 0;
    data.drain = DrainData{};
    data.rule_variables.clear();
    data.nudge.tilt_add = 0;
    data.nudge.frames = 0;
    data.nudge.tilt_threshold = 0;
    data.nudge.lane_minimum_x = 0;
    data.nudge.lane_maximum_y = 0;
    data.nudge.lane_available = true;
    data.ball_ball.divisor = 0;
    data.ball_ball.maximum_dx = 0;
    data.ball_ball.maximum_dy = 0;
    data.ball.width = 0;
    data.ball.height = 0;
    data.ball.transparent = 0;
    data.ball.pixels.clear();
    data.ball.sprite_variable = 0;
    data.ball.has_sprite_table = false;
    data.ball.sprite_table_variable = 0;

    for (auto& level : data.wall_classes) level.fill(WallClass::empty);
    for (auto& level : data.occlusion_classes) level.fill(OcclusionClass::front);
    data.wall_runtime_thresholds.clear();
    data.occlusion_runtime_thresholds.clear();
    data.wall_lut_variants.clear();
    data.initial_balls.fill(InitialBallSlot{});
    data.steps_per_frame = 0;
    data.pit_step_divisor = 0;
    data.frame_rate_numerator = 0;
    data.frame_rate_denominator = 0;
    data.parameter_block_offset = 0;
    data.probe_ring_offset = 0;
    data.normal_table_offset = 0;
    data.pushout_table_offset = 0;
    data.top_segment_variable = 0;
    data.bottom_segment_variable = 0;
    data.ball_sprite_offset = 0;
    data.wall_loop_offset = 0;
    data.occlusion_loop_offset = 0;
    data.pit_step_ip = 0;
    data.plunger_ip = 0;
    data.serve_ip = 0;
    data.drain_ip = 0;
}

std::vector<RuntimeThresholdData> read_runtime_thresholds(
    const ExeReader& reader, const std::vector<std::uint16_t>& variables) {
    std::vector<RuntimeThresholdData> result;
    for (const std::uint16_t variable : variables) {
        RuntimeThresholdData threshold;
        threshold.variable = variable;
        threshold.initial = reader.ds_u8(variable);
        const auto writes = reader.find_code({0xc6, 0x06, variable & 0xff, variable >> 8U, -1});
        for (const std::uint16_t ip : writes) {
            const std::uint8_t value = reader.code_u8(static_cast<std::uint16_t>(ip + 4U));
            if (std::find(threshold.written_values.begin(), threshold.written_values.end(), value) ==
                threshold.written_values.end()) {
                threshold.written_values.push_back(value);
            }
        }
        std::sort(threshold.written_values.begin(), threshold.written_values.end());
        result.push_back(std::move(threshold));
    }
    return result;
}

KnownMemory initial_threshold_memory(const std::vector<RuntimeThresholdData>& thresholds) {
    KnownMemory result;
    for (const auto& threshold : thresholds) {
        result[threshold.variable] = threshold.initial;
    }
    return result;
}

std::uint16_t read_flipper_gate(const ExeReader& reader, const std::uint16_t ip,
                                const std::uint16_t y_variable) {
    for (std::uint32_t offset = 0; offset < 24; ++offset) {
        const std::uint32_t current = static_cast<std::uint32_t>(ip) + offset;
        if (reader.code_u8(current) == 0x81 && reader.code_u8(current + 1U) == 0xbd &&
            reader.code_u16(current + 2U) == y_variable) {
            require_data(reader.code_u8(current + 6U) == 0x72,
                         "flipper gate does not use the expected unsigned branch");
            return reader.code_u16(current + 4U);
        }
    }
    throw core::FormatError("Flipper gate comparison was not found near cs:" + hex_value(ip));
}

// mov bx, [angle]; shl bx, 1; stop a falling ball; inc y; inc or dec x; two table reads
// subtracted from the speeds; sometimes one store to a rule variable.
FlipperKickData::UpperKick read_upper_kick(const ExeReader& reader, const std::uint32_t ip,
                                           const BallVariableMetadata& ball,
                                           const std::vector<FlipperGroupData>& groups) {
    reader.expect_code(ip, {0x8b, 0x1e, -1, -1, 0xd1, 0xe3, 0x83, 0xbd, -1, -1, 0x00, 0x7e, 0x06,
                            0xc7, 0x85, -1, -1, 0x00, 0x00, 0xff, 0x85, -1, -1, 0xff, -1, -1, -1,
                            0x8b, 0x87, -1, -1, 0x29, 0x85, -1, -1, 0x8b, 0x87, -1, -1, 0x29, 0x85, -1, -1});
    require_data(reader.code_u16(ip + 8U) == ball.vy && reader.code_u16(ip + 15U) == ball.vy &&
                     reader.code_u16(ip + 21U) == ball.y && reader.code_u16(ip + 25U) == ball.x &&
                     reader.code_u16(ip + 33U) == ball.vx && reader.code_u16(ip + 41U) == ball.vy,
                 "upper flipper kick does not touch the expected ball variables");
    const std::uint8_t direction = reader.code_u8(ip + 24U);
    require_data(direction == 0x85 || direction == 0x8d, "upper flipper kick does not move the ball sideways");
    FlipperKickData::UpperKick kick;
    kick.available = true;
    kick.dx = direction == 0x85 ? 1 : -1;
    const std::uint16_t angle = reader.code_u16(ip + 2U);
    const auto group = std::find_if(groups.begin(), groups.end(),
                                    [angle](const FlipperGroupData& value) { return value.angle_variable == angle; });
    require_data(group != groups.end(), "upper flipper kick reads an unknown angle");
    kick.group = static_cast<std::size_t>(group - groups.begin());
    for (std::size_t index = 0; index < physics_flipper_angle_count; ++index) {
        const auto offset = static_cast<std::uint32_t>(index * 2U);
        kick.vx[index] = reader.ds_s16(reader.code_u16(ip + 29U) + offset);
        kick.vy[index] = reader.ds_s16(reader.code_u16(ip + 37U) + offset);
    }
    if (reader.code_u8(ip + 43U) == 0xc7 && reader.code_u8(ip + 44U) == 0x06) {
        kick.rule_variable = reader.code_u16(ip + 45U);
        kick.rule_value = reader.code_u16(ip + 47U);
    }
    return kick;
}

std::uint16_t read_pit_divisor(const ExeReader& reader, std::uint16_t& pit_ip) {
    const auto matches = reader.find_code({0xb0, 0x34, 0xe6, 0x43, 0xb8, -1, -1,
                                           0xe6, 0x40, 0x8a, 0xc4, 0xe6, 0x40,
                                           0xe8, -1, -1, 0xeb, 0x32, 0x90});
    require_data(matches.size() == 1, "expected one verified timer PIT setup signature");
    pit_ip = matches.front();
    return reader.code_u16(static_cast<std::uint16_t>(pit_ip + 5U));
}

void decode_real_data(const TableAssets& assets, const TableMetadata& metadata,
                      const ExeReader& reader, PhysicsData& data) {
    if (metadata.launch_ip != no_offset) {
        reader.expect_code(metadata.launch_ip, {0x80, 0x3e, -1, -1, 0x00, 0x75, -1});
        add_provenance(data, "plunger.launch_block.cs", metadata.launch_ip);
        // mov word [variable], value; the block sits between the drain test and the demo's keys.
        const auto stored = [&](const std::uint32_t ip, const std::uint16_t variable) {
            reader.expect_code(ip, {0xc7, 0x06, -1, -1, -1, -1});
            require_data(variable == 0 || reader.code_u16(ip + 2U) == variable,
                         "the launch block writes an unexpected variable");
            return reader.code_u16(ip + 4U);
        };
        const std::uint32_t launch = metadata.launch_ip;
        const auto& balls = metadata.ball_variables;
        data.plunger.launch_hold = stored(launch + 0xa8U, 0);
        data.plunger.launch_vx = static_cast<std::int16_t>(stored(launch + 0xddU, balls.vx));
        data.plunger.launch_vy = static_cast<std::int16_t>(stored(launch + 0xe3U, balls.vy));
        require_data(stored(launch + 0xf1U, balls.active) == 1, "the launch block activates no ball");
        data.plunger.launch_x = static_cast<std::int16_t>(stored(launch + 0xf7U, balls.x));
        data.plunger.launch_y = static_cast<std::int16_t>(stored(launch + 0xfdU, balls.y));
        reader.expect_code(metadata.drain_ip + 0x33U, {0xc6, 0x06, -1, -1, -1});
        data.plunger.launch_delay = reader.code_u8(metadata.drain_ip + 0x37U);
    }
    if (metadata.plunger_ip == no_offset) {
        data.plunger.kind = PlungerKind::launch_flag;
        data.plunger.charge_available = false;
        data.plunger.lane_available = false;
    }
    if (metadata.serve_ip == no_offset) {
        data.serve.available = false;
    }
    if (metadata.nudge_lane_ip == no_offset) {
        data.nudge.lane_available = false;
    }

    require_data(assets.playfield.pixels.size() == physics_playfield_size,
                 "physics requires a 320x400 playfield");
    require_data(assets.playfield.segments.top == metadata.playfield_segments.top &&
                     assets.playfield.segments.bottom == metadata.playfield_segments.bottom &&
                     assets.playfield.segments.after == metadata.playfield_segments.after,
                 "playfield segment chain differs from the verified table metadata");
    data.initial_collision_buffer = assets.playfield.pixels;
    data.top_segment_variable = metadata.top_segment_variable;
    data.bottom_segment_variable = metadata.bottom_segment_variable;

    const auto pointer_matches = reader.find_code({0x9a, -1, -1, -1, -1, 0xa3, -1, -1,
                                                   0x05, 0xa0, 0x0f, 0xa3, -1, -1});
    std::vector<std::uint16_t> matching_pointers;
    for (const std::uint16_t ip : pointer_matches) {
        if (reader.code_u16(static_cast<std::uint16_t>(ip + 6U)) == metadata.top_segment_variable &&
            reader.code_u16(static_cast<std::uint16_t>(ip + 12U)) == metadata.bottom_segment_variable) {
            matching_pointers.push_back(ip);
        }
    }
    require_data(matching_pointers.size() == 1,
                 "expected one playfield segment-pointer signature matching the metadata");
    add_provenance(data, "playfield_pointers.cs", matching_pointers.front());

    const auto substitution_matches = reader.find_code(
        {0xa1, -1, -1, 0x8e, 0xc0, 0xb0, -1, 0xb4, -1, 0xb3, -1,
         0x26, 0x38, 0x05, 0x72, 0x08, 0x26, 0x38, 0x25, 0x77, 0x03, 0x26, 0x88, 0x1d});
    require_data(substitution_matches.size() == metadata.substitution_count,
                 "startup substitution count differs from the verified table metadata");
    for (const std::uint16_t ip : substitution_matches) {
        require_data(ip >= 3, "startup substitution has no preceding instruction");
        InitialSubstitution substitution;
        substitution.code_ip = static_cast<std::uint16_t>(ip - 3U);
        substitution.segment_variable = reader.code_u16(static_cast<std::uint16_t>(ip + 1U));
        substitution.low = reader.code_u8(static_cast<std::uint16_t>(ip + 6U));
        substitution.high = reader.code_u8(static_cast<std::uint16_t>(ip + 8U));
        substitution.replacement = reader.code_u8(static_cast<std::uint16_t>(ip + 10U));
        std::size_t begin = 0;
        if (substitution.segment_variable == metadata.top_segment_variable) {
            substitution.half = 0;
            begin = 0;
        } else if (substitution.segment_variable == metadata.bottom_segment_variable) {
            substitution.half = 1;
            begin = core::MzImage::playfield_half_size;
        } else {
            throw core::FormatError("Startup substitution uses an unknown playfield segment variable");
        }
        for (std::size_t index = 0; index < core::MzImage::playfield_half_size; ++index) {
            auto& pixel = data.initial_collision_buffer[begin + index];
            if (pixel >= substitution.low && pixel <= substitution.high) {
                pixel = substitution.replacement;
            }
        }
        data.initial_substitutions.push_back(substitution);
    }
    mark_loaded(data, "playfield");

    // Ten-word F1 editor parameter block, located by its verified code shape.
    reader.expect_code(metadata.params_ip, {0x83, 0xc7, 0x02, 0x8d, 0x06, -1, -1, 0x3b, 0xf8});
    const std::uint16_t parameter_end = reader.code_u16(static_cast<std::uint16_t>(metadata.params_ip + 5U));
    require_data(parameter_end >= 0x14, "invalid parameter block end");
    const std::uint16_t parameter_block = static_cast<std::uint16_t>(parameter_end - 0x14U);
    require_data(parameter_block == metadata.params_ds,
                 "parameter block address differs from the verified table metadata");
    data.parameter_block_offset = parameter_block;
    for (std::size_t index = 0; index < data.parameters.size(); ++index) {
        data.parameters[index] = reader.ds_s16(static_cast<std::uint16_t>(parameter_block + index * 2U));
    }
    add_provenance(data, "parameters.ds", parameter_block);
    mark_loaded(data, "parameters");

    // Four cap/clamp instruction shapes, in x+, x-, y+, y- order.
    const auto cap_matches = reader.find_code({0xc1, 0xe8, 0x07, 0x3d, -1, 0x00, 0x76, -1,
                                               0xb8, -1, 0x00, 0x81, 0xbd, -1, -1, -1, -1});
    require_data(cap_matches.size() >= 4 && cap_matches[0] == metadata.integration_ip,
                 "integration cap signatures do not match the table metadata");
    std::array<int, 4> caps{};
    std::array<std::uint16_t, 4> accumulator_variables{};
    std::array<std::int16_t, 4> clamps{};
    for (std::size_t index = 0; index < caps.size(); ++index) {
        const std::uint16_t ip = cap_matches[index];
        caps[index] = reader.code_u8(static_cast<std::uint16_t>(ip + 4U));
        require_data(caps[index] == reader.code_u8(static_cast<std::uint16_t>(ip + 9U)),
                     "cap immediate and mov immediate differ");
        accumulator_variables[index] = reader.code_u16(static_cast<std::uint16_t>(ip + 13U));
        clamps[index] = reader.code_s16(static_cast<std::uint16_t>(ip + 15U));
    }
    require_data(accumulator_variables[0] == accumulator_variables[1] &&
                     accumulator_variables[2] == accumulator_variables[3] &&
                     clamps[0] == clamps[2] && clamps[1] == clamps[3],
                 "inconsistent accumulator addresses or clamps");
    data.integration.x_positive_cap = caps[0];
    data.integration.x_negative_cap = caps[1];
    data.integration.y_positive_cap = caps[2];
    data.integration.y_negative_cap = caps[3];
    data.integration.accumulator_clamp_positive = clamps[0];
    data.integration.accumulator_clamp_negative = clamps[1];
    const std::uint16_t accx_variable = accumulator_variables[0];
    const std::uint16_t accy_variable = accumulator_variables[2];

    const auto min_x_matches = reader.find_code({0x83, 0xbd, -1, -1, -1, 0x7d, 0x06,
                                                 0xc7, 0x85, -1, -1, -1, -1});
    require_data(min_x_matches.size() == 1, "expected one signed minimum-x signature");
    const std::uint16_t min_x_ip = min_x_matches.front();
    const std::uint16_t x_variable = reader.code_u16(static_cast<std::uint16_t>(min_x_ip + 2U));
    require_data(x_variable == metadata.ball_variables.x &&
                     reader.code_u16(static_cast<std::uint16_t>(min_x_ip + 9U)) == x_variable,
                 "minimum-x variable does not match the ball array");
    data.integration.minimum_x = reader.code_s8(static_cast<std::uint16_t>(min_x_ip + 4U));
    data.integration.minimum_x_set = reader.code_s16(static_cast<std::uint16_t>(min_x_ip + 11U));

    const auto max_x_matches = reader.find_code({0x81, 0xbd, -1, -1, -1, -1, 0x76, 0x06,
                                                 0xc7, 0x85, -1, -1, -1, -1});
    require_data(max_x_matches.size() <= 1, "ambiguous maximum-x signatures");
    if (!max_x_matches.empty()) {
        const std::uint16_t ip = max_x_matches.front();
        const std::uint16_t maximum = reader.code_u16(static_cast<std::uint16_t>(ip + 4U));
        require_data(reader.code_u16(static_cast<std::uint16_t>(ip + 2U)) == x_variable &&
                         reader.code_u16(static_cast<std::uint16_t>(ip + 10U)) == x_variable &&
                         reader.code_u16(static_cast<std::uint16_t>(ip + 12U)) == maximum,
                     "maximum-x signature has inconsistent variables or immediates");
        data.integration.has_maximum_x = true;
        data.integration.maximum_x = maximum;
        mark_loaded(data, "integration.max_x");
        add_provenance(data, "integration.max_x.cs", ip);
    }

    const std::uint16_t y_reset_ip = metadata.y_reset_ip;
    reader.expect_code(y_reset_ip, {0x83, 0xbd, -1, -1, 0x01, 0x7d, 0x0c, 0xc7, 0x85,
                                    -1, -1, -1, -1, 0xc7, 0x85, -1, -1, 0x00, 0x00});
    const std::uint16_t y_variable = reader.code_u16(static_cast<std::uint16_t>(y_reset_ip + 2U));
    const std::uint16_t vy_variable = reader.code_u16(static_cast<std::uint16_t>(y_reset_ip + 15U));
    require_data(y_variable == metadata.ball_variables.y && vy_variable == metadata.ball_variables.vy &&
                     reader.code_u16(static_cast<std::uint16_t>(y_reset_ip + 9U)) == y_variable,
                 "y-reset variables do not match the ball arrays");
    data.integration.minimum_y = reader.code_s8(static_cast<std::uint16_t>(y_reset_ip + 4U));
    data.integration.y_reset = reader.code_s16(static_cast<std::uint16_t>(y_reset_ip + 11U));

    const std::uint16_t collision_limit_ip = metadata.collision_limit_ip;
    reader.expect_code(collision_limit_ip, {0x81, 0xbd, -1, -1, -1, -1, 0x72, 0x03, 0xe9});
    data.integration.collision_y_limit = reader.code_u16(static_cast<std::uint16_t>(collision_limit_ip + 4U));
    require_data(reader.code_u16(static_cast<std::uint16_t>(collision_limit_ip + 2U)) == y_variable,
                 "collision limit and integration use different y variables");
    mark_loaded(data, "integration");

    // Gravity and all ordered signed DS terms following the parameter load.
    const std::uint16_t gravity_ip = metadata.gravity_ip;
    reader.expect_code(gravity_ip, {0x81, 0xbd, -1, -1, -1, -1, 0x7f, -1, 0xa1, -1, -1});
    data.gravity_cutoff = reader.code_s16(static_cast<std::uint16_t>(gravity_ip + 4U));
    require_data(reader.code_u16(static_cast<std::uint16_t>(gravity_ip + 2U)) == vy_variable &&
                     reader.code_u16(static_cast<std::uint16_t>(gravity_ip + 9U)) ==
                         static_cast<std::uint16_t>(parameter_block + 18U),
                 "gravity variables do not match the ball and parameter arrays");
    std::uint32_t gravity_cursor = static_cast<std::uint32_t>(gravity_ip) + 11U;
    while ((reader.code_u8(gravity_cursor) == 0x03 || reader.code_u8(gravity_cursor) == 0x2b) &&
           reader.code_u8(gravity_cursor + 1U) == 0x06) {
        GravityTerm term;
        term.op = reader.code_u8(gravity_cursor) == 0x03 ? GravityTermOp::add : GravityTermOp::subtract;
        term.variable = reader.code_u16(gravity_cursor + 2U);
        term.initial = reader.ds_s16(term.variable);
        data.gravity_terms.push_back(term);
        gravity_cursor += 4U;
        require_data(data.gravity_terms.size() <= 8, "too many gravity terms in EXE code");
    }
    require_data(reader.code_u8(gravity_cursor) == 0x01 && reader.code_u8(gravity_cursor + 1U) == 0x85 &&
                     reader.code_u16(gravity_cursor + 2U) == vy_variable,
                 "gravity add-back signature is incomplete");
    if (!data.gravity_terms.empty() && data.gravity_terms.front().op == GravityTermOp::add) {
        data.has_extra_gravity = true;
        data.extra_gravity_variable = data.gravity_terms.front().variable;
        data.extra_gravity_initial = data.gravity_terms.front().initial;
    }
    if (metadata.gravity_decay_ip != no_offset) {
        const std::uint16_t decay_ip = metadata.gravity_decay_ip;
        reader.expect_code(decay_ip, {0x83, 0x3e, -1, -1, 0x00, 0x74, 0x04, 0xff, 0x0e, -1, -1});
        require_data(data.has_extra_gravity &&
                         reader.code_u16(static_cast<std::uint16_t>(decay_ip + 2U)) ==
                             data.extra_gravity_variable &&
                         reader.code_u16(static_cast<std::uint16_t>(decay_ip + 9U)) ==
                             data.extra_gravity_variable,
                     "gravity decay does not target the decoded extra-gravity word");
        data.gravity_extra_decay = true;
        add_provenance(data, "gravity.extra_decay.cs", decay_ip);
        mark_loaded(data, "gravity.extra_decay");
    }
    // Every table with extra gravity takes 1 off it per frame. Without that, the
    // ball stays too heavy to get over a ramp.
    require_data(!data.has_extra_gravity || data.gravity_extra_decay,
                 "extra gravity is decoded but its per-frame decay is not");
    if (metadata.gravity_end_ip != no_offset) {
        const std::uint16_t end_ip = metadata.gravity_end_ip;
        reader.expect_code(end_ip, {0x83, 0xc7, 0x02, 0x83, 0xff, -1, 0x74, 0x03, 0xe9});
        const std::uint8_t slot_byte = reader.code_u8(static_cast<std::uint16_t>(end_ip + 5U));
        require_data(slot_byte % 2U == 0 && slot_byte / 2U >= 1 &&
                         slot_byte / 2U <= physics_ball_slot_count,
                     "gravity loop has an invalid slot count");
        data.gravity_slots = static_cast<std::uint8_t>(slot_byte / 2U);
        add_provenance(data, "gravity.slots.cs", end_ip);
        mark_loaded(data, "gravity.slots");
    }
    if (data.capabilities.level == PhysicsValidationLevel::sandbox_validated) {
        for (const auto& term : data.gravity_terms) {
            const auto existing = std::find_if(data.rule_variables.begin(), data.rule_variables.end(),
                                               [&](const RuleVariableData& candidate) {
                                                   return candidate.address == term.variable;
                                               });
            if (existing == data.rule_variables.end()) {
                data.rule_variables.push_back({term.variable, 2, reader.ds_u16(term.variable)});
                add_provenance(data, "gravity.rule_variable.ds", term.variable);
            }
        }
        if (!data.gravity_terms.empty()) {
            mark_loaded(data, "gravity.rule_variables");
        }
    }
    if (reader.code_u8(gravity_cursor + 4U) == 0x83 &&
        reader.code_u8(gravity_cursor + 5U) == 0xff &&
        reader.code_u8(gravity_cursor + 7U) == 0x75 &&
        reader.code_u8(gravity_cursor + 9U) == 0x83 &&
        reader.code_u8(gravity_cursor + 10U) == 0x85 &&
        reader.code_u16(gravity_cursor + 11U) == vy_variable) {
        const std::uint8_t slot_byte = reader.code_u8(gravity_cursor + 6U);
        require_data(slot_byte % 2U == 0 && slot_byte / 2U < physics_ball_slot_count,
                     "gravity slot bonus has an invalid slot index");
        data.has_gravity_slot_bonus = true;
        data.gravity_slot_bonus_slot = static_cast<std::uint8_t>(slot_byte / 2U);
        data.gravity_slot_bonus = reader.code_s8(gravity_cursor + 13U);
        mark_loaded(data, "gravity.slot_bonus");
        add_provenance(data, "gravity.slot_bonus.cs", gravity_cursor + 4U);
    }
    add_provenance(data, "gravity.cs", gravity_ip);
    mark_loaded(data, "gravity");

    // The divisor is an EXE immediate. Steps/frame and exact 59.94 Hz are
    // common verified timing metadata, never an EP1 fallback for a missing read.
    data.pit_step_divisor = read_pit_divisor(reader, data.pit_step_ip);
    data.steps_per_frame = 3;
    data.frame_rate_numerator = 2997;
    data.frame_rate_denominator = 50;
    add_provenance(data, "timing.pit.cs", data.pit_step_ip);
    mark_loaded(data, "timing");

    // Probe ring, normal/push-out tables and symbolic wall/occlusion LUTs.
    reader.expect_code(metadata.wall.sample_ip, {0x03, 0x9c, -1, -1, 0x26, 0x38, 0x07});
    const std::uint16_t ring_table = reader.code_u16(static_cast<std::uint16_t>(metadata.wall.sample_ip + 2U));
    require_data(ring_table == metadata.wall.ring_table &&
                     metadata.wall.ball_x_variable == metadata.ball_variables.x &&
                     metadata.wall.ball_y_variable == metadata.ball_variables.y &&
                     metadata.wall.segment_variable == metadata.top_segment_variable,
                 "wall-loop variables differ from the verified table metadata");
    data.probe_ring_offset = static_cast<std::uint16_t>(ring_table + 2U);
    for (std::size_t index = 0; index < data.probe_offsets.size(); ++index) {
        data.probe_offsets[index] =
            reader.ds_u16(data.probe_ring_offset + static_cast<std::uint32_t>(index * 2U));
    }
    data.wall_loop_offset = metadata.wall.start_ip;
    add_provenance(data, "probe_ring.ds", data.probe_ring_offset);
    add_provenance(data, "wall_loop.cs", metadata.wall.start_ip);
    mark_loaded(data, "probe_ring");

    reader.expect_code(metadata.normal_ip, {0x8b, 0x87, -1, -1, 0xf7, 0xd8, 0xa3});
    data.normal_table_offset = reader.code_u16(static_cast<std::uint16_t>(metadata.normal_ip + 2U));
    require_data(data.normal_table_offset == metadata.normal_ds,
                 "normal table address differs from the table metadata");
    reader.expect_code(metadata.pushout_ip,
                       {0xc1, 0xe3, 0x02, 0x8b, 0x87, -1, -1, 0x29, 0x85, -1, -1,
                        0x8b, 0x87, -1, -1, 0x01, 0x85, -1, -1});
    data.pushout_table_offset = reader.code_u16(static_cast<std::uint16_t>(metadata.pushout_ip + 5U));
    require_data(data.pushout_table_offset == metadata.pushout_ds,
                 "push-out table address differs from the table metadata");
    for (std::size_t index = 0; index < physics_probe_count; ++index) {
        const std::uint32_t normal = data.normal_table_offset + static_cast<std::uint32_t>(index * 4U);
        const std::uint32_t pushout = data.pushout_table_offset + static_cast<std::uint32_t>(index * 4U);
        data.normals[index] = {reader.ds_s16(normal), reader.ds_s16(normal + 2U)};
        data.pushout[index] = {reader.ds_s16(pushout), reader.ds_s16(pushout + 2U)};
    }
    add_provenance(data, "normals.ds", data.normal_table_offset);
    add_provenance(data, "pushout.ds", data.pushout_table_offset);
    mark_loaded(data, "normals");
    mark_loaded(data, "pushout");

    CodeView code(reader);
    data.wall_runtime_thresholds = read_runtime_thresholds(reader, metadata.wall_thresholds);
    const KnownMemory wall_base = initial_threshold_memory(data.wall_runtime_thresholds);
    for (std::size_t level = 0; level < 2; ++level) {
        KnownMemory known = wall_base;
        known[metadata.wall.level_variable] = static_cast<std::uint8_t>(level);
        data.wall_classes[level] = wall_lut(code, metadata.wall.start_ip, metadata.wall.hit_ip,
                                            metadata.wall.miss_ip, known);
    }
    for (const auto& threshold : data.wall_runtime_thresholds) {
        for (const std::uint8_t value : threshold.written_values) {
            if (value == threshold.initial) continue;
            KnownMemory known = wall_base;
            known[threshold.variable] = value;
            known[metadata.wall.level_variable] = 0;
            WallLutVariant variant;
            variant.variable = threshold.variable;
            variant.value = value;
            variant.classes = wall_lut(code, metadata.wall.start_ip, metadata.wall.hit_ip,
                                       metadata.wall.miss_ip, known);
            data.wall_lut_variants.push_back(std::move(variant));
        }
    }
    if (!data.wall_runtime_thresholds.empty()) mark_loaded(data, "wall_runtime_thresholds");
    if (!data.wall_lut_variants.empty()) mark_loaded(data, "wall_lut_variants");
    mark_loaded(data, "wall_luts");

    data.occlusion_runtime_thresholds = read_runtime_thresholds(reader, metadata.occlusion_thresholds);
    const KnownMemory occlusion_base = initial_threshold_memory(data.occlusion_runtime_thresholds);
    for (std::size_t level = 0; level < 2; ++level) {
        KnownMemory known = occlusion_base;
        known[metadata.occlusion.level_variable] = static_cast<std::uint8_t>(level);
        data.occlusion_classes[level] = occlusion_lut(
            code, metadata.occlusion.start_ip, metadata.occlusion.next_pixel_ip,
            metadata.occlusion.store_ip, known);
    }
    if (!data.occlusion_runtime_thresholds.empty()) mark_loaded(data, "occlusion_runtime_thresholds");
    data.occlusion_loop_offset = metadata.occlusion.start_ip;
    add_provenance(data, "occlusion_loop.cs", metadata.occlusion.start_ip);
    mark_loaded(data, "occlusion_luts");

    // Ball sprite header/pixels. EP8's table selects the initial sprite; the
    // dynamic selection behavior remains an explicit unvalidated capability.
    std::uint16_t sprite = metadata.occlusion.sprite;
    if (metadata.occlusion.sprite_table == no_offset) {
        reader.expect_code(metadata.occlusion.start_ip, {0x8d, 0x36, -1, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(metadata.occlusion.start_ip + 2U)) == sprite,
                     "ball sprite address differs from the occlusion signature");
    } else {
        reader.expect_code(metadata.occlusion.start_ip, {0x8b, 0xb7, -1, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(metadata.occlusion.start_ip + 2U)) ==
                         metadata.occlusion.sprite_table,
                     "ball sprite table address differs from the occlusion signature");
        sprite = reader.ds_u16(metadata.occlusion.sprite_table);
        require_data(sprite == metadata.occlusion.sprite,
                     "initial ball sprite table entry differs from the table metadata");
        data.ball.has_sprite_table = true;
        data.ball.sprite_table_variable = metadata.occlusion.sprite_table;
        add_provenance(data, "ball_sprite_table.ds", metadata.occlusion.sprite_table);
        for (std::uint32_t ball = 0; ball < 5; ++ball) {
            const std::uint16_t entry = reader.ds_u16(metadata.occlusion.sprite_table + ball * 2U);
            const auto bytes = reader.ds(entry, metadata.occlusion.sprite_bytes);
            auto& pixels = data.ball.pixels_by_ball.emplace_back();
            std::transform(bytes.begin() + 4, bytes.end(), std::back_inserter(pixels),
                           [](const std::byte value) { return std::to_integer<std::uint8_t>(value); });
        }
    }
    reader.expect_code(static_cast<std::uint16_t>(metadata.occlusion.start_ip + 4U),
                       {0x8d, 0x3e, -1, -1, 0xb9, -1, -1, 0xf3, 0xa4});
    require_data(reader.code_u16(static_cast<std::uint16_t>(metadata.occlusion.start_ip + 6U)) ==
                         metadata.occlusion.sprite_copy &&
                     reader.code_u16(static_cast<std::uint16_t>(metadata.occlusion.start_ip + 9U)) ==
                         metadata.occlusion.sprite_bytes,
                 "ball sprite copy signature differs from the table metadata");
    data.ball.sprite_variable = sprite;
    data.ball_sprite_offset = sprite;
    data.ball.width = reader.ds_u16(sprite);
    data.ball.height = reader.ds_u16(static_cast<std::uint16_t>(sprite + 2U));
    require_data(data.ball.width != 0 && data.ball.height != 0 && data.ball.width <= 64 &&
                     data.ball.height <= 64,
                 "ball dimensions are outside the bounded 64x64 limit");
    const std::size_t ball_size = static_cast<std::size_t>(data.ball.width) * data.ball.height;
    require_data(metadata.occlusion.sprite_bytes == ball_size + 4U,
                 "ball sprite copy size does not match its header and pixels");
    const auto ball_bytes = reader.ds(static_cast<std::uint16_t>(sprite + 4U), ball_size);
    data.ball.pixels.reserve(ball_size);
    for (const std::byte value : ball_bytes) {
        data.ball.pixels.push_back(std::to_integer<std::uint8_t>(value));
    }
    data.ball.transparent = 0;
    const std::size_t ball_file_offset = assets.executable.image_off(metadata.data_segment, sprite);
    const auto ball_sprite = std::find_if(assets.sprites.sprites.begin(), assets.sprites.sprites.end(),
                                          [&](const Sprite& candidate) {
                                              return candidate.kind == SpriteKind::ball &&
                                                     candidate.file_offset == ball_file_offset &&
                                                     candidate.width == data.ball.width &&
                                                     candidate.height == data.ball.height &&
                                                     candidate.pixels == data.ball.pixels;
                                          });
    require_data(ball_sprite != assets.sprites.sprites.end(),
                 "ball header/pixels do not match the decoded TableAssets sprite");
    require_data(ball_sprite->transparent_index && *ball_sprite->transparent_index == 0,
                 "ball sprite must use palette index zero as transparent");
    add_provenance(data, "ball_sprite.ds", sprite);
    mark_loaded(data, "ball");

    // Flipper erase value, groups, outline pointer tables and per-angle pixels.
    reader.expect_code(metadata.flipper_erase_ip,
                       {0x8b, 0xb4, -1, -1, 0xad, 0x8b, 0xc8, 0xb2, -1, 0xad});
    data.flipper_erase_value = reader.code_u8(static_cast<std::uint16_t>(metadata.flipper_erase_ip + 8U));
    for (const auto& substitution : data.initial_substitutions) {
        require_data(substitution.replacement == data.flipper_erase_value,
                     "startup substitution and flipper erase values differ");
    }

    data.flipper_groups.reserve(metadata.groups.size());
    for (const auto& group_metadata : metadata.groups) {
        reader.expect_code(group_metadata.rest_ip, {0x83, 0x3e, -1, -1, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(group_metadata.rest_ip + 2U)) ==
                         group_metadata.angle_variable,
                     "flipper rest comparison uses the wrong angle variable");
        FlipperGroupData group;
        group.left = group_metadata.left;
        group.value = 0;
        group.rest_angle = reader.code_s8(static_cast<std::uint16_t>(group_metadata.rest_ip + 4U));
        group.initial_angle = reader.ds_s16(group_metadata.angle_variable);
        group.initial_drawn = reader.ds_s16(group_metadata.drawn_variable);
        group.angle_variable = group_metadata.angle_variable;
        group.drawn_variable = group_metadata.drawn_variable;
        group.moving_variable = group_metadata.moving_variable;
        data.flipper_groups.push_back(group);
    }
    std::vector<bool> group_value_seen(data.flipper_groups.size(), false);
    for (const auto& flipper_metadata : metadata.flippers) {
        const std::uint16_t draw_ip = flipper_metadata.draw_ip;
        reader.expect_code(draw_ip, {0x8b, 0xb4, -1, -1, 0xad, 0x8b, 0xc8, 0xb2, -1, 0xad, 0x8b, 0xf8});
        FlipperData flipper;
        flipper.group = flipper_metadata.group;
        require_data(flipper.group < data.flipper_groups.size(), "flipper metadata group is out of range");
        flipper.pointer_table = reader.code_u16(static_cast<std::uint16_t>(draw_ip + 2U));
        require_data(flipper.pointer_table == flipper_metadata.pointer_table,
                     "flipper pointer table differs from the table metadata");
        flipper.draw_ip = draw_ip;
        flipper.value = reader.code_u8(static_cast<std::uint16_t>(draw_ip + 8U));
        std::uint32_t cursor = static_cast<std::uint32_t>(draw_ip) + 12U;
        if (reader.code_u8(cursor) == 0x81 && reader.code_u8(cursor + 1U) == 0xc7) {
            flipper.base = reader.code_u16(cursor + 2U);
            cursor += 4U;
        }
        reader.expect_code(cursor, {0x26, 0x88, 0x15});
        cursor += 3U;
        if (reader.code_u8(cursor) == 0x26 && reader.code_u8(cursor + 1U) == 0x88 &&
            reader.code_u8(cursor + 2U) == 0x95) {
            flipper.has_second_row = true;
            flipper.second_row = reader.code_s16(cursor + 3U);
            cursor += 5U;
        }
        require_data(reader.code_u8(cursor) == 0xe2, "flipper draw loop signature is incomplete");
        flipper.segment_variable = flipper_metadata.segment_variable;
        flipper.half = flipper_metadata.half;
        if (flipper.segment_variable == metadata.top_segment_variable) {
            require_data(flipper.half == 0, "top-segment flipper has the wrong outline half");
        } else if (flipper.segment_variable == metadata.bottom_segment_variable) {
            require_data(flipper.half == 1, "bottom-segment flipper has the wrong outline half");
        } else {
            throw core::FormatError("Flipper outline uses an unknown playfield segment variable");
        }

        auto& group = data.flipper_groups[flipper.group];
        if (!group_value_seen[flipper.group]) {
            group.value = flipper.value;
            group_value_seen[flipper.group] = true;
        } else {
            require_data(group.value == flipper.value,
                         "flippers sharing an angle group have different draw values");
        }
        for (std::size_t angle = 0; angle < physics_flipper_angle_count; ++angle) {
            const std::uint16_t list =
                reader.ds_u16(flipper.pointer_table + static_cast<std::uint32_t>(angle * 2U));
            const std::uint16_t count = reader.ds_u16(list);
            const std::size_t multiplier = flipper.has_second_row ? 2U : 1U;
            require_data(count <= 4096U / multiplier, "flipper outline exceeds the bounded pixel limit");
            auto& outline = flipper.outlines[angle];
            outline.reserve(static_cast<std::size_t>(count) * multiplier);
            for (std::size_t index = 0; index < count; ++index) {
                const std::uint16_t relative =
                    reader.ds_u16(list + 2U + static_cast<std::uint32_t>(index * 2U));
                const auto append = [&](const std::int32_t adjustment) {
                    const std::uint32_t shifted =
                        static_cast<std::uint32_t>(static_cast<std::int32_t>(relative) + adjustment) & 0xffffU;
                    const std::uint32_t linear =
                        static_cast<std::uint32_t>(flipper.half) * core::MzImage::playfield_half_size + shifted;
                    require_data(linear < physics_playfield_size, "flipper outline lies outside the playfield");
                    outline.push_back(linear);
                };
                append(flipper.base);
                if (flipper.has_second_row) {
                    append(static_cast<std::int32_t>(flipper.base) + flipper.second_row);
                }
            }
        }
        add_provenance(data, "flipper_outline.cs", draw_ip);
        if (flipper.has_second_row) {
            mark_loaded(data, "flippers.second_row_outlines");
        }
        data.flippers.push_back(std::move(flipper));
    }
    require_data(std::find(group_value_seen.begin(), group_value_seen.end(), false) == group_value_seen.end(),
                 "a flipper group has no associated outline");
    mark_loaded(data, "flippers");

    // Contact 1/2 moving flags and the ball-x split.
    const std::uint16_t contact_ip = metadata.flipper_contact_ip;
    reader.expect_code(contact_ip,
                       {0x26, 0x38, 0x17, 0x75, -1, 0x81, 0xbd, -1, -1, -1, -1,
                        0x77, -1, 0x80, 0x3e, -1, -1, 0x01, 0x75, -1, 0xc6, 0x06,
                        -1, -1, 0x01, 0xeb, -1, 0x90, 0x80, 0x3e, -1, -1, 0x01,
                        0x75, -1, 0xc6, 0x06, -1, -1, 0x02});
    require_data(reader.code_u16(static_cast<std::uint16_t>(contact_ip + 7U)) == metadata.ball_variables.x,
                 "flipper contact split uses the wrong ball-x variable");
    data.flipper_contact_split_x = reader.code_u16(static_cast<std::uint16_t>(contact_ip + 9U));
    const std::uint16_t moving_left = reader.code_u16(static_cast<std::uint16_t>(contact_ip + 15U));
    const std::uint16_t moving_right = reader.code_u16(static_cast<std::uint16_t>(contact_ip + 30U));
    require_data(reader.code_u16(static_cast<std::uint16_t>(contact_ip + 22U)) ==
                     reader.code_u16(static_cast<std::uint16_t>(contact_ip + 37U)),
                 "flipper contact stores use different variables");

    // Moving-flipper side/tip ranges and per-angle top-kick tables.
    const std::uint16_t side_ip = metadata.flipper_side_ip;
    reader.expect_code(side_ip,
                       {0x83, 0xfb, -1, 0x77, -1, 0x83, 0xfb, -1, 0x72, -1, 0x83, 0xfb, -1,
                        0x77, -1, 0x83, 0xc3, -1, 0xbb, -1, -1, 0xeb, -1, 0x90, 0x81, 0xfb,
                        -1, -1, 0x72, -1, 0xbb, -1, -1});
    auto& ranges = data.flipper_kick.ranges;
    ranges.side_max = checked_u8(reader.code_u8(static_cast<std::uint16_t>(side_ip + 2U)) / 4U,
                                 "flipper side_max");
    ranges.low = checked_u8(reader.code_u8(static_cast<std::uint16_t>(side_ip + 7U)) / 4U,
                            "flipper low");
    ranges.side_index = checked_u8(reader.code_u16(static_cast<std::uint16_t>(side_ip + 19U)) / 4U,
                                   "flipper side index");
    ranges.top_max = checked_u8(reader.code_u16(static_cast<std::uint16_t>(side_ip + 26U)) / 4U - 1U,
                                "flipper top_max");
    ranges.tip_index = checked_u8(reader.code_u16(static_cast<std::uint16_t>(side_ip + 31U)) / 4U,
                                  "flipper tip index");
    reader.expect_code(metadata.vy_zero_side_ip, {0x83, 0xbd, -1, -1, -1, 0x7c, 0x06, 0xc7, 0x85});
    reader.expect_code(metadata.vy_zero_top_ip, {0x83, 0xbd, -1, -1, -1, 0x7c, 0x06, 0xc7, 0x85});
    data.flipper_kick.vy_zero_side = reader.code_u8(static_cast<std::uint16_t>(metadata.vy_zero_side_ip + 4U));
    data.flipper_kick.vy_zero_top = reader.code_u8(static_cast<std::uint16_t>(metadata.vy_zero_top_ip + 4U));

    const std::uint16_t top_right_ip = metadata.top_kick_right_ip;
    const std::uint16_t top_left_ip = metadata.top_kick_left_ip;
    reader.expect_code(top_right_ip,
                       {0x8b, 0x1e, -1, -1, 0xd1, 0xe3, 0x8b, 0x87, -1, -1,
                        0x8b, 0x0e, -1, -1, 0xf7, 0xe9, 0x29, 0x85, -1, -1, 0x8b, 0x87, -1, -1});
    reader.expect_code(top_left_ip,
                       {0x8b, 0x1e, -1, -1, 0xd1, 0xe3, 0x8b, 0x87, -1, -1,
                        0x8b, 0x0e, -1, -1, 0xf7, 0xe9, 0x01, 0x85, -1, -1, 0x8b, 0x87, -1, -1});
    const std::uint16_t right_angle_variable = reader.code_u16(static_cast<std::uint16_t>(top_right_ip + 2U));
    const std::uint16_t left_angle_variable = reader.code_u16(static_cast<std::uint16_t>(top_left_ip + 2U));
    const std::uint16_t fx_table = reader.code_u16(static_cast<std::uint16_t>(top_left_ip + 8U));
    const std::uint16_t fy_table = reader.code_u16(static_cast<std::uint16_t>(top_left_ip + 22U));
    require_data(fx_table == reader.code_u16(static_cast<std::uint16_t>(top_right_ip + 8U)) &&
                     fy_table == reader.code_u16(static_cast<std::uint16_t>(top_right_ip + 22U)),
                 "left/right flipper kick tables differ");
    for (std::size_t index = 0; index < physics_flipper_angle_count; ++index) {
        data.flipper_kick.fx[index] = reader.ds_s16(fx_table + static_cast<std::uint32_t>(index * 2U));
        data.flipper_kick.fy[index] = reader.ds_s16(fy_table + static_cast<std::uint32_t>(index * 2U));
    }

    const auto group_by_moving = [&](const std::uint16_t variable) {
        for (std::size_t index = 0; index < data.flipper_groups.size(); ++index) {
            if (data.flipper_groups[index].moving_variable == variable) return index;
        }
        throw core::FormatError("Flipper contact moving variable has no matching group");
    };
    const auto group_by_angle = [&](const std::uint16_t variable) {
        for (std::size_t index = 0; index < data.flipper_groups.size(); ++index) {
            if (data.flipper_groups[index].angle_variable == variable) return index;
        }
        throw core::FormatError("Flipper top-kick angle variable has no matching group");
    };
    data.flipper_map.contact1_moving = group_by_moving(moving_left);
    data.flipper_map.contact2_moving = group_by_moving(moving_right);
    data.flipper_map.contact1_angle = group_by_angle(left_angle_variable);
    data.flipper_map.contact2_angle = group_by_angle(right_angle_variable);
    mark_loaded(data, "flipper_contact");

    if (metadata.flipper_side_gate_ip != no_offset) {
        data.flipper_kick.has_side_min_y = true;
        data.flipper_kick.side_min_y =
            read_flipper_gate(reader, metadata.flipper_side_gate_ip, metadata.ball_variables.y);
        add_provenance(data, "flipper_kick.side_gate.cs", metadata.flipper_side_gate_ip);
    }
    if (metadata.flipper_top_gate_ip != no_offset) {
        data.flipper_kick.has_top_min_y = true;
        data.flipper_kick.top_min_y =
            read_flipper_gate(reader, metadata.flipper_top_gate_ip, metadata.ball_variables.y);
        add_provenance(data, "flipper_kick.top_gate.cs", metadata.flipper_top_gate_ip);
        // cmp word [y], limit; jb upper: 17 bytes into the gate.
        const std::uint32_t branch = static_cast<std::uint32_t>(metadata.flipper_top_gate_ip) + 16U;
        reader.expect_code(branch, {0x72, -1});
        std::uint32_t upper_ip = branch + 2U + reader.code_u8(branch + 1U);
        if (reader.code_u8(upper_ip) == 0x81 && reader.code_u8(upper_ip + 1U) == 0xbd) {
            reader.expect_code(upper_ip, {0x81, 0xbd, -1, -1, -1, -1, 0x72, -1});
            require_data(reader.code_u16(upper_ip + 2U) == metadata.ball_variables.x,
                         "upper flipper kick does not split on the ball column");
            data.flipper_kick.upper_split_x = reader.code_u16(upper_ip + 4U);
            data.flipper_kick.upper_left = read_upper_kick(
                reader, upper_ip + 8U + reader.code_u8(upper_ip + 7U), metadata.ball_variables, data.flipper_groups);
            upper_ip += 8U;
        }
        data.flipper_kick.upper_right =
            read_upper_kick(reader, upper_ip, metadata.ball_variables, data.flipper_groups);
        add_provenance(data, "flipper_kick.upper.cs", static_cast<std::uint16_t>(upper_ip));
    }
    if (data.flipper_kick.has_side_min_y || data.flipper_kick.has_top_min_y) {
        mark_loaded(data, "flipper_kick.gates");
    }
    mark_loaded(data, "flipper_kick");

    const std::uint16_t nudge_impulse_ip = metadata.nudge_impulse_ip;
    reader.expect_code(nudge_impulse_ip,
                       {0x80, 0x3e, -1, -1, -1, 0x72, -1, 0x80, 0x3e, -1, -1, -1, 0x72, -1,
                        0x80, 0x3e, -1, -1, -1, 0x77, -1, 0xa0, -1, -1, 0xc0, 0xe0, -1,
                        0xb4, 0x00, 0x29, 0x85, -1, -1, 0x83, 0x85, -1, -1, -1});
    data.nudge_impulse.minimum_timer = reader.code_u8(static_cast<std::uint16_t>(nudge_impulse_ip + 4U));
    data.nudge_impulse.direction_min = reader.code_u8(static_cast<std::uint16_t>(nudge_impulse_ip + 11U));
    data.nudge_impulse.direction_max = reader.code_u8(static_cast<std::uint16_t>(nudge_impulse_ip + 18U));
    data.nudge_impulse.vy_shift = reader.code_u8(static_cast<std::uint16_t>(nudge_impulse_ip + 26U));
    data.nudge_impulse.vx = static_cast<std::int16_t>(
        reader.code_u8(static_cast<std::uint16_t>(nudge_impulse_ip + 37U)));
    // EP3 cs:1A85 leaves its captive ball alone: cmp di, slot * 2; je.
    if (nudge_impulse_ip >= 5U && reader.code_u8(nudge_impulse_ip - 5U) == 0x83 &&
        reader.code_u8(nudge_impulse_ip - 4U) == 0xff && reader.code_u8(nudge_impulse_ip - 2U) == 0x74) {
        const std::uint8_t slot_bytes = reader.code_u8(nudge_impulse_ip - 3U);
        require_data(slot_bytes % 2U == 0 && slot_bytes / 2U < physics_ball_slot_count,
                     "nudge impulse exempts an invalid ball slot");
        data.nudge_impulse.skipped_slots = static_cast<std::uint8_t>(1U << (slot_bytes / 2U));
        add_provenance(data, "nudge_impulse.skipped_slots.cs", static_cast<std::uint16_t>(nudge_impulse_ip - 5U));
    }
    mark_loaded(data, "nudge_impulse");

    // Active-surface kicker path: optional active max, cooldown gate, optional
    // x/y windows, call target and whether the probe append is reachable.
    KickerPathData path;
    path.path_ip = metadata.kicker_path_ip;
    std::uint32_t cursor = metadata.kicker_path_ip;
    if (reader.code_u8(cursor) == 0x26 && reader.code_u8(cursor + 1U) == 0x80 &&
        reader.code_u8(cursor + 2U) == 0x3f) {
        require_data(reader.code_u8(cursor + 4U) == 0x77,
                     "kicker active-max path has an unknown branch");
        path.has_active_max = true;
        path.active_max = reader.code_u8(cursor + 3U);
        cursor += 6U;
    }
    const std::uint32_t cooldown_gate = cursor;
    reader.expect_code(cooldown_gate, {0x80, 0x3e, -1, -1, 0x00, 0x75, -1});
    const std::uint16_t cooldown_variable = reader.code_u16(cooldown_gate + 2U);
    const std::int32_t cooling_target =
        static_cast<std::int32_t>((cooldown_gate + 7U + reader.code_s8(cooldown_gate + 6U)) & 0xffffU);
    cursor += 7U;
    while ((reader.code_u8(cursor) == 0x81 || reader.code_u8(cursor) == 0x83) &&
           reader.code_u8(cursor + 1U) == 0xbd) {
        const bool word = reader.code_u8(cursor) == 0x81;
        const std::uint16_t variable = reader.code_u16(cursor + 2U);
        KickerWindow window;
        if (variable == metadata.ball_variables.x) window.coord = KickerWindowCoord::x;
        else if (variable == metadata.ball_variables.y) window.coord = KickerWindowCoord::y;
        else throw core::FormatError("Kicker window uses an unknown coordinate variable");
        const std::uint8_t branch = reader.code_u8(cursor + (word ? 6U : 5U));
        require_data(branch == 0x77 || branch == 0x72, "kicker window has an unknown branch");
        window.no_contact_if = branch == 0x77 ? KickerWindowBranch::above : KickerWindowBranch::below;
        window.value = word ? reader.code_u16(cursor + 4U) : reader.code_u8(cursor + 4U);
        path.windows.push_back(window);
        cursor += word ? 8U : 7U;
    }
    require_data(reader.code_u8(cursor) == 0xe8, "kicker path does not end in the expected call");
    const std::int32_t call_target =
        static_cast<std::int32_t>((cursor + 3U + reader.code_s16(cursor + 1U)) & 0xffffU);
    require_data(call_target == metadata.kicker_hit_ip,
                 "kicker call target differs from the verified handler address");
    cursor += 3U;
    while (reader.code_u8(cursor) == 0xc7 && reader.code_u8(cursor + 1U) == 0x06) {
        cursor += 6U;
    }
    std::int32_t destination = static_cast<std::int32_t>(cursor);
    if (reader.code_u8(cursor) == 0xeb) {
        destination = static_cast<std::int32_t>((cursor + 2U + reader.code_s8(cursor + 1U)) & 0xffffU);
    } else if (reader.code_u8(cursor) == 0xe9) {
        destination = static_cast<std::int32_t>((cursor + 3U + reader.code_s16(cursor + 1U)) & 0xffffU);
    }
    path.contact_on_fire = destination == metadata.wall.hit_ip;
    path.cooling_contact = cooling_target == metadata.wall.hit_ip;
    path.available = true;
    data.kicker_path = std::move(path);
    data.kicker_cooldown_variable = cooldown_variable;
    add_provenance(data, "kicker.path.cs", metadata.kicker_path_ip);

    // Cooldown immediate and tilt gate in the handler. Absence of a recognized
    // tilt gate is data (EP6), not an EP1 default.
    std::optional<std::uint32_t> cooldown_store;
    for (std::uint32_t offset = 0; offset < 96; ++offset) {
        const std::uint32_t ip = static_cast<std::uint32_t>(metadata.kicker_hit_ip) + offset;
        if (reader.code_u8(ip) == 0xc6 && reader.code_u8(ip + 1U) == 0x06 &&
            reader.code_u16(ip + 2U) == cooldown_variable) {
            cooldown_store = ip;
            break;
        }
    }
    require_data(cooldown_store.has_value(), "kicker cooldown store was not found");
    data.kicker_cooldown_frames = reader.code_u8(*cooldown_store + 4U);
    data.kicker_cooldown_is_sensor_lockout = data.table == 5 || data.table == 6;
    data.sensor_lockout_per_ball = data.table >= 9;
    if (data.table >= 9) {
        data.scan_last_row = 0x18b;
    }
    std::optional<std::uint32_t> tilt_gate;
    for (std::uint32_t offset = 0; offset < 32; ++offset) {
        const std::uint32_t ip = static_cast<std::uint32_t>(metadata.kicker_hit_ip) + offset;
        if (reader.code_u8(ip) == 0x80 && reader.code_u8(ip + 1U) == 0x3e &&
            reader.code_u8(ip + 4U) == 0x01 &&
            (reader.code_u8(ip + 5U) == 0x74 ||
             (reader.code_u8(ip + 5U) == 0x75 && reader.code_u8(ip + 6U) == 0x03 &&
              (reader.code_u8(ip + 7U) == 0xe9 || reader.code_u8(ip + 7U) == 0xeb)))) {
            tilt_gate = ip;
            data.kicker_tilt_variable = reader.code_u16(ip + 2U);
            break;
        }
    }
    data.kicker_tilt_disables = tilt_gate.has_value();
    data.kicker_cooldown_set_when_tilted =
        tilt_gate && *cooldown_store < *tilt_gate;

    if (metadata.kicker_layer_gate_ip != no_offset) {
        const std::uint16_t ip = metadata.kicker_layer_gate_ip;
        reader.expect_code(ip, {0x80, 0xbd, -1, -1, 0x00, 0x74, 0x03, 0xe9, -1, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(ip + 2U)) == metadata.wall.level_variable,
                     "kicker layer gate uses an unknown ball-layer variable");
        data.kicker_hit.requires_layer0 = true;
        add_provenance(data, "kicker.requires_layer0.cs", ip);
        mark_loaded(data, "kicker.requires_layer0");
    }
    if (metadata.kicker_constant_store_ip != no_offset) {
        const std::uint16_t hit_ip = metadata.kicker_hit_ip;
        reader.expect_code(static_cast<std::uint16_t>(hit_ip + 22U),
                           {0xa0, -1, -1, 0xa2, -1, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(hit_ip + 23U)) ==
                         static_cast<std::uint16_t>(parameter_block + 4U),
                     "kicker parameter load does not use params.kicker");
        const std::uint16_t kick_variable = reader.code_u16(static_cast<std::uint16_t>(hit_ip + 26U));
        reader.expect_code(static_cast<std::uint16_t>(hit_ip + 33U),
                           {0x81, 0xbd, -1, -1, -1, -1, 0x72, 0x03, 0xeb, -1, 0x90});
        require_data(reader.code_u16(static_cast<std::uint16_t>(hit_ip + 35U)) == metadata.ball_variables.y,
                     "kicker constant threshold uses an unknown y variable");
        data.kicker_hit.kick_constant_y = reader.code_u16(static_cast<std::uint16_t>(hit_ip + 37U));
        const std::uint16_t store_ip = metadata.kicker_constant_store_ip;
        reader.expect_code(store_ip, {0xc6, 0x06, -1, -1, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(store_ip + 2U)) == kick_variable,
                     "kicker constant store uses a different kick-strength variable");
        data.kicker_hit.has_kick_constant_when_y_at_least = true;
        data.kicker_hit.kick_constant = reader.code_u8(static_cast<std::uint16_t>(store_ip + 4U));
        add_provenance(data, "kicker.kick_constant.cs", store_ip);
        mark_loaded(data, "kicker.kick_constant_when_y_at_least");
    }
    add_provenance(data, "kicker.hit.cs", metadata.kicker_hit_ip);
    mark_loaded(data, "kicker");

    // Plunger charge/lane and the explicitly different launch-flag variation.
    if (metadata.plunger_ip != no_offset) {
        const std::uint16_t plunger_ip = metadata.plunger_ip;
        reader.expect_code(plunger_ip, {0x81, 0x3e, -1, -1, -1, -1, -1, -1,
                                        0x83, 0x06, -1, -1, -1});
        data.plunger.charge_variable = reader.code_u16(static_cast<std::uint16_t>(plunger_ip + 2U));
        data.plunger.maximum = reader.code_u16(static_cast<std::uint16_t>(plunger_ip + 4U));
        const std::uint8_t branch = reader.code_u8(static_cast<std::uint16_t>(plunger_ip + 6U));
        require_data(branch == 0x77 || branch == 0x73, "unknown plunger comparison branch");
        data.plunger.add_while_equal = branch == 0x77;
        data.plunger.step = reader.code_u8(static_cast<std::uint16_t>(plunger_ip + 12U));
        data.plunger.kind = PlungerKind::charge;
        data.plunger.charge_available = true;
        data.plunger_ip = plunger_ip;
        // mov ax, [charge]; shr ax, shift; add ax, row; then the sprite is drawn there.
        const std::uint32_t sprite_ip = static_cast<std::uint32_t>(plunger_ip) + 13U;
        reader.expect_code(sprite_ip, {0xa1, -1, -1, 0xc1, 0xe8, -1, 0x05, -1, -1});
        require_data(reader.code_u16(sprite_ip + 1U) == data.plunger.charge_variable,
                     "plunger sprite does not follow the charge");
        data.plunger.sprite_shift = reader.code_u8(sprite_ip + 5U);
        data.plunger.sprite_row = reader.code_u16(sprite_ip + 7U);
        require_data(data.plunger.sprite_shift < 16U && data.plunger.sprite_row < physics_playfield_height,
                     "plunger sprite row is out of range");
        add_provenance(data, "plunger.cs", plunger_ip);
        mark_loaded(data, "plunger.charge");

        const std::uint16_t lane_ip = metadata.lane_ip;
        require_data(lane_ip != no_offset, "charged plunger has no lane metadata");
        reader.expect_code(lane_ip, {0x81, 0x3e, -1, -1, -1, -1, 0x72, -1,
                                     0x81, 0x3e, -1, -1, -1, -1, 0x72, -1});
        require_data(reader.code_u16(static_cast<std::uint16_t>(lane_ip + 2U)) == metadata.ball_variables.x &&
                         reader.code_u16(static_cast<std::uint16_t>(lane_ip + 10U)) == metadata.ball_variables.y,
                     "plunger lane variables do not match the ball arrays");
        data.plunger.lane_minimum_x = reader.code_u16(static_cast<std::uint16_t>(lane_ip + 4U));
        data.plunger.lane_minimum_y = reader.code_u16(static_cast<std::uint16_t>(lane_ip + 12U));
        data.plunger.lane_available = true;

        const auto layer_gate = [&]() {
            if (lane_ip < 7) return false;
            const std::uint32_t ip = static_cast<std::uint32_t>(lane_ip) - 7U;
            return reader.code_u8(ip) == 0x80 && reader.code_u8(ip + 1U) == 0x3e &&
                   reader.code_u16(ip + 2U) == metadata.wall.level_variable &&
                   reader.code_u8(ip + 4U) == 0x00 &&
                   (reader.code_u8(ip + 5U) == 0x75 || reader.code_u8(ip + 5U) == 0x74);
        };
        data.plunger.lane_layer_test = layer_gate();
        const std::uint32_t active_end = static_cast<std::uint32_t>(lane_ip) -
                                         (data.plunger.lane_layer_test ? 7U : 0U);
        bool active_found = false;
        for (std::uint32_t ip = active_end - 8U; ip + 7U <= active_end; ++ip) {
            const bool short_form = reader.code_u8(ip) == 0x83 && reader.code_u8(ip + 1U) == 0x3e &&
                                    reader.code_u16(ip + 2U) == metadata.ball_variables.active &&
                                    reader.code_u8(ip + 4U) == 0x00 && reader.code_u8(ip + 5U) == 0x74 &&
                                    ip + 7U == active_end;
            const bool word_form = reader.code_u8(ip) == 0x81 && reader.code_u8(ip + 1U) == 0x3e &&
                                   reader.code_u16(ip + 2U) == metadata.ball_variables.active &&
                                   reader.code_u16(ip + 4U) == 0x0000 && reader.code_u8(ip + 6U) == 0x74 &&
                                   ip + 8U == active_end;
            if (short_form || word_form) {
                require_data(!active_found, "ambiguous plunger active-ball gate");
                active_found = true;
            }
        }
        require_data(active_found, "plunger active-ball gate was not found");
        data.plunger.lane_layer_test_known = true;
        mark_loaded(data, "plunger.lane");
        mark_loaded(data, "plunger.lane_layer_test");
        add_provenance(data, "plunger.lane.cs", lane_ip);
    }

    // Serve stores are read in order: y, vy, vx, x, active. This accepts the
    // nonzero-vx EP5/EP6 form instead of treating it as an EP1 fallback.
    if (metadata.serve_ip != no_offset) {
        const std::uint16_t serve_ip = metadata.serve_ip;
        reader.expect_code(serve_ip, {0xc6, 0x06, -1, -1, -1});
        data.serve.delay_variable = reader.code_u16(static_cast<std::uint16_t>(serve_ip + 2U));
        data.serve.delay = reader.code_u8(static_cast<std::uint16_t>(serve_ip + 4U));
        std::uint32_t serve_cursor = static_cast<std::uint32_t>(serve_ip) + 5U;
        std::array<std::uint16_t, 5> variables{};
        std::array<std::int16_t, 5> values{};
        for (std::size_t index = 0; index < values.size(); ++index) {
            reader.expect_code(serve_cursor, {0xc7, 0x06, -1, -1, -1, -1});
            variables[index] = reader.code_u16(serve_cursor + 2U);
            values[index] = reader.code_s16(serve_cursor + 4U);
            serve_cursor += 6U;
        }
        require_data(values[4] == 1, "serve active immediate is not one");
        require_data(variables[0] == metadata.ball_variables.y &&
                         variables[1] == metadata.ball_variables.vy &&
                         variables[2] == metadata.ball_variables.vx &&
                         variables[3] == metadata.ball_variables.x &&
                         variables[4] == metadata.ball_variables.active,
                     "serve stores do not match the ball arrays");
        data.serve.y = values[0];
        data.serve.vy = values[1];
        data.serve.vx = values[2];
        data.serve.x = values[3];
        data.serve.active_variable = variables[4];
        data.serve.available = true;
        if (reader.code_u8(serve_cursor) == 0xc6 && reader.code_u8(serve_cursor + 1U) == 0x06 &&
            reader.code_u16(serve_cursor + 2U) == metadata.wall.level_variable) {
            data.serve.has_layer_override = true;
            data.serve.layer = reader.code_u8(serve_cursor + 4U);
            require_data(data.serve.layer <= 1, "serve layer override must be 0 or 1");
        }
        require_data(data.serve.has_layer_override == metadata.serve_layer_explicit,
                     "serve layer override differs from the verified table metadata");
        data.serve_ip = serve_ip;
        add_provenance(data, "serve.cs", serve_ip);
        mark_loaded(data, "serve");
        if (data.serve.has_layer_override) mark_loaded(data, "serve.layer");
    }

    const std::uint16_t drain_ip = metadata.drain_ip;
    reader.expect_code(drain_ip, {0x81, 0xbd, -1, -1, -1, -1, 0x72, -1});
    data.drain_y = reader.code_u16(static_cast<std::uint16_t>(drain_ip + 4U));
    data.drain_ip = drain_ip;
    add_provenance(data, "drain.cs", drain_ip);
    mark_loaded(data, "drain");

    const auto decode_standard_drain = [&]() {
        require_data(metadata.drain_loop_ip != no_offset && metadata.drain_serve_check_ip != no_offset,
                     "standard drain loop/serve-check metadata is incomplete");
        const std::uint16_t loop_ip = metadata.drain_loop_ip;
        reader.expect_code(loop_ip, {0xbf, -1, -1, 0xb9, 0x00, 0x00});
        const std::uint16_t slot_bytes = reader.code_u16(static_cast<std::uint16_t>(loop_ip + 1U));
        require_data(slot_bytes != 0 && slot_bytes % 2U == 0 && slot_bytes / 2U <= physics_ball_slot_count,
                     "drain loop has an invalid slot count");
        data.drain.slots = static_cast<std::uint8_t>(slot_bytes / 2U);
        data.drain.serve_when_empty_present = true;
        const std::uint16_t serve_check_ip = metadata.drain_serve_check_ip;
        reader.expect_code(serve_check_ip, {0x83, 0xf9, -1, 0x75, -1});
        data.drain.serve_when_empty = reader.code_u8(static_cast<std::uint16_t>(serve_check_ip + 2U));
        require_data(data.drain.serve_when_empty == data.drain.slots,
                     "drain serve threshold differs from the verified empty-slot count");
        add_provenance(data, "drain.slots.cs", loop_ip);
        add_provenance(data, "drain.serve_when_empty.cs", serve_check_ip);
        mark_loaded(data, "drain.slots");
        mark_loaded(data, "drain.serve_when_empty");
    };
    if (metadata.drain_loop_ip != no_offset || metadata.drain_serve_check_ip != no_offset) {
        decode_standard_drain();
    }

    if (metadata.drain_transfer_ip != no_offset) {
        require_data(metadata.drain_transfer_clear_ip != no_offset &&
                         metadata.drain_inactive_clear_ip != no_offset,
                     "EP2 drain transfer metadata is incomplete");
        const std::uint16_t transfer_ip = metadata.drain_transfer_ip;
        reader.expect_code(transfer_ip,
                           {0x83, 0x3e, -1, -1, 0x01, 0x74, 0x4d,
                            0x83, 0x3e, -1, -1, 0x01, 0x75, 0x3a,
                            0x83, 0x3e, -1, -1, 0x01, 0x74, 0x52,
                            0xbb, 0x02, 0x00});
        require_data(reader.code_u16(static_cast<std::uint16_t>(transfer_ip + 2U)) ==
                         metadata.ball_variables.active &&
                         reader.code_u16(static_cast<std::uint16_t>(transfer_ip + 9U)) ==
                             static_cast<std::uint16_t>(metadata.ball_variables.active + 2U) &&
                         reader.code_u16(static_cast<std::uint16_t>(transfer_ip + 16U)) ==
                             static_cast<std::uint16_t>(metadata.ball_variables.active + 4U),
                     "drain transfer active-slot tests do not match slots 0/1/2");

        // Verify the move itself: source active=0, destination active=1, then
        // exactly x/y/vx/vy. Accumulators and layer have no store in this block.
        std::uint32_t drain_cursor = static_cast<std::uint32_t>(transfer_ip) + 24U;
        reader.expect_code(drain_cursor, {0xc7, 0x87, -1, -1, 0x00, 0x00});
        require_data(reader.code_u16(drain_cursor + 2U) == metadata.ball_variables.active,
                     "drain transfer source-active store is invalid");
        drain_cursor += 6U;
        reader.expect_code(drain_cursor, {0xc7, 0x06, -1, -1, 0x01, 0x00});
        require_data(reader.code_u16(drain_cursor + 2U) == metadata.ball_variables.active,
                     "drain transfer destination-active store is invalid");
        drain_cursor += 6U;
        const std::array<std::uint16_t, 4> copied{
            metadata.ball_variables.x, metadata.ball_variables.y,
            metadata.ball_variables.vx, metadata.ball_variables.vy};
        for (const std::uint16_t variable : copied) {
            reader.expect_code(drain_cursor, {0x8b, 0x87, -1, -1, 0xa3, -1, -1});
            require_data(reader.code_u16(drain_cursor + 2U) == variable &&
                             reader.code_u16(drain_cursor + 5U) == variable,
                         "drain transfer copies an unexpected ball field");
            drain_cursor += 7U;
        }
        require_data(drain_cursor == metadata.drain_transfer_clear_ip,
                     "drain transfer contains stores beyond x/y/vx/vy");
        reader.expect_code(drain_cursor, {0xc6, 0x06, -1, -1, 0x00});
        const std::uint16_t rule_variable = reader.code_u16(drain_cursor + 2U);
        reader.expect_code(metadata.drain_inactive_clear_ip, {0xc6, 0x06, -1, -1, 0x00});
        require_data(reader.code_u16(static_cast<std::uint16_t>(metadata.drain_inactive_clear_ip + 2U)) ==
                         rule_variable,
                     "drain transfer clear branches use different rule variables");

        // Verify the alternate slot-2 source and the slot-0-active/both-source-
        // inactive clear branch between the two clear stores.
        const std::uint32_t alternate = static_cast<std::uint32_t>(metadata.drain_transfer_clear_ip) + 5U;
        reader.expect_code(alternate,
                           {0xeb, 0x20, 0x90,
                            0x83, 0x3e, -1, -1, 0x01, 0x75, 0x18,
                            0xbb, 0x04, 0x00, 0xeb, 0xc4,
                            0x83, 0x3e, -1, -1, 0x01, 0x74, 0x0c,
                            0x83, 0x3e, -1, -1, 0x01, 0x74, 0x05});
        require_data(reader.code_u16(alternate + 5U) ==
                         static_cast<std::uint16_t>(metadata.ball_variables.active + 4U) &&
                         reader.code_u16(alternate + 17U) ==
                             static_cast<std::uint16_t>(metadata.ball_variables.active + 2U) &&
                         reader.code_u16(alternate + 24U) ==
                             static_cast<std::uint16_t>(metadata.ball_variables.active + 4U) &&
                         alternate + 29U == metadata.drain_inactive_clear_ip,
                     "drain transfer alternate/clear branches are not the verified EP2 path");

        data.drain.clear_layer_on_drain = false;
        data.drain.transfer.available = true;
        data.drain.transfer.from_slots = {1, 2};
        data.drain.transfer.to_slot = 0;
        data.drain.transfer.copy_x = true;
        data.drain.transfer.copy_y = true;
        data.drain.transfer.copy_vx = true;
        data.drain.transfer.copy_vy = true;
        data.drain.transfer.source_active_after = 0;
        data.drain.transfer.has_rule_variable = true;
        data.drain.transfer.rule_variable = rule_variable;
        data.rule_variables.push_back({rule_variable, 1, reader.ds_u8(rule_variable)});
        add_provenance(data, "drain.transfer.cs", transfer_ip);
        add_provenance(data, "drain.rule_variable.ds", rule_variable);
        mark_loaded(data, "drain.transfer");
        mark_loaded(data, "drain.rule_variables");
    }

    const std::uint16_t nudge_ip = metadata.nudge_ip;
    reader.expect_code(nudge_ip, {0x80, 0x06, -1, -1, -1, 0xc6, 0x06, -1, -1, -1, 0x83, 0x2e});
    data.nudge.tilt_add = reader.code_u8(static_cast<std::uint16_t>(nudge_ip + 4U));
    data.nudge.frames = reader.code_u8(static_cast<std::uint16_t>(nudge_ip + 9U));
    reader.expect_code(metadata.tilt_ip,
                       {0x80, 0x3e, -1, -1, -1, 0x76, -1, 0x80, 0x3e, -1, -1, 0x01, 0x74});
    data.nudge.tilt_threshold = reader.code_u8(static_cast<std::uint16_t>(metadata.tilt_ip + 4U));
    mark_loaded(data, "nudge");
    if (metadata.nudge_lane_ip != no_offset) {
        const std::uint16_t lane_ip = metadata.nudge_lane_ip;
        reader.expect_code(lane_ip, {0x81, 0x3e, -1, -1, -1, -1, 0x72, 0x07,
                                     0x83, 0x3e, -1, -1, -1, 0x77});
        data.nudge.lane_minimum_x = reader.code_u16(static_cast<std::uint16_t>(lane_ip + 4U));
        data.nudge.lane_maximum_y = reader.code_u8(static_cast<std::uint16_t>(lane_ip + 12U));
        data.nudge.lane_available = true;
        add_provenance(data, "nudge.lane.cs", lane_ip);
        mark_loaded(data, "nudge.lane");
    }

    const std::uint16_t ball_ball_ip = metadata.ball_ball_ip;
    reader.expect_code(ball_ball_ip,
                       {0xc7, 0x06, -1, -1, -1, -1, 0xc7, 0x06, -1, -1, -1, -1, 0x83, 0x3e});
    require_data(reader.code_u16(static_cast<std::uint16_t>(ball_ball_ip + 2U)) == parameter_block &&
                     reader.code_u16(static_cast<std::uint16_t>(ball_ball_ip + 8U)) ==
                         static_cast<std::uint16_t>(parameter_block + 2U),
                 "ball-ball divisor does not target parameter words 0 and 1");
    data.ball_ball.divisor = reader.code_s16(static_cast<std::uint16_t>(ball_ball_ip + 4U));
    require_data(data.ball_ball.divisor == reader.code_s16(static_cast<std::uint16_t>(ball_ball_ip + 10U)),
                 "ball-ball divisor writes differ");
    data.ball_ball.maximum_dx = static_cast<std::int16_t>(data.ball.width);
    data.ball_ball.maximum_dy = static_cast<std::int16_t>(data.ball.height);
    mark_loaded(data, "ball_ball");

    // Initial contents of all five DS slots, including stale inactive slots.
    for (std::size_t index = 0; index < data.initial_balls.size(); ++index) {
        const std::uint32_t stride = static_cast<std::uint32_t>(index * 2U);
        auto& ball = data.initial_balls[index];
        ball.active = reader.ds_u16(metadata.ball_variables.active + stride);
        ball.x = reader.ds_s16(metadata.ball_variables.x + stride);
        ball.y = reader.ds_s16(metadata.ball_variables.y + stride);
        ball.vx = reader.ds_s16(metadata.ball_variables.vx + stride);
        ball.vy = reader.ds_s16(metadata.ball_variables.vy + stride);
        ball.accx = reader.ds_s16(accx_variable + stride);
        ball.accy = reader.ds_s16(accy_variable + stride);
        ball.layer = reader.ds_u8(metadata.wall.level_variable + stride);
    }
    mark_loaded(data, "ball_slots");
    mark_loaded(data, "provenance");
}

} // namespace

PhysicsData load_physics_data(const TableAssets& assets) {
    const auto& metadata = metadata_for(assets.table);
    const int table = assets.table;
    if (!assets.version.supported || assets.version.development_override ||
        assets.version.actual_sha256 != assets.version.expected_sha256 ||
        assets.version.expected_sha256 != core::expected_table_sha256(table)) {
        throw core::FormatError("EP" + std::to_string(table) +
                                " physics refuses an unknown or development-override executable hash");
    }
    if (assets.executable.entry_cs() != metadata.code_segment ||
        assets.executable.data_segment() != metadata.data_segment) {
        throw core::FormatError("EP" + std::to_string(table) +
                                " physics segments differ from the verified table metadata");
    }

    ExeReader reader(assets.executable, table, metadata.code_segment, metadata.data_segment);
    PhysicsData data;
    reset_real_data(data, table);
    data.source_sha256 = assets.version.actual_sha256;
    data.code_segment = metadata.code_segment;
    data.data_segment = metadata.data_segment;
    decode_real_data(assets, metadata, reader, data);
    validate_physics_data(data);
    return data;
}

PhysicsData load_physics_data(const core::DataDirectory& data, const int table,
                              const TableLoadOptions& options) {
    const auto assets = load_table_assets(data, table, options);
    return load_physics_data(assets);
}

} // namespace epic::engine
