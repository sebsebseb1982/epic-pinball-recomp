#include "game/scenario.h"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace epic::game {
namespace {

using json::Type;
using json::Value;

void known_fields(const Value& object, const std::initializer_list<std::string_view> fields) {
    for (const auto& [key, value] : object.object()) {
        static_cast<void>(value);
        const bool known = std::any_of(fields.begin(), fields.end(), [&key](const std::string_view field) {
            return key == field;
        });
        if (!known) {
            throw std::invalid_argument("Unknown scenario field: " + key);
        }
    }
}

const Value& required(const Value& object, const std::string_view key) {
    const Value* value = object.find(key);
    if (value == nullptr) {
        throw std::invalid_argument("Missing required scenario field: " + std::string(key));
    }
    return *value;
}

std::int16_t int16_value(const Value& value, const std::string& field) {
    const std::int64_t parsed = value.integer();
    if (parsed < std::numeric_limits<std::int16_t>::min() ||
        parsed > std::numeric_limits<std::int16_t>::max()) {
        throw std::invalid_argument(field + " is outside signed 16-bit range");
    }
    return static_cast<std::int16_t>(parsed);
}

std::uint8_t small_value(const Value& value, const std::string& field, const std::uint32_t maximum) {
    const std::int64_t parsed = value.integer();
    if (parsed < 0 || parsed > maximum) {
        throw std::invalid_argument(field + " is outside 0.." + std::to_string(maximum));
    }
    return static_cast<std::uint8_t>(parsed);
}

bool bool_value(const Value& value, const std::string& field) {
    if (value.is(Type::boolean)) {
        return value.boolean_value();
    }
    if (value.is(Type::number)) {
        const std::int64_t parsed = value.integer();
        if (parsed == 0 || parsed == 1) {
            return parsed == 1;
        }
    }
    throw std::invalid_argument(field + " must be a boolean (or 0/1)");
}

BallState parse_ball(const Value& value) {
    known_fields(value, {"active", "x", "y", "xf", "yf", "accx", "accy", "vx", "vy", "layer"});
    BallState ball(0, 0); // A specified slot starts active unless active=0 is explicit.
    ball.x = int16_value(required(value, "x"), "ball.x");
    ball.y = int16_value(required(value, "y"), "ball.y");
    if (const Value* field = value.find("active")) {
        ball.active = small_value(*field, "ball.active", 1);
    }
    if (const Value* field = value.find("vx")) {
        ball.vx = int16_value(*field, "ball.vx");
    }
    if (const Value* field = value.find("vy")) {
        ball.vy = int16_value(*field, "ball.vy");
    }
    if (const Value* field = value.find("layer")) {
        ball.layer = small_value(*field, "ball.layer", 1);
    }
    if (value.find("xf") && value.find("accx")) {
        throw std::invalid_argument("Use only one of ball.xf and ball.accx");
    }
    if (value.find("yf") && value.find("accy")) {
        throw std::invalid_argument("Use only one of ball.yf and ball.accy");
    }
    if (const Value* field = value.find("xf")) {
        ball.accx = int16_value(*field, "ball.xf");
    } else if (const Value* accumulator = value.find("accx")) {
        ball.accx = int16_value(*accumulator, "ball.accx");
    }
    if (const Value* field = value.find("yf")) {
        ball.accy = int16_value(*field, "ball.yf");
    } else if (const Value* accumulator = value.find("accy")) {
        ball.accy = int16_value(*accumulator, "ball.accy");
    }
    return ball;
}

FrameInput parse_input(const Value& value) {
    if (value.is(Type::number)) {
        return FrameInput(small_value(value, "inputs[] bitmask", 63));
    }
    known_fields(value, {"left", "right", "plunger", "nudgeA", "nudgeB", "space", "enter", "key", "viewUp", "viewDown"});
    std::uint8_t bits = 0;
    const auto add = [&](const char* name, const InputBit bit) {
        if (const Value* field = value.find(name); field != nullptr && bool_value(*field, name)) {
            bits = static_cast<std::uint8_t>(bits | static_cast<std::uint8_t>(bit));
        }
    };
    add("left", InputBit::left);
    add("right", InputBit::right);
    add("plunger", InputBit::plunger);
    add("nudgeA", InputBit::nudge_a);
    add("nudgeB", InputBit::nudge_b);
    add("space", InputBit::space);
    add("enter", InputBit::enter);
    FrameInput input(bits);
    const auto held = [&](const char* name) {
        const Value* field = value.find(name);
        return field != nullptr && bool_value(*field, name);
    };
    input.view_up = held("viewUp");
    input.view_down = held("viewDown");
    if (const Value* field = value.find("key")) {
        constexpr std::array<std::pair<std::string_view, InputKey>, 12> keys{{
            {"pause", InputKey::pause},
            {"quit", InputKey::quit},
            {"yes", InputKey::yes},
            {"no", InputKey::no},
            {"addBall", InputKey::add_ball},
            {"tracking", InputKey::tracking},
            {"music", InputKey::music},
            {"sound", InputKey::sound},
            {"fast", InputKey::fast},
            {"instant", InputKey::instant},
            {"panel", InputKey::panel},
            {"other", InputKey::other},
        }};
        const auto found = std::find_if(keys.begin(), keys.end(),
                                        [&](const auto& entry) { return entry.first == field->string(); });
        if (found == keys.end()) {
            throw std::invalid_argument("inputs[].key must be pause, quit, yes, no, addBall, tracking, music, "
                                        "sound, fast, instant, panel or other");
        }
        input.key = found->second;
    }
    return input;
}

void parse_params(const Value& value, Scenario& scenario) {
    // EXE order; the alias map also accepts upstream rest_x/rest_y/up_y/up_x.
    static constexpr std::array<std::string_view, 10> canonical{
        "rest_div_x", "rest_div_y", "kicker", "flip_top_x", "flip_top_y",
        "flip_side_x", "flip_side_y", "up_div_y", "up_div_x", "gravity",
    };
    static constexpr std::array<std::string_view, 10> aliases{
        "rest_x", "rest_y", "kicker", "flip_top_x", "flip_top_y",
        "flip_side_x", "flip_side_y", "up_y", "up_x", "gravity",
    };
    if (value.is(Type::array)) {
        const auto& values = value.array();
        if (values.size() != scenario.parameter_overrides.size()) {
            throw std::invalid_argument("params array must contain exactly 10 entries");
        }
        for (std::size_t index = 0; index < values.size(); ++index) {
            if (!values[index].is(Type::null)) {
                scenario.parameter_overrides[index] = int16_value(values[index], "params[]");
            }
        }
        return;
    }
    known_fields(value, {"rest_div_x", "rest_div_y", "rest_x", "rest_y", "kicker", "flip_top_x",
                         "flip_top_y", "flip_side_x", "flip_side_y", "up_div_y", "up_div_x",
                         "up_y", "up_x", "gravity"});
    for (std::size_t index = 0; index < canonical.size(); ++index) {
        const Value* field = value.find(canonical[index]);
        const Value* alias = value.find(aliases[index]);
        if (field != nullptr && alias != nullptr && canonical[index] != aliases[index]) {
            throw std::invalid_argument("Duplicate parameter alias for " + std::string(canonical[index]));
        }
        if (field == nullptr) {
            field = alias;
        }
        if (field != nullptr && !field->is(Type::null)) {
            scenario.parameter_overrides[index] = int16_value(*field, "params." + std::string(canonical[index]));
        }
    }
}

std::uint16_t rule_address(const std::string_view text) {
    if (!text.starts_with("0x") || text.size() <= 2U || text.size() > 6U) {
        throw std::invalid_argument("pokes.rule_vars keys must be 0x followed by 1..4 hex digits");
    }
    const std::string_view digits = text.substr(2U);
    std::uint16_t address = 0;
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), address, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size()) {
        throw std::invalid_argument("Invalid pokes.rule_vars hexadecimal address: " + std::string(text));
    }
    return address;
}

