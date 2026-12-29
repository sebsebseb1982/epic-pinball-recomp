#pragma once

// Original synthetic fixtures generated from the PSM/PSM16 format definitions.
// They contain no commercial game data.  Hex storage keeps this header small
// and makes the fixture bytes easy to audit; decoding happens only in tests.

#include <cstddef>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace epic::test::psm_fixtures {

inline constexpr char synthetic_psm_hex[] =
    "50534d20d701000046494c455449544c1800000053796e746865746963206c69626f70656e6d70742050534d53444654080000004d41494e534f4e47534f4e471f0000004d41494e534f4e472001014f504c480c00000003000706087d01503020200044534d50600100008053594e5448000000494e533053796e7468657469632073696e650000000000000000000000000000000000000000000000000000000001000000000000ff00000000001f00000000ab20000000000000000000000000000000000000000000000808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe00000201030304050506070607080708080808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe00000201030304050506070607080708080808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe00000201030304050506070607080708080808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe0000020103030405050607060708070850424f4410000000100000005030202001000600c0004000";

inline constexpr char synthetic_psm16_hex[] =
    "50534dfe53796e7468657469632050534d313600000000000000000000000000000000000000000000000000000000000000000000000000000000000000001a001000067d30010001000100010001000100960000009b000000a0000000b4010000000000001000000000000000000000000000000000000000000000000000000000000000000000000000000000000000504f5244005050414e075050415408000101801901000000000000000000000808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe00000201030304050506070607080708080808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe00000201030304050506070607080708080808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe00000201030304050506070607080708080808070807060706050504030301020000fefffdfdfcfbfbfaf9faf9f8f9f8f8f8f8f9f8f9faf9fafbfbfcfdfdfffe000002010303040505060706070807085053414853594e5448000000000000000053796e7468657469632073696e6500000000000000000000b0000000000000000100900001000000000000000100007040ab20";

inline unsigned hex_digit(const char value) {
    if (value >= '0' && value <= '9') return static_cast<unsigned>(value - '0');
    if (value >= 'a' && value <= 'f') return static_cast<unsigned>(value - 'a' + 10);
    if (value >= 'A' && value <= 'F') return static_cast<unsigned>(value - 'A' + 10);
    throw std::invalid_argument("Invalid synthetic PSM hex digit");
}

inline std::vector<std::byte> decode_hex(const std::string_view hex) {
    if (hex.size() % 2U != 0) {
        throw std::invalid_argument("Odd synthetic PSM hex length");
    }
    std::vector<std::byte> result;
    result.reserve(hex.size() / 2U);
    for (std::size_t index = 0; index < hex.size(); index += 2U) {
        const unsigned value = (hex_digit(hex[index]) << 4U) | hex_digit(hex[index + 1U]);
        result.push_back(static_cast<std::byte>(value));
    }
    return result;
}

inline std::vector<std::byte> make_synthetic_psm() {
    return decode_hex(synthetic_psm_hex);
}

inline std::vector<std::byte> make_synthetic_psm16() {
    return decode_hex(synthetic_psm16_hex);
}

} // namespace epic::test::psm_fixtures
