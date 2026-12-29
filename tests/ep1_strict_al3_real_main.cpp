#include "core/data_locator.h"
#include "core/mz_image.h"
#include "core/sha256.h"
#include "core/version.h"
#include "game/ep1_strict_al3.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef EPIC_TEST_DATA_DIR
#define EPIC_TEST_DATA_DIR "."
#endif

namespace {

constexpr std::uint16_t object_segment = 0x2623;
constexpr std::uint16_t font8_address = 0xbc26;

void expect(const bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::uint8_t code_u8(const epic::core::MzImage& executable, const std::uint16_t ip) {
    return std::to_integer<std::uint8_t>(executable.bytes(executable.entry_cs(), ip, 1)[0]);
}

std::uint16_t code_u16(const epic::core::MzImage& executable, const std::uint16_t ip) {
    const auto bytes = executable.bytes(executable.entry_cs(), ip, 2);
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[0]) |
        (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[1])) << 8U));
}

std::uint16_t ds_u16(const epic::core::MzImage& executable, const std::uint16_t ds,
                     const std::uint16_t address) {
    const auto bytes = executable.bytes(ds, address, 2);
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[0]) |
        (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[1])) << 8U));
}

std::vector<std::uint8_t> ds_bytes(const epic::core::MzImage& executable,
                                   const std::uint16_t ds, const std::uint16_t address,
                                   const std::size_t count) {
    const auto bytes = executable.bytes(ds, address, count);
    std::vector<std::uint8_t> result;
    result.reserve(bytes.size());
    for (const std::byte value : bytes) {
        result.push_back(std::to_integer<std::uint8_t>(value));
    }
    return result;
}

std::size_t glyph_index(const std::uint8_t raw) {
    const auto folded = static_cast<std::uint8_t>(raw > 0x60U ? raw - 0x20U : raw);
    if (folded < 0x20U || folded - 0x20U >= 71U) {
        throw std::runtime_error("Unsupported real font character");
    }
    return static_cast<std::size_t>(folded - 0x20U);
}

// Reads the original 7x7 font8 cells as data. This is not a font routine
// backend and does not enable F5, award, hint, timer or presentation dispatch.
std::vector<std::uint16_t> make_two_zero_font_list(const epic::core::MzImage& executable) {
    constexpr std::size_t characters = 2;
    constexpr std::size_t advance = 16;
    constexpr std::uint32_t start = (320U - characters * advance) / 2U + 1U;
    static_assert(start == 0x91U);
    const std::array<std::uint8_t, characters> text{
        static_cast<std::uint8_t>('0'), static_cast<std::uint8_t>('0')};
    std::vector<std::uint16_t> dots;
    for (std::size_t character = 0; character < text.size(); ++character) {
        const std::size_t glyph = glyph_index(text[character]);
        const std::uint32_t address = static_cast<std::uint32_t>(font8_address) +
                                      static_cast<std::uint32_t>(glyph) * 8U;
        expect(address <= 0xffffU, "Real font address overflow");
        const auto bytes = executable.bytes(object_segment, static_cast<std::uint16_t>(address), 8);
        for (std::size_t column = 0; column < 7; ++column) {
            for (std::size_t row = 0; row < 7; ++row) {
                const auto bits = std::to_integer<std::uint8_t>(bytes[row]);
                if ((bits & static_cast<std::uint8_t>(0x80U >> column)) == 0U) {
                    continue;
                }
                const std::uint64_t position = static_cast<std::uint64_t>(start) +
                                               static_cast<std::uint64_t>(character) * advance +
                                               static_cast<std::uint64_t>(column) * 2U +
                                               static_cast<std::uint64_t>(row) * 0x280U;
                expect(position <= 0xffffU, "Real font dot offset overflow");
                dots.push_back(static_cast<std::uint16_t>(position));
            }
        }
    }
    expect(dots.size() == 72U && dots.size() > 50U, "Real nonempty font list size mismatch");
    for (const std::uint16_t word : dots) {
        expect(word > 1U, "Real font list unexpectedly contains a terminator/dead word");
    }
    return dots;
}

std::vector<std::uint16_t> with_guards(std::vector<std::uint16_t> dots) {
    dots.insert(dots.end(), epic::game::Ep1StrictAl3Runner::original_guard_word_count, 0U);
    return dots;
}

