#include "test_framework.h"

#include "game/ep1_strict_al3.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {

using epic::game::Ep1StrictAl3Config;
using epic::game::Ep1StrictAl3Error;
using epic::game::Ep1StrictAl3Runner;
using epic::game::Ep1StrictAl3ShownState;

std::vector<std::uint16_t> with_guards(std::vector<std::uint16_t> dots) {
    dots.insert(dots.end(), Ep1StrictAl3Runner::original_guard_word_count, 0U);
    return dots;
}

std::vector<std::uint16_t> storage(std::initializer_list<std::uint16_t> dots) {
    return with_guards(std::vector<std::uint16_t>(dots));
}

std::vector<std::uint16_t> make_dots(const std::size_t count) {
    std::vector<std::uint16_t> result;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        result.push_back(static_cast<std::uint16_t>(2U + (index * 37U) % 60000U));
    }
    return result;
}

// Test projection of the reviewed shared plot (cs:43EE..4427). Directed literal
// expectations, not this helper alone, are the authority for the word-1 filter.
std::vector<std::uint16_t> shown_words(const std::vector<std::uint16_t>& raw) {
    std::vector<std::uint16_t> result;
    for (std::size_t index = 0; index < raw.size(); ++index) {
        const std::uint16_t word = raw[index];
        if (index != 0U && word == 0U) {
            break;
        }
        if (word != 1U) {
            result.push_back(word);
        }
    }
    return result;
}

Ep1StrictAl3Config make_config() {
    Ep1StrictAl3Config config;
    config.raw_storage_capacity = 128;
    config.delay_capacity = Ep1StrictAl3Runner::delay_word_count;
    config.wave_table.assign(Ep1StrictAl3Runner::wave_byte_count, 0);
    config.initial_scratch = 0x7d64;
    config.initial_counter = 1;
    config.initial_step = 0;
    config.initial_effect = 3;
    return config;
}

void set_wave(Ep1StrictAl3Config& config, const std::size_t index, const std::int16_t value) {
    const std::uint16_t bits = std::bit_cast<std::uint16_t>(value);
    config.wave_table.at(index * 2U) = static_cast<std::uint8_t>(bits & 0xffU);
    config.wave_table.at(index * 2U + 1U) = static_cast<std::uint8_t>(bits >> 8U);
}

std::uint16_t wave_bits(const Ep1StrictAl3Config& config, const std::size_t index) {
    const std::uint16_t word = static_cast<std::uint16_t>(
        config.wave_table.at(index * 2U) |
        (static_cast<std::uint16_t>(config.wave_table.at(index * 2U + 1U)) << 8U));
    return word;
}

Ep1StrictAl3Runner make_runner(const Ep1StrictAl3Config& config,
                               const std::vector<std::uint16_t>& raw_words) {
    Ep1StrictAl3Runner runner;
    CHECK(runner.start(config, raw_words) == Ep1StrictAl3Error::none);
    return runner;
}

void expect_start_error(Ep1StrictAl3Runner& runner, const Ep1StrictAl3Config& config,
                        const std::vector<std::uint16_t>& raw_words,
                        const Ep1StrictAl3Error expected) {
    const auto before = runner.snapshot();
    const auto runtime = runner.runtime_config();
    CHECK(runner.start(config, raw_words) == expected);
    CHECK(runner.snapshot() == before);
    CHECK(runner.runtime_config() == runtime);
}

void expect_default_shown(const Ep1StrictAl3ShownState& shown) {
    CHECK(!shown.visible);
    CHECK(shown.dots.empty());
    CHECK(shown.scratch == 0);
    CHECK(shown.counter == 0);
    CHECK(shown.step == 0);
    CHECK(shown.effect == 0);
    CHECK(shown.render_frames == 0);
    CHECK(shown.frames_remaining == -1);
}

void expect_zero_delay(const Ep1StrictAl3Runner& runner) {
    CHECK(runner.raw_state().delay_words.size() == Ep1StrictAl3Runner::delay_word_count);
    CHECK(std::all_of(runner.raw_state().delay_words.begin(),
                      runner.raw_state().delay_words.end(),
                      [](const std::uint16_t word) { return word == 0U; }));
}

} // namespace

TEST_CASE("Strict AL3 start defers plot and first tick uses AL3 metadata") {
    auto config = make_config();
    set_wave(config, 0, 0x1234);
    const auto raw = storage({100, 200});
    Ep1StrictAl3Runner runner;
    CHECK(runner.start(config, raw) == Ep1StrictAl3Error::none);

    CHECK(runner.raw_state().raw_words == raw);
    CHECK(runner.raw_state().scratch == 0x7d64);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.raw_state().step == 0);
    CHECK(runner.raw_state().effect == 3);
    CHECK(runner.raw_state().render_frames == 0);
    CHECK(runner.raw_state().frames_remaining == -1);
    CHECK(runner.raw_state().running);
    expect_zero_delay(runner);
    expect_default_shown(runner.shown_state());
    CHECK(!runner.render().has_value());

    const auto first = runner.tick();
    CHECK(first.error == Ep1StrictAl3Error::none);
    CHECK(first.plotted && !first.expired);
    CHECK(first.selected_wave == 0x1234);
    CHECK(first.visited_groups == 1 && first.visited_dots == 2);
    CHECK(runner.raw_state().raw_words == raw); // Old delays are zero on frame one.
    CHECK(runner.raw_state().scratch == 0x8f98);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.raw_state().step == 1);
    CHECK(runner.raw_state().effect == 3);
    CHECK(runner.raw_state().render_frames == 1);
    CHECK(runner.raw_state().frames_remaining == -1);
    CHECK(runner.raw_state().delay_words[0] == 0x1234);
    CHECK(runner.raw_state().delay_words[7] == 0);

    CHECK(runner.shown_state().visible);
    CHECK(runner.shown_state().dots == shown_words(raw));
    CHECK(runner.shown_state().scratch == 0x8f98);
    CHECK(runner.shown_state().counter == 1);
    CHECK(runner.shown_state().step == 1);
    CHECK(runner.shown_state().effect == 3);
    CHECK(runner.shown_state().render_frames == 1);
    CHECK(runner.shown_state().frames_remaining == -1);
    CHECK(*runner.render() == runner.shown_state());
}

