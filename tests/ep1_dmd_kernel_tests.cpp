#include "ep1_dmd_kernel_oracle.h"
#include "test_framework.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

using epic::game::Ep1DmdKernel;
using epic::game::Ep1DmdKernelData;
using epic::game::Ep1DmdRefusal;
using epic::test::compare_dmd_message;
using epic::test::dmd_text;
using epic::test::DmdAppend;

// Synthetic tables and glyphs, unrelated to EP1's. Fixed xorshift seed.
Ep1DmdKernelData make_data(std::uint32_t seed = 0x1234567U) {
    const auto next = [&seed]() {
        seed ^= seed << 13U;
        seed ^= seed >> 17U;
        seed ^= seed << 5U;
        return seed;
    };
    Ep1DmdKernelData data;
    for (auto& value : data.velocity) {
        value = static_cast<std::int16_t>(static_cast<int>(next() % 7U) - 3 +
                                          320 * (static_cast<int>(next() % 5U) - 2));
    }
    for (auto& value : data.wave) {
        value = static_cast<std::int16_t>(static_cast<int>(next() % 5U) - 2 +
                                          320 * (static_cast<int>(next() % 3U) - 1));
    }
    for (auto& value : data.shake) {
        value = static_cast<std::int16_t>(static_cast<int>(next() % 9U) - 4 +
                                          320 * (static_cast<int>(next() % 3U) - 1));
    }
    for (auto& value : data.sway) {
        value = static_cast<std::int16_t>(static_cast<int>(next() % 3U) - 1 +
                                          320 * (static_cast<int>(next() % 3U) - 1));
    }
    for (auto& value : data.font8) {
        value = static_cast<std::uint8_t>(next());
    }
    for (auto& value : data.font5) {
        value = static_cast<std::uint8_t>(next());
    }
    std::fill_n(data.font8.begin(), 8, std::uint8_t{0}); // Space.
    std::fill_n(data.font5.begin(), 5, std::uint8_t{0});
    data.initial_scratch = 0x7d64;
    data.initial_fade = 5;
    return data;
}

// Exactly `dots` set cells in the 7x7 font8 glyph of `character`.
void set_glyph(Ep1DmdKernelData& data, const char character, unsigned dots) {
    for (std::size_t row = 0; row < 8; ++row) {
        std::uint8_t bits = 0;
        for (unsigned column = 0; column < 7 && row < 7 && dots != 0; ++column, --dots) {
            bits = static_cast<std::uint8_t>(bits | (0x80U >> column));
        }
        data.font8[static_cast<std::size_t>(character - ' ') * 8U + row] = bits;
    }
}

struct Observed {
    std::vector<std::uint16_t> raw;
    std::uint16_t counter, step, scratch;
    std::uint8_t effect, fade;
    epic::game::Ep1DmdShown shown;
    bool operator==(const Observed&) const = default;
};

Observed observe(const Ep1DmdKernel& kernel) {
    return {{kernel.raw_words().begin(), kernel.raw_words().end()}, kernel.counter(), kernel.step(),
            kernel.scratch(), kernel.effect(), kernel.fade(), kernel.shown()};
}

} // namespace

TEST_CASE("S4c kernel AL=1 matches the strict runner through expiry") {
    for (const std::uint32_t seed : {1U, 77U, 0xdeadbeefU}) {
        const auto data = make_data(seed);
        Ep1DmdKernel kernel(data);
        const std::vector<DmdAppend> appends{
            {0, dmd_text("second"), Ep1DmdKernel::append_font5_routine, 0x11c0},
            {57, dmd_text(" 123"), Ep1DmdKernel::append_font8_routine, 0x1e28},
            {230, dmd_text("late"), Ep1DmdKernel::append_font5_routine, 0x2f28}};
        CHECK(compare_dmd_message(kernel, data, dmd_text("Level 1: TEST"), 0x0001, 0x0f00, appends, 400) == 260);
        // A second message inherits the wrapped fade left by the first one.
        CHECK(kernel.fade() == 0);
        CHECK(compare_dmd_message(kernel, data, dmd_text("FONT8"), 0x0101, 0x0280, {}, 400) == 260);
    }
}

