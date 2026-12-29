#include "game/ep1_dmd_semantics.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>

namespace epic::game {
namespace {

// This is a small decoder for the canonical instruction forms used by the
// reviewed routines. Layout-preserving semantically equivalent supported
// encodings are accepted at fixed instruction addresses and range lengths;
// different-length encodings are rejected. This is not a byte-encoding identity
// check. It produces an operand-level representation and never runs or
// symbolically executes the instruction stream. One ES override is accepted only
// for an expected explicit memory operand; one F3 is accepted only before AB
// STOSW. Repeated, conflicting, misplaced and all other prefixes fail closed.
// Entry DS setup and required MZ relocations are validated separately.
// Expectations below are small operand-level semantic signatures, not raw
// commercial routine blobs or execution-derived output oracles.
enum class Reg : std::uint8_t {
    none,
    al,
    cl,
    dl,
    bl,
    ah,
    ch,
    dh,
    bh,
    ax,
    cx,
    dx,
    bx,
    sp,
    bp,
    si,
    di,
    es,
    cs,
    ss,
    ds,
};

enum class Segment : std::uint8_t { none, es, cs, ss, ds };
enum class OperandKind : std::uint8_t { none, reg, imm, mem };

struct Operand {
    OperandKind kind = OperandKind::none;
    std::uint8_t size = 0; // bytes; immediates are normalized to this width
    Reg reg = Reg::none;
    std::int32_t imm = 0;
    Segment segment = Segment::none;
    bool segment_override = false;
    Reg base = Reg::none;
    Reg index = Reg::none;
    std::int32_t disp = 0;
    bool absolute = false;