TEST_CASE("Strict AL3 replacement and append preserve shown and replacement clears only delay") {
    auto config_a = make_config();
    set_wave(config_a, 0, 1);
    auto runner = make_runner(config_a, storage({10, 20}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    const auto shown_a = runner.shown_state();
    const auto retained_scratch = runner.raw_state().scratch;
    CHECK(shown_a.render_frames == 1);

    auto config_b = make_config();
    config_b.initial_scratch = 0x9999;
    set_wave(config_b, 0, 7);
    CHECK(runner.start(config_b, storage({30})) == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().scratch == retained_scratch);
    CHECK(runner.raw_state().counter == 1 && runner.raw_state().step == 0);
    CHECK(runner.raw_state().effect == 3 && runner.raw_state().render_frames == 0);
    expect_zero_delay(runner);
    CHECK(runner.shown_state() == shown_a);
    CHECK(*runner.render() == shown_a);

    const std::array<std::uint16_t, 2> added{40, 1};
    CHECK(runner.append_dots(added) == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == storage({30, 40, 1}));
    CHECK(runner.raw_state().scratch == retained_scratch);
    CHECK(runner.raw_state().counter == 1 && runner.raw_state().step == 0);
    CHECK(runner.raw_state().render_frames == 0);
    expect_zero_delay(runner);
    CHECK(runner.shown_state() == shown_a);

    const auto first_b = runner.tick();
    CHECK(first_b.error == Ep1StrictAl3Error::none && first_b.selected_wave == 7);
    CHECK(runner.raw_state().scratch == static_cast<std::uint16_t>(retained_scratch + 7U));
    CHECK(runner.raw_state().delay_words[0] == 7);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({30, 40}));
    CHECK(runner.shown_state().render_frames == 1);
    CHECK(runner.shown_state().step == 1);
}

TEST_CASE("Strict AL3 every old step zero through 34 selects the reviewed wave index") {
    for (std::uint16_t old_step = 0; old_step <= 34; ++old_step) {
        auto config = make_config();
        config.raw_storage_capacity = 8;
        config.initial_scratch = 0;
        config.initial_step = old_step;
        for (std::size_t index = 0; index < Ep1StrictAl3Runner::wave_word_count; ++index) {
            set_wave(config, index, static_cast<std::int16_t>(0x2000 + index));
        }
        set_wave(config, 0, 0x1111);
        set_wave(config, 34, 0x7f34);
        auto runner = make_runner(config, storage({2}));

        const std::size_t expected_index = old_step == 34U ? 0U : old_step;
        const std::uint16_t expected_wave = wave_bits(config, expected_index);
        const auto result = runner.tick();
        CHECK(result.error == Ep1StrictAl3Error::none);
        CHECK(result.selected_wave == expected_wave);
        CHECK(runner.raw_state().step == (old_step == 34U ? 0U : old_step + 1U));
        CHECK(runner.raw_state().scratch == expected_wave);
        CHECK(runner.raw_state().delay_words[0] == expected_wave);
        CHECK(runner.raw_state().raw_words[0] == 2);
        CHECK(result.visited_dots == 1);
        if (old_step == 34U) {
            CHECK(result.selected_wave == 0x1111);
            CHECK(result.selected_wave != 0x7f34);
        }
    }
}

TEST_CASE("Strict AL3 old 34 wraps to step zero then one and never selects wave 34") {
    auto config = make_config();
    config.initial_scratch = 0;
    config.initial_step = 34;
    set_wave(config, 0, 0x1111);
    set_wave(config, 1, 0x2222);
    set_wave(config, 34, 0x7f34);
    auto runner = make_runner(config, storage({4}));

    const auto at_zero = runner.tick();
    CHECK(at_zero.selected_wave == 0x1111 && runner.raw_state().step == 0);
    const auto at_one = runner.tick();
    CHECK(at_one.selected_wave == 0x1111 && runner.raw_state().step == 1);
    const auto at_two = runner.tick();
    CHECK(at_two.selected_wave == 0x2222 && runner.raw_state().step == 2);
    CHECK(at_zero.selected_wave != 0x7f34 && at_one.selected_wave != 0x7f34 &&
          at_two.selected_wave != 0x7f34);
}

TEST_CASE("Strict AL3 hundreds of wraps retain counter one and infinite frame metadata") {
    auto config = make_config();
    config.initial_scratch = 0xffff;
    for (std::size_t index = 0; index < Ep1StrictAl3Runner::wave_word_count; ++index) {
        set_wave(config, index, static_cast<std::int16_t>(1000 + index * 7U));
    }
    auto runner = make_runner(config, storage({3, 4, 5}));
    std::uint16_t expected_step = 0;
    std::uint16_t expected_scratch = config.initial_scratch;
    const std::uint16_t unused_wave34 = wave_bits(config, 34);

    for (std::size_t frame = 0; frame < 1000; ++frame) {
        const std::size_t selected_index = expected_step == 34U ? 0U : expected_step;
        const std::uint16_t expected_wave = wave_bits(config, selected_index);
        expected_step = expected_step == 34U ? 0U : static_cast<std::uint16_t>(expected_step + 1U);
        expected_scratch = static_cast<std::uint16_t>(expected_scratch + expected_wave);

        const auto result = runner.tick();
        CHECK(result.error == Ep1StrictAl3Error::none);
        CHECK(result.plotted && !result.expired);
        CHECK(result.selected_wave == expected_wave);
        CHECK(result.selected_wave != unused_wave34);
        CHECK(runner.raw_state().step == expected_step);
        CHECK(runner.raw_state().scratch == expected_scratch);
        CHECK(runner.raw_state().counter == 1 && runner.raw_state().effect == 3);
        CHECK(runner.raw_state().running);
        CHECK(runner.raw_state().render_frames == frame + 1U);
        CHECK(runner.raw_state().frames_remaining == -1);
        CHECK(runner.shown_state().visible);
        CHECK(runner.shown_state().counter == 1 && runner.shown_state().step == expected_step);
        CHECK(runner.shown_state().effect == 3);
        CHECK(runner.shown_state().render_frames == frame + 1U);
        CHECK(runner.shown_state().frames_remaining == -1);
    }
}

TEST_CASE("Strict AL3 signed waves wrap scratch delay and dots and replacement retains scratch") {
    auto config_a = make_config();
    config_a.initial_scratch = 1;
    set_wave(config_a, 0, -2);
    set_wave(config_a, 1, 3);
    auto runner = make_runner(config_a, storage({3}));
    const auto first = runner.tick();
    CHECK(first.error == Ep1StrictAl3Error::none && first.selected_wave == 0xfffe);
    CHECK(runner.raw_state().scratch == 0xffff);
    CHECK(runner.raw_state().delay_words[0] == 0xfffe);
    CHECK(runner.raw_state().raw_words == storage({3}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().scratch == 2);
    CHECK(runner.raw_state().delay_words[0] == 3);
    CHECK(runner.raw_state().raw_words == storage({1})); // 3 + 0xFFFE modulo 16 bits.
    const auto shown_a = runner.shown_state();

    auto config_b = make_config();
    config_b.initial_scratch = 0x1234;
    set_wave(config_b, 0, 4);
    CHECK(runner.start(config_b, storage({8})) == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().scratch == 2);
    CHECK(runner.shown_state() == shown_a);
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().scratch == 6);
}

TEST_CASE("Strict AL3 first frame stores wave while dots receive old zero delays") {
    auto config = make_config();
    set_wave(config, 0, 0x1234);
    set_wave(config, 1, 0x2345);
    set_wave(config, 2, 0x3456);
    const auto raw = with_guards(make_dots(15));
    auto runner = make_runner(config, raw);

    const auto first = runner.tick();
    CHECK(first.error == Ep1StrictAl3Error::none);
    CHECK(first.visited_groups == 3 && first.visited_dots == 15);
    CHECK(runner.raw_state().raw_words == raw);
    CHECK(runner.raw_state().delay_words[0] == 0x1234);
    CHECK(runner.raw_state().delay_words[7] == 0);
    CHECK(runner.raw_state().delay_words[14] == 0);
    CHECK(runner.raw_state().delay_words[1] == 0);
    CHECK(runner.raw_state().delay_words[6] == 0);
    CHECK(runner.raw_state().delay_words[8] == 0);
    CHECK(runner.raw_state().delay_words[13] == 0);

    auto expected = raw;
    for (std::size_t index = 0; index < 7; ++index) {
        expected[index] = static_cast<std::uint16_t>(expected[index] + 0x1234U);
    }
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.raw_state().delay_words[0] == 0x2345);
    CHECK(runner.raw_state().delay_words[7] == 0x1234);
    CHECK(runner.raw_state().delay_words[14] == 0);

    for (std::size_t index = 0; index < 7; ++index) {
        expected[index] = static_cast<std::uint16_t>(expected[index] + 0x2345U);
    }
    for (std::size_t index = 7; index < 14; ++index) {
        expected[index] = static_cast<std::uint16_t>(expected[index] + 0x1234U);
    }
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.raw_state().delay_words[0] == 0x3456);
    CHECK(runner.raw_state().delay_words[7] == 0x2345);
    CHECK(runner.raw_state().delay_words[14] == 0x1234);
    CHECK(runner.raw_state().raw_words[15] == 0);
    CHECK(runner.raw_state().raw_words[16] == 0 && runner.raw_state().raw_words[17] == 0);
}

