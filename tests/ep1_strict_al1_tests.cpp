#include "test_framework.h"

#include "game/ep1_strict_al1.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace {

using epic::game::Ep1StrictAl1Config;
using epic::game::Ep1StrictAl1Error;
using epic::game::Ep1StrictAl1EventKind;
using epic::game::Ep1StrictAl1Runner;
using epic::game::Ep1StrictAl1TickResult;

constexpr std::uint16_t dot(const std::uint16_t x, const std::uint16_t y) {
    return static_cast<std::uint16_t>(y * 320U + x);
}

std::vector<std::uint16_t> with_guards(std::vector<std::uint16_t> dots) {
    dots.insert(dots.end(), Ep1StrictAl1Runner::original_guard_word_count, 0U);
    return dots;
}

std::vector<std::uint16_t> storage(std::initializer_list<std::uint16_t> dots) {
    return with_guards(std::vector<std::uint16_t>(dots));
}

std::vector<std::uint16_t> make_dots(const std::size_t count) {
    std::vector<std::uint16_t> result;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        result.push_back(dot(static_cast<std::uint16_t>(7U + index % 250U),
                             static_cast<std::uint16_t>(7U + (index / 250U) % 180U)));
    }
    return result;
}

std::vector<std::uint16_t> shown_words(const std::vector<std::uint16_t>& raw) {
    std::vector<std::uint16_t> result;
    for (std::size_t index = 0; index < raw.size(); ++index) {
        if (index != 0U && raw[index] == 0U) {
            break;
        }
        if (raw[index] != 1U) {
            result.push_back(raw[index]);
        }
    }
    return result;
}

Ep1StrictAl1Config make_config() {
    Ep1StrictAl1Config config;
    config.raw_storage_capacity = 128;
    config.text_history_capacity = 4;
    config.velocity_table.assign(Ep1StrictAl1Runner::velocity_byte_count, 0);
    config.initial_scratch = 0x7d64;
    config.initial_counter = 1;
    config.initial_step = 0;
    config.initial_effect = 1;
    config.initial_fade = 0x3f;
    config.initial_dac_index = 0xff;
    config.initial_dac_grey = 0x3f;
    return config;
}

void set_velocity(Ep1StrictAl1Config& config, const std::size_t index, const std::int16_t value) {
    const std::uint16_t bits = std::bit_cast<std::uint16_t>(value);
    config.velocity_table.at(index * 2U) = static_cast<std::uint8_t>(bits & 0xffU);
    config.velocity_table.at(index * 2U + 1U) = static_cast<std::uint8_t>(bits >> 8U);
}

Ep1StrictAl1Runner make_runner(const Ep1StrictAl1Config& config,
                               const std::vector<std::uint16_t>& raw_words) {
    Ep1StrictAl1Runner runner;
    CHECK(runner.start(config, raw_words) == Ep1StrictAl1Error::none);
    return runner;
}

void advance_to(Ep1StrictAl1Runner& runner, const std::uint16_t target,
                const std::uint16_t rate = 11000) {
    while (runner.raw_state().counter < target) {
        const auto previous = runner.raw_state().counter;
        const auto result = runner.tick(rate);
        CHECK(result.error == Ep1StrictAl1Error::none);
        CHECK(runner.raw_state().counter == static_cast<std::uint16_t>(previous + 1U));
    }
    CHECK(runner.raw_state().counter == target);
}

void expect_start_error(Ep1StrictAl1Runner& runner, const Ep1StrictAl1Config& config,
                        const std::vector<std::uint16_t>& raw_words,
                        const Ep1StrictAl1Error expected) {
    const auto before = runner.snapshot();
    const auto runtime = runner.runtime_config();
    CHECK(runner.start(config, raw_words) == expected);
    CHECK(runner.snapshot() == before);
    CHECK(runner.runtime_config() == runtime);
}

void expect_default_shown(const epic::game::Ep1StrictAl1ShownState& shown) {
    CHECK(!shown.visible);
    CHECK(shown.counter == 0);
    CHECK(shown.dac_index == 0);
    CHECK(shown.grey == 0);
    CHECK(shown.dots.empty());
    CHECK(shown.text_history.empty());
}

void expect_trace(const Ep1StrictAl1TickResult& result,
                  std::initializer_list<Ep1StrictAl1EventKind> kinds) {
    CHECK(result.trace.size == kinds.size());
    std::size_t index = 0;
    for (const auto kind : kinds) {
        CHECK(result.trace.entries[index].kind == kind);
        ++index;
    }
}

} // namespace

TEST_CASE("Strict AL1 start updates raw state but first accepted tick plots counter two") {
    auto config = make_config();
    config.initial_scratch = 0x1234;
    config.initial_fade = 0x22;
    const auto raw = storage({dot(20, 20), 1, dot(30, 30)});
    const std::array<std::string, 1> text{"A"};
    Ep1StrictAl1Runner runner;
    CHECK(runner.start(config, raw, std::span<const std::string>(text)) ==
          Ep1StrictAl1Error::none);

    CHECK(runner.raw_state().raw_words == raw);
    CHECK(runner.raw_state().scratch == 0x1234);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.raw_state().fade == 0x22);
    CHECK(runner.raw_state().dac_index == 0xff);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.raw_state().running);
    expect_default_shown(runner.shown_state());
    CHECK(!runner.render().has_value());
    CHECK(runner.message_text_history().size() == 1);
    CHECK(runner.shown_state().text_history.empty());

    const auto first = runner.tick(11000);
    CHECK(first.error == Ep1StrictAl1Error::none);
    expect_trace(first, {Ep1StrictAl1EventKind::counter_increment,
                         Ep1StrictAl1EventKind::plot});
    CHECK(first.trace.entries[0].counter == 2);
    CHECK(first.trace.entries[1].counter == 2);
    CHECK(first.trace.entries[1].value == 2);
    CHECK(runner.raw_state().counter == 2);
    CHECK(runner.raw_state().fade == 0x22);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.shown_state().visible);
    CHECK(runner.shown_state().counter == 2);
    CHECK(runner.shown_state().dac_index == 0xff);
    CHECK(runner.shown_state().grey == 0x3f);
    const std::vector<std::uint16_t> expected_dots{dot(20, 20), dot(30, 30)};
    CHECK(runner.shown_state().dots == expected_dots);
    CHECK(runner.shown_state().text_history.size() == 1);
    CHECK(runner.shown_state().text_history[0] == "A");
    CHECK(*runner.render() == runner.shown_state());
}

