#include "game/trace.h"

#include <algorithm>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace epic::game {
namespace {

void optional_direction(std::ostringstream& output, const std::optional<std::uint8_t> direction) {
    if (direction) {
        output << static_cast<unsigned>(*direction);
    } else {
        output << "null";
    }
}

std::size_t left_group(const ClassicPhysics& physics) {
    const auto& groups = physics.data().flipper_groups;
    const auto found = std::find_if(groups.begin(), groups.end(), [](const auto& group) { return group.left; });
    return found == groups.end() ? physics.data().flipper_map.contact1_angle
                                 : static_cast<std::size_t>(found - groups.begin());
}

std::size_t right_group(const ClassicPhysics& physics) {
    const auto& groups = physics.data().flipper_groups;
    const auto found = std::find_if(groups.begin(), groups.end(), [](const auto& group) { return !group.left; });
    return found == groups.end() ? physics.data().flipper_map.contact2_angle
                                 : static_cast<std::size_t>(found - groups.begin());
}

const char* rule_event_kind(const RuleEventKind kind) noexcept {
    switch (kind) {
        case RuleEventKind::audio: return "audio";
        case RuleEventKind::audio_sweep: return "audio_sweep";
        case RuleEventKind::lamp: return "lamp";
        case RuleEventKind::message: return "message";
        case RuleEventKind::unsupported: return "unsupported";
        case RuleEventKind::score_refresh: return "score_refresh";
        case RuleEventKind::ball_lost: return "ball_lost";
        case RuleEventKind::new_game: return "new_game";
        case RuleEventKind::game_over: return "game_over";
        case RuleEventKind::number_text: return "number_text";
        case RuleEventKind::audio_rate: return "audio_rate";
    }
    return "unknown";
}

void json_string(std::ostringstream& output, const std::string_view text) {
    output << '"';
    for (const unsigned char value : text) {
        switch (value) {
            case '"': output << "\\\""; break;
            case '\\': output << "\\\\"; break;
            case '\b': output << "\\b"; break;
            case '\f': output << "\\f"; break;
            case '\n': output << "\\n"; break;
            case '\r': output << "\\r"; break;
            case '\t': output << "\\t"; break;
            default:
                if (value < 0x20) {
                    output << "\\u00" << "0123456789abcdef"[value >> 4U]
                           << "0123456789abcdef"[value & 0x0fU];
                } else {
                    output << static_cast<char>(value);
                }
        }
    }
    output << '"';
}

void json_bytes(std::ostringstream& output, const std::vector<std::uint8_t>& bytes) {
    output << '[';
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << static_cast<unsigned>(bytes[index]);
    }
    output << ']';
}

void json_event(std::ostringstream& output, const RuleEvent& event) {
    output << "{\"kind\":\"" << rule_event_kind(event.kind) << "\",\"handler\":";
    json_string(output, event.handler);
    output << ",\"value\":" << event.value << ",\"auxiliary\":" << event.auxiliary
           << ",\"extra\":" << event.extra << '}';
}