TEST_CASE("Strict AL3 group sizes seven eight fourteen and fifteen use fourteen-byte stride") {
    for (const std::size_t dot_count : {std::size_t{7}, std::size_t{8}, std::size_t{14},
                                       std::size_t{15}}) {
        auto config = make_config();
        set_wave(config, 0, 1);
        set_wave(config, 1, 2);
        set_wave(config, 2, 3);
        const auto raw = with_guards(make_dots(dot_count));
        auto runner = make_runner(config, raw);

        const auto first = runner.tick();
        CHECK(first.error == Ep1StrictAl3Error::none);
        CHECK(first.visited_groups == dot_count / 7U + 1U);
        CHECK(first.visited_dots == dot_count);
        CHECK(runner.raw_state().raw_words == raw);
        CHECK(runner.raw_state().delay_words[0] == 1);

        auto expected = raw;
        for (std::size_t index = 0; index < 7; ++index) {
            expected[index] = static_cast<std::uint16_t>(expected[index] + 1U);
        }
        const auto second = runner.tick();
        CHECK(second.error == Ep1StrictAl3Error::none);
        CHECK(second.visited_groups == dot_count / 7U + 1U);
        CHECK(second.visited_dots == dot_count);
        CHECK(runner.raw_state().raw_words == expected);
        CHECK(runner.raw_state().delay_words[0] == 2);
        CHECK(runner.raw_state().delay_words[7] == 1);
        CHECK(runner.raw_state().delay_words[1] == 0);
        CHECK(runner.raw_state().delay_words[6] == 0);
        CHECK(runner.raw_state().delay_words[8] == 0);
        CHECK(runner.raw_state().delay_words[13] == 0);
        if (dot_count < 14U) {
            CHECK(runner.raw_state().delay_words[14] == 0);
        }

        if (dot_count >= 14U) {
            CHECK(runner.tick().error == Ep1StrictAl3Error::none);
            CHECK(runner.raw_state().delay_words[0] == 3);
            CHECK(runner.raw_state().delay_words[7] == 2);
            CHECK(runner.raw_state().delay_words[14] == 1);
        }
    }
}

