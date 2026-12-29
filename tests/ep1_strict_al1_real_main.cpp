#include "core/data_locator.h"
#include "core/mz_image.h"
#include "core/sha256.h"
#include "core/version.h"
#include "game/ep1_strict_al1.h"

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

std::uint8_t ds_u8(const epic::core::MzImage& executable, const std::uint16_t ds,
                   const std::uint16_t address) {
    return std::to_integer<std::uint8_t>(executable.bytes(ds, address, 1)[0]);
}

std::uint16_t ds_u16(const epic::core::MzImage& executable, const std::uint16_t ds,
                     const std::uint16_t address) {
    const auto bytes = executable.bytes(ds, address, 2);
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[0]) |
        (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[1])) << 8U));
}

std::uint32_t ds_u32(const epic::core::MzImage& executable, const std::uint16_t ds,
                     const std::uint16_t address) {
    const auto bytes = executable.bytes(ds, address, 4);
    std::uint32_t result = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        result |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[index]))
                  << (index * 8U);
    }
    return result;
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

std::vector<std::uint8_t> ds_string(const epic::core::MzImage& executable,
                                    const std::uint16_t ds, const std::uint16_t address) {
    const auto bytes = executable.bytes(ds, address, 31);
    std::vector<std::uint8_t> result;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const auto value = std::to_integer<std::uint8_t>(bytes[index]);
        if (value == 0U) {
            return result;
        }
        result.push_back(value);
    }
    throw std::runtime_error("Unterminated real font string");
}

struct FontGeometry {
    std::uint16_t base;
    std::size_t stride;
    std::size_t columns;
    std::size_t rows;
    std::size_t advance;
};

constexpr FontGeometry font5{0xbe5e, 5, 5, 5, 11};
constexpr FontGeometry font8{0xbc26, 8, 7, 7, 16};

std::size_t glyph_index(const std::uint8_t raw) {
    const auto folded = static_cast<std::uint8_t>(raw > 0x60U ? raw - 0x20U : raw);
    if (folded < 0x20U || folded - 0x20U >= 71U) {
        throw std::runtime_error("Unsupported real font character");
    }
    return static_cast<std::size_t>(folded - 0x20U);
}

void append_text_dots(const epic::core::MzImage& executable, const FontGeometry& geometry,
                      const std::vector<std::uint8_t>& text, const std::uint32_t start,
                      std::vector<std::uint16_t>& output) {
    for (std::size_t character = 0; character < text.size(); ++character) {
        const std::size_t glyph = glyph_index(text[character]);
        const auto address = static_cast<std::uint32_t>(geometry.base) + glyph * geometry.stride;
        expect(address <= 0xffffU, "Real font address overflow");
        const auto bytes = executable.bytes(object_segment, static_cast<std::uint16_t>(address),
                                            geometry.stride);
        for (std::size_t column = 0; column < geometry.columns; ++column) {
            for (std::size_t row = 0; row < geometry.rows; ++row) {
                const auto bits = std::to_integer<std::uint8_t>(bytes[row]);
                if ((bits & static_cast<std::uint8_t>(0x80U >> column)) == 0U) {
                    continue;
                }
                const std::uint64_t position = static_cast<std::uint64_t>(start) +
                                               static_cast<std::uint64_t>(character) *
                                                   geometry.advance +
                                               static_cast<std::uint64_t>(column) * 2U +
                                               static_cast<std::uint64_t>(row) * 0x280U;
                expect(position <= 0xffffU, "Real font dot offset overflow");
                output.push_back(static_cast<std::uint16_t>(position));
            }
        }
    }
}

std::uint32_t centred_start(const std::uint32_t input_di, const std::size_t characters,
                            const std::size_t advance) {
    const std::size_t width = characters * advance;
    expect(width <= 320U, "Real primary text exceeds original width");
    const std::uint32_t result = input_di + static_cast<std::uint32_t>((320U - width) / 2U) + 1U;
    expect(result <= 0xffffU, "Centred real font start overflow");
    return result;
}

