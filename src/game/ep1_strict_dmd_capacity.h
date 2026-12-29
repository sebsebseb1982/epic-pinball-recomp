#pragma once

#include <cstddef>
#include <cstdint>

namespace epic::game {

// EP1 DMD storage arithmetic shared by the production kernel (ep1_dmd_kernel.h)
// and the independent test-only runners. None of these values is an original
// capacity check: the reviewed 16-bit routines do not perform corresponding
// bounds checks. Addresses are DS offsets and all regions are half-open.
struct Ep1StrictDmdCapacity {
    static constexpr std::size_t original_guard_word_count = 3;

    static constexpr std::uint32_t raw_list_address = 0x10c2;
    static constexpr std::uint32_t first_restore_address = 0x1b56;
    static constexpr std::uint32_t second_restore_address = 0x306e;
    static constexpr std::uint32_t delay_address = 0x4586;
    static constexpr std::uint32_t delay_end = 0x5012;

    // [10C2,1B56) = 0xA94 bytes = 1354 uint16 words. Raw storage alone
    // therefore permits S=N+3<=1354, with first raw-region overflow at 1355.
    static constexpr std::size_t raw_region_word_count =
        (first_restore_address - raw_list_address) / 2U;
    static constexpr std::size_t raw_region_max_raw_storage_words = raw_region_word_count;
    static constexpr std::size_t raw_region_first_refused_words =
        raw_region_max_raw_storage_words + 1U;

    // cs:1654..1662 clears 0x546 words at 4586..5011. AL=3 accesses delay at
    // 14*g before dots 7*g. Group 192 is the last valid access and permits a
    // terminator at dot index 1350: delay-only S<=1353, first delay overflow 1354.
    static constexpr std::size_t delay_word_count = 0x546;
    static constexpr std::size_t delay_only_max_words_before_terminator = 1350;
    static constexpr std::size_t delay_only_max_raw_storage_words =
        delay_only_max_words_before_terminator + original_guard_word_count;
    static constexpr std::size_t delay_only_first_refused_words =
        delay_only_max_raw_storage_words + 1U;

    // Alternative common-plot restore regions [1B56,306E) and [306E,4586)
    // each contain 2700 words. cs:440D..4412 emits two words per changed record;
    // cs:4427..4430 then writes three tail words. Under the explicit assumptions
    // that these regions are dedicated and every candidate emits a changed record,
    // 2*R+3<=2700 gives R<=1348 and S=R+3<=1351 (first refusal 1352).
    static constexpr std::size_t restore_region_word_count =
        (second_restore_address - first_restore_address) / 2U;
    static constexpr std::size_t restore_record_word_count = 2;
    static constexpr std::size_t restore_tail_word_count = 3;
    static constexpr std::size_t restore_max_changed_records =
        (restore_region_word_count - restore_tail_word_count) / restore_record_word_count;
    static constexpr std::size_t restore_limited_max_raw_storage_words =
        restore_max_changed_records + original_guard_word_count;
    static constexpr std::size_t restore_limited_first_refused_words =
        restore_limited_max_raw_storage_words + 1U;

    // Exclusive region ownership and a workload-independent changed-record maximum
    // are not proven by instruction footprints alone. The kernel and both runners
    // therefore deliberately use one conservative shared policy: S<=1350 TOTAL uint16 words,
    // including all three raw guards; S=1351 is the first policy refusal. This is
    // one word below the conditional restore arithmetic above, not an original limit.
    static constexpr std::size_t port_max_raw_storage_words = 1350;
    static constexpr std::size_t port_first_refused_raw_storage_words =
        port_max_raw_storage_words + 1U;
};

static_assert(Ep1StrictDmdCapacity::raw_region_word_count == 1354);
static_assert(Ep1StrictDmdCapacity::raw_region_first_refused_words == 1355);
static_assert(Ep1StrictDmdCapacity::delay_address +
                  Ep1StrictDmdCapacity::delay_word_count * 2U ==
              Ep1StrictDmdCapacity::delay_end);
static_assert(Ep1StrictDmdCapacity::delay_only_max_raw_storage_words == 1353);
static_assert(Ep1StrictDmdCapacity::delay_only_first_refused_words == 1354);
static_assert(Ep1StrictDmdCapacity::restore_region_word_count == 2700);
static_assert(Ep1StrictDmdCapacity::restore_max_changed_records == 1348);
static_assert(Ep1StrictDmdCapacity::restore_limited_max_raw_storage_words == 1351);
static_assert(Ep1StrictDmdCapacity::restore_limited_first_refused_words == 1352);
static_assert(Ep1StrictDmdCapacity::port_max_raw_storage_words == 1350);
static_assert(Ep1StrictDmdCapacity::port_first_refused_raw_storage_words == 1351);
static_assert(Ep1StrictDmdCapacity::port_max_raw_storage_words <
              Ep1StrictDmdCapacity::restore_limited_max_raw_storage_words);

} // namespace epic::game