TEST_CASE("Strict AL1 replacement and append between ticks preserve previous shown state") {
    auto config_a = make_config();
    config_a.initial_scratch = 0x1111;
    config_a.initial_fade = 0x22;
    const auto raw_a = storage({dot(20, 20)});
    const std::array<std::string, 1> text_a{"A"};
    Ep1StrictAl1Runner runner;
    CHECK(runner.start(config_a, raw_a, std::span<const std::string>(text_a)) ==
          Ep1StrictAl1Error::none);
    CHECK(runner.tick(11000).error == Ep1StrictAl1Error::none);
    const auto shown_a = runner.shown_state();
    CHECK(shown_a.counter == 2);

    auto config_b = config_a;
    config_b.initial_scratch = 0x2222;
    config_b.initial_fade = 0x11;
    set_velocity(config_b, 0, 7);
    const auto raw_b = storage({dot(40, 40)});
    const std::array<std::string, 1> text_b{"B"};
    CHECK(runner.start(config_b, raw_b, std::span<const std::string>(text_b)) ==
          Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.raw_state().scratch == 0x1111);
    CHECK(runner.raw_state().fade == 0x22);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.runtime_config().message_fade_baseline == 0x22);
    CHECK(runner.shown_state() == shown_a);
    CHECK(*runner.render() == shown_a);

    const std::array<std::uint16_t, 2> added{dot(50, 50), dot(60, 60)};
    const std::array<std::string, 1> added_text{"add"};
    CHECK(runner.append_dots(std::span<const std::uint16_t>(added),
                             std::span<const std::string>(added_text)) ==
          Ep1StrictAl1Error::none);
    const auto expected_b = storage({dot(40, 40), dot(50, 50), dot(60, 60)});
    CHECK(runner.raw_state().raw_words == expected_b);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.shown_state() == shown_a);
    CHECK(runner.message_text_history().size() == 2);

    const auto first_b = runner.tick(11000);
    CHECK(first_b.error == Ep1StrictAl1Error::none);
    CHECK(first_b.trace.entries[0].counter == 2);
    CHECK(runner.shown_state().counter == 2);
    CHECK(runner.shown_state().dots == shown_words(expected_b));
    CHECK(runner.shown_state().text_history.size() == 2);
    CHECK(runner.shown_state().text_history[0] == "B");
    CHECK(runner.shown_state().text_history[1] == "add");

    const auto shown_b = runner.shown_state();
    const std::array<std::uint16_t, 1> later{dot(70, 70)};
    const std::array<std::string, 1> later_text{"later"};
    CHECK(runner.append_dots(std::span<const std::uint16_t>(later),
                             std::span<const std::string>(later_text)) ==
          Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().counter == 2);
    CHECK(runner.shown_state() == shown_b);
    const auto next = runner.tick(11000);
    CHECK(next.error == Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().counter == 3);
    CHECK(runner.shown_state().counter == 3);
    CHECK(runner.shown_state().dots.size() == 4);
    CHECK(runner.shown_state().text_history.size() == 3);
}

TEST_CASE("Strict AL1 active replacement preserves scratch and fade until counter 200") {
    auto config_a = make_config();
    config_a.initial_scratch = 0x1111;
    config_a.initial_fade = 0x22;
    set_velocity(config_a, 0, 1);
    const auto raw_a = storage({dot(100, 100)});
    auto runner = make_runner(config_a, raw_a);
    advance_to(runner, 200);
    CHECK(runner.raw_state().fade == 61);
    const auto shown_a = runner.shown_state();
    CHECK(shown_a.counter == 200 && shown_a.grey == 62);

    auto config_b = make_config();
    config_b.initial_scratch = 0x2222;
    config_b.initial_fade = 0x11;
    set_velocity(config_b, 0, 5);
    const auto raw_b = storage({dot(120, 120)});
    CHECK(runner.start(config_b, raw_b) == Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.raw_state().scratch == 0x1111);
    CHECK(runner.raw_state().fade == 61);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.runtime_config().message_fade_baseline == 61);
    CHECK(runner.shown_state() == shown_a);
    CHECK(runner.raw_state().dac_grey == 0x3f && shown_a.grey == 62);
    CHECK(*runner.render() == shown_a);
    CHECK(runner.render()->grey == 62);

    advance_to(runner, 199);
    CHECK(runner.raw_state().fade == 61);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.shown_state().counter == 199);
    CHECK(runner.shown_state().grey == 0x3f);
    const auto at_200 = runner.tick(12000);
    CHECK(at_200.error == Ep1StrictAl1Error::none);
    CHECK(at_200.sound.has_value());
    CHECK(runner.raw_state().fade == 61);
    CHECK(runner.raw_state().dac_grey == 62);
    CHECK(runner.raw_state().scratch == 0x1111);
    CHECK(runner.raw_state().raw_words[0] == static_cast<std::uint16_t>(raw_b[0] + 5U));
    CHECK(runner.shown_state().grey == 62);
}