void expect_guards(const std::vector<std::uint16_t>& raw) {
    expect(raw.size() >= 3U, "Real raw storage lacks guards");
    for (std::size_t index = raw.size() - 3U; index < raw.size(); ++index) {
        expect(raw[index] == 0U, "Real raw guard was truncated or overwritten");
    }
}

// Separate word-level reference with its own raw/delay/shown vectors; it does
// not call the runner or derive expectations from runner output. Raw/step/delay
// checks are independent calculations. Its shown projection follows the same
// reviewed cs:43EE..4427 convention as the runner and is NOT independent
// semantic authority for that shared-plot interpretation.
class ReferenceAl3 {
public:
    ReferenceAl3(const std::array<std::int16_t, 35>& waves, std::vector<std::uint16_t> raw,
                 const std::uint16_t scratch, const std::uint16_t step)
        : waves_(waves), raw_(std::move(raw)), delay_(0x546, 0U), scratch_(scratch), step_(step) {
        expect(raw_.size() == 75U, "Reference real shape size mismatch");
        expect(step_ <= 34U, "Reference initial step is abnormal");
        expect_guards(raw_);
    }

    std::uint16_t tick() {
        last_groups_ = 0;
        last_dots_ = 0;
        const std::uint16_t old_step = step_;
        expect(old_step <= 34U, "Reference old step is abnormal");
        std::size_t wave_index = old_step;
        step_ = static_cast<std::uint16_t>(old_step + 1U);
        if (step_ > 34U) {
            step_ = 0;
            wave_index = 0;
            ++wraps_;
        }
        expect(wave_index < 34U, "Reference selected unused wave 34");
        const std::uint16_t selected = std::bit_cast<std::uint16_t>(waves_[wave_index]);
        scratch_ = static_cast<std::uint16_t>(scratch_ + selected);
        std::uint16_t ax = selected;

        for (std::size_t group = 0;; ++group) {
            const std::size_t delay_offset = group * 14U;
            expect(delay_offset + 2U <= 0x0a8cU, "Reference delay access is out of range");
            const std::size_t delay_index = delay_offset / 2U;
            expect(delay_index < delay_.size(), "Reference delay index is out of range");
            const std::uint16_t old_cx = delay_[delay_index];
            delay_[delay_index] = ax;
            ++last_groups_;
            const std::size_t first_dot = group * 7U;
            for (std::size_t position = 0; position < 7U; ++position) {
                const std::size_t dot_index = first_dot + position;
                expect(dot_index < raw_.size(), "Reference list lookahead is out of range");
                if (raw_[dot_index] == 0U) {
                    plot();
                    return selected;
                }
                raw_[dot_index] = static_cast<std::uint16_t>(raw_[dot_index] + old_cx);
                ++last_dots_;
            }
            ax = old_cx;
        }
    }

    const std::vector<std::uint16_t>& raw() const noexcept { return raw_; }
    const std::vector<std::uint16_t>& delay() const noexcept { return delay_; }
    const std::vector<std::uint16_t>& shown() const noexcept { return shown_; }
    std::uint16_t scratch() const noexcept { return scratch_; }
    std::uint16_t step() const noexcept { return step_; }
    std::size_t wraps() const noexcept { return wraps_; }
    std::size_t last_groups() const noexcept { return last_groups_; }
    std::size_t last_dots() const noexcept { return last_dots_; }

private:
    void plot() {
        shown_.clear();
        expect(!raw_.empty(), "Reference plot has no word zero");
        for (std::size_t index = 0; index < raw_.size(); ++index) {
            const std::uint16_t word = raw_[index];
            // Same reviewed shared-plot convention as the runner: consume word
            // zero even at zero, skip every word 1, stop at a subsequent zero.
            if (index != 0U && word == 0U) {
                break;
            }
            if (word != 1U) {
                shown_.push_back(word);
            }
        }
    }

    std::array<std::int16_t, 35> waves_{};
    std::vector<std::uint16_t> raw_;
    std::vector<std::uint16_t> delay_;
    std::vector<std::uint16_t> shown_;
    std::uint16_t scratch_ = 0;
    std::uint16_t step_ = 0;
    std::size_t wraps_ = 0;
    std::size_t last_groups_ = 0;
    std::size_t last_dots_ = 0;
};