    bool operator==(const Operand&) const = default;
};

enum class Mnemonic : std::uint8_t {
    invalid,
    add,
    sub,
    xor_,
    cmp,
    mov,
    lea,
    inc,
    dec,
    push,
    pop,
    pushaw,
    popaw,
    nop,
    jcc,
    jmp,
    lcall,
    ret,
    retf,
    out,
    mul,
    div,
    shl_one,
    shl_imm,
    shl_cl,
    shr_one,
    shr_imm,
    shr_cl,
    rep_stosw,
    stosw,
    cli,
};

struct Instruction {
    std::uint32_t address = 0;
    std::uint8_t size = 0;
    Mnemonic mnemonic = Mnemonic::invalid;
    std::array<Operand, 2> operands{};
    std::uint8_t operand_count = 0;
    std::uint8_t condition = 0xff;
    std::int32_t target = -1;
    std::uint16_t far_segment = 0;
};

constexpr std::array<Reg, 8> reg8{Reg::al, Reg::cl, Reg::dl, Reg::bl,
                                  Reg::ah, Reg::ch, Reg::dh, Reg::bh};
constexpr std::array<Reg, 8> reg16{Reg::ax, Reg::cx, Reg::dx, Reg::bx,
                                   Reg::sp, Reg::bp, Reg::si, Reg::di};
constexpr std::array<Reg, 4> segment_regs{Reg::es, Reg::cs, Reg::ss, Reg::ds};

std::uint8_t reg_size(const Reg reg) {
    if (reg >= Reg::al && reg <= Reg::bh) {
        return 1;
    }
    return reg == Reg::none ? 0 : 2;
}

Operand R(const Reg reg) {
    Operand result;
    result.kind = OperandKind::reg;
    result.reg = reg;
    result.size = reg_size(reg);
    return result;
}

Operand I(const std::int32_t value, const std::uint8_t size) {
    Operand result;
    result.kind = OperandKind::imm;
    result.size = size;
    const std::uint32_t mask = size == 1 ? 0xffU : 0xffffU;
    result.imm = static_cast<std::int32_t>(static_cast<std::uint32_t>(value) & mask);
    return result;
}

Segment default_segment(const Reg base, const Reg index) {
    return base == Reg::bp || index == Reg::bp ? Segment::ss : Segment::ds;
}

Operand make_mem(const std::uint8_t size, const Reg base, const Reg index,
                 const std::int32_t disp, const Segment segment,
                 const bool absolute = false) {
    Operand result;
    result.kind = OperandKind::mem;
    result.size = size;
    result.base = base;
    result.index = index;
    result.disp = disp;
    result.absolute = absolute;
    result.segment_override = segment != Segment::none;
    result.segment = segment == Segment::none ? default_segment(base, index) : segment;
    return result;
}

Operand M(const std::uint8_t size, const Reg base, const Reg index, const std::int32_t disp,
          const Segment segment = Segment::none) {
    return make_mem(size, base, index, disp, segment);
}

Operand A(const std::uint16_t address, const std::uint8_t size,
          const Segment segment = Segment::none) {
    return make_mem(size, Reg::none, Reg::none, address, segment, true);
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
        if (!ok) {
            return 0;
        }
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
    result.mem.base = bases[result.rm];
    result.mem.index = indices[result.rm];
    bool absolute = false;
    std::int32_t displacement = 0;
    if (result.mod == 0 && result.rm == 6) {
        result.mem.base = Reg::none;
        result.mem.index = Reg::none;
        displacement = cursor.u16();
        absolute = true;
    } else if (result.mod == 1) {
        displacement = cursor.s8();
    } else if (result.mod == 2) {
        displacement = cursor.s16();
    }
    result.mem = make_mem(0, result.mem.base, result.mem.index, displacement, segment, absolute);
    return result;
}

Operand rm_operand(const ModRM& modrm, const std::uint8_t size) {
    if (modrm.memory) {
        Operand result = modrm.mem;
        result.size = size;
        return result;
    }
    return R(size == 1 ? reg8[modrm.rm] : reg16[modrm.rm]);
}

void set_operand(Instruction& instruction, const Operand& operand) {
    if (instruction.operand_count < instruction.operands.size()) {
        instruction.operands[instruction.operand_count++] = operand;
    } else {
        instruction.operand_count = static_cast<std::uint8_t>(instruction.operands.size() + 1U);
    }
}

Mnemonic alu_mnemonic(const std::uint8_t operation) {
    switch (operation) {
        case 0: return Mnemonic::add;
        case 5: return Mnemonic::sub;
        case 6: return Mnemonic::xor_;
        case 7: return Mnemonic::cmp;
        default: return Mnemonic::invalid;
    }
}

bool opcode_is(const std::uint8_t op, const std::initializer_list<std::uint8_t> allowed) {
    return std::find(allowed.begin(), allowed.end(), op) != allowed.end();
}

std::int32_t relative_target(const std::uint32_t ip, const std::size_t instruction_size,
                             const std::int32_t displacement) {
    const std::int64_t value = static_cast<std::int64_t>(ip) +
                               static_cast<std::int64_t>(instruction_size) + displacement;
    const std::int64_t wrapped = value % 0x10000;
    return static_cast<std::int32_t>(wrapped < 0 ? wrapped + 0x10000 : wrapped);
}

std::optional<Instruction> decode_instruction(const core::MzImage& executable,
                                               const std::uint16_t code_segment,
                                               const std::uint32_t ip,
                                               const std::uint32_t limit) {
    if (ip >= limit || limit > 0x10000U) {
        return std::nullopt;
    }
    std::size_t available = static_cast<std::size_t>(
        std::min<std::uint32_t>(15U, limit - ip));
    std::span<const std::byte> bytes;
    try {
        // Cap the probe at the real load-image end as well as the reviewed
        // range.  A complete terminal instruction need not have 15 bytes of
        // padding after it, while a truncated instruction still fails below.
        const std::size_t position = executable.image_off(
            code_segment, static_cast<std::uint16_t>(ip));
        if (position >= executable.image_end()) {
            return std::nullopt;
        }
        available = std::min(available, executable.image_end() - position);
        if (available == 0) {
            return std::nullopt;
        }
        bytes = executable.bytes(code_segment, static_cast<std::uint16_t>(ip), available);
    } catch (...) {
        return std::nullopt;
    }
    Cursor cursor{bytes};
    Segment segment = Segment::none;
    bool rep = false;
    std::uint8_t op = 0;
    for (unsigned prefix = 0; prefix < 15; ++prefix) {
        op = cursor.u8();
        switch (op) {
            case 0x26:
                if (segment != Segment::none) {
                    return std::nullopt;
                }
                segment = Segment::es;
                continue;
            case 0x2e:
            case 0x36:
            case 0x3e:
                // Only the ES override occurs in the reviewed signatures.
                return std::nullopt;
            case 0xf3:
                if (rep) {
                    return std::nullopt;
                }
                rep = true;
                continue;
            case 0x64:
            case 0x65:
            case 0x66:
            case 0x67:
            case 0xf0:
            case 0xf2:
                return std::nullopt;
            default:
                break;
        }
        break;
    }
    if (!cursor.ok) {
        return std::nullopt;
    }

    Instruction result;
    result.address = ip;
    const auto finish = [&]() -> std::optional<Instruction> {
        if (rep && op != 0xab) {
            return std::nullopt;
        }
        if (!cursor.ok || cursor.position == 0 || cursor.position > 15 ||
            result.operand_count > result.operands.size()) {
            return std::nullopt;
        }
        if (segment != Segment::none) {
            const bool has_memory = std::any_of(
                result.operands.begin(), result.operands.end(), [](const Operand& operand) {
                    return operand.kind == OperandKind::mem;
                });
            if (!has_memory) {
                return std::nullopt;
            }
        }
        result.size = static_cast<std::uint8_t>(cursor.position);
        return result;
    };
    const auto relative = [&](const std::int32_t displacement) {
        return relative_target(ip, cursor.position, displacement);
    };
    const auto set_branch = [&](const Mnemonic mnemonic, const std::uint8_t condition,
                                const std::int32_t target) {
        result.mnemonic = mnemonic;
        result.condition = condition;
        result.target = target;
    };

    if (op <= 0x3d && (op & 7U) < 6U) {
        if (!opcode_is(op, {0x01, 0x03, 0x2b, 0x2c, 0x32, 0x3c, 0x3d})) {
            return std::nullopt;
        }
        const std::uint8_t operation = static_cast<std::uint8_t>(op >> 3U);
        const std::uint8_t form = static_cast<std::uint8_t>(op & 7U);
        result.mnemonic = alu_mnemonic(operation);
        if (result.mnemonic == Mnemonic::invalid) {
            return std::nullopt;
        }
        if (form < 4) {
            const std::uint8_t size = (form & 1U) == 0 ? 1 : 2;
            const ModRM modrm = read_modrm(cursor, segment);
            const Operand rm = rm_operand(modrm, size);
            const Operand reg = R(size == 1 ? reg8[modrm.reg] : reg16[modrm.reg]);
            if (form < 2) {
                set_operand(result, rm);
                set_operand(result, reg);
            } else {
                set_operand(result, reg);
                set_operand(result, rm);
            }
        } else {
            const std::uint8_t size = form == 4 ? 1 : 2;
            set_operand(result, R(form == 4 ? Reg::al : Reg::ax));
            set_operand(result, I(form == 4 ? cursor.u8() : cursor.u16(), size));
        }
        return finish();
    }

    if (op >= 0x40 && op <= 0x4f) {
        if (!opcode_is(op, {0x41, 0x42, 0x43, 0x47})) {
            return std::nullopt;
        }
        result.mnemonic = op < 0x48 ? Mnemonic::inc : Mnemonic::dec;
        set_operand(result, R(reg16[op & 7U]));
        return finish();
    }
    if (op >= 0x50 && op <= 0x5f) {
        if (!opcode_is(op, {0x50, 0x53, 0x57, 0x58, 0x5b, 0x5f})) {
            return std::nullopt;
        }
        result.mnemonic = op < 0x58 ? Mnemonic::push : Mnemonic::pop;
        set_operand(result, R(reg16[op & 7U]));
        return finish();
    }
    if (op == 0x06 || op == 0x0e || op == 0x16 || op == 0x1e ||
        op == 0x07 || op == 0x17 || op == 0x1f) {
        const bool push = op == 0x06 || op == 0x0e || op == 0x16 || op == 0x1e;
        const std::uint8_t index = op == 0x06 || op == 0x07 ? 0
                                     : op == 0x0e ? 1
                                                  : op == 0x16 || op == 0x17 ? 2 : 3;
        result.mnemonic = push ? Mnemonic::push : Mnemonic::pop;
        set_operand(result, R(segment_regs[index]));
        return finish();
    }
    if (op == 0x60 || op == 0x61) {
        result.mnemonic = op == 0x60 ? Mnemonic::pushaw : Mnemonic::popaw;
        return finish();
    }
    if (op >= 0x70 && op <= 0x7f) {
        const std::int8_t displacement = cursor.s8();
        set_branch(Mnemonic::jcc, static_cast<std::uint8_t>(op & 0x0fU), relative(displacement));
        return finish();
    }
    if (op >= 0x80 && op <= 0x83) {
        if (op == 0x82) {
            return std::nullopt;
        }
        const ModRM modrm = read_modrm(cursor, segment);
        result.mnemonic = alu_mnemonic(modrm.reg);
        if (result.mnemonic == Mnemonic::invalid) {
            return std::nullopt;
        }
        const std::uint8_t size = op == 0x80 ? 1 : 2;
        const Operand rm = rm_operand(modrm, size);
        std::int32_t immediate = 0;
        if (op == 0x81) {
            immediate = cursor.u16();
        } else if (op == 0x83) {
            immediate = cursor.s8();
        } else {
            immediate = cursor.u8();
        }
        set_operand(result, rm);
        set_operand(result, I(immediate, size));
        return finish();
    }
    if (op >= 0x88 && op <= 0x8b) {
        if (op == 0x88) {
            return std::nullopt;
        }
        const std::uint8_t size = (op & 1U) == 0 ? 1 : 2;
        const ModRM modrm = read_modrm(cursor, segment);
        const Operand rm = rm_operand(modrm, size);
        const Operand reg = R(size == 1 ? reg8[modrm.reg] : reg16[modrm.reg]);
        result.mnemonic = Mnemonic::mov;
        if (op <= 0x89) {
            set_operand(result, rm);
            set_operand(result, reg);
        } else {
            set_operand(result, reg);
            set_operand(result, rm);
        }
        return finish();
    }
    if (op == 0x8c || op == 0x8e) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg >= segment_regs.size() || (op == 0x8e && modrm.reg == 1)) {
            return std::nullopt;
        }
        const Operand rm = rm_operand(modrm, 2);
        const Operand sreg = R(segment_regs[modrm.reg]);
        result.mnemonic = Mnemonic::mov;
        if (op == 0x8c) {
            set_operand(result, rm);
            set_operand(result, sreg);
        } else {
            set_operand(result, sreg);
            set_operand(result, rm);
        }
        return finish();
    }
    if (op == 0x8d) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (!modrm.memory) {
            return std::nullopt;
        }
        result.mnemonic = Mnemonic::lea;
        set_operand(result, R(reg16[modrm.reg]));
        Operand memory = modrm.mem;
        memory.size = 2;
        set_operand(result, memory);
        return finish();
    }
    if (op == 0x90) {
        result.mnemonic = Mnemonic::nop;
        return finish();
    }
    if (op == 0x9a) {
        const std::uint16_t offset = cursor.u16();
        const std::uint16_t segment_value = cursor.u16();
        result.mnemonic = Mnemonic::lcall;
        result.target = offset;
        result.far_segment = segment_value;
        return finish();
    }
    if (op >= 0xa0 && op <= 0xa3) {
        if (op == 0xa3) {
            return std::nullopt;
        }
        const std::uint8_t size = (op & 1U) == 0 ? 1 : 2;
        const Operand memory = A(cursor.u16(), size, segment);
        const Operand accumulator = R(size == 1 ? Reg::al : Reg::ax);
        result.mnemonic = Mnemonic::mov;
        if (op < 0xa2) {
            set_operand(result, accumulator);
            set_operand(result, memory);
        } else {
            set_operand(result, memory);
            set_operand(result, accumulator);
        }
        return finish();
    }
    if (op == 0xab) {
        if (!rep) {
            return std::nullopt;
        }
        result.mnemonic = Mnemonic::rep_stosw;
        return finish();
    }
    if (op >= 0xb0 && op <= 0xbf) {
        if (!opcode_is(op, {0xb0, 0xb1, 0xb2, 0xb4, 0xb8, 0xb9, 0xba, 0xbb, 0xbe, 0xbf})) {
            return std::nullopt;
        }
        const std::uint8_t size = op < 0xb8 ? 1 : 2;
        result.mnemonic = Mnemonic::mov;
        set_operand(result, R(size == 1 ? reg8[op & 7U] : reg16[op & 7U]));
        set_operand(result, I(size == 1 ? cursor.u8() : cursor.u16(), size));
        return finish();
    }
    if (op == 0xc3 || op == 0xcb) {
        result.mnemonic = op == 0xc3 ? Mnemonic::ret : Mnemonic::retf;
        return finish();
    }
    if (op == 0xc6 || op == 0xc7) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg != 0) {
            return std::nullopt;
        }
        const std::uint8_t size = op == 0xc6 ? 1 : 2;
        result.mnemonic = Mnemonic::mov;
        set_operand(result, rm_operand(modrm, size));
        set_operand(result, I(size == 1 ? cursor.u8() : cursor.u16(), size));
        return finish();
    }
    if (op == 0xc0 || op == 0xc1 || op == 0xd0 || op == 0xd1 || op == 0xd2 || op == 0xd3) {
        if (!opcode_is(op, {0xc1, 0xd1, 0xd2})) {
            return std::nullopt;
        }
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg != 4 && modrm.reg != 5) {
            return std::nullopt;
        }
        const bool left = modrm.reg == 4;
        const std::uint8_t size = op == 0xc0 || op == 0xd0 || op == 0xd2 ? 1 : 2;
        if (op == 0xc0 || op == 0xc1) {
            result.mnemonic = left ? Mnemonic::shl_imm : Mnemonic::shr_imm;
            set_operand(result, rm_operand(modrm, size));
            set_operand(result, I(cursor.u8(), 1));
        } else if (op == 0xd0 || op == 0xd1) {
            result.mnemonic = left ? Mnemonic::shl_one : Mnemonic::shr_one;
            set_operand(result, rm_operand(modrm, size));
            set_operand(result, I(1, 1));
        } else {
            result.mnemonic = left ? Mnemonic::shl_cl : Mnemonic::shr_cl;
            set_operand(result, rm_operand(modrm, size));
            set_operand(result, R(Reg::cl));
        }
        return finish();
    }
    if (op == 0xe9 || op == 0xeb) {
        const std::int32_t displacement = op == 0xeb ? cursor.s8() : cursor.s16();
        set_branch(Mnemonic::jmp, 0xff, relative(displacement));
        return finish();
    }
    if (op == 0xee) {
        result.mnemonic = Mnemonic::out;
        set_operand(result, R(Reg::dx));
        set_operand(result, R(Reg::al));
        return finish();
    }
    if (op == 0xfe || op == 0xff) {
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg > 1) {
            return std::nullopt;
        }
        result.mnemonic = modrm.reg == 0 ? Mnemonic::inc : Mnemonic::dec;
        set_operand(result, rm_operand(modrm, op == 0xfe ? 1 : 2));
        return finish();
    }
    if (op == 0xf6 || op == 0xf7) {
        if (op != 0xf7) {
            return std::nullopt;
        }
        const ModRM modrm = read_modrm(cursor, segment);
        if (modrm.reg != 4 && modrm.reg != 6) {
            return std::nullopt;
        }
        result.mnemonic = modrm.reg == 4 ? Mnemonic::mul : Mnemonic::div;
        set_operand(result, rm_operand(modrm, op == 0xf6 ? 1 : 2));
        return finish();
    }
    if (op == 0xfa) {
        result.mnemonic = Mnemonic::cli;
        return finish();
    }
    if (rep) {
        return std::nullopt;
    }
    return std::nullopt;
}