TEST_CASE("Strict AL3 terminator inside a group preserves zero later words and later groups") {
    auto config = make_config();
    set_wave(config, 0, 5);
    set_wave(config, 1, 9);
    auto runner = make_runner(config, storage({10, 11, 12, 13, 14, 15, 16, 17}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().delay_words[0] == 5);
    CHECK(runner.raw_state().delay_words[7] == 0);

    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    const std::vector<std::uint16_t> expected{24, 25, 26, 27, 28, 29, 30, 22, 0, 0, 0};
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.raw_state().raw_words[8] == 0);
    CHECK(runner.raw_state().raw_words[9] == 0 && runner.raw_state().raw_words[10] == 0);
    CHECK(runner.raw_state().delay_words[14] == 0);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>(expected.begin(), expected.begin() + 8));
}

TEST_CASE("Strict AL3 append into nonzero-delay group participates on next tick only") {
    auto config = make_config();
    config.raw_storage_capacity = 16;
    set_wave(config, 0, 5);
    set_wave(config, 1, 7);
    auto runner = make_runner(config, storage({10, 20, 30}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().delay_words[0] == 5);
    const auto before = runner.snapshot();

    const std::array<std::uint16_t, 2> added{40, 50};
    CHECK(runner.append_dots(added) == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == storage({10, 20, 30, 40, 50}));
    CHECK(runner.raw_state().delay_words == before.raw.delay_words);
    CHECK(runner.raw_state().scratch == before.raw.scratch);
    CHECK(runner.raw_state().counter == before.raw.counter);
    CHECK(runner.raw_state().step == before.raw.step);
    CHECK(runner.raw_state().render_frames == before.raw.render_frames);
    CHECK(runner.shown_state() == before.shown);

    const auto next = runner.tick();
    CHECK(next.error == Ep1StrictAl3Error::none && next.visited_dots == 5);
    CHECK(runner.raw_state().raw_words == storage({15, 25, 35, 45, 55}));
    CHECK(runner.raw_state().delay_words[0] == 7);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({15, 25, 35, 45, 55}));
    CHECK(runner.shown_state().render_frames == before.shown.render_frames + 1U);
}

TEST_CASE("Strict AL3 append crosses into a later nonzero-delay group on the next tick") {
    auto config = make_config();
    config.raw_storage_capacity = 16;
    set_wave(config, 0, 5);
    set_wave(config, 1, 7);
    set_wave(config, 2, 11);
    auto runner = make_runner(config, storage({2, 3, 4, 5, 6, 7, 8}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == storage({7, 8, 9, 10, 11, 12, 13}));
    CHECK(runner.raw_state().delay_words[0] == 7);
    CHECK(runner.raw_state().delay_words[7] == 5);
    const auto before = runner.snapshot();

    const std::array<std::uint16_t, 2> added{20, 21};
    CHECK(runner.append_dots(added) == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == storage({7, 8, 9, 10, 11, 12, 13, 20, 21}));
    CHECK(runner.raw_state().delay_words == before.raw.delay_words);
    CHECK(runner.shown_state() == before.shown);

    const auto next = runner.tick();
    CHECK(next.error == Ep1StrictAl3Error::none);
    CHECK(next.visited_groups == 2 && next.visited_dots == 9);
    CHECK(runner.raw_state().raw_words ==
          storage({14, 15, 16, 17, 18, 19, 20, 25, 26}));
    CHECK(runner.raw_state().delay_words[0] == 11);
    CHECK(runner.raw_state().delay_words[7] == 7);
    CHECK(runner.raw_state().delay_words[14] == 0);
    CHECK(runner.shown_state().dots ==
          std::vector<std::uint16_t>({14, 15, 16, 17, 18, 19, 20, 25, 26}));
}

TEST_CASE("Strict AL3 shared plot filters word one after raw movement regression") {
    const auto config = make_config();
    const auto raw = storage({1, 2, 1, 3});
    auto runner = make_runner(config, raw);

    const auto result = runner.tick();
    CHECK(result.error == Ep1StrictAl3Error::none);
    CHECK(result.visited_dots == 4);
    CHECK(runner.raw_state().raw_words == raw);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({2, 3}));
}

TEST_CASE("Strict AL3 shared plot filters modulo-produced word one") {
    auto config = make_config();
    set_wave(config, 0, -1);
    const auto raw = storage({4, 2, 3});
    auto runner = make_runner(config, raw);

    const auto first = runner.tick();
    CHECK(first.error == Ep1StrictAl3Error::none && first.visited_dots == 3);
    CHECK(runner.raw_state().raw_words == raw);
    CHECK(runner.raw_state().delay_words[0] == 0xffff);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({4, 2, 3}));

    const auto second = runner.tick();
    CHECK(second.error == Ep1StrictAl3Error::none && second.visited_dots == 3);
    CHECK(runner.raw_state().raw_words == storage({3, 1, 2}));
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({3, 2}));
}