void expect_complete_state(const epic::game::Ep1StrictAl3Runner& runner,
                           const ReferenceAl3& reference, const std::size_t frame) {
    expect(runner.raw_state().raw_words == reference.raw(), "Real complete raw list mismatch");
    expect(runner.raw_state().delay_words == reference.delay(),
           "Real complete 1350-word delay mismatch");
    expect(runner.raw_state().scratch == reference.scratch(), "Real scratch mismatch");
    expect(runner.raw_state().counter == 1U && runner.raw_state().step == reference.step() &&
               runner.raw_state().effect == 3U && runner.raw_state().running &&
               runner.raw_state().render_frames == frame &&
               runner.raw_state().frames_remaining == -1,
           "Real raw AL3 metadata mismatch");
    expect(runner.shown_state().visible && runner.shown_state().dots == reference.shown(),
           "Real complete shown list mismatch");
    expect(runner.shown_state().scratch == reference.scratch() &&
               runner.shown_state().counter == 1U &&
               runner.shown_state().step == reference.step() &&
               runner.shown_state().effect == 3U &&
               runner.shown_state().render_frames == frame &&
               runner.shown_state().frames_remaining == -1,
           "Real shown AL3 metadata mismatch");
    expect_guards(runner.raw_state().raw_words);
}

} // namespace