TEST_CASE("Strict AL1 post-expiry restart preserves fade zero and remains invisible until tick") {
    auto config_a = make_config();
    config_a.initial_scratch = 0x7d64;
    const auto raw_a = storage({dot(100, 100)});
    const std::array<std::string, 1> text_a{"A"};
    Ep1StrictAl1Runner runner;
    CHECK(runner.start(config_a, raw_a, std::span<const std::string>(text_a)) ==
          Ep1StrictAl1Error::none);
    advance_to(runner, 260);
    CHECK(runner.tick(11000).expired);
    const auto expired_snapshot = runner.snapshot();
    const auto expired_runtime = runner.runtime_config();
    const auto retained_raw = runner.raw_state().raw_words;
    CHECK(runner.raw_state().counter == 0);
    CHECK(runner.raw_state().fade == 0);
    CHECK(runner.raw_state().dac_grey == 1);
    expect_default_shown(runner.shown_state());

    const std::array<std::uint16_t, 1> appended{dot(20, 20)};
    CHECK(runner.append_dots(std::span<const std::uint16_t>(appended)) ==
          Ep1StrictAl1Error::inactive);
    CHECK(runner.snapshot() == expired_snapshot);
    CHECK(runner.runtime_config() == expired_runtime);

    auto config_b = make_config();
    config_b.initial_scratch = 0x1234;
    config_b.initial_fade = 0x22;
    const auto raw_b = storage({dot(120, 120)});
    const std::array<std::string, 1> text_b{"B"};
    CHECK(runner.start(config_b, raw_b, std::span<const std::string>(text_b)) ==
          Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().counter == 1);
    CHECK(runner.raw_state().running);
    CHECK(runner.raw_state().scratch == 0x7d64);
    CHECK(runner.raw_state().fade == 0);
    CHECK(runner.raw_state().dac_index == 0xff);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.raw_state().raw_words == raw_b);
    CHECK(runner.raw_state().raw_words.size() == retained_raw.size());
    expect_default_shown(runner.shown_state());
    CHECK(!runner.render().has_value());
    CHECK(runner.runtime_config().message_fade_baseline == 0);

    advance_to(runner, 199);
    CHECK(runner.raw_state().fade == 0);
    CHECK(runner.raw_state().dac_grey == 0x3f);
    CHECK(runner.shown_state().visible);
    CHECK(runner.shown_state().counter == 199);
    CHECK(runner.shown_state().grey == 0x3f);
    const auto at_200 = runner.tick(8000);
    CHECK(at_200.sound.has_value());
    CHECK(at_200.sound->full_ax == 0x700d);
    CHECK(at_200.sound->live_rate_hz == 8000);
    CHECK(runner.raw_state().fade == 61);
    CHECK(runner.raw_state().dac_grey == 62);
}

TEST_CASE("Strict AL1 only first successful start consumes initial scratch and fade") {
    const auto raw = storage({dot(100, 100)});
    auto config_a = make_config();
    config_a.initial_scratch = 0xaaaa;
    config_a.initial_fade = 0x11;
    Ep1StrictAl1Runner runner;
    runner.set_allocation_countdown_for_testing(0);
    CHECK(runner.start(config_a, raw) == Ep1StrictAl1Error::allocation_failure);
    CHECK(!runner.runtime_config().configured);
    CHECK(runner.raw_state().counter == 0);
    expect_default_shown(runner.shown_state());

    auto config_b = make_config();
    config_b.initial_scratch = 0xbbbb;
    config_b.initial_fade = 0x22;
    CHECK(runner.start(config_b, raw) == Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().scratch == 0xbbbb);
    CHECK(runner.raw_state().fade == 0x22);
}

TEST_CASE("Strict AL1 counters two through 199 have no movement fade DAC write or sound") {
    auto config = make_config();
    config.initial_fade = 0x25;
    set_velocity(config, 0, 9);
    const auto raw = storage({dot(100, 100)});
    auto runner = make_runner(config, raw);

    for (std::uint16_t expected = 2; expected <= 199; ++expected) {
        const auto result = runner.tick(expected % 2U == 0U ? 0 : 11000);
        CHECK(result.error == Ep1StrictAl1Error::none);
        CHECK(result.plotted && !result.expired && !result.sound.has_value());
        expect_trace(result, {Ep1StrictAl1EventKind::counter_increment,
                              Ep1StrictAl1EventKind::plot});
        CHECK(runner.raw_state().counter == expected);
        CHECK(runner.raw_state().raw_words == raw);
        CHECK(runner.raw_state().fade == 0x25);
        CHECK(runner.raw_state().dac_index == 0xff);
        CHECK(runner.raw_state().dac_grey == 0x3f);
        CHECK(runner.shown_state().counter == expected);
        CHECK(runner.shown_state().grey == 0x3f);
        CHECK(runner.shown_state().dots == shown_words(raw));
    }
}

TEST_CASE("Strict AL1 199 to 200 has ordered fade sound DAC movement and plot events") {
    auto config = make_config();
    set_velocity(config, 0, 1);
    const auto raw = storage({dot(100, 100)});
    auto runner = make_runner(config, raw);
    advance_to(runner, 199);

    const auto result = runner.tick(22050);
    CHECK(result.error == Ep1StrictAl1Error::none);
    CHECK(result.plotted && !result.expired);
    CHECK(result.sound.has_value());
    CHECK(result.sound->full_ax == 0x700d);
    CHECK(result.sound->live_rate_hz == 22050);
    CHECK(result.sound->sample == 0x0d && result.sound->pan == 7);
    expect_trace(result,
                 {Ep1StrictAl1EventKind::counter_increment,
                  Ep1StrictAl1EventKind::fade_initialize,
                  Ep1StrictAl1EventKind::sound,
                  Ep1StrictAl1EventKind::dac_write,
                  Ep1StrictAl1EventKind::fade_decrement,
                  Ep1StrictAl1EventKind::movement,
                  Ep1StrictAl1EventKind::plot});
    CHECK(result.trace.entries[0].value == 200);
    CHECK(result.trace.entries[1].value == 62);
    CHECK(result.trace.entries[2].value == 0x700d);
    CHECK(result.trace.entries[2].live_rate_hz == 22050);
    CHECK(result.trace.entries[3].value == 62);
    CHECK(result.trace.entries[4].value == 61);
    CHECK(result.trace.entries[5].value == 1);
    CHECK(result.trace.entries[6].value == 1);
    const auto expected = storage({static_cast<std::uint16_t>(raw[0] + 1U)});
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.raw_state().fade == 61);
    CHECK(runner.raw_state().dac_grey == 62);
    CHECK(runner.shown_state().counter == 200);
    CHECK(runner.shown_state().grey == 62);
    CHECK(runner.shown_state().dots == shown_words(expected));
}

