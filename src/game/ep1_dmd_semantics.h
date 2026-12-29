#pragma once

#include "core/mz_image.h"

namespace epic::game {

// Fail-closed static validation of reviewed EP1 DMD operand semantics and
// required MZ entry/relocation data. Covered ranges are dmd_message 15DE..1678,
// primary fonts 584B..58B7 and 58B8..5924 (plus the 5925 far-return stub), AL=1
// 3E3F..3EDB, AL=3 3F60..3FF0, appends 5926..5A33, and live-rate 0197..019D.
// Layout-preserving semantically equivalent supported encodings are accepted at
// fixed instruction addresses and range lengths; different-length encodings are
// rejected. This is not a byte-encoding identity proof. One ES override is
// accepted only for an expected explicit memory operand; one F3 is accepted only
// before AB STOSW. Repeated, conflicting, misplaced and all other prefixes fail.
// Entry DS setup and required
// relocation records are checked; unexpected relocations in reviewed ranges fail.
// The immediate sound far-call target is checked; other sound-routine instructions
// and out-of-range callees are outside this bounded review. Relocated runtime
// memory, dynamic pointers, font contents and runtime list/glyph safety are not
// proven. The executable is read as data only and never executed. Returns false
// for semantic mismatches within the supported equivalence, unsupported
// instructions/prefixes, missing/wrong/duplicate relocations, bounded-read
// failure, FormatError, or other exception. Not connected to runtime presentation.
bool validate_ep1_dmd_semantics(const core::MzImage& executable) noexcept;

} // namespace epic::game