TEST_CASE("S4c kernel AL=3 matches the strict runner and never expires") {
    for (const std::uint32_t seed : {2U, 99U, 0xcafef00dU}) {
        const auto data = make_data(seed);
        Ep1DmdKernel kernel(data);
        const std::vector<DmdAppend> appends{
            {41, dmd_text("more"), Ep1DmdKernel::append_font8_routine, 0x2f28}};
        CHECK(compare_dmd_message(kernel, data, dmd_text("DOUBLE"), 0x0103, 0x3e80, appends, 300) == 300);
        CHECK(kernel.running());
        // Replacement clears delay and step but keeps the accumulated scratch.
        CHECK(compare_dmd_message(kernel, data, dmd_text("AGAIN"), 0x0003, 0x3e80, {}, 80) == 80);
    }
}

TEST_CASE("S4c kernel AL=9 matches the legacy animation including appends") {
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    const std::vector<DmdAppend> appends{
        {3, dmd_text("early"), Ep1DmdKernel::append_font5_routine, 0x11c0},
        {120, dmd_text("moving"), Ep1DmdKernel::append_font8_routine, 0x1e28}};
    CHECK(compare_dmd_message(kernel, data, dmd_text("KICKER"), 0x0009, 0x0140, appends, 400) == 180);
}

TEST_CASE("S4d kernel AL=8 matches its closed form including appends and column wrap") {
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    const std::vector<DmdAppend> appends{
        {3, dmd_text("early"), Ep1DmdKernel::append_font5_routine, 0x11c0},
        {110, dmd_text("moving"), Ep1DmdKernel::append_font8_routine, 0x1e28}};
    CHECK(compare_dmd_message(kernel, data, dmd_text("SHOOT"), 0x0008, 0x0f00, appends, 400) == 180);
    // Uncentred text covers columns 0..5: 4 and 5 die at once, 0..3 wrap.
    for (std::uint16_t column = 0; column < 6; ++column) {
        CHECK(compare_dmd_message(kernel, data, dmd_text("EDGE"), 0x0408,
                                  static_cast<std::uint16_t>(320 * 20 + column), {}, 400) == 180);
    }
}

TEST_CASE("S5b kernel AL=11 matches its closed form up to the first row") {
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    const std::vector<DmdAppend> appends{
        {3, dmd_text("early"), Ep1DmdKernel::append_font5_routine, 0x11de},
        {130, dmd_text("moving"), Ep1DmdKernel::append_font8_routine, 0x1e28}};
    CHECK(compare_dmd_message(kernel, data, dmd_text("RAMP"), 0x000b, 0x0280, appends, 400) == 150);
    // Rows 2..34 die at different frames; columns never matter.
    for (std::uint16_t row = 2; row < 35; row += 4) {
        CHECK(compare_dmd_message(kernel, data, dmd_text("EDGE"), 0x040b,
                                  static_cast<std::uint16_t>(320 * row + 1), {}, 400) == 150);
    }
}

TEST_CASE("S6a kernel AL=5 matches its closed form, fade and table restart included") {
    for (const std::uint32_t seed : {5U, 77U, 0xfeedbeefU}) {
        const auto data = make_data(seed);
        Ep1DmdKernel kernel(data);
        const std::vector<DmdAppend> appends{
            {25, dmd_text("ok"), Ep1DmdKernel::append_font5_routine, 0x9148},
            {200, dmd_text("late"), Ep1DmdKernel::append_font5_routine, 0xb148}};
        CHECK(compare_dmd_message(kernel, data, dmd_text("GAME OVER"), 0x0105, 0x7080, {}, 500) == 410);
        CHECK(compare_dmd_message(kernel, data, dmd_text("EDGE"), 0x0405, 320 * 90 + 8, appends, 500) == 410);
    }
}

