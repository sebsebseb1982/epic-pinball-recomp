// Runs single rule handlers on states read from standard input, and prints what they
// changed. It lets local tools compare the hand-written rules with another reading of the
// same routines; it contains no expected value.
//
// epic-table-rules-probe DATA_DIRECTORY TABLE
//   S value slot tilted lockout x y vx vy layer | K contact slot tilted | G | F
//   then five balls: active x y vx vy layer, then address byte pairs (hexadecimal), then .
#include "engine/physics_data.h"
#include "engine/table_assets.h"
#include "game/classic_physics.h"
#include "game/table_rules.h"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace epic;

int main(const int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: epic-table-rules-probe DATA_DIRECTORY TABLE\n";
        return 2;
    }
    try {
        const auto assets = engine::load_table_assets(std::filesystem::path(argv[1]), std::stoi(argv[2]));
        const auto data = engine::load_physics_data(assets);
        const auto rules = game::make_table_rules(data, assets.executable);
        if (!rules) {
            std::cerr << "no rules for this table\n";
            return 2;
        }
        game::ClassicPhysics physics(data, game::ClassicPhysics::ExecutionScope::table_rules);
        physics.attach_rules(rules.get());
        for (std::string text; std::getline(std::cin, text);) {
            std::istringstream input(text);
            char kind = 0;
            input >> kind;
            int value = 0;
            std::size_t slot = 0;
            int tilted = 0;
            game::SensorContext ball;
            int lockout = 0;
            int layer = 0;
            if (kind == 'S') {
                input >> value >> slot >> tilted >> lockout >> ball.x >> ball.y >> ball.vx >> ball.vy >> layer;
            } else if (kind == 'K') {
                input >> value >> slot >> tilted;
            }
            rules->reset();
            for (std::size_t index = 0; index < 5; ++index) {
                game::BallState state;
                int ball_layer = 0;
                input >> state.active >> state.x >> state.y >> state.vx >> state.vy >> ball_layer;
                state.layer = static_cast<std::uint8_t>(ball_layer);
                physics.set_ball(index, state);
            }
            physics.set_tilted(tilted != 0);
            physics.set_extra_gravity(0);
            auto memory = rules->data_segment();
            for (std::string address; input >> address && address != ".";) {
                std::string byte;
                input >> byte;
                memory[std::stoul(address, nullptr, 16)] = static_cast<std::uint8_t>(std::stoul(byte, nullptr, 16));
            }
            const std::vector<std::uint8_t> before(memory.begin(), memory.end());
            static_cast<void>(rules->take_events());
            if (kind == 'S') {
                ball.physics = &physics;
                ball.ball_index = slot;
                ball.value = static_cast<std::uint8_t>(value);
                ball.layer = static_cast<std::uint8_t>(layer);
                ball.lockout = static_cast<std::uint8_t>(lockout);
                ball.tilted = tilted != 0;
                rules->dispatch_sensor(ball);
                std::cout << "C " << ball.x << ' ' << ball.y << ' ' << ball.vx << ' ' << ball.vy << ' '
                          << int{ball.layer} << ' ' << int{ball.writeback} << ' ' << int{ball.lockout} << ' '
                          << int{ball.cooldown} << ' ' << physics.extra_gravity();
            } else if (kind == 'K') {
                rules->kicker(physics, slot, static_cast<std::uint8_t>(value));
                std::cout << 'C';
            } else {
                if (kind == 'F') {
                    rules->frame_timers(physics); // Hints and the tables' own clocks.
                }
                rules->mode_timer(physics);
                std::cout << 'C';
            }
            std::cout << " B";
            for (const auto& state : physics.balls()) {
                std::cout << ' ' << state.active << ' ' << state.x << ' ' << state.y << ' ' << state.vx << ' '
                          << state.vy << ' ' << int{state.layer};
            }
            std::cout << " M" << std::hex;
            for (std::size_t address = 0; address < 0x10000; ++address) {
                if (memory[address] != before[address]) {
                    std::cout << ' ' << address << ' ' << int{memory[address]};
                }
            }
            std::cout << " T";
            const auto& shown = *rules->presentation();
            if (shown.message) {
                std::cout << ' ' << shown.message->ds_offset << ' ' << shown.message->mode_word << ' '
                          << static_cast<std::uint16_t>(shown.message->position);
            }
            for (const auto& line : shown.texts) {
                std::cout << ' ' << line.ds_offset << ' ' << (line.routine == game::TableRules::font8 ? 8 : 5) << ' '
                          << static_cast<std::uint16_t>(line.position);
            }
            std::cout << std::dec << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