Instruction E(const std::uint32_t ip, const Mnemonic mnemonic,
              const Operand& first = Operand{}, const Operand& second = Operand{}) {
    Instruction result;
    result.address = ip;
    result.mnemonic = mnemonic;
    if (first.kind != OperandKind::none) {
        set_operand(result, first);
    }
    if (second.kind != OperandKind::none) {
        set_operand(result, second);
    }
    return result;
}

Instruction J(const std::uint32_t ip, const std::uint8_t condition, const std::uint16_t target) {
    Instruction result = E(ip, Mnemonic::jcc);
    result.condition = condition;
    result.target = target;
    return result;
}

Instruction JP(const std::uint32_t ip, const std::uint16_t target) {
    Instruction result = E(ip, Mnemonic::jmp);
    result.target = target;
    return result;
}

Instruction FC(const std::uint32_t ip, const std::uint16_t segment, const std::uint16_t target) {
    Instruction result = E(ip, Mnemonic::lcall);
    result.far_segment = segment;
    result.target = target;
    return result;
}

bool same_semantics(const Instruction& actual, const Instruction& expected) {
    return actual.mnemonic == expected.mnemonic &&
           actual.operand_count == expected.operand_count &&
           actual.operands == expected.operands && actual.condition == expected.condition &&
           actual.target == expected.target && actual.far_segment == expected.far_segment;
}

class RoutineValidator {
public:
    RoutineValidator(const core::MzImage& executable, const std::uint16_t code_segment,
                     const std::uint32_t begin, const std::uint32_t end)
        : executable_(executable), code_segment_(code_segment), ip_(begin), end_(end) {}

    void expect(const Instruction& expected) {
        if (!ok_) {
            return;
        }
        if (expected.address != ip_ || ip_ >= end_) {
            ok_ = false;
            return;
        }
        const auto actual = decode_instruction(executable_, code_segment_, ip_, end_);
        if (!actual || !same_semantics(*actual, expected)) {
            ok_ = false;
            return;
        }
        ip_ += actual->size;
    }

    bool finish() const noexcept { return ok_ && ip_ == end_; }

private:
    const core::MzImage& executable_;
    std::uint16_t code_segment_;
    std::uint32_t ip_;
    std::uint32_t end_;
    bool ok_ = true;
};

std::optional<Instruction> instruction_at(const core::MzImage& executable,
                                          const std::uint16_t code_segment,
                                          const std::uint32_t ip) {
    return decode_instruction(executable, code_segment, ip,
                              std::min<std::uint32_t>(0x10000U, ip + 15U));
}

constexpr std::uint16_t effect_address = 0x0b3a;
constexpr std::uint16_t step_address = 0x0b3b;
constexpr std::uint16_t counter_address = 0x0b3d;
constexpr std::uint16_t fade_address = 0x0b3f;
constexpr std::uint16_t velocity_address = 0x0b40;
constexpr std::uint16_t wave_address = 0x0bf6;
constexpr std::uint16_t scratch_address = 0x10c0;
constexpr std::uint16_t list_address = 0x10c2;
constexpr std::uint16_t delay_address = 0x4586;
constexpr std::uint16_t sound_rate_address = 0x0adc;
constexpr std::uint16_t object_segment = 0x2623;
constexpr std::uint16_t object_pointer = 0x050c;
constexpr std::int32_t font8_displacement = -0x43da;
constexpr std::int32_t font5_displacement = -0x41a2;

// Condition codes are the low nibble of the 16-bit Jcc opcode.
constexpr std::uint8_t cc_jb = 0x02;
constexpr std::uint8_t cc_jae = 0x03;
constexpr std::uint8_t cc_je = 0x04;
constexpr std::uint8_t cc_jne = 0x05;
constexpr std::uint8_t cc_jbe = 0x06;
constexpr std::uint8_t cc_ja = 0x07;
constexpr std::uint8_t cc_jl = 0x0c;

enum class FontKind : std::uint8_t { font8, font5 };