TEST_CASE("Strict AL3 shared plot keeps zero word zero and stops at subsequent zero") {
    const auto config = make_config();
    const auto raw = storage({0, 2});
    auto runner = make_runner(config, raw);

    const auto result = runner.tick();
    CHECK(result.error == Ep1StrictAl3Error::none && result.visited_dots == 0);
    CHECK(runner.raw_state().raw_words == raw);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({0, 2}));
    CHECK(runner.raw_state().raw_words[2] == 0);
    CHECK(runner.raw_state().raw_words[3] == 0 && runner.raw_state().raw_words[4] == 0);
}

TEST_CASE("Strict AL3 word one stays live in movement and append but plot filters it") {
    auto config = make_config();
    set_wave(config, 0, 4);
    set_wave(config, 1, 2);
    auto runner = make_runner(config, storage({1, 2, 1, 3}));
    const auto first = runner.tick();
    CHECK(first.error == Ep1StrictAl3Error::none && first.visited_dots == 4);
    CHECK(runner.raw_state().raw_words == storage({1, 2, 1, 3}));
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({2, 3}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == storage({5, 6, 5, 7}));
    CHECK(runner.raw_state().delay_words[0] == 2);
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({5, 6, 5, 7}));
    const auto shown = runner.shown_state();

    const std::array<std::uint16_t, 1> one{1};
    CHECK(runner.append_dots(one) == Ep1StrictAl3Error::none);
    CHECK(runner.shown_state() == shown);
    const auto third = runner.tick();
    CHECK(third.error == Ep1StrictAl3Error::none && third.visited_dots == 5);
    CHECK(runner.raw_state().raw_words == storage({7, 8, 7, 9, 3}));
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({7, 8, 7, 9, 3}));

    // With zero old delay, the appended word 1 remains raw and is filtered only
    // when the next tick plots; append itself leaves the previous shown state.
    auto append_config = make_config();
    auto append_runner = make_runner(append_config, storage({2}));
    CHECK(append_runner.tick().error == Ep1StrictAl3Error::none);
    const auto before_append = append_runner.shown_state();
    CHECK(append_runner.append_dots(one) == Ep1StrictAl3Error::none);
    CHECK(append_runner.raw_state().raw_words == storage({2, 1}));
    CHECK(append_runner.shown_state() == before_append);
    const auto append_tick = append_runner.tick();
    CHECK(append_tick.error == Ep1StrictAl3Error::none && append_tick.visited_dots == 2);
    CHECK(append_runner.raw_state().raw_words == storage({2, 1}));
    CHECK(append_runner.shown_state().dots == std::vector<std::uint16_t>({2}));
}

TEST_CASE("Strict AL3 has no coordinate kill and uint16 dot addition wraps atomically") {
    auto config = make_config();
    config.initial_scratch = 0xfffe;
    set_wave(config, 0, 5);
    auto runner = make_runner(config, storage({2, 6, 0xfffe, 0xffff}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().scratch == 3);
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words == storage({7, 11, 3, 4}));
    // The exact raw expectation proves that out-of-coordinate words are only
    // advanced modulo 16 bits, never killed to word 1.
    CHECK(runner.shown_state().dots == std::vector<std::uint16_t>({7, 11, 3, 4}));

    auto wrap_config = make_config();
    set_wave(wrap_config, 0, 2);
    auto wrap = make_runner(wrap_config, storage({8, 0xfffe, 9}));
    CHECK(wrap.tick().error == Ep1StrictAl3Error::none);
    CHECK(wrap.tick().error == Ep1StrictAl3Error::none);
    CHECK(wrap.raw_state().raw_words == storage({10, 0, 11}));
    CHECK(wrap.raw_state().raw_words[2] == 11); // Nonzero raw data after the new zero remains.
    CHECK(wrap.shown_state().dots == std::vector<std::uint16_t>({10}));
    const auto before = wrap.snapshot();
    const auto stopped = wrap.tick();
    CHECK(stopped.error == Ep1StrictAl3Error::none && stopped.visited_dots == 1);
    CHECK(wrap.raw_state().raw_words == before.raw.raw_words);
    CHECK(wrap.shown_state().dots == std::vector<std::uint16_t>({10}));
    const std::array<std::uint16_t, 1> append{11};
    CHECK(wrap.append_dots(append) == Ep1StrictAl3Error::invalid_list);
    CHECK(wrap.snapshot().raw.raw_words == before.raw.raw_words);

    auto word0_config = make_config();
    set_wave(word0_config, 0, 2);
    set_wave(word0_config, 1, 7);
    auto word0 = make_runner(word0_config, storage({0xfffe, 9}));
    CHECK(word0.tick().error == Ep1StrictAl3Error::none);
    CHECK(word0.tick().error == Ep1StrictAl3Error::none);
    CHECK(word0.raw_state().raw_words == storage({0, 11}));
    CHECK(word0.raw_state().delay_words[0] == 7);
    CHECK(word0.shown_state().dots == std::vector<std::uint16_t>({0, 11}));
    const auto word0_shown = word0.shown_state();
    const std::array<std::uint16_t, 1> word0_append{13};
    CHECK(word0.append_dots(word0_append) == Ep1StrictAl3Error::none);
    CHECK(word0.raw_state().raw_words == storage({0, 11, 13}));
    CHECK(word0.raw_state().delay_words[0] == 7);
    CHECK(word0.shown_state() == word0_shown);
    const auto word0_next = word0.tick();
    CHECK(word0_next.error == Ep1StrictAl3Error::none && word0_next.visited_dots == 0);
    CHECK(word0.raw_state().raw_words == storage({0, 11, 13}));
    CHECK(word0.shown_state().dots == std::vector<std::uint16_t>({0, 11, 13}));
}