TEST_CASE("Strict AL1 200 to 201 moves again without sound and preserves event order") {
    auto config = make_config();
    set_velocity(config, 0, 1);
    const auto raw = storage({dot(100, 100)});
    auto runner = make_runner(config, raw);
    advance_to(runner, 200);
    const auto at_201 = runner.tick(0);
    CHECK(at_201.error == Ep1StrictAl1Error::none);
    CHECK(!at_201.sound.has_value());
    expect_trace(at_201, {Ep1StrictAl1EventKind::counter_increment,
                          Ep1StrictAl1EventKind::dac_write,
                          Ep1StrictAl1EventKind::fade_decrement,
                          Ep1StrictAl1EventKind::movement,
                          Ep1StrictAl1EventKind::plot});
    CHECK(at_201.trace.entries[0].value == 201);
    CHECK(at_201.trace.entries[1].value == 61);
    CHECK(at_201.trace.entries[2].value == 60);
    CHECK(at_201.trace.entries[3].value == 1);
    const auto expected = storage({static_cast<std::uint16_t>(raw[0] + 2U)});
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.raw_state().fade == 60);
    CHECK(runner.raw_state().dac_grey == 61);
    CHECK(runner.shown_state().grey == 61);
}

TEST_CASE("Strict AL1 260 plots grey two and 261 moves then resets entire shown struct") {
    auto config = make_config();
    config.initial_scratch = 0x7d64;
    set_velocity(config, 0, 1);
    const auto raw = storage({dot(100, 100)});
    const std::array<std::string, 1> text{"history"};
    Ep1StrictAl1Runner runner;
    CHECK(runner.start(config, raw, std::span<const std::string>(text)) ==
          Ep1StrictAl1Error::none);
    advance_to(runner, 259);
    const auto word_before_260 = runner.raw_state().raw_words[0];
    const auto at_260 = runner.tick(11000);
    CHECK(at_260.error == Ep1StrictAl1Error::none && at_260.plotted);
    CHECK(runner.raw_state().counter == 260);
    CHECK(runner.raw_state().raw_words[0] == static_cast<std::uint16_t>(word_before_260 + 1U));
    CHECK(runner.raw_state().fade == 1 && runner.raw_state().dac_grey == 2);
    CHECK(runner.shown_state().visible && runner.shown_state().counter == 260);
    CHECK(runner.shown_state().grey == 2);
    CHECK(runner.shown_state().text_history.size() == 1);

    const auto word_before_261 = runner.raw_state().raw_words[0];
    const auto at_261 = runner.tick(0);
    CHECK(at_261.error == Ep1StrictAl1Error::none);
    CHECK(at_261.expired && !at_261.plotted && !at_261.sound.has_value());
    expect_trace(at_261, {Ep1StrictAl1EventKind::counter_increment,
                          Ep1StrictAl1EventKind::dac_write,
                          Ep1StrictAl1EventKind::fade_decrement,
                          Ep1StrictAl1EventKind::expiry_mark,
                          Ep1StrictAl1EventKind::movement,
                          Ep1StrictAl1EventKind::expiry});
    CHECK(at_261.trace.entries[0].value == 261);
    CHECK(at_261.trace.entries[1].value == 1);
    CHECK(at_261.trace.entries[2].value == 0);
    CHECK(at_261.trace.entries[3].value == 0xffff);
    CHECK(at_261.trace.entries[3].counter == 0xffff);
    CHECK(at_261.trace.entries[4].counter == 0xffff);
    CHECK(at_261.trace.entries[4].value == 1);
    CHECK(at_261.trace.entries[5].counter == 0);
    CHECK(runner.raw_state().counter == 0 && !runner.raw_state().running);
    CHECK(runner.raw_state().raw_words.size() == raw.size());
    CHECK(runner.raw_state().raw_words[0] == static_cast<std::uint16_t>(word_before_261 + 1U));
    for (std::size_t index = 1; index < raw.size(); ++index) {
        CHECK(runner.raw_state().raw_words[index] == 0);
    }
    CHECK(runner.raw_state().fade == 0);
    CHECK(runner.raw_state().dac_index == 0xff && runner.raw_state().dac_grey == 1);
    CHECK(runner.raw_state().scratch == 0x7d64);
    expect_default_shown(runner.shown_state());
    CHECK(runner.message_text_history().empty());
    CHECK(!runner.render().has_value());

    const auto expired = runner.snapshot();
    const auto inactive = runner.tick(11000);
    CHECK(inactive.error == Ep1StrictAl1Error::inactive);
    CHECK(inactive.trace.size == 0);
    CHECK(runner.snapshot() == expired);
}

TEST_CASE("Strict AL1 exact x and y survival and kill boundaries") {
    const auto config = make_config();
    const auto raw = storage({dot(7, 7), dot(313, 7), dot(7, 195), dot(313, 195),
                              dot(6, 7), dot(314, 7), dot(7, 6), dot(7, 196),
                              dot(313, 196), dot(314, 195), dot(6, 195)});
    auto runner = make_runner(config, raw);
    advance_to(runner, 200);
    auto expected = raw;
    for (std::size_t index = 4; index < 11; ++index) {
        expected[index] = 1;
    }
    CHECK(runner.raw_state().raw_words == expected);
    const std::vector<std::uint16_t> expected_shown{
        dot(7, 7), dot(313, 7), dot(7, 195), dot(313, 195)};
    CHECK(runner.shown_state().dots == expected_shown);
}

TEST_CASE("Strict AL1 uint16 wrap occurs before unsigned division") {
    auto config = make_config();
    set_velocity(config, 0, 2248);
    const auto raw = storage({0xffff});
    auto runner = make_runner(config, raw);
    advance_to(runner, 200);
    constexpr std::uint16_t expected_dot = dot(7, 7);
    const auto expected = storage({expected_dot});
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.shown_state().dots == shown_words(expected));
}

TEST_CASE("Strict AL1 signed little-endian velocities and dead words consume slots") {
    auto config = make_config();
    set_velocity(config, 0, -1);
    set_velocity(config, 1, 320);
    set_velocity(config, 2, 2);
    const auto raw = storage({dot(20, 20), 1, dot(30, 30)});
    auto runner = make_runner(config, raw);
    advance_to(runner, 200);
    const auto expected = storage({static_cast<std::uint16_t>(raw[0] - 1U), 1,
                                   static_cast<std::uint16_t>(raw[2] + 2U)});
    CHECK(runner.raw_state().raw_words == expected);
    CHECK(runner.shown_state().dots == shown_words(expected));
}