struct FontShape {
    std::vector<std::uint16_t> dots;
    std::vector<std::uint16_t> raw;
};

FontShape finish_shape(std::vector<std::uint16_t> dots) {
    expect(dots.size() + 3U <= epic::game::Ep1StrictAl1Runner::port_max_raw_storage_words,
           "Real font shape exceeds shared port capacity");
    FontShape result;
    result.dots = dots;
    result.raw = std::move(dots);
    result.raw.insert(result.raw.end(), 3, 0U);
    expect(result.raw.size() == result.dots.size() + 3U, "Real shape guard units mismatch");
    for (std::size_t index = result.dots.size(); index < result.raw.size(); ++index) {
        expect(result.raw[index] == 0U, "Real shape guards are not zero");
    }
    return result;
}

FontShape make_zero_shape(const epic::core::MzImage& executable, const std::size_t count) {
    expect(count == 2U || count == 20U, "Unexpected real zero-shape count");
    const std::vector<std::uint8_t> text(count, static_cast<std::uint8_t>('0'));
    const auto start = centred_start(0, text.size(), font8.advance);
    if (count == 2U) {
        expect(start == 0x91U, "Two-zero primary centring mismatch");
    } else {
        expect(start == 0x0001U, "Twenty-zero primary centring mismatch");
    }
    std::vector<std::uint16_t> dots;
    append_text_dots(executable, font8, text, start, dots);
    expect(dots.size() == count * 36U, "Real font8 zero dot count mismatch");
    return finish_shape(std::move(dots));
}

struct F5Shape {
    FontShape shape;
    std::size_t main_dots = 0;
    std::size_t award_dots = 0;
};

F5Shape make_f5_level5_s8_shape(const epic::core::MzImage& executable,
                                const std::uint16_t ds) {
    // Data-only capacity fixture for the known normal-award L=5/S=8 shape.
    // No F5 dispatch, award, timer or production effect is executed or enabled.
    constexpr std::uint16_t message_table_entry = 0x075a;
    constexpr std::uint16_t award_address = 0x08a9;
    const std::uint16_t message_pointer = ds_u16(executable, ds, message_table_entry);
    expect(message_pointer == 0x07bcU, "Real F5 message pointer mismatch");
    auto message = ds_string(executable, ds, message_pointer);
    expect(message.size() == 23U && message[6] == static_cast<std::uint8_t>('1'),
           "Real F5 message geometry mismatch");
    message[6] = static_cast<std::uint8_t>('1' + 2); // S=8 -> S>>2 = 2.
    const auto main_start = centred_start(0x0f00, message.size(), font5.advance);
    expect(main_start == 0x0f22U, "Real F5 main centring mismatch");
    std::vector<std::uint16_t> main_dots;
    append_text_dots(executable, font5, message, main_start, main_dots);
    expect(main_dots.size() == 209U, "Real F5 main dot count mismatch");

    const std::uint32_t award = ds_u32(executable, ds, award_address);
    expect(award == 20000000U, "Real F5 award value mismatch");
    const auto decimal = std::to_string(award);
    expect(decimal.size() == 8U, "Real F5 formatted width mismatch");
    std::vector<std::uint8_t> formatted(11, static_cast<std::uint8_t>(' '));
    const auto digit_start = formatted.size() - decimal.size();
    expect(digit_start == 3U, "Real F5 formatter alignment mismatch");
    for (std::size_t index = 0; index < decimal.size(); ++index) {
        formatted[digit_start + index] = static_cast<std::uint8_t>(decimal[index]);
    }
    std::vector<std::uint16_t> award_dots;
    append_text_dots(executable, font8, formatted, 0x1e28, award_dots);
    expect(award_dots.size() == 277U, "Real F5 award dot count mismatch");

    main_dots.insert(main_dots.end(), award_dots.begin(), award_dots.end());
    expect(main_dots.size() == 486U, "Real F5 combined dot count mismatch");
    expect(0x10c2U + 486U * 2U == 0x148eU && 0x10c2U + 489U * 2U == 0x1494U,
           "Real F5 guard address units mismatch");
    return F5Shape{finish_shape(std::move(main_dots)), 209, 277};
}