void parse_pokes(const Value& value, Scenario& scenario) {
    known_fields(value, {"kicker_cooldown", "sensor_lockout", "sensor_cooldown", "extra_gravity",
                         "tilted", "rule_vars"});
    if (const Value* cooldown = value.find("kicker_cooldown")) {
        scenario.pokes.kicker_cooldown = small_value(*cooldown, "pokes.kicker_cooldown", 255);
    }
    if (const Value* lockout = value.find("sensor_lockout")) {
        scenario.pokes.sensor_lockout = small_value(*lockout, "pokes.sensor_lockout", 255);
    }
    if (const Value* cooldown = value.find("sensor_cooldown")) {
        scenario.pokes.sensor_cooldown = small_value(*cooldown, "pokes.sensor_cooldown", 255);
    }
    if (const Value* gravity = value.find("extra_gravity")) {
        scenario.pokes.extra_gravity = int16_value(*gravity, "pokes.extra_gravity");
    }
    if (const Value* tilted = value.find("tilted")) {
        scenario.pokes.tilted = bool_value(*tilted, "pokes.tilted");
    }
    if (const Value* variables = value.find("rule_vars")) {
        for (const auto& [key, entry] : variables->object()) {
            if (scenario.pokes.rule_variables.size() >= epic::engine::physics_max_rule_variables) {
                throw std::invalid_argument("pokes.rule_vars exceeds the bounded auxiliary storage");
            }
            const std::uint16_t address = rule_address(key);
            const auto duplicate = std::find_if(
                scenario.pokes.rule_variables.begin(), scenario.pokes.rule_variables.end(),
                [address](const RuleVariableOverride& variable) { return variable.address == address; });
            if (duplicate != scenario.pokes.rule_variables.end()) {
                throw std::invalid_argument("Duplicate pokes.rule_vars address: " + key);
            }
            const std::int64_t parsed = entry.integer();
            if (parsed < 0 || parsed > 0xffff) {
                throw std::invalid_argument("pokes.rule_vars values must be in 0..65535");
            }
            scenario.pokes.rule_variables.push_back({address, static_cast<std::uint16_t>(parsed)});
        }
    }
}