int main(const int argc, char* argv[]) {
    std::filesystem::path root = EPIC_TEST_DATA_DIR;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--data" && index + 1 < argc) {
            root = argv[++index];
        } else {
            std::cerr << "Usage: epic-strict-al3-real-data-tests [--data DIRECTORY]\n";
            return 64;
        }
    }

    std::error_code error;
    if (!std::filesystem::is_directory(root, error) || error) {
        std::cout << "SKIP: legal EP1 data directory is absent\n";
        return 77;
    }

    try {
        const epic::core::DataDirectory data(root);
        const auto* executable_path = data.find("EP1.EXE");
        if (executable_path == nullptr) {
            std::cout << "SKIP: EP1.EXE is absent\n";
            return 77;
        }

        const auto expected_hash = epic::core::expected_table_sha256(1);
        const auto actual_hash = epic::core::sha256_file(*executable_path);
        if (actual_hash != expected_hash) {
            std::cerr << "Unsupported EP1.EXE SHA-256: " << actual_hash << '\n';
            return 2;
        }

        // Data only: the supported original is never executed or emulated.
        epic::core::MzImage executable(data.read("EP1.EXE"));
        expect(executable.entry_cs() == 0x3223U, "Unexpected EP1 entry CS");
        const std::uint16_t ds = executable.data_segment();
        expect(ds == 0x0015U, "Unexpected EP1 data segment");
        expect(ds_u16(executable, ds, 0x10c0) == 0x7d64, "Unexpected initial scratch");

        const std::uint16_t start_step = code_u16(executable, 0x1629);
        const std::uint16_t start_counter = code_u16(executable, 0x1668);
        const std::uint16_t delay_words = code_u16(executable, 0x1655);
        const std::uint16_t delay_address = code_u16(executable, 0x1660);
        const std::uint8_t al3_effect = code_u8(executable, 0x3f64);
        const std::uint8_t step_limit = code_u8(executable, 0x3f79);
        const std::uint16_t wave_address = code_u16(executable, 0x3f89);
        const std::uint16_t scratch_address = code_u16(executable, 0x3f8d);
        const std::uint16_t al3_delay_address = code_u16(executable, 0x3f94);
        const std::uint8_t group_stride = code_u8(executable, 0x3f9c);
        expect(start_step == 0 && start_counter == 1 && al3_effect == 3 && step_limit == 0x22,
               "Unsupported AL3 start/step controls");
        expect(delay_words == 0x546 && delay_address == 0x4586 &&
                   al3_delay_address == 0x4586 && group_stride == 14,
               "Unsupported AL3 delay geometry");
        expect(wave_address == 0x0bf6 && scratch_address == 0x10c0,
               "Unsupported AL3 wave/scratch addresses");
        expect(0x4586U + delay_words * 2U == 0x5012U, "Real delay end mismatch");

        // Data-only evidence for the shared plot's dead-word-1 convention:
        // word zero is loaded first and skipped only when equal to 1; later
        // words plot above 1, skip 1, and fall through to termination at zero.
        expect(code_u8(executable, 0x43ee) == 0xad && code_u16(executable, 0x43f0) == 1U &&
                   code_u8(executable, 0x43f2) == 0x74 && code_u8(executable, 0x43f3) == 0x28 &&
                   code_u8(executable, 0x441c) == 0xad && code_u16(executable, 0x441e) == 1U &&
                   code_u8(executable, 0x4420) == 0x77 && code_u8(executable, 0x4421) == 0xd2 &&
                   code_u16(executable, 0x4423) == 1U && code_u8(executable, 0x4425) == 0x74 &&
                   code_u8(executable, 0x4426) == 0xf5 && code_u8(executable, 0x4427) == 0xc7,
               "Shared plot dead-word-1 static evidence mismatch");

        epic::game::Ep1StrictAl3Config config;
        config.raw_storage_capacity = epic::game::Ep1StrictAl3Runner::port_max_raw_storage_words;
        config.delay_capacity = delay_words;
        config.wave_table = ds_bytes(executable, ds, wave_address,
                                     epic::game::Ep1StrictAl3Runner::wave_byte_count);
        config.initial_scratch = ds_u16(executable, ds, scratch_address);
        config.initial_counter = start_counter;
        config.initial_step = start_step;
        config.initial_effect = al3_effect;

        std::array<std::int16_t, 35> reference_waves{};
        for (std::size_t index = 0; index < reference_waves.size(); ++index) {
            const std::uint16_t address = static_cast<std::uint16_t>(wave_address + index * 2U);
            const std::uint16_t word = ds_u16(executable, ds, address);
            reference_waves[index] = std::bit_cast<std::int16_t>(word);
            const std::uint16_t configured = static_cast<std::uint16_t>(
                config.wave_table[index * 2U] |
                (static_cast<std::uint16_t>(config.wave_table[index * 2U + 1U]) << 8U));
            expect(configured == word, "Real configured wave byte mismatch");
        }
        expect(reference_waves[3] == 320 && reference_waves[20] == -320 &&
                   reference_waves[34] == 0,
               "Independent real wave checkpoints mismatch");

        const auto dots = make_two_zero_font_list(executable);
        const auto raw = with_guards(dots);
        expect(raw.size() == 75U, "Real raw font shape guard units mismatch");
        expect_guards(raw);
        ReferenceAl3 reference(reference_waves, raw, config.initial_scratch, config.initial_step);
        epic::game::Ep1StrictAl3Runner runner;
        expect(runner.start(config, raw) == epic::game::Ep1StrictAl3Error::none,
               "Real AL3 font list was rejected");
        expect(runner.raw_state().raw_words == raw &&
                   runner.raw_state().delay_words == reference.delay() &&
                   runner.raw_state().scratch == 0x7d64 && runner.raw_state().counter == 1 &&
                   runner.raw_state().step == 0 && runner.raw_state().effect == 3 &&
                   runner.raw_state().render_frames == 0 &&
                   runner.raw_state().frames_remaining == -1 && runner.raw_state().running,
               "Real initial AL3 state mismatch");
        expect(!runner.shown_state().visible && runner.shown_state().dots.empty() &&
                   !runner.render().has_value(),
               "Real AL3 start plotted before the first tick");

        constexpr std::size_t tick_count = 140;
        for (std::size_t frame = 1; frame <= tick_count; ++frame) {
            const std::uint16_t expected_wave = reference.tick();
            const auto result = runner.tick();
            expect(result.error == epic::game::Ep1StrictAl3Error::none && result.plotted &&
                       !result.expired && result.selected_wave == expected_wave &&
                       result.visited_groups == reference.last_groups() &&
                       result.visited_dots == reference.last_dots(),
                   "Real AL3 tick result mismatch");
            expect_complete_state(runner, reference, frame);
        }
        expect(reference.wraps() == 4U, "Real AL3 test did not cover four step wraps");

        std::cout << "[PASS] real EP1 strict AL=3: 72 font dots x 140 ticks, four step wraps, "
                     "complete 75-word list/1350-word delay/shown comparisons; SHA-256 "
                  << actual_hash << '\n';
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Real strict AL=3 test error: " << exception.what() << '\n';
        return 6;
    }
}