TEST_CASE("S5c kernel AL=2, 6, 0 and 100 match their closed forms") {
    for (const std::uint32_t seed : {3U, 41U, 0xfeedbeefU}) {
        const auto data = make_data(seed);
        Ep1DmdKernel kernel(data);
        const std::vector<DmdAppend> appends{
            {40, dmd_text("ok"), Ep1DmdKernel::append_font5_routine, 0x5f48},
            {300, dmd_text("late"), Ep1DmdKernel::append_font8_routine, 0x9148}};
        CHECK(compare_dmd_message(kernel, data, dmd_text("TILT"), 0x0102, 0xc800, appends, 900) == 800);
        CHECK(compare_dmd_message(kernel, data, dmd_text("EDGE"), 0x0402, 320 * 90 + 6, {}, 900) == 800);
        CHECK(compare_dmd_message(kernel, data, dmd_text("BEGIN"), 0x0006, 0xc800, appends, 400) == 261);
        CHECK(compare_dmd_message(kernel, data, dmd_text("BONUS"), 0x0064, 0x2584, appends, 400) == 400);
        CHECK(compare_dmd_message(kernel, data, dmd_text("NONE"), 0x0100, 0x7080, {}, 300) == 300);
    }
    // cs:04C1 moves a live counter; cs:0C19 rewrites the grey a running text is shown with.
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    kernel.set_counter(50);
    CHECK(!kernel.running());
    CHECK(kernel.start(dmd_text("GO"), 0x0006, 0xc800) == Ep1DmdRefusal::none);
    kernel.set_counter(50);
    kernel.set_grey(41);
    CHECK(kernel.frames_remaining() == 212 && kernel.tick().plotted && kernel.shown().grey == 41);
    unsigned ticks = 1;
    while (kernel.tick().plotted) {
        ++ticks;
    }
    CHECK(ticks == 211);
}

TEST_CASE("S12 kernel AL=7 moves groups of four and AL=10 throws the dots up") {
    const auto data = make_data();
    Ep1DmdKernel wave(data);
    CHECK(wave.start(dmd_text("WAVE"), 0x0007, 0x3e80) == Ep1DmdRefusal::none);
    const std::vector<std::uint16_t> before(wave.raw_words().begin(), wave.raw_words().end());
    constexpr std::size_t frames = 90;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        CHECK(wave.tick().plotted);
    }
    CHECK(wave.counter() == 1);
    for (std::size_t dot = 0; dot + Ep1DmdKernel::guard_words < before.size(); ++dot) {
        // Group n has seen the first frames - n displacements.
        const std::size_t group = dot / 4U;
        std::uint16_t expected = before[dot];
        for (std::size_t frame = group + 1U; frame < frames; ++frame) {
            const std::size_t step = (frame - group - 1U) % data.wave.size();
            // The step restarts one frame early, so the first entry stands in for the last.
            expected = static_cast<std::uint16_t>(expected + data.wave[step + 1U == data.wave.size() ? 0U : step]);
        }
        CHECK(wave.raw_words()[dot] == expected);
    }

    Ep1DmdKernel fountain(data);
    CHECK(fountain.start(dmd_text("UP"), 0x000a, 0x7d00) == Ep1DmdRefusal::none);
    const std::vector<std::uint16_t> still(fountain.raw_words().begin(), fountain.raw_words().end());
    for (unsigned frame = 0; frame < 148; ++frame) {
        CHECK(fountain.tick().plotted);
    }
    CHECK(std::equal(still.begin(), still.end(), fountain.raw_words().begin()));
    CHECK(fountain.shown().grey == 0x3f);
    for (unsigned frame = 0; frame < 5; ++frame) {
        CHECK(fountain.tick().plotted); // Counters 150 to 154; the weight starts at 152.
    }
    CHECK(fountain.shown().grey == 0x3f - 4);
    for (std::size_t dot = 0; dot + Ep1DmdKernel::guard_words < still.size(); ++dot) {
        const int speed = data.velocity[dot % 25U];
        const auto moved = static_cast<std::uint16_t>(still[dot] - 5 * (speed < 0 ? -speed : speed) + 3 * 320);
        CHECK(fountain.raw_words()[dot] == moved);
    }
    unsigned rest = 0;
    while (fountain.running()) {
        static_cast<void>(fountain.tick());
        ++rest;
    }
    CHECK(rest == 212 - 154);
}