struct FontLabels {
    std::uint16_t entry = 0;
    std::uint16_t body = 0;
    std::uint16_t stride = 0;
    std::uint16_t mov_bx = 0;
    std::uint16_t set_cl = 0;
    std::uint16_t column = 0;
    std::uint16_t push_bx = 0;
    std::uint16_t push_di = 0;
    std::uint16_t load = 0;
    std::uint16_t shift = 0;
    std::uint16_t jae = 0;
    std::uint16_t store = 0;
    std::uint16_t add_si = 0;
    std::uint16_t row_add = 0;
    std::uint16_t inc_bx = 0;
    std::uint16_t dec_dl = 0;
    std::uint16_t row_jne = 0;
    std::uint16_t pop_di = 0;
    std::uint16_t pop_bx = 0;
    std::uint16_t col_add = 0;
    std::uint16_t inc_cl = 0;
    std::uint16_t cmp_cl = 0;
    std::uint16_t col_jne = 0;
    std::uint16_t after_col = 0;
    std::uint16_t tail_pop_bx = 0;
    std::uint16_t store_pointer = 0;
    std::uint16_t pop_ds = 0;
    std::uint16_t inc_outer_bx = 0;
    std::uint16_t next_load = 0;
    std::uint16_t next_cmp = 0;
    std::uint16_t next_jbe = 0;
    std::uint16_t next_sub = 0;
    std::uint16_t next_zero = 0;
    std::uint16_t next_jne = 0;
    std::uint16_t term0 = 0;
    std::uint16_t term1 = 0;
    std::uint16_t term2 = 0;
    std::uint16_t ret = 0;
};

std::uint16_t plus_ip(const std::uint16_t base, const std::uint32_t offset) {
    return static_cast<std::uint16_t>(static_cast<std::uint32_t>(base) + offset);
}

FontLabels font_labels(const std::uint16_t entry, const FontKind kind, const bool append) {
    FontLabels l;
    l.entry = entry;
    l.body = plus_ip(entry, append ? 0x25U : 0x0cU);
    const std::uint32_t extra = kind == FontKind::font8 ? 0U : 2U;
    l.stride = plus_ip(l.body, 0x0b);
    l.mov_bx = plus_ip(l.body, 0x0e + extra);
    l.set_cl = plus_ip(l.body, 0x10 + extra);
    l.column = plus_ip(l.body, 0x12 + extra);
    l.push_bx = plus_ip(l.column, 2);
    l.push_di = plus_ip(l.push_bx, 1);
    l.load = plus_ip(l.push_di, 1);
    l.shift = plus_ip(l.load, 4);
    l.jae = plus_ip(l.shift, 2);
    l.store = plus_ip(l.jae, 2);
    l.add_si = plus_ip(l.store, 3);
    l.row_add = plus_ip(l.add_si, 3);
    l.inc_bx = plus_ip(l.row_add, 4);
    l.dec_dl = plus_ip(l.inc_bx, 1);
    l.row_jne = plus_ip(l.dec_dl, 2);
    l.pop_di = plus_ip(l.row_jne, 2);
    l.pop_bx = plus_ip(l.pop_di, 1);
    l.col_add = plus_ip(l.pop_bx, 1);
    l.inc_cl = plus_ip(l.col_add, 3);
    l.cmp_cl = plus_ip(l.inc_cl, 2);
    l.col_jne = plus_ip(l.cmp_cl, 3);
    l.after_col = plus_ip(l.col_jne, 2);
    // font8 and append-font5 use a three-byte ADD; primary font5 uses INC.
    l.tail_pop_bx = plus_ip(l.after_col,
                            kind == FontKind::font8 ? 3U : (append ? 3U : 1U));
    l.store_pointer = plus_ip(l.tail_pop_bx, 1);
    l.pop_ds = plus_ip(l.store_pointer, 4);
    l.inc_outer_bx = plus_ip(l.pop_ds, 1);
    l.next_load = plus_ip(l.inc_outer_bx, 1);
    l.next_cmp = plus_ip(l.next_load, 2);
    l.next_jbe = plus_ip(l.next_cmp, 2);
    l.next_sub = plus_ip(l.next_jbe, 2);
    l.next_zero = plus_ip(l.next_sub, 2);
    l.next_jne = plus_ip(l.next_zero, 2);
    l.term0 = plus_ip(l.next_jne, 2);
    l.term1 = plus_ip(l.term0, 5);
    l.term2 = plus_ip(l.term1, 6);
    l.ret = plus_ip(l.term2, 6);
    return l;
}