struct MovementStats {
    std::size_t kills = 0;
    std::size_t survivals = 0;
    std::size_t dead_skips = 0;
    std::size_t visited = 0;
    std::size_t wrapped_visits = 0;
};

// Independent per-dot oracle. It does not call the runner or derive expected
// shown dots by filtering the runner's raw output. Every current font dot is
// tracked separately, and expected raw storage is rebuilt with three guards.
class ReferenceMovement {
public:
    ReferenceMovement(const FontShape& shape,
                      const std::array<std::int16_t, 50>& velocities)
        : dots_(shape.dots), raw_(shape.raw), shown_(shape.dots), velocities_(velocities) {
        expect(dots_.size() == 72U && raw_.size() == 75U,
               "Reference movement requires two-zero shape");
        for (const auto word : dots_) {
            expect(word > 1U, "Reference initial dot is terminator/dead");
        }
    }

    MovementStats move() {
        MovementStats stats;
        slots_used_.fill(false);
        shown_.clear();
        for (std::size_t index = 0; index < dots_.size(); ++index) {
            const std::size_t slot = index % velocities_.size();
            slots_used_[slot] = true;
            ++stats.visited;
            if (index >= velocities_.size()) {
                ++stats.wrapped_visits;
            }
            const std::uint16_t current = dots_[index];
            if (current == 1U) {
                ++stats.dead_skips;
                ++total_dead_skips_;
                continue;
            }
            const std::uint16_t velocity = std::bit_cast<std::uint16_t>(velocities_[slot]);
            const std::uint16_t moved = static_cast<std::uint16_t>(
                static_cast<std::uint32_t>(current) + static_cast<std::uint32_t>(velocity));
            const std::uint32_t wide = moved;
            const std::uint32_t x = wide % 320U;
            const std::uint32_t y = wide / 320U;
            if (x >= 7U && x <= 313U && y >= 7U && y <= 195U) {
                dots_[index] = moved;
                shown_.push_back(moved);
                ++stats.survivals;
                ++total_survivals_;
            } else {
                dots_[index] = 1U;
                ++stats.kills;
                ++total_kills_;
            }
        }
        raw_ = dots_;
        raw_.insert(raw_.end(), 3, 0U);
        for (const bool used : slots_used_) {
            expect(used, "Reference did not cover every velocity slot");
        }
        expect(stats.visited == 72U && stats.wrapped_visits == 22U,
               "Reference velocity wrap coverage mismatch");
        return stats;
    }

    const std::vector<std::uint16_t>& raw() const noexcept { return raw_; }
    const std::vector<std::uint16_t>& shown() const noexcept { return shown_; }
    std::size_t total_kills() const noexcept { return total_kills_; }
    std::size_t total_survivals() const noexcept { return total_survivals_; }
    std::size_t total_dead_skips() const noexcept { return total_dead_skips_; }

private:
    std::vector<std::uint16_t> dots_;
    std::vector<std::uint16_t> raw_;
    std::vector<std::uint16_t> shown_;
    std::array<std::int16_t, 50> velocities_;
    std::array<bool, 50> slots_used_{};
    std::size_t total_kills_ = 0;
    std::size_t total_survivals_ = 0;
    std::size_t total_dead_skips_ = 0;
};

void expect_guards(const std::vector<std::uint16_t>& raw) {
    expect(raw.size() >= 3U, "Raw storage lacks guards");
    for (std::size_t index = raw.size() - 3U; index < raw.size(); ++index) {
        expect(raw[index] == 0U, "Raw guard was truncated or overwritten");
    }
}

void expect_default_shown(const epic::game::Ep1StrictAl1ShownState& shown) {
    expect(!shown.visible && shown.counter == 0 && shown.dac_index == 0 && shown.grey == 0 &&
               shown.dots.empty() && shown.text_history.empty(),
           "Shown struct was not completely reset");
}

} // namespace