TEST_CASE("S14 kernel timings start, end and sound the effects of each table") {
    auto data = make_data();
    data.timing = {100, 0, 150, 0}; // EP5.
    // Ticks until expiry, and any sound on the way.
    const auto run = [](const Ep1DmdKernelData& table, const std::uint16_t ax) {
        Ep1DmdKernel kernel(table);
        CHECK(kernel.start(dmd_text("AB"), ax, 0x3e80) == Ep1DmdRefusal::none);
        std::pair<std::int32_t, unsigned> seen{0, 0};
        const auto remaining = kernel.frames_remaining();
        for (; kernel.running() && seen.first < 1000; ++seen.first) {
            seen.second += kernel.tick().sound_ax.value_or(0);
        }
        CHECK(seen.first == remaining);
        return seen;
    };
    CHECK(run(data, 0x0001) == std::pair(160, 0U));
    CHECK(run(data, 0x0006) == std::pair(211, 0U));
    CHECK(run(data, 0x0009) == std::pair(180, 0U));
    CHECK(run(data, 0x000b) == std::pair(150, 0U));
    data.timing = {200, 0x700b, 200, 0}; // EP3.
    CHECK(run(data, 0x0001) == std::pair(260, 0x700bU));
    CHECK(run(data, 0x0008) == std::pair(180, 0U));
    data.timing = {};
    CHECK(run(data, 0x0001) == std::pair(260, 0x700dU));
    CHECK(run(data, 0x0006) == std::pair(261, 0U));
    CHECK(run(data, 0x0008) == std::pair(180, 0x000eU));
}

TEST_CASE("S4c one kernel carries shared state across effect changes") {
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    CHECK(compare_dmd_message(kernel, data, dmd_text("ONE"), 0x0001, 0x0f00, {}, 215) == 215);
    const auto shown = kernel.shown();
    CHECK(shown.grey < 0x3f);
    CHECK(compare_dmd_message(kernel, data, dmd_text("THREE"), 0x0103, 0x3e80, {}, 50) == 50);
    CHECK(compare_dmd_message(kernel, data, dmd_text("NINE"), 0x0009, 0x0140, {}, 400) == 180);
    CHECK(compare_dmd_message(kernel, data, dmd_text("ONE"), 0x0401, 0x0f08, {}, 400) == 260);
}

TEST_CASE("S4c blank text keeps the original empty-list behaviour") {
    const auto data = make_data();
    for (const std::uint16_t ax : {std::uint16_t{0x0001}, std::uint16_t{0x0003}}) {
        Ep1DmdKernel kernel(data);
        CHECK(compare_dmd_message(kernel, data, dmd_text("  "), ax, 0x0f00, {}, 230) == 230);
    }
}