TEST_CASE("Strict AL1 original empty leading-zero and nonempty three-guard storage") {
    auto empty_config = make_config();
    const std::vector<std::uint16_t> empty{0, 0, 0};
    auto empty_runner = make_runner(empty_config, empty);
    const auto first = empty_runner.tick(11000);
    CHECK(first.error == Ep1StrictAl1Error::none);
    const std::vector<std::uint16_t> initial_shown{0};
    CHECK(empty_runner.shown_state().dots == initial_shown);
    advance_to(empty_runner, 200);
    const std::vector<std::uint16_t> moved_empty{1, 0, 0};
    CHECK(empty_runner.raw_state().raw_words == moved_empty);
    CHECK(empty_runner.shown_state().dots.empty());
    advance_to(empty_runner, 260);
    CHECK(empty_runner.tick(11000).expired);
    CHECK(empty_runner.raw_state().raw_words == moved_empty);

    auto leading_config = make_config();
    set_velocity(leading_config, 0, 2247);
    set_velocity(leading_config, 1, 1);
    const auto leading = storage({0, dot(20, 20)});
    auto leading_runner = make_runner(leading_config, leading);
    CHECK(leading_runner.tick(11000).error == Ep1StrictAl1Error::none);
    const std::vector<std::uint16_t> leading_shown{0, dot(20, 20)};
    CHECK(leading_runner.shown_state().dots == leading_shown);
    advance_to(leading_runner, 200);
    const auto leading_expected = storage(
        {dot(7, 7), static_cast<std::uint16_t>(leading[1] + 1U)});
    CHECK(leading_runner.raw_state().raw_words == leading_expected);
    CHECK(leading_runner.shown_state().dots == shown_words(leading_expected));
    for (std::size_t index = leading_expected.size() - 3; index < leading_expected.size(); ++index) {
        CHECK(leading_runner.raw_state().raw_words[index] == 0);
    }

    const auto config = make_config();
    const auto nonempty = storage({dot(30, 30)});
    auto nonempty_runner = make_runner(config, nonempty);
    CHECK(nonempty_runner.raw_state().raw_words == nonempty);
    CHECK(nonempty_runner.tick(11000).error == Ep1StrictAl1Error::none);
    CHECK(nonempty_runner.shown_state().dots == shown_words(nonempty));

    const std::vector<std::uint16_t> leading_zero_with_guards{0, 0, 0, 0};
    auto guard_runner = make_runner(config, leading_zero_with_guards);
    CHECK(guard_runner.raw_state().raw_words == leading_zero_with_guards);
}

TEST_CASE("Strict AL1 malformed storage and nonzero trailing data are refused atomically") {
    auto config = make_config();
    config.raw_storage_capacity = 16;
    const auto baseline = storage({dot(100, 100)});
    auto runner = make_runner(config, baseline);
    CHECK(runner.tick(11000).error == Ep1StrictAl1Error::none);

    const std::array<std::vector<std::uint16_t>, 12> invalid{{
        {},
        {0},
        {0, 0},
        {dot(100, 100)},
        {dot(100, 100), 0},
        {dot(100, 100), 0, 0},
        {dot(100, 100), 0, dot(20, 20), 0, 0, 0},
        {dot(100, 100), 0, 0, 0, dot(20, 20)},
        {dot(100, 100), 0, 0, 0, 0},
        {0, 0, dot(20, 20), 0, 0, 0},
        {dot(100, 100), dot(20, 20), dot(30, 30)},
        {0, dot(20, 20), dot(30, 30)},
    }};
    for (const auto& words : invalid) {
        expect_start_error(runner, config, words, Ep1StrictAl1Error::invalid_list);
    }
}

TEST_CASE("Strict AL1 velocity indices wrap and restart with retained guards") {
    auto config = make_config();
    set_velocity(config, 0, 1);
    set_velocity(config, 1, 2);
    set_velocity(config, 49, 49);
    auto raw = make_dots(52);
    raw = with_guards(std::move(raw));
    auto runner = make_runner(config, raw);
    advance_to(runner, 199);

    const auto delta = [](const std::size_t index) -> std::uint16_t {
        switch (index % 50U) {
            case 0: return 1;
            case 1: return 2;
            case 49: return 49;
            default: return 0;
        }
    };
    auto expected = raw;
    for (std::size_t index = 0; index < 52; ++index) {
        expected[index] = static_cast<std::uint16_t>(expected[index] + delta(index));
    }
    CHECK(runner.tick(11000).error == Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().raw_words == expected);
    for (std::size_t index = 0; index < 52; ++index) {
        expected[index] = static_cast<std::uint16_t>(expected[index] + delta(index));
    }
    CHECK(runner.tick(11000).error == Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().raw_words == expected);
    for (std::size_t index = 52; index < expected.size(); ++index) {
        CHECK(expected[index] == 0);
    }
}