void json_presentation(std::ostringstream& output, const PresentationState& presentation) {
    output << "{\"scores\":[";
    for (std::size_t player = 0; player < presentation.scores.size(); ++player) {
        if (player != 0) {
            output << ',';
        }
        output << presentation.scores[player];
    }
    output << "],\"current_player\":" << presentation.current_player
           << ",\"player_count\":" << presentation.player_count
           << ",\"ball_number\":" << presentation.ball_number
           << ",\"tilted\":" << (presentation.tilted ? "true" : "false")
           << ",\"game_over\":" << (presentation.game_over ? "true" : "false")
           << ",\"lamps\":[";
    for (std::size_t slot = 0; slot < presentation.lamps.size(); ++slot) {
        if (slot != 0) {
            output << ',';
        }
        output << (presentation.lamps[slot] ? 1 : 0);
    }
    output << "],\"lamp_states\":";
    json_bytes(output, presentation.lamp_states);
    output << ",\"lamp_phase\":" << static_cast<unsigned>(presentation.lamp_phase);
    output << ",\"lamp_writes\":[";
    for (std::size_t index = 0; index < presentation.lamp_writes.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << "{\"handler\":";
        json_string(output, presentation.lamp_writes[index].handler);
        output << ",\"slot\":" << presentation.lamp_writes[index].slot << ",\"state\":"
               << static_cast<unsigned>(presentation.lamp_writes[index].state) << '}';
    }
    output << "],\"lamp_sprites\":";
    json_bytes(output, presentation.lamp_sprites);
    output << ",\"lamp_draws\":[";
    for (std::size_t index = 0; index < presentation.lamp_draws.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << "{\"slot\":" << static_cast<unsigned>(presentation.lamp_draws[index].slot)
               << ",\"sprite\":" << static_cast<unsigned>(presentation.lamp_draws[index].sprite) << '}';
    }
    output << "],\"lamp_update_serial\":" << presentation.lamp_update_serial;
    output << ",\"message\":";
    if (!presentation.message) {
        output << "null";
    } else {
        const auto& message = *presentation.message;
        output << "{\"exe_offset\":" << message.exe_offset << ",\"ds_offset\":" << message.ds_offset
               << ",\"mode_word\":" << message.mode_word << ",\"mode\":"
               << static_cast<unsigned>(message.mode) << ",\"position\":" << message.position
               << ",\"frames_remaining\":" << message.frames_remaining
               << ",\"serial\":" << message.serial << ",\"render_frames\":" << message.render_frames
               << ",\"counter\":" << message.counter << ",\"effect_support\":\""
               << (message.effect_support == MessageEffectSupport::static_only
                       ? "static_only"
                       : (message.effect_support == MessageEffectSupport::animated ? "animated" : "unsupported"))
               << "\",\"bytes\":";
        json_bytes(output, message.bytes);
        output << '}';
    }
    output << ",\"texts\":[";
    for (std::size_t index = 0; index < presentation.texts.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        const auto& text = presentation.texts[index];
        output << "{\"exe_offset\":" << text.exe_offset << ",\"ds_offset\":" << text.ds_offset
               << ",\"position\":" << text.position << ",\"routine\":" << text.routine
               << ",\"message_serial\":" << text.message_serial
               << ",\"after_renders\":" << text.after_renders << ",\"bytes\":";
        json_bytes(output, text.bytes);
        output << '}';
    }
    output << "],\"audio_events\":[";
    for (std::size_t index = 0; index < presentation.audio_events.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        json_event(output, presentation.audio_events[index]);
    }
    output << "],\"message_serial\":" << presentation.message_serial
           << ",\"message_render_frames\":" << presentation.message_render_frames
           << ",\"message_counter\":" << presentation.message_counter
           << ",\"message_effect\":" << static_cast<unsigned>(presentation.message_effect);
    if (presentation.strict_dmd) {
        // Only with the strict kernel, so every legacy trace keeps its exact bytes.
        const auto& strict = *presentation.strict_dmd;
        output << ",\"strict_dmd\":{\"visible\":" << (strict.visible ? "true" : "false")
               << ",\"grey\":" << static_cast<unsigned>(strict.grey) << ",\"dots\":[";
        for (std::size_t index = 0; index < strict.dots.size(); ++index) {
            if (index != 0) {
                output << ',';
            }
            output << strict.dots[index];
        }
        output << "]}";
    }
    output << '}';
}

} // namespace

