#include "game/panel_dmd.h"
#include "test_framework.h"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace {

using epic::game::PanelDmd;
using epic::game::PanelDmdData;
using epic::game::PanelFont;

// Synthetic glyphs and tables: 'A' is one dot, top left, in every font; '#' a full glyph.
PanelDmdData make_data() {
    PanelDmdData data;
    const auto row = [](auto& font, const std::size_t stride, const char character, const std::size_t line,
                        const std::uint8_t bits) {
        font[static_cast<std::size_t>(character - ' ') * stride + line] = bits;
    };
    row(data.common.font8, 8, 'A', 0, 0x80);
    row(data.common.font5, 5, 'A', 0, 0x80);
    row(data.font4, 5, 'A', 0, 0x80);
    for (std::size_t line = 0; line < 8; ++line) {
        row(data.common.font8, 8, '#', line, 0xff);
        if (line < 5) {
            row(data.common.font5, 5, '#', line, 0xff);
            row(data.font4, 5, '#', line, 0xff);
        }
    }
    data.common.velocity.fill(-321);
    data.common.wave.fill(320);
    data.common.shake.fill(1);
    data.common.sway.fill(-1);
    data.stairs.fill(640);
    return data;
}

struct Panel {
    PanelDmd dots{make_data()};
    PanelDmd::State state;
    std::vector<std::uint16_t> places;
    std::vector<std::uint8_t> colors;

    static std::span<const std::uint8_t> bytes(const std::string_view text) {
        return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
    }
    PanelDmd::Refusal start(const std::string_view text, const std::uint16_t ax, const std::uint16_t di,
                            const std::uint8_t color = 0x22) {
        return dots.start(bytes(text), ax, di, color, state);
    }
    PanelDmd::Refusal append(const std::string_view text, const PanelFont font, const std::uint16_t di,
                             const std::uint8_t color = 0x33) {
        return dots.append(bytes(text), font, di, color);
    }
    const std::vector<std::uint16_t>& plot() {
        dots.plot(places, colors);
        return places;
    }
    PanelDmd::Tick move(const unsigned frames = 1, const std::uint16_t marquee = 0) {
        PanelDmd::Tick tick;
        for (unsigned frame = 0; frame < frames; ++frame) {
            tick = dots.move(state, marquee);
        }
        return tick;
    }
};

using Dots = std::vector<std::uint16_t>;

} // namespace

TEST_CASE("panel texts are centred by three fonts and keep one colour per dot") {
    Panel panel;
    CHECK(panel.start("A", 0x0001, 640) == PanelDmd::Refusal::none); // 11 wide.
    CHECK(panel.plot() == Dots{640 + 155});
    CHECK(panel.state.effect == 1 && panel.state.counter == 1 && panel.state.step == 0);
    CHECK(panel.dots.red() == 0x3f);
    CHECK(panel.start("A", 0x0100, 640) == PanelDmd::Refusal::none); // 16 wide.
    CHECK(panel.plot() == Dots{640 + 153});
    CHECK(panel.start("A", 0x0200, 640) == PanelDmd::Refusal::none); // 8 wide.
    CHECK(panel.plot() == Dots{640 + 157});
    CHECK(panel.start("AA", 0x0300, 640) == PanelDmd::Refusal::none); // Not centred.
    CHECK((panel.plot() == Dots{640, 651}));
    CHECK(panel.start("a", 0x0400, 640) == PanelDmd::Refusal::none); // Small letters are capitals.
    CHECK(panel.append("A", PanelFont::medium, 3200) == PanelDmd::Refusal::none);
    CHECK(panel.append("A", PanelFont::small, 3300, 0x44) == PanelDmd::Refusal::none);
    CHECK((panel.plot() == Dots{640, 3200, 3300}));
    CHECK((panel.colors == std::vector<std::uint8_t>{0x22, 0x33, 0x44}));
    CHECK(panel.start("#", 0x0400, 0) == PanelDmd::Refusal::none);
    CHECK(panel.plot().size() == 49); // Seven columns of seven rows, every other pixel.
    CHECK(panel.places.back() == 12 + 6 * 640);
}