TEST_CASE("Strict AL1 shared conservative capacity accepts 513 and exact 1350 with movement wrap") {
    static_assert(Ep1StrictAl1Runner::derived_shared_word_count == 0x546);
    static_assert(Ep1StrictAl1Runner::port_first_refused_raw_storage_words == 1351);
    static_assert(epic::game::Ep1StrictDmdCapacity::delay_only_max_raw_storage_words == 1353);
    static_assert(epic::game::Ep1StrictDmdCapacity::restore_limited_max_raw_storage_words == 1351);
    static_assert(Ep1StrictAl1Runner::port_max_raw_storage_words ==
                  epic::game::Ep1StrictDmdCapacity::port_max_raw_storage_words);
    static_assert(Ep1StrictAl1Runner::derived_shared_storage_address +
                      Ep1StrictAl1Runner::derived_shared_word_count * 2U ==
                  Ep1StrictAl1Runner::derived_shared_storage_end);
    static_assert(Ep1StrictAl1Runner::port_max_raw_storage_words == 1350);

    for (const std::size_t words : {std::size_t{513}, std::size_t{1350}}) {
        auto config = make_config();
        config.raw_storage_capacity = Ep1StrictAl1Runner::port_max_raw_storage_words;
        set_velocity(config, 0, 1);
        set_velocity(config, 1, 2);
        set_velocity(config, 49, 49);
        const std::size_t dot_count = words - Ep1StrictAl1Runner::original_guard_word_count;
        const auto raw = with_guards(make_dots(dot_count));
        auto runner = make_runner(config, raw);
        CHECK(runner.runtime_config().raw_storage_capacity == 1350);
        advance_to(runner, 199);
        const auto result = runner.tick(11000);
        CHECK(result.error == Ep1StrictAl1Error::none);
        CHECK(result.trace.entries[5].kind == Ep1StrictAl1EventKind::movement);
        CHECK(result.trace.entries[5].value == dot_count);

        const auto delta = [](const std::size_t index) -> std::uint16_t {
            switch (index % 50U) {
                case 0: return 1;
                case 1: return 2;
                case 49: return 49;
                default: return 0;
            }
        };
        auto expected = raw;
        for (std::size_t index = 0; index < dot_count; ++index) {
            expected[index] = static_cast<std::uint16_t>(expected[index] + delta(index));
        }
        CHECK(runner.raw_state().raw_words == expected);
        CHECK(runner.raw_state().raw_words.size() == words);
        CHECK(runner.shown_state().dots == shown_words(expected));
        CHECK(runner.shown_state().dots.size() == dot_count);
        for (std::size_t index = dot_count; index < words; ++index) {
            CHECK(runner.raw_state().raw_words[index] == 0);
        }
    }
}

TEST_CASE("Strict AL1 capacity and list 1351 are rejected atomically") {
    auto config = make_config();
    config.raw_storage_capacity = 1350;
    const auto baseline_raw = storage({dot(100, 100)});
    auto runner = make_runner(config, baseline_raw);
    CHECK(runner.tick(11000).error == Ep1StrictAl1Error::none);
    auto control = runner;
    const auto before = runner.snapshot();
    const auto runtime = runner.runtime_config();

    const auto too_large = with_guards(make_dots(1351 - 3));
    CHECK(runner.start(config, too_large) == Ep1StrictAl1Error::invalid_capacity);
    CHECK(runner.snapshot() == before);
    CHECK(runner.runtime_config() == runtime);
    auto bad_config = config;
    bad_config.raw_storage_capacity = 1351;
    expect_start_error(runner, bad_config, baseline_raw, Ep1StrictAl1Error::invalid_capacity);
    bad_config = config;
    bad_config.raw_storage_capacity = 2;
    expect_start_error(runner, bad_config, baseline_raw, Ep1StrictAl1Error::invalid_capacity);

    const auto left = runner.tick(11000);
    const auto right = control.tick(11000);
    CHECK(left == right);
    CHECK(runner.snapshot() == control.snapshot());
    CHECK(runner.runtime_config() == control.runtime_config());
}

TEST_CASE("Strict AL1 shared boundary append accepts 1350 and refuses 1351 atomically") {
    auto config = make_config();
    config.raw_storage_capacity = Ep1StrictAl1Runner::port_max_raw_storage_words;
    const std::size_t initial_dots =
        Ep1StrictAl1Runner::port_max_raw_storage_words - Ep1StrictAl1Runner::original_guard_word_count - 1U;
    auto runner = make_runner(config, with_guards(make_dots(initial_dots)));
    CHECK(runner.raw_state().raw_words.size() ==
          Ep1StrictAl1Runner::port_max_raw_storage_words - 1U);
    const std::array<std::uint16_t, 1> last{dot(20, 20)};
    CHECK(runner.append_dots(last) == Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().raw_words.size() == Ep1StrictAl1Runner::port_max_raw_storage_words);
    const auto at_capacity = runner.snapshot();
    const auto runtime = runner.runtime_config();
    CHECK(runner.append_dots(last) == Ep1StrictAl1Error::invalid_capacity);
    CHECK(runner.snapshot() == at_capacity);
    CHECK(runner.runtime_config() == runtime);
}

TEST_CASE("Strict AL1 shape-sized 720 and 486 dot storage includes exactly three guards") {
    for (const std::size_t dot_count : {std::size_t{720}, std::size_t{486}}) {
        auto config = make_config();
        config.raw_storage_capacity = 1350;
        const auto raw = with_guards(make_dots(dot_count));
        auto runner = make_runner(config, raw);
        CHECK(runner.raw_state().raw_words.size() == dot_count + 3);
        expect_default_shown(runner.shown_state());
        const auto first = runner.tick(11000);
        CHECK(first.error == Ep1StrictAl1Error::none);
        CHECK(runner.shown_state().dots.size() == dot_count);
        CHECK(runner.shown_state().dots == shown_words(raw));
        for (std::size_t index = dot_count; index < raw.size(); ++index) {
            CHECK(runner.raw_state().raw_words[index] == 0);
        }
    }
}

TEST_CASE("Strict AL1 all dead dots do not accelerate counter fade or expiry") {
    const auto config = make_config();
    const auto dead_raw = storage({dot(6, 6)});
    const auto live_raw = storage({dot(7, 7)});
    auto dead = make_runner(config, dead_raw);
    auto live = make_runner(config, live_raw);
    advance_to(dead, 199);
    advance_to(live, 199);
    for (std::uint16_t expected = 200; expected <= 260; ++expected) {
        const auto dead_result = dead.tick(11000);
        const auto live_result = live.tick(11000);
        CHECK(dead_result.error == live_result.error);
        CHECK(dead_result.plotted == live_result.plotted);
        CHECK(dead_result.expired == live_result.expired);
        CHECK(dead_result.sound == live_result.sound);
        CHECK(dead.raw_state().counter == expected);
        CHECK(dead.raw_state().counter == live.raw_state().counter);
        CHECK(dead.raw_state().fade == live.raw_state().fade);
        CHECK(dead.raw_state().dac_grey == live.raw_state().dac_grey);
        CHECK(dead.shown_state().counter == live.shown_state().counter);
        CHECK(dead.shown_state().grey == live.shown_state().grey);
        if (expected == 200U) {
            CHECK(dead.raw_state().raw_words[0] == 1);
            CHECK(dead.shown_state().dots.empty() && dead.shown_state().visible);
        }
    }
    CHECK(dead.tick(11000).expired);
    CHECK(live.tick(11000).expired);
    CHECK(dead.raw_state().counter == 0 && live.raw_state().counter == 0);
}