Scenario from_json(const Value& root) {
    known_fields(root, {"name", "description", "table", "frames", "ball", "balls", "inputs", "params",
                        "on_drain", "mode", "max_response_iterations", "serve_on_empty", "pokes"});
    Scenario scenario;
    if (const Value* table = root.find("table")) {
        const std::int64_t parsed = table->integer();
        // Whether the table can run is for ClassicPhysics and the game mode to say.
        if (parsed < 1 || parsed > 13) {
            throw std::invalid_argument("table is outside 1..13");
        }
        scenario.table = static_cast<int>(parsed);
    }
    if (const Value* name = root.find("name")) {
        static_cast<void>(name->string());
    }
    if (const Value* description = root.find("description")) {
        static_cast<void>(description->string());
    }
    if (const Value* mode = root.find("mode"); mode != nullptr && mode->string() != "physics") {
        throw std::invalid_argument("Sandbox scenarios implement only mode='physics'; sensors and rules are refused");
    }
    if (const Value* frames = root.find("frames")) {
        const std::int64_t parsed = frames->integer();
        if (parsed < 0 || parsed > maximum_scenario_frames) {
            throw std::invalid_argument("frames is outside 0..1000000");
        }
        scenario.frames = static_cast<std::uint32_t>(parsed);
        scenario.frames_present = true;
    }

    scenario.balls[0] = parse_ball(required(root, "ball"));
    scenario.ball_present[0] = true;
    if (const Value* balls = root.find("balls")) {
        const auto& values = balls->array();
        if (values.size() > 4) {
            throw std::invalid_argument("balls contains slots 1..4 and accepts at most 4 entries");
        }
        for (std::size_t index = 0; index < values.size(); ++index) {
            scenario.balls[index + 1U] = parse_ball(values[index]);
            scenario.ball_present[index + 1U] = true;
        }
    }
    if (const Value* inputs = root.find("inputs")) {
        const auto& values = inputs->array();
        if (values.size() > maximum_scenario_frames) {
            throw std::invalid_argument("inputs exceeds 1000000 frames");
        }
        scenario.inputs.reserve(values.size());
        for (const auto& value : values) {
            scenario.inputs.push_back(parse_input(value));
        }
    }
    if (const Value* params = root.find("params")) {
        parse_params(*params, scenario);
    }
    if (const Value* limit = root.find("max_response_iterations")) {
        const std::int64_t parsed = limit->integer();
        if (parsed < 1 || parsed > ClassicPhysics::maximum_response_iterations) {
            throw std::invalid_argument("max_response_iterations must be in 1..10000");
        }
        scenario.response_limit = static_cast<std::uint32_t>(parsed);
    }
    if (const Value* on_drain = root.find("on_drain")) {
        const auto& mode = on_drain->string();
        if (mode == "stop") {
            scenario.drain_mode = DrainMode::stop;
        } else if (mode == "continue") {
            scenario.drain_mode = DrainMode::continue_;
        } else {
            throw std::invalid_argument("on_drain must be 'stop' or 'continue'");
        }
    }
    if (const Value* serve = root.find("serve_on_empty")) {
        scenario.serve_on_empty = bool_value(*serve, "serve_on_empty");
    }
    if (const Value* pokes = root.find("pokes")) {
        parse_pokes(*pokes, scenario);
    }
    return scenario;
}

} // namespace

void apply_scenario_pokes(ClassicPhysics& physics, const ScenarioPokes& pokes) {
    if (pokes.kicker_cooldown) {
        physics.set_kicker_cooldown(*pokes.kicker_cooldown);
    }
    if (pokes.sensor_lockout) {
        physics.set_sensor_lockout(*pokes.sensor_lockout);
    }
    if (pokes.sensor_cooldown) {
        physics.set_sensor_cooldown(*pokes.sensor_cooldown);
    }
    if (pokes.extra_gravity) {
        physics.set_extra_gravity(*pokes.extra_gravity);
    }
    if (pokes.tilted) {
        physics.set_tilted(*pokes.tilted);
    }
    // DS pokes are applied last, as in the reference scenario harness.
    for (const auto& variable : pokes.rule_variables) {
        physics.set_rule_variable(variable.address, variable.value);
    }
}

json::Limits scenario_json_limits() noexcept {
    json::Limits limits;
    limits.maximum_bytes = 1024U * 1024U;
    limits.maximum_depth = 16;
    limits.maximum_nodes = 100000;
    limits.maximum_string_bytes = 1024;
    limits.maximum_container_elements = 100000;
    return limits;
}

Scenario parse_scenario(const std::string_view text) {
    return from_json(json::parse(text, scenario_json_limits()));
}

Scenario parse_scenario_file(const std::filesystem::path& path) {
    return from_json(json::parse_file(path, scenario_json_limits()));
}

} // namespace epic::game