bool validate_font_routine(const core::MzImage& executable, const std::uint16_t code_segment,
                           const std::uint16_t entry, const FontKind kind, const bool append) {
    const FontLabels l = font_labels(entry, kind, append);
    RoutineValidator v(executable, code_segment, entry, plus_ip(l.ret, 1));
    const std::int32_t displacement = kind == FontKind::font8 ? font8_displacement
                                                               : font5_displacement;
    const std::uint8_t rows = kind == FontKind::font8 ? 7 : 5;
    const std::uint8_t columns = kind == FontKind::font8 ? 8 : 6;

    if (!append) {
        v.expect(E(l.entry, Mnemonic::mov, R(Reg::ax), R(Reg::ds)));
        v.expect(E(plus_ip(l.entry, 2), Mnemonic::mov, R(Reg::es), R(Reg::ax)));
        v.expect(E(plus_ip(l.entry, 4), Mnemonic::mov, R(Reg::al),
                   M(1, Reg::bx, Reg::none, 0)));
        v.expect(E(plus_ip(l.entry, 6), Mnemonic::cmp, R(Reg::al), I(0x60, 1)));
        v.expect(J(plus_ip(l.entry, 8), cc_jbe, l.body));
        v.expect(E(plus_ip(l.entry, 10), Mnemonic::sub, R(Reg::al), I(0x20, 1)));
    } else {
        v.expect(E(l.entry, Mnemonic::mov, R(Reg::ax), R(Reg::ds)));
        v.expect(E(plus_ip(l.entry, 2), Mnemonic::mov, R(Reg::es), R(Reg::ax)));
        v.expect(E(plus_ip(l.entry, 4), Mnemonic::push, R(Reg::ds)));
        v.expect(E(plus_ip(l.entry, 5), Mnemonic::mov, R(Reg::ax), I(object_segment, 2)));
        v.expect(E(plus_ip(l.entry, 8), Mnemonic::mov, R(Reg::ds), R(Reg::ax)));
        v.expect(E(plus_ip(l.entry, 10), Mnemonic::mov, R(Reg::si), A(object_pointer, 2)));
        v.expect(E(plus_ip(l.entry, 14), Mnemonic::mov, A(object_pointer, 2), I(0, 2)));
        v.expect(E(plus_ip(l.entry, 20), Mnemonic::pop, R(Reg::ds)));
        v.expect(E(plus_ip(l.entry, 21), Mnemonic::cmp, R(Reg::si), I(0, 2)));
        v.expect(J(plus_ip(l.entry, 24), cc_jne, plus_ip(l.entry, 0x1d)));
        v.expect(JP(plus_ip(l.entry, 26), l.ret));
        v.expect(E(plus_ip(l.entry, 28), Mnemonic::nop));
        v.expect(E(plus_ip(l.entry, 0x1d), Mnemonic::mov, R(Reg::al),
                   M(1, Reg::bx, Reg::none, 0)));
        v.expect(E(plus_ip(l.entry, 0x1f), Mnemonic::cmp, R(Reg::al), I(0x60, 1)));
        v.expect(J(plus_ip(l.entry, 0x21), cc_jbe, l.body));
        v.expect(E(plus_ip(l.entry, 0x23), Mnemonic::sub, R(Reg::al), I(0x20, 1)));
    }

    v.expect(E(l.body, Mnemonic::push, R(Reg::ds)));
    v.expect(E(plus_ip(l.body, 1), Mnemonic::push, R(Reg::bx)));
    v.expect(E(plus_ip(l.body, 2), Mnemonic::mov, R(Reg::cx), I(object_segment, 2)));
    v.expect(E(plus_ip(l.body, 5), Mnemonic::mov, R(Reg::ds), R(Reg::cx)));
    v.expect(E(plus_ip(l.body, 7), Mnemonic::sub, R(Reg::al), I(0x20, 1)));
    v.expect(E(plus_ip(l.body, 9), Mnemonic::mov, R(Reg::ah), I(0, 1)));
    if (kind == FontKind::font8) {
        v.expect(E(l.stride, Mnemonic::shl_imm, R(Reg::ax), I(3, 1)));
    } else {
        v.expect(E(l.stride, Mnemonic::mov, R(Reg::bx), I(5, 2)));
        v.expect(E(plus_ip(l.stride, 3), Mnemonic::mul, R(Reg::bx)));
    }
    v.expect(E(l.mov_bx, Mnemonic::mov, R(Reg::bx), R(Reg::ax)));
    v.expect(E(l.set_cl, Mnemonic::mov, R(Reg::cl), I(1, 1)));
    v.expect(E(l.column, Mnemonic::mov, R(Reg::dl), I(rows, 1)));
    v.expect(E(l.push_bx, Mnemonic::push, R(Reg::bx)));
    v.expect(E(l.push_di, Mnemonic::push, R(Reg::di)));
    v.expect(E(l.load, Mnemonic::mov, R(Reg::al),
               M(1, Reg::bx, Reg::none, displacement)));
    v.expect(E(l.shift, Mnemonic::shl_cl, R(Reg::al), R(Reg::cl)));
    v.expect(J(l.jae, cc_jae, l.row_add));
    v.expect(E(l.store, Mnemonic::mov, M(2, Reg::si, Reg::none, 0, Segment::es), R(Reg::di)));
    v.expect(E(l.add_si, Mnemonic::add, R(Reg::si), I(2, 2)));
    v.expect(E(l.row_add, Mnemonic::add, R(Reg::di), I(0x280, 2)));
    v.expect(E(l.inc_bx, Mnemonic::inc, R(Reg::bx)));
    v.expect(E(l.dec_dl, Mnemonic::dec, R(Reg::dl)));
    v.expect(J(l.row_jne, cc_jne, l.load));
    v.expect(E(l.pop_di, Mnemonic::pop, R(Reg::di)));
    v.expect(E(l.pop_bx, Mnemonic::pop, R(Reg::bx)));
    v.expect(E(l.col_add, Mnemonic::add, R(Reg::di), I(2, 2)));
    v.expect(E(l.inc_cl, Mnemonic::inc, R(Reg::cl)));
    v.expect(E(l.cmp_cl, Mnemonic::cmp, R(Reg::cl), I(columns, 1)));
    v.expect(J(l.col_jne, cc_jne, l.column));
    if (kind == FontKind::font8) {
        v.expect(E(l.after_col, Mnemonic::add, R(Reg::di), I(2, 2)));
    } else if (append) {
        v.expect(E(l.after_col, Mnemonic::add, R(Reg::di), I(1, 2)));
    } else {
        v.expect(E(l.after_col, Mnemonic::inc, R(Reg::di)));
    }
    v.expect(E(l.tail_pop_bx, Mnemonic::pop, R(Reg::bx)));
    v.expect(E(l.store_pointer, Mnemonic::mov, A(object_pointer, 2), R(Reg::si)));
    v.expect(E(l.pop_ds, Mnemonic::pop, R(Reg::ds)));
    v.expect(E(l.inc_outer_bx, Mnemonic::inc, R(Reg::bx)));
    v.expect(E(l.next_load, Mnemonic::mov, R(Reg::al), M(1, Reg::bx, Reg::none, 0)));
    v.expect(E(l.next_cmp, Mnemonic::cmp, R(Reg::al), I(0x60, 1)));
    v.expect(J(l.next_jbe, cc_jbe, l.next_zero));
    v.expect(E(l.next_sub, Mnemonic::sub, R(Reg::al), I(0x20, 1)));
    v.expect(E(l.next_zero, Mnemonic::cmp, R(Reg::al), I(0, 1)));
    v.expect(J(l.next_jne, cc_jne, l.body));
    v.expect(E(l.term0, Mnemonic::mov, M(2, Reg::si, Reg::none, 0, Segment::es), I(0, 2)));
    v.expect(E(l.term1, Mnemonic::mov, M(2, Reg::si, Reg::none, 2, Segment::es), I(0, 2)));
    v.expect(E(l.term2, Mnemonic::mov, M(2, Reg::si, Reg::none, 4, Segment::es), I(0, 2)));
    v.expect(E(l.ret, Mnemonic::retf));
    return v.finish();
}

bool validate_dmd_message(const core::MzImage& executable, const std::uint16_t code_segment) {
    RoutineValidator v(executable, code_segment, 0x15de, 0x1679);
    v.expect(E(0x15de, Mnemonic::push, R(Reg::es)));
    v.expect(E(0x15df, Mnemonic::pushaw));
    v.expect(E(0x15e0, Mnemonic::cmp, R(Reg::ah), I(2, 1)));
    v.expect(J(0x15e3, cc_jbe, 0x15eb));
    v.expect(E(0x15e5, Mnemonic::sub, R(Reg::ah), I(3, 1)));
    v.expect(JP(0x15e8, 0x1625));
    v.expect(E(0x15ea, Mnemonic::nop));
    v.expect(E(0x15eb, Mnemonic::mov, R(Reg::cx), I(0, 2)));
    v.expect(E(0x15ee, Mnemonic::push, R(Reg::bx)));
    v.expect(E(0x15ef, Mnemonic::cmp, M(1, Reg::bx, Reg::none, 0), I(0, 1)));
    v.expect(J(0x15f2, cc_je, 0x15ff));
    v.expect(E(0x15f4, Mnemonic::inc, R(Reg::cx)));
    v.expect(E(0x15f5, Mnemonic::inc, R(Reg::bx)));
    v.expect(E(0x15f6, Mnemonic::cmp, R(Reg::cx), I(0x1e, 2)));
    v.expect(J(0x15f9, cc_jbe, 0x15ef));
    v.expect(E(0x15fb, Mnemonic::pop, R(Reg::bx)));
    v.expect(JP(0x15fc, 0x1676));
    v.expect(E(0x15fe, Mnemonic::nop));
    v.expect(E(0x15ff, Mnemonic::pop, R(Reg::bx)));
    v.expect(E(0x1600, Mnemonic::push, R(Reg::ax)));
    v.expect(E(0x1601, Mnemonic::mov, R(Reg::al), I(8, 1)));
    v.expect(E(0x1603, Mnemonic::cmp, R(Reg::ah), I(2, 1)));
    v.expect(J(0x1606, cc_je, 0x1611));
    v.expect(E(0x1608, Mnemonic::mov, R(Reg::al), I(0x0b, 1)));
    v.expect(E(0x160a, Mnemonic::cmp, R(Reg::ah), I(0, 1)));
    v.expect(J(0x160d, cc_je, 0x1611));
    v.expect(E(0x160f, Mnemonic::mov, R(Reg::al), I(0x10, 1)));
    v.expect(E(0x1611, Mnemonic::xor_, R(Reg::ah), R(Reg::ah)));
    v.expect(E(0x1613, Mnemonic::mul, R(Reg::cx)));
    v.expect(E(0x1615, Mnemonic::mov, R(Reg::cx), I(0x140, 2)));
    v.expect(E(0x1618, Mnemonic::sub, R(Reg::cx), R(Reg::ax)));
    v.expect(E(0x161a, Mnemonic::pop, R(Reg::ax)));
    v.expect(E(0x161b, Mnemonic::cmp, R(Reg::cx), I(0, 2)));
    v.expect(J(0x161e, cc_jl, 0x15fc));
    v.expect(E(0x1620, Mnemonic::shr_one, R(Reg::cx), I(1, 1)));
    v.expect(E(0x1622, Mnemonic::inc, R(Reg::cx)));
    v.expect(E(0x1623, Mnemonic::add, R(Reg::di), R(Reg::cx)));
    v.expect(E(0x1625, Mnemonic::mov, A(step_address, 2), I(0, 2)));
    v.expect(E(0x162b, Mnemonic::mov, A(effect_address, 1), R(Reg::al)));
    v.expect(E(0x162e, Mnemonic::lea, R(Reg::si), A(list_address, 2)));
    v.expect(E(0x1632, Mnemonic::cmp, R(Reg::ah), I(2, 1)));
    v.expect(J(0x1635, cc_jne, 0x163f));
    v.expect(FC(0x1637, code_segment, 0x5925));
    v.expect(JP(0x163c, 0x1654));
    v.expect(E(0x163e, Mnemonic::nop));
    v.expect(E(0x163f, Mnemonic::cmp, R(Reg::ah), I(0, 1)));
    v.expect(J(0x1642, cc_je, 0x164c));
    v.expect(FC(0x1644, code_segment, 0x584b));
    v.expect(JP(0x1649, 0x1654));
    v.expect(E(0x164b, Mnemonic::nop));
    v.expect(FC(0x164c, code_segment, 0x58b8));
    v.expect(JP(0x1651, 0x1654));
    v.expect(E(0x1653, Mnemonic::nop));
    v.expect(E(0x1654, Mnemonic::mov, R(Reg::cx), I(0x546, 2)));
    v.expect(E(0x1657, Mnemonic::mov, R(Reg::ax), R(Reg::ds)));
    v.expect(E(0x1659, Mnemonic::mov, R(Reg::es), R(Reg::ax)));
    v.expect(E(0x165b, Mnemonic::mov, R(Reg::ax), I(0, 2)));
    v.expect(E(0x165e, Mnemonic::lea, R(Reg::di), A(delay_address, 2)));
    v.expect(E(0x1662, Mnemonic::rep_stosw));
    v.expect(E(0x1664, Mnemonic::mov, A(counter_address, 2), I(1, 2)));
    v.expect(E(0x166a, Mnemonic::mov, R(Reg::al), I(0xff, 1)));
    v.expect(E(0x166c, Mnemonic::mov, R(Reg::dx), I(0x3c8, 2)));
    v.expect(E(0x166f, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x1670, Mnemonic::inc, R(Reg::dx)));
    v.expect(E(0x1671, Mnemonic::mov, R(Reg::al), I(0x3f, 1)));
    v.expect(E(0x1673, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x1674, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x1675, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x1676, Mnemonic::popaw));
    v.expect(E(0x1677, Mnemonic::pop, R(Reg::es)));
    v.expect(E(0x1678, Mnemonic::ret));
    return v.finish();
}