TEST_CASE("Strict AL1 repeated snapshots renders and runtime reads are pure") {
    auto config = make_config();
    set_velocity(config, 0, 3);
    const auto raw = storage({dot(100, 100), 1});
    const std::array<std::string, 1> text{"pure"};
    Ep1StrictAl1Runner runner;
    CHECK(runner.start(config, raw, std::span<const std::string>(text)) ==
          Ep1StrictAl1Error::none);
    advance_to(runner, 200);
    const auto before = runner.snapshot();
    const auto before_render = runner.render();
    const auto runtime = runner.runtime_config();
    const auto& const_runner = runner;
    for (int iteration = 0; iteration < 8; ++iteration) {
        CHECK(const_runner.snapshot() == before);
        CHECK(const_runner.render() == before_render);
        CHECK(const_runner.runtime_config() == runtime);
        CHECK(const_runner.raw_state().counter == 200);
        CHECK(const_runner.raw_state().fade == 61);
        CHECK(const_runner.shown_state().grey == 62);
    }
}

TEST_CASE("Strict AL1 invalid config counter step table capacity and start DAC fail atomically") {
    const auto base = make_config();
    const auto raw = storage({dot(100, 100)});
    auto runner = make_runner(base, raw);
    CHECK(runner.tick(11000).error == Ep1StrictAl1Error::none);
    const auto expect_mutation = [&](const auto& mutation, const Ep1StrictAl1Error expected) {
        auto config = base;
        mutation(config);
        expect_start_error(runner, config, raw, expected);
    };
    expect_mutation([](Ep1StrictAl1Config& config) { config.raw_storage_capacity = 0; },
                    Ep1StrictAl1Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl1Config& config) { config.raw_storage_capacity = 2; },
                    Ep1StrictAl1Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl1Config& config) { config.raw_storage_capacity = 1351; },
                    Ep1StrictAl1Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl1Config& config) { config.text_history_capacity = 17; },
                    Ep1StrictAl1Error::invalid_capacity);
    expect_mutation([](Ep1StrictAl1Config& config) { config.velocity_table.resize(99); },
                    Ep1StrictAl1Error::invalid_table);
    expect_mutation([](Ep1StrictAl1Config& config) { config.velocity_table.resize(101); },
                    Ep1StrictAl1Error::invalid_table);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_counter = 0; },
                    Ep1StrictAl1Error::invalid_counter);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_counter = 2; },
                    Ep1StrictAl1Error::invalid_counter);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_counter = 0xffff; },
                    Ep1StrictAl1Error::invalid_counter);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_step = 1; },
                    Ep1StrictAl1Error::invalid_step);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_effect = 0; },
                    Ep1StrictAl1Error::invalid_effect);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_effect = 2; },
                    Ep1StrictAl1Error::invalid_effect);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_fade = 0x40; },
                    Ep1StrictAl1Error::invalid_config);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_dac_index = 0; },
                    Ep1StrictAl1Error::invalid_config);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_dac_grey = 0x11; },
                    Ep1StrictAl1Error::invalid_config);
    expect_mutation([](Ep1StrictAl1Config& config) { config.initial_dac_grey = 0x40; },
                    Ep1StrictAl1Error::invalid_config);

    Ep1StrictAl1Runner default_runner;
    expect_start_error(default_runner, Ep1StrictAl1Config{}, raw,
                       Ep1StrictAl1Error::invalid_capacity);
}

TEST_CASE("Strict AL1 zero live rate at 200 fails closed and permits valid retry") {
    const auto config = make_config();
    const auto raw = storage({dot(100, 100)});
    auto runner = make_runner(config, raw);
    advance_to(runner, 199);
    const auto before = runner.snapshot();
    const auto runtime = runner.runtime_config();
    const auto refused = runner.tick(0);
    CHECK(refused.error == Ep1StrictAl1Error::invalid_rate);
    CHECK(refused.trace.size == 0 && !refused.sound.has_value());
    CHECK(runner.snapshot() == before);
    CHECK(runner.runtime_config() == runtime);
    const auto accepted = runner.tick(12000);
    CHECK(accepted.error == Ep1StrictAl1Error::none);
    CHECK(accepted.sound.has_value() && accepted.sound->live_rate_hz == 12000);
    CHECK(accepted.sound->full_ax == 0x700d);
}

TEST_CASE("Strict AL1 start allocation failures preserve private state and subsequent behavior") {
    auto config_a = make_config();
    set_velocity(config_a, 0, 1);
    const auto raw_a = with_guards(make_dots(52));
    const std::array<std::string, 1> text_a{"A"};
    Ep1StrictAl1Runner initial;
    CHECK(initial.start(config_a, raw_a, std::span<const std::string>(text_a)) ==
          Ep1StrictAl1Error::none);
    advance_to(initial, 4);
    const auto baseline = initial;

    auto config_b = make_config();
    config_b.raw_storage_capacity = 4;
    config_b.initial_scratch = 0x2222;
    config_b.initial_fade = 0x11;
    for (std::size_t index = 0; index < 50; ++index) {
        set_velocity(config_b, index, static_cast<std::int16_t>(index + 1U));
    }
    const auto raw_b = storage({dot(120, 120)});
    const std::array<std::string, 1> text_b{"B"};

    for (std::size_t point = 0; point < Ep1StrictAl1Runner::start_allocation_checkpoints;
         ++point) {
        auto injected = baseline;
        auto control = baseline;
        injected.set_allocation_countdown_for_testing(point);
        CHECK(injected.start(config_b, raw_b, std::span<const std::string>(text_b)) ==
              Ep1StrictAl1Error::allocation_failure);
        CHECK(injected.snapshot() == baseline.snapshot());
        CHECK(injected.runtime_config() == baseline.runtime_config());
        CHECK(injected.shown_state() == baseline.shown_state());
        for (std::uint16_t expected = 5; expected <= 200; ++expected) {
            const auto left = injected.tick(11000);
            const auto right = control.tick(11000);
            CHECK(left == right);
            CHECK(injected.snapshot() == control.snapshot());
            CHECK(injected.runtime_config() == control.runtime_config());
        }
    }
}