int main(const int argc, char* argv[]) {
    std::filesystem::path root = EPIC_TEST_DATA_DIR;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--data" && index + 1 < argc) {
            root = argv[++index];
        } else {
            std::cerr << "Usage: epic-strict-al1-real-data-tests [--data DIRECTORY]\n";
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
        expect(ds_u8(executable, ds, 0x0b3a) == 0, "Unexpected initial effect");
        expect(ds_u16(executable, ds, 0x0b3b) == 0, "Unexpected initial step");
        expect(ds_u16(executable, ds, 0x0b3d) == 0, "Unexpected initial counter");
        expect(ds_u16(executable, ds, 0x10c0) == 0x7d64, "Unexpected initial scratch");
        expect(ds_u8(executable, ds, 0x0b3f) == 0x3f, "Unexpected initial fade");
        const std::uint16_t initial_rate = ds_u16(executable, ds, 0x0adc);
        expect(initial_rate == 11000, "Unexpected initial live rate");

        const std::uint16_t start_step = code_u16(executable, 0x1629);
        const std::uint16_t start_counter = code_u16(executable, 0x1668);
        const std::uint8_t start_dac_index = code_u8(executable, 0x166b);
        const std::uint8_t start_dac_grey = code_u8(executable, 0x1672);
        const std::uint8_t al1_effect = code_u8(executable, 0x3e43);
        const std::uint8_t fade_start = code_u8(executable, 0x3e67);
        const std::uint16_t sound_ax = code_u16(executable, 0x3e69);
        const std::uint16_t division_width = code_u16(executable, 0x3ea5);
        const std::uint8_t velocity_bytes = code_u8(executable, 0x3ecc);
        const std::uint16_t delay_words = code_u16(executable, 0x1655);
        expect(start_step == 0 && start_counter == 1 && al1_effect == 1,
               "Unsupported AL=1 start controls");
        expect(start_dac_index == 0xff && start_dac_grey == 0x3f && fade_start == 0x3e,
               "Unsupported AL=1 fade/DAC immediates");
        expect(sound_ax == 0x700d && division_width == 320 && velocity_bytes == 100,
               "Unsupported AL=1 sound/movement immediates");
        expect(delay_words == 0x546 && delay_words ==
                   epic::game::Ep1StrictAl1Runner::derived_shared_word_count,
               "Derived delay 1350-word evidence mismatch");
        expect(0x4586U + delay_words * 2U == 0x5012U,
               "Derived delay storage end mismatch");

        epic::game::Ep1StrictAl1Config config;
        config.raw_storage_capacity = epic::game::Ep1StrictAl1Runner::port_max_raw_storage_words;
        config.text_history_capacity = 0;
        config.velocity_table = ds_bytes(executable, ds, 0x0b40,
                                         epic::game::Ep1StrictAl1Runner::velocity_byte_count);
        config.initial_scratch = ds_u16(executable, ds, 0x10c0);
        config.initial_counter = start_counter;
        config.initial_step = start_step;
        config.initial_effect = al1_effect;
        config.initial_fade = ds_u8(executable, ds, 0x0b3f);
        config.initial_dac_index = start_dac_index;
        config.initial_dac_grey = start_dac_grey;

        std::array<std::int16_t, 50> reference_velocities{};
        for (std::size_t index = 0; index < reference_velocities.size(); ++index) {
            reference_velocities[index] = std::bit_cast<std::int16_t>(ds_u16(
                executable, ds, static_cast<std::uint16_t>(0x0b40U + index * 2U)));
        }
        expect(config.velocity_table.size() == 100 && reference_velocities[0] == 6 &&
                   reference_velocities[1] == 642 && reference_velocities[2] == -2556 &&
                   reference_velocities[49] == 2560,
               "Independent velocity table/checkpoints mismatch");

        const auto two_zeros = make_zero_shape(executable, 2);
        expect(two_zeros.dots.size() == 72U && two_zeros.raw.size() == 75U,
               "Two-zero real shape units mismatch");
        expect_guards(two_zeros.raw);
        ReferenceMovement reference(two_zeros, reference_velocities);
        epic::game::Ep1StrictAl1Runner runner;
        expect(runner.start(config, two_zeros.raw) == epic::game::Ep1StrictAl1Error::none,
               "Real two-zero list was rejected");
        expect(runner.raw_state().counter == 1 && runner.raw_state().running &&
                   runner.raw_state().scratch == 0x7d64 &&
                   runner.raw_state().fade == config.initial_fade &&
                   runner.raw_state().dac_index == 0xff &&
                   runner.raw_state().dac_grey == 0x3f &&
                   runner.raw_state().raw_words == two_zeros.raw,
               "Real initial raw state mismatch");
        expect_default_shown(runner.shown_state());
        expect(!runner.render().has_value(), "Real start plotted counter 1");

        for (std::uint16_t expected = 2; expected <= 199; ++expected) {
            const auto result = runner.tick(initial_rate);
            expect(result.error == epic::game::Ep1StrictAl1Error::none && result.plotted &&
                       !result.expired && !result.sound.has_value(),
                   "Real delay tick produced an effect");
            expect(runner.raw_state().counter == expected &&
                       runner.raw_state().raw_words == reference.raw() &&
                       runner.raw_state().fade == config.initial_fade &&
                       runner.raw_state().dac_grey == 0x3f &&
                       runner.shown_state().counter == expected &&
                       runner.shown_state().grey == 0x3f &&
                       runner.shown_state().dots == reference.shown(),
                   "Real delay raw/shown mismatch");
            expect_guards(runner.raw_state().raw_words);
        }

        std::size_t sound_count = 0;
        const std::uint16_t changed_rate = static_cast<std::uint16_t>(initial_rate + 1000U);
        for (std::uint16_t expected = 200; expected <= 261; ++expected) {
            const auto stats = reference.move();
            if (expected == 200U) {
                expect(stats.kills == 40U && stats.survivals == 32U && stats.dead_skips == 0U,
                       "Real first-movement kill/survival evidence mismatch");
            }
            const std::uint16_t rate = expected == 200U
                                           ? changed_rate
                                           : (expected == 261U
                                                  ? static_cast<std::uint16_t>(0)
                                                  : initial_rate);
            const auto result = runner.tick(rate);
            expect(result.error == epic::game::Ep1StrictAl1Error::none,
                   "Real movement tick was rejected");
            std::size_t movement_events = 0;
            for (const auto& event : result.trace.span()) {
                if (event.kind == epic::game::Ep1StrictAl1EventKind::movement) {
                    ++movement_events;
                    expect(event.value == 72U, "Real movement did not visit every dot");
                }
            }
            expect(movement_events == 1U, "Real movement event count mismatch");
            expect(runner.raw_state().raw_words == reference.raw(),
                   "Real complete raw movement vector mismatch");
            expect_guards(runner.raw_state().raw_words);

            if (expected <= 260U) {
                const auto expected_grey = static_cast<std::uint8_t>(262U - expected);
                const auto expected_fade = static_cast<std::uint8_t>(261U - expected);
                expect(result.plotted && !result.expired && runner.raw_state().counter == expected &&
                           runner.raw_state().fade == expected_fade &&
                           runner.raw_state().dac_grey == expected_grey &&
                           runner.shown_state().visible &&
                           runner.shown_state().counter == expected &&
                           runner.shown_state().grey == expected_grey &&
                           runner.shown_state().dots == reference.shown(),
                       "Real movement shown/fade mismatch");
            } else {
                expect(result.expired && !result.plotted && runner.raw_state().counter == 0 &&
                           !runner.raw_state().running && runner.raw_state().fade == 0 &&
                           runner.raw_state().dac_index == 0xff &&
                           runner.raw_state().dac_grey == 1 &&
                           runner.raw_state().scratch == 0x7d64 &&
                           runner.raw_state().step == 0 && runner.raw_state().effect == 1,
                       "Real expiry raw inactive state mismatch");
                expect_default_shown(runner.shown_state());
                expect(runner.message_text_history().empty() && !runner.render().has_value(),
                       "Real expiry did not clear shown/pending state");
            }

            if (expected == 200U) {
                expect(result.sound.has_value(), "Real counter 200 sound is absent");
                ++sound_count;
                expect(result.sound->full_ax == sound_ax && result.sound->full_ax == 0x700d &&
                           result.sound->sample == 0x0d && result.sound->pan == 7 &&
                           result.sound->live_rate_hz == changed_rate,
                       "Real sound AX/sample/pan/live-rate mismatch");
            } else {
                expect(!result.sound.has_value(), "Real movement emitted an extra sound");
            }
        }

        expect(sound_count == 1U && reference.total_kills() == 71U &&
                   reference.total_survivals() == 877U && reference.total_dead_skips() == 3516U &&
                   reference.shown().size() == 1U,
               "Real complete movement statistics mismatch");
        expect(runner.raw_state().raw_words == reference.raw() &&
                   runner.raw_state().raw_words.size() == 75U,
               "Real expiry truncated the retained raw vector");
        expect_guards(runner.raw_state().raw_words);

        // Post-expiry replacement preserves raw fade zero and remains invisible
        // until the real counter increment to 2 plots the new raw list.
        expect(runner.start(config, two_zeros.raw) == epic::game::Ep1StrictAl1Error::none &&
                   runner.raw_state().counter == 1 && runner.raw_state().running &&
                   runner.raw_state().fade == 0 && runner.raw_state().scratch == 0x7d64 &&
                   runner.raw_state().dac_grey == 0x3f,
               "Real post-expiry raw restart mismatch");
        expect_default_shown(runner.shown_state());
        const auto restart_tick = runner.tick(initial_rate);
        expect(restart_tick.error == epic::game::Ep1StrictAl1Error::none &&
                   runner.raw_state().counter == 2 && runner.raw_state().fade == 0 &&
                   runner.shown_state().visible && runner.shown_state().counter == 2 &&
                   runner.shown_state().dots == two_zeros.dots,
               "Real post-expiry first-tick plot mismatch");

        // Real capacity shapes: primary 20-'0' font8 and normal-award L5/S8.
        const auto twenty_zeros = make_zero_shape(executable, 20);
        expect(twenty_zeros.dots.size() == 720U && twenty_zeros.raw.size() == 723U,
               "Twenty-zero real capacity shape mismatch");
        epic::game::Ep1StrictAl1Runner twenty_runner;
        expect(twenty_runner.start(config, twenty_zeros.raw) ==
                   epic::game::Ep1StrictAl1Error::none &&
                   twenty_runner.raw_state().raw_words.size() == 723U,
               "Real 720-dot shape was rejected");
        expect(twenty_runner.tick(initial_rate).error == epic::game::Ep1StrictAl1Error::none &&
                   twenty_runner.shown_state().dots == twenty_zeros.dots,
               "Real 720-dot first-tick shape mismatch");
        expect_guards(twenty_runner.raw_state().raw_words);

        const auto f5 = make_f5_level5_s8_shape(executable, ds);
        expect(f5.main_dots == 209U && f5.award_dots == 277U &&
                   f5.shape.dots.size() == 486U && f5.shape.raw.size() == 489U,
               "Real 486-dot F5 capacity shape mismatch");
        epic::game::Ep1StrictAl1Runner f5_runner;
        expect(f5_runner.start(config, f5.shape.raw) == epic::game::Ep1StrictAl1Error::none &&
                   f5_runner.raw_state().raw_words.size() == 489U,
               "Real 486-dot F5 shape was rejected");
        expect(f5_runner.tick(initial_rate).error == epic::game::Ep1StrictAl1Error::none &&
                   f5_runner.shown_state().dots == f5.shape.dots,
               "Real 486-dot F5 first-tick shape mismatch");
        expect_guards(f5_runner.raw_state().raw_words);

        std::cout << "[PASS] real EP1 strict AL=1: 72 dots x 62 movement ticks, 50 slots, "
                     "71 kills/877 survivals/3516 dead skips; shapes 723/489 words; SHA-256 "
                  << actual_hash << '\n';
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Real strict AL=1 test error: " << exception.what() << '\n';
        return 6;
    }
}