TEST_CASE("Strict AL3 empty leading-zero and nonempty storage retain three guards") {
    auto config = make_config();
    set_wave(config, 0, 0x1234);

    const std::vector<std::uint16_t> empty{0, 0, 0};
    auto empty_runner = make_runner(config, empty);
    const auto empty_tick = empty_runner.tick();
    CHECK(empty_tick.error == Ep1StrictAl3Error::none && empty_tick.visited_dots == 0);
    CHECK(empty_runner.raw_state().raw_words == empty);
    CHECK(empty_runner.raw_state().delay_words[0] == 0x1234);
    CHECK(empty_runner.shown_state().dots == std::vector<std::uint16_t>({0}));
    const auto empty_shown = empty_runner.shown_state();
    const std::array<std::uint16_t, 1> empty_append{5};
    CHECK(empty_runner.append_dots(empty_append) == Ep1StrictAl3Error::none);
    CHECK(empty_runner.raw_state().raw_words == storage({5}));
    CHECK(empty_runner.raw_state().delay_words[0] == 0x1234);
    CHECK(empty_runner.shown_state() == empty_shown);
    CHECK(empty_runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(empty_runner.raw_state().raw_words == storage({0x1239}));
    CHECK(empty_runner.shown_state().dots == std::vector<std::uint16_t>({0x1239}));

    const auto leading = storage({0, 0x2345});
    auto leading_runner = make_runner(config, leading);
    const auto leading_tick = leading_runner.tick();
    CHECK(leading_tick.error == Ep1StrictAl3Error::none && leading_tick.visited_dots == 0);
    CHECK(leading_runner.raw_state().raw_words == leading);
    CHECK(leading_runner.shown_state().dots == std::vector<std::uint16_t>({0, 0x2345}));
    const auto leading_shown = leading_runner.shown_state();
    const std::array<std::uint16_t, 1> leading_append{0x3456};
    CHECK(leading_runner.append_dots(leading_append) == Ep1StrictAl3Error::none);
    CHECK(leading_runner.raw_state().raw_words == storage({0, 0x2345, 0x3456}));
    CHECK(leading_runner.raw_state().delay_words[0] == 0x1234);
    CHECK(leading_runner.shown_state() == leading_shown);
    const auto leading_next = leading_runner.tick();
    CHECK(leading_next.error == Ep1StrictAl3Error::none && leading_next.visited_dots == 0);
    CHECK(leading_runner.raw_state().raw_words == storage({0, 0x2345, 0x3456}));
    CHECK(leading_runner.shown_state().dots ==
          std::vector<std::uint16_t>({0, 0x2345, 0x3456}));

    const auto nonempty = storage({5, 6});
    auto nonempty_runner = make_runner(config, nonempty);
    CHECK(nonempty_runner.tick().error == Ep1StrictAl3Error::none);
    CHECK(nonempty_runner.raw_state().raw_words == nonempty);
    CHECK(nonempty_runner.shown_state().dots == std::vector<std::uint16_t>({5, 6}));
    for (std::size_t index = nonempty.size() - 3; index < nonempty.size(); ++index) {
        CHECK(nonempty_runner.raw_state().raw_words[index] == 0);
    }

    const std::vector<std::uint16_t> leading_zero_with_guards{0, 0, 0, 0};
    auto guard_runner = make_runner(config, leading_zero_with_guards);
    CHECK(guard_runner.raw_state().raw_words == leading_zero_with_guards);
}

TEST_CASE("Strict AL3 malformed storage nonzero trailing data and missing lookahead fail atomically") {
    auto config = make_config();
    config.raw_storage_capacity = 16;
    auto runner = make_runner(config, storage({100}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);

    const std::array<std::vector<std::uint16_t>, 12> invalid{{
        {},
        {0},
        {0, 0},
        {100},
        {100, 0},
        {100, 0, 0},
        {100, 0, 20, 0, 0, 0},
        {100, 0, 0, 0, 20},
        {100, 0, 0, 0, 0},
        {0, 0, 20, 0, 0, 0},
        {100, 20, 30},
        {0, 20, 30},
    }};
    for (const auto& words : invalid) {
        expect_start_error(runner, config, words, Ep1StrictAl3Error::invalid_list);
    }
}

TEST_CASE("Strict AL3 invalid step table counter effect and capacities fail before mutation") {
    const auto base = make_config();
    const auto raw = storage({100});
    auto runner = make_runner(base, raw);
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    auto control = runner;
    const auto expect_mutation = [&](const auto& mutation, const Ep1StrictAl3Error expected) {
        auto config = base;
        mutation(config);
        expect_start_error(runner, config, raw, expected);
    };

    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_step = 35; },
                    Ep1StrictAl3Error::invalid_step);
    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_step = 0xffff; },
                    Ep1StrictAl3Error::invalid_step);
    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_counter = 0; },
                    Ep1StrictAl3Error::invalid_counter);
    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_counter = 2; },
                    Ep1StrictAl3Error::invalid_counter);
    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_counter = 0xffff; },
                    Ep1StrictAl3Error::invalid_counter);
    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_effect = 0; },
                    Ep1StrictAl3Error::invalid_effect);
    expect_mutation([](Ep1StrictAl3Config& config) { config.initial_effect = 2; },
                    Ep1StrictAl3Error::invalid_effect);
    expect_mutation([](Ep1StrictAl3Config& config) { config.wave_table.resize(69); },
                    Ep1StrictAl3Error::invalid_table);
    expect_mutation([](Ep1StrictAl3Config& config) { config.wave_table.resize(71); },
                    Ep1StrictAl3Error::invalid_table);
    expect_mutation([](Ep1StrictAl3Config& config) { config.raw_storage_capacity = 2; },
                    Ep1StrictAl3Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl3Config& config) {
                        config.raw_storage_capacity = Ep1StrictAl3Runner::port_max_raw_storage_words + 1U;
                    },
                    Ep1StrictAl3Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl3Config& config) { config.delay_capacity = 0; },
                    Ep1StrictAl3Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl3Config& config) { config.delay_capacity = 0x545; },
                    Ep1StrictAl3Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl3Config& config) { config.delay_capacity = 0x547; },
                    Ep1StrictAl3Error::invalid_capacity);

    const auto left = runner.tick();
    const auto right = control.tick();
    CHECK(left == right);
    CHECK(runner.snapshot() == control.snapshot());
    CHECK(runner.runtime_config() == control.runtime_config());

    Ep1StrictAl3Runner inactive;
    const auto before = inactive.snapshot();
    CHECK(inactive.tick().error == Ep1StrictAl3Error::inactive);
    CHECK(inactive.snapshot() == before);
    const std::array<std::uint16_t, 1> word{1};
    CHECK(inactive.append_dots(word) == Ep1StrictAl3Error::inactive);
}