bool validate_al1(const core::MzImage& executable, const std::uint16_t code_segment) {
    RoutineValidator v(executable, code_segment, 0x3e3f, 0x3edc);
    v.expect(E(0x3e3f, Mnemonic::cmp, A(effect_address, 1), I(1, 1)));
    v.expect(J(0x3e44, cc_je, 0x3e49));
    v.expect(JP(0x3e46, 0x3edc));
    v.expect(E(0x3e49, Mnemonic::inc, A(counter_address, 2)));
    v.expect(E(0x3e4d, Mnemonic::cmp, A(counter_address, 2), I(0xc8, 2)));
    v.expect(J(0x3e53, cc_jae, 0x3e58));
    v.expect(JP(0x3e55, 0x4373));
    v.expect(E(0x3e58, Mnemonic::mov, R(Reg::si), I(0, 2)));
    // The second comparison is intentionally separate: it controls fade init.
    v.expect(E(0x3e5b, Mnemonic::cmp, A(counter_address, 2), I(0xc8, 2)));
    v.expect(J(0x3e61, cc_jne, 0x3e70));
    v.expect(E(0x3e63, Mnemonic::mov, A(fade_address, 1), I(0x3e, 1)));
    v.expect(E(0x3e68, Mnemonic::mov, R(Reg::ax), I(0x700d, 2)));
    v.expect(FC(0x3e6b, code_segment, 0x014a));
    v.expect(E(0x3e70, Mnemonic::mov, R(Reg::al), I(0xff, 1)));
    v.expect(E(0x3e72, Mnemonic::mov, R(Reg::dx), I(0x3c8, 2)));
    v.expect(E(0x3e75, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x3e76, Mnemonic::inc, R(Reg::dx)));
    v.expect(E(0x3e77, Mnemonic::mov, R(Reg::al), A(fade_address, 1)));
    v.expect(E(0x3e7a, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x3e7b, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x3e7c, Mnemonic::out, R(Reg::dx), R(Reg::al)));
    v.expect(E(0x3e7d, Mnemonic::dec, A(fade_address, 1)));
    v.expect(E(0x3e81, Mnemonic::cmp, R(Reg::al), I(1, 1)));
    v.expect(J(0x3e83, cc_ja, 0x3e8b));
    v.expect(E(0x3e85, Mnemonic::mov, A(counter_address, 2), I(0xffff, 2)));
    v.expect(E(0x3e8b, Mnemonic::mov, R(Reg::di), I(0, 2)));
    v.expect(E(0x3e8e, Mnemonic::cmp, M(2, Reg::di, Reg::none, list_address), I(1, 2)));
    v.expect(J(0x3e93, cc_je, 0x3ec4));
    v.expect(E(0x3e95, Mnemonic::mov, R(Reg::ax),
               M(2, Reg::si, Reg::none, velocity_address)));
    v.expect(E(0x3e99, Mnemonic::add, M(2, Reg::di, Reg::none, list_address), R(Reg::ax)));
    v.expect(E(0x3e9d, Mnemonic::mov, R(Reg::dx), I(0, 2)));
    v.expect(E(0x3ea0, Mnemonic::mov, R(Reg::ax), M(2, Reg::di, Reg::none, list_address)));
    v.expect(E(0x3ea4, Mnemonic::mov, R(Reg::cx), I(0x140, 2)));
    v.expect(E(0x3ea7, Mnemonic::div, R(Reg::cx)));
    v.expect(E(0x3ea9, Mnemonic::cmp, R(Reg::dx), I(7, 2)));
    v.expect(J(0x3eac, cc_jb, 0x3ebe));
    v.expect(E(0x3eae, Mnemonic::cmp, R(Reg::dx), I(0x139, 2)));
    v.expect(J(0x3eb2, cc_ja, 0x3ebe));
    v.expect(E(0x3eb4, Mnemonic::cmp, R(Reg::ax), I(7, 2)));
    v.expect(J(0x3eb7, cc_jb, 0x3ebe));
    v.expect(E(0x3eb9, Mnemonic::cmp, R(Reg::ax), I(0xc4, 2)));
    v.expect(J(0x3ebc, cc_jb, 0x3ec4));
    v.expect(E(0x3ebe, Mnemonic::mov, M(2, Reg::di, Reg::none, list_address), I(1, 2)));
    v.expect(E(0x3ec4, Mnemonic::add, R(Reg::di), I(2, 2)));
    v.expect(E(0x3ec7, Mnemonic::add, R(Reg::si), I(2, 2)));
    v.expect(E(0x3eca, Mnemonic::cmp, R(Reg::si), I(0x64, 2)));
    v.expect(J(0x3ecd, cc_jne, 0x3ed2));
    v.expect(E(0x3ecf, Mnemonic::mov, R(Reg::si), I(0, 2)));
    v.expect(E(0x3ed2, Mnemonic::cmp, M(2, Reg::di, Reg::none, list_address), I(0, 2)));
    v.expect(J(0x3ed7, cc_jne, 0x3e8e));
    v.expect(JP(0x3ed9, 0x4373));
    return v.finish();
}

