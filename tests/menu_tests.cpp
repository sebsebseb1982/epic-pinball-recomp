#include "test_framework.h"

#include "core/format_error.h"
#include "core/help_file.h"
#include "core/intro_file.h"
#include "core/menu_program.h"
#include "core/menu_state.h"
#include "core/text_screen.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using epic::core::ByteBuffer;
using epic::core::MenuConfig;
using epic::core::MenuHighScores;

TEST_CASE("S18 high scores go above the equal ones and wait for their initials") {
    MenuHighScores scores{ByteBuffer(MenuHighScores::file_size)};
    auto& table = scores.table(3);
    for (std::uint32_t rank = 0; rank < 5; ++rank) {
        table[rank] = {{'A', 'B', static_cast<char>('0' + rank), ' '}, 500 - 100 * rank};
    }
    CHECK(!scores.insert(3, 99) && table[4].score == 100);
    CHECK(scores.insert(3, 300));
    CHECK(table[1].score == 400 && table[2].score == 300 && table[2].unnamed());
    CHECK(table[3].score == 300 && table[3].initials[2] == '2' && table[4].score == 200);
    CHECK(scores.table(2)[0].score == 0);
    CHECK(scores.insert(3, 0xffffffffU) && table[0].score == 0xffffffffU && table[4].score == 300);

    const auto file = scores.file();
    CHECK(file.size() == 1000 && MenuHighScores(file).table(3) == table);
    CHECK_THROWS(MenuHighScores(ByteBuffer(999)));
    CHECK_THROWS(scores.insert(25, 1));
}

TEST_CASE("S18 options keep the bytes that the menu does not use") {
    ByteBuffer original(MenuConfig::file_size, std::byte{0x40});
    MenuConfig config(original);
    config.music_volume = 6;
    config.sound_volume = 0;
    config.music = false;
    config.slow_pc = true;
    config.set_table(12, {false, 7, 2, true});
    const auto file = config.file();
    CHECK(file.size() == original.size() && file[0] == original[0] && file[109] == original[109]);
    CHECK(file[7] == std::byte{1}); // The original clears the other bits too, cs:493B.
    const MenuConfig again(file);
    CHECK(again.music_volume == 6 && again.sound_volume == 0 && !again.music && again.slow_pc);
    const auto table = again.table(12);
    CHECK(!table.sound && table.balls == 7 && table.angle == 2 && table.music);
    CHECK_THROWS(MenuConfig(ByteBuffer(109)));
}

TEST_CASE("S18 the last text screen becomes UTF-8 with ANSI colours") {
    ByteBuffer screen(4000, std::byte{0x20});
    for (std::size_t cell = 0; cell < 2000; ++cell) {
        screen[2 * cell + 1] = std::byte{0x07};
    }
    screen[0] = std::byte{'E'};
    screen[1] = std::byte{0x1c}; // Light red on blue.
    screen[2] = std::byte{0xdb};
    screen[3] = std::byte{0x1c};
    screen[4] = std::byte{0x01};
    screen[6] = std::byte{0x82};
    const auto text = epic::core::text_screen(screen);
    CHECK(text.starts_with("\x1b[0;91;44mE\xe2\x96\x88\x1b[0;37;40m\xe2\x98\xba\xc3\xa9 "));
    CHECK(static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')) == 25 && text.ends_with("\x1b[0m\n"));
    CHECK_THROWS(epic::core::text_screen(ByteBuffer(3999)));
}

TEST_CASE("S18 truncated menu and help files are refused") {
    for (const std::size_t size : {std::size_t{0}, std::size_t{5}, std::size_t{700}}) {
        CHECK_THROWS(epic::core::IntroFile(ByteBuffer(size, std::byte{0xff})));
        CHECK_THROWS(epic::core::MenuProgram(ByteBuffer(size, std::byte{0xff})));
        CHECK_THROWS(epic::core::HelpFile(ByteBuffer(size, std::byte{0xff})));
    }
}