TEST_CASE("Strict AL3 shared conservative capacity accepts 1350 and rejects 1351") {
    static_assert(Ep1StrictAl3Runner::last_delay_group == 192);
    static_assert(Ep1StrictAl3Runner::last_delay_group_byte_offset == 0x0a80);
    static_assert(Ep1StrictAl3Runner::first_overflow_delay_group == 193);
    static_assert(Ep1StrictAl3Runner::first_overflow_delay_byte_offset == 0x0a8e);
    static_assert(Ep1StrictAl3Runner::delay_only_max_raw_storage_words == 1353);
    static_assert(Ep1StrictAl3Runner::delay_only_first_refused_words == 1354);
    static_assert(Ep1StrictAl3Runner::port_max_raw_storage_words == 1350);
    static_assert(Ep1StrictAl3Runner::port_first_refused_raw_storage_words == 1351);
    static_assert(epic::game::Ep1StrictDmdCapacity::restore_limited_max_raw_storage_words == 1351);
    CHECK(1351U / 7U == Ep1StrictAl3Runner::first_overflow_delay_group);
    CHECK(Ep1StrictAl3Runner::first_overflow_delay_group * 14U == 0x0a8e);

    for (const std::size_t raw_size : {std::size_t{513}, std::size_t{1349}, std::size_t{1350}}) {
        auto config = make_config();
        config.raw_storage_capacity = Ep1StrictAl3Runner::port_max_raw_storage_words;
        set_wave(config, 0, 1);
        const std::size_t dot_count = raw_size - Ep1StrictAl3Runner::original_guard_word_count;
        const auto raw = with_guards(make_dots(dot_count));
        auto runner = make_runner(config, raw);
        const auto result = runner.tick();
        CHECK(result.error == Ep1StrictAl3Error::none);
        CHECK(result.visited_groups == dot_count / 7U + 1U);
        CHECK(result.visited_dots == dot_count);
        CHECK(runner.raw_state().raw_words.size() == raw_size);
        CHECK(runner.raw_state().delay_words.size() == 0x546);
        CHECK(runner.shown_state().dots.size() == dot_count);
        for (std::size_t index = dot_count; index < raw_size; ++index) {
            CHECK(runner.raw_state().raw_words[index] == 0);
        }
        if (raw_size == 1350U) {
            CHECK(result.visited_groups == 193);
            CHECK(dot_count == 1347);
            CHECK(192U * 14U == 0x0a80);
        }
    }

    auto config = make_config();
    config.raw_storage_capacity = Ep1StrictAl3Runner::port_max_raw_storage_words;
    auto runner = make_runner(config, storage({100}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    auto control = runner;
    const auto too_large = with_guards(make_dots(1348));
    CHECK(too_large.size() == 1351);
    expect_start_error(runner, config, too_large, Ep1StrictAl3Error::invalid_capacity);
    const auto left = runner.tick();
    const auto right = control.tick();
    CHECK(left == right);
    CHECK(runner.snapshot() == control.snapshot());
}

TEST_CASE("Strict AL3 group 192 receives old delay and append reaches shared capacity") {
    auto config = make_config();
    config.raw_storage_capacity = Ep1StrictAl3Runner::port_max_raw_storage_words;
    for (std::size_t index = 0; index < Ep1StrictAl3Runner::wave_word_count; ++index) {
        set_wave(config, index, 1);
    }
    const std::size_t dot_count =
        Ep1StrictAl3Runner::port_max_raw_storage_words - Ep1StrictAl3Runner::original_guard_word_count;
    const auto raw = with_guards(make_dots(dot_count));
    auto runner = make_runner(config, raw);
    for (std::size_t frame = 1; frame <= 193; ++frame) {
        const auto result = runner.tick();
        CHECK(result.error == Ep1StrictAl3Error::none);
        CHECK(result.visited_groups == 193 && result.visited_dots == dot_count);
        CHECK(runner.raw_state().counter == 1);
        CHECK(runner.raw_state().render_frames == frame);
    }

    // With every selected wave equal to one, group g has received exactly
    // 192-g old-delay additions after 193 ticks. Its delay word is then one.
    // The shared boundary ends inside group 192, which is still exercised.
    auto expected_raw = raw;
    std::vector<std::uint16_t> expected_delay(Ep1StrictAl3Runner::delay_word_count, 0U);
    for (std::size_t group = 0; group <= 192; ++group) {
        const std::size_t begin = group * 7U;
        const std::size_t end = std::min(begin + 7U, dot_count);
        const std::uint16_t addition = static_cast<std::uint16_t>(192U - group);
        for (std::size_t index = begin; index < end; ++index) {
            expected_raw[index] = static_cast<std::uint16_t>(expected_raw[index] + addition);
        }
        expected_delay[group * 7U] = 1;
    }
    CHECK(runner.raw_state().raw_words == expected_raw);
    CHECK(runner.raw_state().delay_words == expected_delay);
    CHECK(runner.raw_state().delay_words[1344] == 1); // Byte offset 0xA80.
    CHECK(runner.raw_state().delay_words[1343] == 0);
    CHECK(runner.raw_state().delay_words[1349] == 0);
    CHECK(runner.shown_state().dots == shown_words(expected_raw));
    CHECK(runner.shown_state().dots.size() == dot_count);
    for (std::size_t index = dot_count; index < runner.raw_state().raw_words.size(); ++index) {
        CHECK(runner.raw_state().raw_words[index] == 0);
    }

    const auto at_capacity = runner.snapshot();
    const std::array<std::uint16_t, 1> overflow{1};
    CHECK(runner.append_dots(overflow) == Ep1StrictAl3Error::invalid_capacity);
    CHECK(runner.snapshot() == at_capacity);

    auto appended = make_runner(config, with_guards(make_dots(dot_count - 1U)));
    CHECK(appended.raw_state().raw_words.size() ==
          Ep1StrictAl3Runner::port_max_raw_storage_words - 1U);
    const std::array<std::uint16_t, 1> last_word{0x1234};
    CHECK(appended.append_dots(last_word) == Ep1StrictAl3Error::none);
    CHECK(appended.raw_state().raw_words.size() == Ep1StrictAl3Runner::port_max_raw_storage_words);
    expect_default_shown(appended.shown_state());
    const auto boundary_tick = appended.tick();
    CHECK(boundary_tick.error == Ep1StrictAl3Error::none);
    CHECK(boundary_tick.visited_groups == 193 && boundary_tick.visited_dots == dot_count);
    CHECK(appended.raw_state().raw_words[dot_count - 1U] == 0x1234);
    for (std::size_t index = dot_count; index < appended.raw_state().raw_words.size(); ++index) {
        CHECK(appended.raw_state().raw_words[index] == 0);
    }
    CHECK(appended.shown_state().dots.size() == dot_count);
}

TEST_CASE("Strict AL3 known 489 and 723 word shapes fit with exactly three guards") {
    for (const std::size_t raw_size : {std::size_t{489}, std::size_t{723}}) {
        auto config = make_config();
        config.raw_storage_capacity = Ep1StrictAl3Runner::port_max_raw_storage_words;
        const std::size_t dot_count = raw_size - 3U;
        const auto raw = with_guards(make_dots(dot_count));
        auto runner = make_runner(config, raw);
        CHECK(runner.raw_state().raw_words.size() == raw_size);
        expect_default_shown(runner.shown_state());
        const auto result = runner.tick();
        CHECK(result.error == Ep1StrictAl3Error::none && result.visited_dots == dot_count);
        CHECK(runner.shown_state().dots == shown_words(raw));
        CHECK(runner.shown_state().dots.size() == dot_count);
        for (std::size_t index = dot_count; index < raw_size; ++index) {
            CHECK(runner.raw_state().raw_words[index] == 0);
        }
    }
}

TEST_CASE("Strict AL3 append enforces exact capacity and refuses zero atomically") {
    auto config = make_config();
    config.raw_storage_capacity = 5;
    auto runner = make_runner(config, storage({10}));
    const std::array<std::uint16_t, 1> zero{0};
    const auto baseline = runner.snapshot();
    CHECK(runner.append_dots(zero) == Ep1StrictAl3Error::invalid_list);
    CHECK(runner.snapshot() == baseline);

    const std::array<std::uint16_t, 1> extra{20};
    CHECK(runner.append_dots(extra) == Ep1StrictAl3Error::none);
    CHECK(runner.raw_state().raw_words.size() == config.raw_storage_capacity);
    const auto at_capacity = runner.snapshot();
    const std::array<std::uint16_t, 1> overflow{30};
    CHECK(runner.append_dots(overflow) == Ep1StrictAl3Error::invalid_capacity);
    CHECK(runner.snapshot() == at_capacity);
}

TEST_CASE("Strict AL3 repeated snapshots renders and runtime reads are pure") {
    auto config = make_config();
    set_wave(config, 0, 3);
    auto runner = make_runner(config, storage({100, 1}));
    CHECK(runner.tick().error == Ep1StrictAl3Error::none);
    const auto before = runner.snapshot();
    const auto before_render = runner.render();
    const auto runtime = runner.runtime_config();
    const auto& const_runner = runner;
    for (int iteration = 0; iteration < 8; ++iteration) {
        CHECK(const_runner.snapshot() == before);
        CHECK(const_runner.render() == before_render);
        CHECK(const_runner.runtime_config() == runtime);
        CHECK(const_runner.raw_state().counter == 1);
        CHECK(const_runner.raw_state().step == 1);
        CHECK(const_runner.shown_state().render_frames == 1);
    }
}