bool validate_al3(const core::MzImage& executable, const std::uint16_t code_segment) {
    RoutineValidator v(executable, code_segment, 0x3f60, 0x3ff1);
    v.expect(E(0x3f60, Mnemonic::cmp, A(effect_address, 1), I(3, 1)));
    v.expect(J(0x3f65, cc_je, 0x3f6d));
    v.expect(JP(0x3f67, 0x3ff1));
    v.expect(JP(0x3f6a, 0x3fee));
    v.expect(E(0x3f6d, Mnemonic::mov, R(Reg::di), A(step_address, 2)));
    v.expect(E(0x3f71, Mnemonic::inc, A(step_address, 2)));
    v.expect(E(0x3f75, Mnemonic::cmp, A(step_address, 2), I(0x22, 2)));
    v.expect(J(0x3f7a, cc_jbe, 0x3f85));
    v.expect(E(0x3f7c, Mnemonic::mov, A(step_address, 2), I(0, 2)));
    v.expect(E(0x3f82, Mnemonic::mov, R(Reg::di), I(0, 2)));
    v.expect(E(0x3f85, Mnemonic::shl_one, R(Reg::di), I(1, 1)));
    v.expect(E(0x3f87, Mnemonic::mov, R(Reg::ax), M(2, Reg::di, Reg::none, wave_address)));
    v.expect(E(0x3f8b, Mnemonic::add, A(scratch_address, 2), R(Reg::ax)));
    v.expect(E(0x3f8f, Mnemonic::mov, R(Reg::di), I(0, 2)));
    v.expect(E(0x3f92, Mnemonic::mov, R(Reg::cx), M(2, Reg::di, Reg::none, delay_address)));
    v.expect(E(0x3f96, Mnemonic::mov, M(2, Reg::di, Reg::none, delay_address), R(Reg::ax)));
    v.expect(E(0x3f9a, Mnemonic::add, R(Reg::di), I(0x0e, 2)));

    struct GroupPair {
        std::uint16_t compare;
        std::uint16_t branch;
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
        v.expect(E(group.compare, Mnemonic::cmp,
                   M(2, Reg::di, Reg::none, group.address), I(0, 2)));
        v.expect(J(group.branch, cc_je, 0x3fee));
        v.expect(E(group.add, Mnemonic::add,
                   M(2, Reg::di, Reg::none, group.address), R(Reg::cx)));
    }
    v.expect(E(0x3fea, Mnemonic::mov, R(Reg::ax), R(Reg::cx)));
    v.expect(JP(0x3fec, 0x3f92));
    v.expect(JP(0x3fee, 0x4373));
    return v.finish();
}

bool validate_noop_font(const core::MzImage& executable, const std::uint16_t code_segment) {
    RoutineValidator v(executable, code_segment, 0x5925, 0x5926);
    v.expect(E(0x5925, Mnemonic::retf));
    return v.finish();
}

bool validate_live_rate(const core::MzImage& executable, const std::uint16_t code_segment) {
    // The reviewed sound interface ends after the live-rate store at 019D.
    // The rest of the sound routine is outside this validator's stated scope.
    RoutineValidator v(executable, code_segment, 0x0197, 0x019e);
    v.expect(E(0x0197, Mnemonic::mov, R(Reg::ax), A(sound_rate_address, 2)));
    v.expect(E(0x019a, Mnemonic::mov,
               M(2, Reg::di, Reg::none, -0x1b, Segment::es), R(Reg::ax)));
    return v.finish();
}

std::optional<Operand> operand_at(const core::MzImage& executable,
                                  const std::uint16_t code_segment,
                                  const std::uint32_t ip, const std::size_t index) {
    const auto instruction = instruction_at(executable, code_segment, ip);
    if (!instruction || index >= instruction->operand_count) {
        return std::nullopt;
    }
    return instruction->operands[index];
}

bool immediate_is(const core::MzImage& executable, const std::uint16_t code_segment,
                  const std::uint32_t ip, const std::size_t index, const std::int32_t value) {
    const auto operand = operand_at(executable, code_segment, ip, index);
    return operand && operand->kind == OperandKind::imm && operand->imm == value;
}

bool displacement_is(const core::MzImage& executable, const std::uint16_t code_segment,
                     const std::uint32_t ip, const std::size_t index,
                     const std::int32_t value) {
    const auto operand = operand_at(executable, code_segment, ip, index);
    return operand && operand->kind == OperandKind::mem && operand->disp == value;
}

bool absolute_is(const core::MzImage& executable, const std::uint16_t code_segment,
                 const std::uint32_t ip, const std::size_t index, const std::uint16_t value) {
    const auto operand = operand_at(executable, code_segment, ip, index);
    return operand && operand->kind == OperandKind::mem && operand->absolute &&
           operand->base == Reg::none && operand->index == Reg::none && operand->disp == value;
}

bool cross_check_fonts(const core::MzImage& executable, const std::uint16_t code_segment) {
    // Compare the actual decoded operands, not just the expected constants.
    // This keeps primary and append font geometry from drifting independently.
    const auto primary8 = operand_at(executable, code_segment, 0x586d, 1);
    const auto primary5 = operand_at(executable, code_segment, 0x58dc, 1);
    const auto append8 = operand_at(executable, code_segment, 0x5961, 1);
    const auto append5 = operand_at(executable, code_segment, 0x59e9, 1);
    const auto valid_font_operand = [](const std::optional<Operand>& operand) {
        return operand && operand->kind == OperandKind::mem && operand->size == 1 &&
               operand->base == Reg::bx && operand->index == Reg::none && !operand->absolute;
    };
    if (!valid_font_operand(primary8) || !valid_font_operand(primary5) ||
        !valid_font_operand(append8) || !valid_font_operand(append5) ||
        primary8->disp != append8->disp || primary5->disp != append5->disp ||
        primary8->disp != font8_displacement || primary5->disp != font5_displacement) {
        return false;
    }

    // Both the entry DS load and the per-character DS load must name the same
    // object segment in primary and append routines.
    static constexpr std::array<std::uint32_t, 6> segment_loads{
        0x5859, 0x58c6, 0x594d, 0x59d3, 0x592b, 0x59b1};
    for (const auto ip : segment_loads) {
        if (!immediate_is(executable, code_segment, ip, 1, object_segment)) {
            return false;
        }
    }

    // Pointer stores in all four bodies, plus append loads and clears, must
    // all refer to one object-line pointer.
    static constexpr std::array<std::uint32_t, 4> pointer_stores{
        0x5894, 0x5901, 0x5988, 0x5a10};
    for (const auto ip : pointer_stores) {
        if (!absolute_is(executable, code_segment, ip, 0, object_pointer)) {
            return false;
        }
    }
    static constexpr std::array<std::uint32_t, 2> pointer_loads{0x5930, 0x59b6};
    for (const auto ip : pointer_loads) {
        if (!absolute_is(executable, code_segment, ip, 1, object_pointer)) {
            return false;
        }
    }
    static constexpr std::array<std::uint32_t, 2> pointer_clears{0x5934, 0x59ba};
    for (const auto ip : pointer_clears) {
        if (!absolute_is(executable, code_segment, ip, 0, object_pointer)) {
            return false;
        }
    }

    const auto primary8_stride = instruction_at(executable, code_segment, 0x5862);
    const auto append8_stride = instruction_at(executable, code_segment, 0x5956);
    const auto primary5_stride = instruction_at(executable, code_segment, 0x58cf);
    const auto append5_stride = instruction_at(executable, code_segment, 0x59dc);
    const auto primary5_multiply = instruction_at(executable, code_segment, 0x58d2);
    const auto append5_multiply = instruction_at(executable, code_segment, 0x59df);
    if (!primary8_stride || !append8_stride || !primary5_stride || !append5_stride ||
        !primary5_multiply || !append5_multiply ||
        !same_semantics(*primary8_stride, E(0, Mnemonic::shl_imm, R(Reg::ax), I(3, 1))) ||
        !same_semantics(*append8_stride, *primary8_stride) ||
        !same_semantics(*primary5_stride, E(0, Mnemonic::mov, R(Reg::bx), I(5, 2))) ||
        !same_semantics(*append5_stride, *primary5_stride) ||
        !same_semantics(*primary5_multiply, E(0, Mnemonic::mul, R(Reg::bx))) ||
        !same_semantics(*append5_multiply, *primary5_multiply)) {
        return false;
    }
    return true;
}