TEST_CASE("Strict AL1 tick allocation failures at 200 are atomic and retry matches control") {
    const auto config = make_config();
    const auto raw = with_guards(make_dots(2));
    auto initial = make_runner(config, raw);
    advance_to(initial, 199);
    const auto baseline = initial;
    auto control = baseline;
    const auto expected = control.tick(12000);
    CHECK(expected.error == Ep1StrictAl1Error::none);

    for (std::size_t point = 0; point < Ep1StrictAl1Runner::tick_allocation_checkpoints;
         ++point) {
        auto injected = baseline;
        injected.set_allocation_countdown_for_testing(point);
        const auto failed = injected.tick(12000);
        CHECK(failed.error == Ep1StrictAl1Error::allocation_failure);
        CHECK(failed.trace.size == 0 && !failed.sound.has_value());
        CHECK(injected.snapshot() == baseline.snapshot());
        CHECK(injected.runtime_config() == baseline.runtime_config());
        const auto retry = injected.tick(12000);
        CHECK(retry == expected);
        CHECK(injected.snapshot() == control.snapshot());
        CHECK(injected.runtime_config() == control.runtime_config());
    }
}

TEST_CASE("Strict AL1 expiry allocation failure is atomic and retry matches control") {
    const auto config = make_config();
    const auto raw = with_guards(make_dots(2));
    auto initial = make_runner(config, raw);
    advance_to(initial, 260);
    const auto baseline = initial;
    auto control = baseline;
    const auto expected = control.tick(11000);
    CHECK(expected.error == Ep1StrictAl1Error::none && expected.expired);

    auto injected = baseline;
    injected.set_allocation_countdown_for_testing(0);
    const auto failed = injected.tick(11000);
    CHECK(failed.error == Ep1StrictAl1Error::allocation_failure);
    CHECK(failed.trace.size == 0 && !failed.sound.has_value());
    CHECK(!failed.plotted && !failed.expired);
    CHECK(injected.snapshot() == baseline.snapshot());
    CHECK(injected.runtime_config() == baseline.runtime_config());
    CHECK(injected.raw_state().counter == 260);
    CHECK(injected.shown_state().visible && injected.shown_state().grey == 2);

    const auto retry = injected.tick(11000);
    CHECK(retry == expected);
    CHECK(injected.snapshot() == control.snapshot());
    CHECK(injected.runtime_config() == control.runtime_config());
    expect_default_shown(injected.shown_state());
}

TEST_CASE("Strict AL1 append rejects sentinel words and enforces exact capacity") {
    auto config = make_config();
    config.raw_storage_capacity = 5;
    auto runner = make_runner(config, storage({dot(100, 100)}));
    const auto baseline = runner.snapshot();
    const std::array<std::uint16_t, 1> zero{0};
    const std::array<std::uint16_t, 1> dead{1};
    CHECK(runner.append_dots(std::span<const std::uint16_t>(zero)) ==
          Ep1StrictAl1Error::invalid_list);
    CHECK(runner.snapshot() == baseline);
    CHECK(runner.append_dots(std::span<const std::uint16_t>(dead)) ==
          Ep1StrictAl1Error::invalid_list);
    CHECK(runner.snapshot() == baseline);

    const std::array<std::uint16_t, 1> extra{dot(20, 20)};
    CHECK(runner.append_dots(std::span<const std::uint16_t>(extra)) ==
          Ep1StrictAl1Error::none);
    CHECK(runner.raw_state().raw_words.size() == config.raw_storage_capacity);
    const auto at_capacity = runner.snapshot();
    CHECK(runner.append_dots(std::span<const std::uint16_t>(extra)) ==
          Ep1StrictAl1Error::invalid_capacity);
    CHECK(runner.snapshot() == at_capacity);
}

TEST_CASE("Strict AL1 append allocation failures are atomic and retry matches control") {
    auto config = make_config();
    const auto raw = storage({dot(100, 100)});
    const std::array<std::string, 1> text_a{"A"};
    Ep1StrictAl1Runner initial;
    CHECK(initial.start(config, raw, std::span<const std::string>(text_a)) ==
          Ep1StrictAl1Error::none);
    CHECK(initial.tick(11000).error == Ep1StrictAl1Error::none);
    const auto baseline = initial;
    const std::array<std::uint16_t, 2> added{dot(20, 20), dot(30, 30)};
    const std::array<std::string, 1> added_text{"add"};

    auto control = baseline;
    CHECK(control.append_dots(std::span<const std::uint16_t>(added),
                              std::span<const std::string>(added_text)) ==
          Ep1StrictAl1Error::none);
    const auto appended_snapshot = control.snapshot();
    const auto expected_tick = control.tick(11000);

    for (std::size_t point = 0; point < Ep1StrictAl1Runner::append_allocation_checkpoints;
         ++point) {
        auto injected = baseline;
        injected.set_allocation_countdown_for_testing(point);
        CHECK(injected.append_dots(std::span<const std::uint16_t>(added),
                                   std::span<const std::string>(added_text)) ==
              Ep1StrictAl1Error::allocation_failure);
        CHECK(injected.snapshot() == baseline.snapshot());
        CHECK(injected.runtime_config() == baseline.runtime_config());
        CHECK(injected.shown_state() == baseline.shown_state());
        CHECK(injected.append_dots(std::span<const std::uint16_t>(added),
                                   std::span<const std::string>(added_text)) ==
              Ep1StrictAl1Error::none);
        CHECK(injected.snapshot() == appended_snapshot);
        const auto actual_tick = injected.tick(11000);
        CHECK(actual_tick == expected_tick);
        CHECK(injected.snapshot() == control.snapshot());
        CHECK(injected.runtime_config() == control.runtime_config());
    }
}