TEST_CASE("panel drops what does not fit and leaves the running text alone") {
    Panel panel;
    CHECK(panel.append("A", PanelFont::medium, 0) == PanelDmd::Refusal::none); // Nothing to follow.
    CHECK(panel.plot().size() <= 1);
    CHECK(panel.start("A", 0x0007, 640) == PanelDmd::Refusal::none);
    const auto before = panel.plot();
    CHECK(panel.start("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", 0x0001, 0) == PanelDmd::Refusal::too_wide); // 330.
    CHECK(panel.start("AAAAAAAAAAAAAAAAAAAAA", 0x0101, 0) == PanelDmd::Refusal::too_wide);          // 336.
    CHECK(panel.start("\x9f", 0x0001, 0) == PanelDmd::Refusal::glyph);
    CHECK(panel.start("", 0x0001, 0) == PanelDmd::Refusal::glyph);
    CHECK(panel.plot() == before);
    CHECK(panel.state.effect == 7);
    // 49 dots a character: the list holds 24 of them.
    std::string_view full = "#########################";
    CHECK(panel.start(full, 0x0401, 0) == PanelDmd::Refusal::capacity);
}

TEST_CASE("panel scatter waits then throws the dots away while colour 255 fades") {
    Panel panel;
    static_cast<void>(panel.start("A", 0x0001, 10 * 320));
    auto tick = panel.move(148);
    CHECK(panel.plot() == Dots{10 * 320 + 155});
    CHECK(!tick.sound_ax && !tick.expired);
    tick = panel.move();
    CHECK(tick.sound_ax == 0x700d);
    CHECK(panel.plot() == Dots{9 * 320 + 154});
    CHECK(panel.dots.red() == 0x3e);
    tick = panel.move(10);
    CHECK(panel.plot().empty()); // Past the first row.
    CHECK(!tick.expired);
    tick = panel.move(51);
    CHECK(tick.expired && panel.state.counter == 0xffff);
}

TEST_CASE("panel slides, falls, climbs down stairs and rises") {
    Panel panel;
    static_cast<void>(panel.start("A", 0x0008, 640));
    static_cast<void>(panel.move(99));
    CHECK(panel.plot() == Dots{640 + 151}); // To the left.
    CHECK(panel.move(5).sound_ax == 0x000e);
    CHECK(panel.move(75).sound_ax == std::nullopt);
    CHECK(panel.plot().empty());
    CHECK(panel.move().expired);

    static_cast<void>(panel.start("A", 0x0009, 640));
    static_cast<void>(panel.move(99));
    CHECK(panel.plot() == Dots{640 + 159});

    static_cast<void>(panel.start("A", 0x000b, 640));
    static_cast<void>(panel.move(199));
    CHECK(panel.plot() == Dots{320 + 155}); // Up, without its sound.
    static_cast<void>(panel.move());
    CHECK(panel.plot().empty() || panel.places == Dots{155});

    static_cast<void>(panel.start("AA", 0x0004, 640));
    static_cast<void>(panel.move(50)); // The first step only fills the first delay.
    CHECK((panel.plot() == Dots{640 + 640 + 150, 640 + 161})); // The second one a frame later.
    static_cast<void>(panel.move());
    CHECK((panel.plot() == Dots{640 + 1280 + 150, 640 + 640 + 161}));

    static_cast<void>(panel.start("A", 0x000a, 20 * 320));
    static_cast<void>(panel.move(149));
    CHECK(panel.plot() == Dots{19 * 320 + 154}); // The speeds are -321.
}

TEST_CASE("panel lights run along a text and a shade travels through it") {
    Panel panel;
    static_cast<void>(panel.start("AAAAAAAA", 0x0007, 640, 0x20));
    static_cast<void>(panel.move(1, 0));
    static_cast<void>(panel.plot());
    CHECK((panel.colors == std::vector<std::uint8_t>{0x20, 0x2f, 0x20, 0x20, 0x20, 0x2f, 0x20, 0x20}));
    static_cast<void>(panel.move(1, 0));
    static_cast<void>(panel.plot());
    CHECK((panel.colors == std::vector<std::uint8_t>{0x20, 0x2f, 0x2f, 0x20, 0x20, 0x2f, 0x2f, 0x20}));
    CHECK(!panel.move(5000, 3).expired); // It only ends when something else comes.

    static_cast<void>(panel.start("AAAAAAAA", 0x000c, 640, 0x20));
    static_cast<void>(panel.move(40));
    static_cast<void>(panel.plot());
    CHECK(std::any_of(panel.colors.begin(), panel.colors.end(), [](const auto color) { return color != 0x20; }));
    CHECK(panel.places.size() == 8);
    CHECK(!panel.move(5000).expired);
}

TEST_CASE("panel obeys a rule that asks for the end whatever the effect") {
    Panel panel;
    static_cast<void>(panel.start("A", 0x0000, 640));
    CHECK(!panel.move(3000).expired);
    panel.state.counter = 0xffff;
    CHECK(panel.move().expired);
    panel.state.counter = 0;
    CHECK(!panel.move().expired);
}