bool cross_check_layout(const core::MzImage& executable, const std::uint16_t code_segment) {
    // List, delay, control, table and live-rate addresses are related across
    // routines.  These checks supplement the per-instruction signatures.
    if (!absolute_is(executable, code_segment, 0x162e, 1, list_address) ||
        !displacement_is(executable, code_segment, 0x3e8e, 0, list_address) ||
        !displacement_is(executable, code_segment, 0x3e95, 1, velocity_address) ||
        !displacement_is(executable, code_segment, 0x3ed2, 0, list_address) ||
        !absolute_is(executable, code_segment, 0x165e, 1, delay_address) ||
        !displacement_is(executable, code_segment, 0x3f92, 1, delay_address) ||
        !displacement_is(executable, code_segment, 0x3f96, 0, delay_address) ||
        !displacement_is(executable, code_segment, 0x3f87, 1, wave_address) ||
        !absolute_is(executable, code_segment, 0x3f8b, 0, scratch_address) ||
        !absolute_is(executable, code_segment, 0x0197, 1, sound_rate_address)) {
        return false;
    }
    if (!absolute_is(executable, code_segment, 0x1625, 0, step_address) ||
        !absolute_is(executable, code_segment, 0x3f6d, 1, step_address) ||
        !absolute_is(executable, code_segment, 0x1664, 0, counter_address) ||
        !absolute_is(executable, code_segment, 0x3e49, 0, counter_address) ||
        !absolute_is(executable, code_segment, 0x162b, 0, effect_address) ||
        !absolute_is(executable, code_segment, 0x3e3f, 0, effect_address) ||
        !absolute_is(executable, code_segment, 0x3f60, 0, effect_address) ||
        !absolute_is(executable, code_segment, 0x3e63, 0, fade_address) ||
        !absolute_is(executable, code_segment, 0x3e77, 1, fade_address)) {
        return false;
    }

    const auto first_group = operand_at(executable, code_segment, 0x3f9d, 0);
    const auto stride = operand_at(executable, code_segment, 0x3f9a, 1);
    if (!first_group || first_group->kind != OperandKind::mem || !stride ||
        stride->kind != OperandKind::imm ||
        first_group->disp + stride->imm != list_address) {
        return false;
    }
    return immediate_is(executable, code_segment, 0x1654, 1, 0x546) &&
           immediate_is(executable, code_segment, 0x3eca, 1, 0x64) &&
           immediate_is(executable, code_segment, 0x3f75, 1, 0x22) &&
           immediate_is(executable, code_segment, 0x3f9a, 1, 0x0e);
}

enum class RelocationKind : std::uint8_t { entry_ds, far_call, object_segment };
struct RequiredRelocation {
    std::uint16_t ip;
    RelocationKind kind;
};

constexpr std::array<RequiredRelocation, 11> required_relocations{{
    {0x0006, RelocationKind::entry_ds},
    {0x163a, RelocationKind::far_call}, {0x1647, RelocationKind::far_call},
    {0x164f, RelocationKind::far_call}, {0x3e6e, RelocationKind::far_call},
    {0x585a, RelocationKind::object_segment}, {0x58c7, RelocationKind::object_segment},
    {0x592c, RelocationKind::object_segment}, {0x594e, RelocationKind::object_segment},
    {0x59b2, RelocationKind::object_segment}, {0x59d4, RelocationKind::object_segment},
}};

std::uint16_t relocation_initial(const RelocationKind kind, const std::uint16_t code_segment) {
    switch (kind) {
        case RelocationKind::entry_ds: return 0x0015;
        case RelocationKind::far_call: return code_segment;
        case RelocationKind::object_segment: return 0x2623;
    }
    return 0;
}

bool reviewed_ip(const std::uint32_t ip) {
    return (ip < 0x000aU) || (ip >= 0x0197U && ip < 0x019eU) ||
           (ip >= 0x15deU && ip < 0x1679U) || (ip >= 0x584bU && ip < 0x5926U) ||
           (ip >= 0x3e3fU && ip < 0x3edcU) || (ip >= 0x3f60U && ip < 0x3ff1U) ||
           (ip >= 0x5926U && ip < 0x5a34U);
}

bool reviewed_word(const std::uint32_t ip) {
    // A relocation writes two bytes. Check the complete footprint, including a
    // word that starts one byte before a reviewed range.
    return reviewed_ip(ip) || (ip < 0xffffU && reviewed_ip(ip + 1U));
}

bool exact_relocation(const core::MzRelocation& relocation, const RequiredRelocation& required,
                      const std::uint16_t code_segment, const std::size_t code_base) {
    return relocation.segment == code_segment && relocation.offset == required.ip &&
           relocation.initial_value == relocation_initial(required.kind, code_segment) &&
           relocation.target_file_offset == code_base + required.ip;
}

bool validate_entry_and_relocations(const core::MzImage& executable,
                                    const std::uint16_t code_segment) {
    static constexpr std::array<std::uint8_t, 10> entry_expected{
        0x1e, 0xb8, 0x00, 0x00, 0x50, 0xb8, 0x15, 0x00, 0x8e, 0xd8};
    const auto entry = executable.bytes(code_segment, 0, entry_expected.size());
    if (!std::equal(entry_expected.begin(), entry_expected.end(), entry.begin(),
                    [](const std::uint8_t left, const std::byte right) {
                        return left == std::to_integer<std::uint8_t>(right);
                    }) ||
        executable.data_segment() != 0x0015U) {
        return false;
    }

    const std::size_t code_base = executable.image_off(code_segment, 0);
    for (const auto& required : required_relocations) {
        std::size_t matches = 0;
        for (const auto& relocation : executable.relocations()) {
            if (relocation.segment == code_segment && relocation.offset == required.ip) {
                ++matches;
                if (!exact_relocation(relocation, required, code_segment, code_base)) {
                    return false;
                }
            }
        }
        if (matches != 1U) {
            return false;
        }
    }

    for (const auto& relocation : executable.relocations()) {
        if (relocation.target_file_offset < code_base) {
            // A two-byte write ending at code_base overlaps entry offset zero.
            if (code_base - relocation.target_file_offset == 1U) {
                return false;
            }
            continue;
        }
        const std::uint64_t wide_ip = relocation.target_file_offset - code_base;
        if (wide_ip >= 0x10000U) {
            continue;
        }
        const auto ip = static_cast<std::uint32_t>(wide_ip);
        if (!reviewed_word(ip)) {
            continue;
        }
        const auto required = std::find_if(required_relocations.begin(), required_relocations.end(),
                                           [ip](const RequiredRelocation& candidate) {
                                               return candidate.ip == ip;
                                           });
        if (required == required_relocations.end() ||
            !exact_relocation(relocation, *required, code_segment, code_base)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool validate_ep1_dmd_semantics(const core::MzImage& executable) noexcept {
    try {
        const std::uint16_t code_segment = executable.entry_cs();
        if (!validate_entry_and_relocations(executable, code_segment) ||
            !validate_dmd_message(executable, code_segment) ||
            !validate_font_routine(executable, code_segment, 0x584b, FontKind::font8, false) ||
            !validate_font_routine(executable, code_segment, 0x58b8, FontKind::font5, false) ||
            !validate_noop_font(executable, code_segment) ||
            !validate_al1(executable, code_segment) ||
            !validate_al3(executable, code_segment) ||
            !validate_font_routine(executable, code_segment, 0x5926, FontKind::font8, true) ||
            !validate_font_routine(executable, code_segment, 0x59ac, FontKind::font5, true) ||
            !validate_live_rate(executable, code_segment) ||
            !cross_check_fonts(executable, code_segment) ||
            !cross_check_layout(executable, code_segment)) {
            return false;
        }
        return true;
    } catch (...) {
        // FormatError, bounded-read failures and allocation failures all have
        // the same fail-closed public result; no exception crosses the API.
        return false;
    }
}

} // namespace epic::game