std::string trace_record(const std::uint64_t frame, const unsigned step, const ClassicPhysics& physics,
                         const StepReport& report) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    const auto& ball = physics.balls()[0];
    const RulesRuntime* rules = physics.rules();
    const PresentationState* presentation = rules == nullptr ? nullptr : rules->presentation();
    std::vector<ResponseRecord> mine;
    for (const auto& response : report.log) {
        if (response.ball == 0) {
            mine.push_back(response);
        }
    }
    const auto first = std::find_if(mine.begin(), mine.end(), [](const ResponseRecord& response) {
        return response.first;
    });
    const std::size_t left = left_group(physics);
    const std::size_t right = right_group(physics);
    if (left >= physics.flippers().size() || right >= physics.flippers().size()) {
        throw std::logic_error("trace flipper map is out of range");
    }

    output << "{\"frame\":" << frame << ",\"step\":" << step << ",\"ball\":{\"x\":" << ball.x
           << ",\"y\":" << ball.y << ",\"xf\":" << ball.accx << ",\"yf\":" << ball.accy
           << ",\"vx\":" << ball.vx << ",\"vy\":" << ball.vy << "},\"collided\":"
           << (report.collided ? "true" : "false") << ",\"k\":";
    if (first == mine.end()) {
        output << "null";
    } else {
        output << static_cast<unsigned>(first->direction);
    }
    output << ",\"left_flipper_pos\":" << physics.flippers()[left].angle
           << ",\"right_flipper_pos\":" << physics.flippers()[right].angle << ",\"extra\":{";

    output << "\"layer\":" << static_cast<unsigned>(ball.layer) << ",\"active\":" << ball.active
           << ",\"responses\":" << mine.size() << ",\"k_all\":[";
    for (std::size_t index = 0; index < mine.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << static_cast<unsigned>(mine[index].direction);
    }
    output << "],\"flipper_contact\":"
           << (first == mine.end() ? 0U : static_cast<unsigned>(first->flipper_contact)) << ",\"kick\":"
           << (first == mine.end() ? 0U : static_cast<unsigned>(first->kick)) << ",\"lflip_moving\":"
           << (physics.flippers()[left].moving ? 1 : 0) << ",\"rflip_moving\":"
           << (physics.flippers()[right].moving ? 1 : 0)
           << ",\"plunger_charge\":" << physics.plunger_charge() << ",\"loop_guard\":"
           << report.loop_guard_trips << ",\"divide_faults\":" << report.divide_faults;

    output << ",\"balls\":[";
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        const auto& state = physics.balls()[index];
        if (index != 0) {
            output << ',';
        }
        output << '[' << state.active << ',' << state.x << ',' << state.y << ',' << state.accx << ','
               << state.accy << ',' << state.vx << ',' << state.vy << ',' << static_cast<unsigned>(state.layer)
               << ']';
    }
    output << "],\"tilted\":" << (physics.tilted() ? 1 : 0) << ",\"tilt_meter\":"
           << static_cast<unsigned>(physics.tilt_meter()) << ",\"nudge_timer\":"
           << static_cast<unsigned>(physics.nudge_timer()) << ",\"kicker_cooldown\":"
           << static_cast<unsigned>(physics.kicker_cooldown()) << ",\"serve_delay\":"
           << static_cast<unsigned>(physics.serve_delay()) << ",\"contact_direction\":"
           << static_cast<unsigned>(physics.contact_dir()) << ",\"contact_dir_opposite\":"
           << static_cast<unsigned>(physics.contact_dir_opposite()) << ",\"first_contact_direction\":";
    optional_direction(output, report.first_direction);
    output << ",\"last_contact_direction\":";
    optional_direction(output, report.last_direction);
    output << ",\"probe_calls\":" << report.probe_calls << ",\"probe_hits\":" << report.probe_hits
           << ",\"wall_responses\":" << report.responses << ",\"ball_ball_responses\":"
           << report.ball_ball_responses << ",\"ball_responses\":[";
    for (std::size_t index = 0; index < report.ball_responses.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << report.ball_responses[index];
    }
    output << "],\"loop_guard_trips_total\":" << physics.loop_guard_trips()
           << ",\"divide_faults_total\":" << physics.divide_faults() << ",\"response_dvx\":"
           << physics.response_dvx() << ",\"response_dvy\":" << physics.response_dvy()
           << ",\"flipper_angles\":[";
    for (std::size_t index = 0; index < physics.flippers().size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << physics.flippers()[index].angle;
    }
    output << "],\"flipper_drawn\":[";
    for (std::size_t index = 0; index < physics.flippers().size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << physics.flippers()[index].drawn;
    }
    output << "],\"flipper_moving\":[";
    for (std::size_t index = 0; index < physics.flippers().size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << (physics.flippers()[index].moving ? 1 : 0);
    }
    output << "]";
    if (physics.data().capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated) {
        // Additive sandbox fields keep the legacy EP1 trace byte-identical.
        // Identity/scope fields are emitted only for a nonempty explicit scope,
        // so EP2 and all established EP13 bytes retain their existing shape.
        output << ",\"table\":" << physics.data().table << ",\"validation\":\""
               << epic::engine::physics_validation_level_name(physics.data().capabilities.level) << "\"";
        if (!physics.data().capabilities.validated_scope.empty()) {
            output << ",\"validated_table\":" << physics.data().capabilities.validated_table
                   << ",\"scope\":\"" << physics.data().capabilities.validated_scope << "\"";
        }
        const auto variables = physics.rule_variables();
        if (!variables.empty()) {
            output << ",\"rule_vars\":[";
            for (std::size_t index = 0; index < variables.size(); ++index) {
                if (index != 0) {
                    output << ',';
                }
                output << "{\"address\":" << variables[index].address << ",\"size\":"
                       << static_cast<unsigned>(variables[index].size) << ",\"value\":"
                       << variables[index].value << '}';
            }
            output << ']';
        }
    }
    if (rules != nullptr) {
        // Additive fields are emitted only with an attached runtime. In
        // particular, every M2 physics-only EP1/EP2/EP13 record stays identical.
        const unsigned remaining = rules->balls_remaining();
        // Zero is the last ball: its bonus is still on show before game_over.
        const int ball_number = rules->ball_number();
        output << ",\"rules\":{\"mode\":\""
               << (rules->table() != 0  ? "EP" + std::to_string(rules->table()) + "_GAME"
                   : presentation != nullptr ? "EP1_M3B_PARTIAL"
                                             : "EP1_M3A_PARTIAL") << "\",\"score\":"
               << rules->score(rules->current_player()) << ",\"scores\":[";
        for (std::size_t player = 0; player < 4; ++player) {
            if (player != 0) {
                output << ',';
            }
            output << rules->score(player);
        }
        output << "],\"current_player\":" << rules->current_player()
               << ",\"balls_remaining\":" << remaining << ",\"ball_number\":" << ball_number
               << ",\"game_over\":" << (rules->game_over() ? "true" : "false")
               << ",\"score_refreshes\":" << rules->score_refreshes()
               << ",\"extra_gravity\":" << physics.extra_gravity()
               << ",\"sensor_lockout\":" << static_cast<unsigned>(physics.sensor_lockout())
               << ",\"sensor_cooldown\":" << static_cast<unsigned>(physics.sensor_cooldown())
               << ",\"candidates\":" << report.sensor_candidates
               << ",\"dispatched\":" << report.sensor_dispatched
               << ",\"handled\":" << report.sensor_handled
               << ",\"candidates_total\":" << physics.sensor_candidates_total()
               << ",\"dispatched_total\":" << physics.sensor_dispatched_total()
               << ",\"handled_total\":" << physics.sensor_handled_total() << ",\"events\":[";
        for (std::size_t index = 0; index < report.rule_events.size(); ++index) {
            const auto& event = report.rule_events[index];
            if (index != 0) {
                output << ',';
            }
            output << "{\"kind\":\"" << rule_event_kind(event.kind) << "\",\"handler\":";
            json_string(output, event.handler);
            output << ",\"value\":" << event.value << ",\"auxiliary\":" << event.auxiliary
                   << ",\"extra\":" << event.extra << '}';
        }
        output << ']';
        if (presentation != nullptr) {
            output << ",\"presentation\":";
            json_presentation(output, *presentation);
        }
        output << '}';
    }
    // These sandbox/format strings are versioned byte contracts. M3c/M3d/M3e/M3f/M3h/M3i/M3j add
    // handler semantics without changing the established M3A/M3B schemas.
    output << "},\"sandbox\":\"";
    if (rules != nullptr && rules->table() != 0) {
        output << "EP" << rules->table() << " GAME/WIP - NOT COMPLETE\",\"format\":\"epic-physics-game-m3b-v2\"}\n";
        return output.str();
    }
    output << (rules == nullptr
                   ? "PHYSICS SANDBOX/WIP"
                   : (presentation != nullptr
                          ? "EP1 GAME M3B/WIP - PARTIAL RULES/LAMPS/STATIC DMD; NO FULL BONUS/MODES/EFFECTS"
                          : "EP1 GAME M3A/WIP - PARTIAL RULES; NO FULL BONUS/MODES"));
    output << "\",\"format\":\""
           << (rules == nullptr
                   ? "epic-physics-sandbox-v1"
                   : (presentation != nullptr ? "epic-physics-game-m3b-v2" : "epic-physics-game-m3a-v1"))
           << "\"}\n";
    return output.str();
}

void write_trace_record(std::ostream& output, const std::uint64_t frame, const unsigned step,
                        const ClassicPhysics& physics, const StepReport& report) {
    output << trace_record(frame, step, physics, report);
    if (!output) {
        throw std::runtime_error("Failed to write physics trace");
    }
}

} // namespace epic::game
