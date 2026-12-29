#pragma once

#include "game/classic_physics.h"

#include <cstdint>
#include <ostream>
#include <string>

namespace epic::game {

// One deterministic JSON object per physics step. The basic field names match
// tools/emu/trace_schema.json; extra contains all five slots and WIP counters.
// sandbox_validated traces add table/validation and bounded auxiliary DS state;
// EP13 and EP7 also name validated_table and their exact limited scope when
// nonempty. Attached EP1 M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j rules add conditional score/scan/game
// fields and diagnostic events. Presentation adds lamps/messages only when
// PresentationState is present. Legacy physics-only EP1/EP2/EP13 and
// --no-presentation M3a records remain byte-identical.
std::string trace_record(std::uint64_t frame, unsigned step, const ClassicPhysics& physics,
                         const StepReport& report);
void write_trace_record(std::ostream& output, std::uint64_t frame, unsigned step,
                        const ClassicPhysics& physics, const StepReport& report);

} // namespace epic::game