TEST_CASE("S4c kernel refusals are explicit and atomic") {
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    CHECK(kernel.append(dmd_text("A"), Ep1DmdKernel::append_font5_routine, 0x1000) == Ep1DmdRefusal::inactive);
    CHECK(kernel.start(dmd_text("BASE"), 0x0001, 0x0f00) == Ep1DmdRefusal::none);
    CHECK(kernel.tick().plotted);
    const auto before = observe(kernel);
    for (const unsigned effect : {4U, 12U, 99U, 101U, 255U}) {
        CHECK(kernel.start(dmd_text("A"), static_cast<std::uint16_t>(effect), 0x0f00) == Ep1DmdRefusal::effect);
    }
    CHECK(kernel.start(dmd_text("A"), 0x0201, 0x0f00) == Ep1DmdRefusal::font);
    CHECK(kernel.start(dmd_text("A"), 0x0501, 0x0f00) == Ep1DmdRefusal::font);
    CHECK(kernel.start({}, 0x0001, 0x0f00) == Ep1DmdRefusal::empty);
    CHECK(kernel.start(dmd_text(std::string(31, 'A')), 0x0001, 0x0f00) == Ep1DmdRefusal::length);
    CHECK(kernel.start(dmd_text(std::string(30, 'A')), 0x0001, 0x0f00) == Ep1DmdRefusal::width);
    CHECK(kernel.start(dmd_text(std::string(21, 'A')), 0x0101, 0x0f00) == Ep1DmdRefusal::width);
    CHECK(kernel.start(std::vector<std::uint8_t>{0x1f}, 0x0001, 0x0f00) == Ep1DmdRefusal::glyph);
    CHECK(kernel.start(std::vector<std::uint8_t>{0x87}, 0x0001, 0x0f00) == Ep1DmdRefusal::glyph);
    CHECK(kernel.append({}, Ep1DmdKernel::append_font5_routine, 0x1000) == Ep1DmdRefusal::empty);
    CHECK(kernel.append(dmd_text("A"), 0x584b, 0x1000) == Ep1DmdRefusal::font);
    CHECK(observe(kernel) == before);
    CHECK(Ep1DmdKernel().start(dmd_text("A"), 1, 0) == Ep1DmdRefusal::unavailable);

    auto dotted = data;
    set_glyph(dotted, 'A', 49);
    Ep1DmdKernel zero(dotted);
    CHECK(zero.start(dmd_text("A"), 0x0401, 0) == Ep1DmdRefusal::dot);
    CHECK(zero.start(dmd_text("A"), 0x0401, 1) == Ep1DmdRefusal::dot);
    CHECK(zero.start(dmd_text("A"), 0x0401, 2) == Ep1DmdRefusal::none);
}

TEST_CASE("S4c kernel capacity accepts 1350 words including guards and refuses 1351") {
    auto data = make_data();
    set_glyph(data, 'A', 49);
    set_glyph(data, 'B', 24);
    set_glyph(data, 'C', 1);
    Ep1DmdKernel kernel(data);
    // 27 * 49 + 24 = 1347 dots. The last AL=3 delay group stays in range.
    const auto twenty = dmd_text(std::string(20, 'A'));
    CHECK(kernel.start(twenty, 0x0103, 0x0f00) == Ep1DmdRefusal::none);
    CHECK(kernel.append(dmd_text("AAAAAAABC"), Ep1DmdKernel::append_font8_routine, 0x2f28) ==
          Ep1DmdRefusal::capacity);
    CHECK(kernel.append(dmd_text("AAAAAAA"), Ep1DmdKernel::append_font8_routine, 0x2f28) == Ep1DmdRefusal::none);
    CHECK(kernel.append(dmd_text("B"), Ep1DmdKernel::append_font8_routine, 0x4f28) == Ep1DmdRefusal::none);
    CHECK(kernel.raw_words().size() == 1350);
    const auto before = observe(kernel);
    CHECK(kernel.append(dmd_text("C"), Ep1DmdKernel::append_font8_routine, 0x4f28) == Ep1DmdRefusal::capacity);
    CHECK(observe(kernel) == before);
    for (unsigned tick = 0; tick < 300; ++tick) {
        CHECK(kernel.tick().plotted);
    }
}

TEST_CASE("S4c kernel copies are independent and stop blanks") {
    const auto data = make_data();
    Ep1DmdKernel kernel(data);
    CHECK(kernel.start(dmd_text("BASE"), 0x0003, 0x3e80) == Ep1DmdRefusal::none);
    CHECK(kernel.tick().plotted);
    const auto before = observe(kernel);
    auto trial = kernel;
    CHECK(trial.start(dmd_text("TRIAL"), 0x0001, 0x0f00) == Ep1DmdRefusal::none);
    static_cast<void>(trial.tick());
    CHECK(observe(kernel) == before);
    kernel.stop();
    CHECK(!kernel.running() && !kernel.shown().visible && !kernel.tick().plotted);
}
