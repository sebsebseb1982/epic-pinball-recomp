#pragma once

#include "engine/sprites.h"
#include "game/classic_physics.h"
#include "game/rules.h"
#include "platform/framebuffer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace epic::platform {

using DotOffset = std::int64_t;

enum class DotTextRejection : std::uint8_t {
    none,
    too_long,
    too_wide,
    unsupported_font,
    missing_font,
    invalid_font,
};

struct DotTextResult {
    std::vector<DotOffset> dots;
    DotTextRejection rejection = DotTextRejection::none;
    bool operator==(const DotTextResult&) const = default;
};

// EP1 dmd_message/DotText geometry. Offsets are y*320+x relative to the
// target origin; columns and rows are two pixels apart (row stride 0x280).
DotTextResult generate_dot_text(const game::MessageRef& message, const engine::SpriteSet& sprites);
DotTextResult generate_dot_line(const game::TextRef& text, const engine::SpriteSet& sprites);
// EP1 effect 9: counter 100..180 moves each live word by four per frame.
// Words wrap at 16 bits and are killed permanently when x modulo 320 reaches 315.
std::vector<DotOffset> animate_effect9_dots(const std::vector<DotOffset>& dots,
                                            std::int32_t counter,
                                            std::int32_t start_counter = 100);

// Existing EP1 12x17 big digits, expressed only in terms of the shared state
// value so the renderer does not call back into the rules producer.
void draw_score_digits(IndexedFrame& frame, const engine::SpriteSet& sprites,
                       std::uint32_t score, int overlay_y = 2);

// EP1 cs:32E9: each pass takes (v>>3)+1 from every nonzero 6-bit DAC component.
ColorPalette dim_palette(const ColorPalette& palette, unsigned passes);
// EP1 cs:1301: from black, each pass adds ((target-v)>>3)+1 until the target is reached.
ColorPalette rise_palette(const ColorPalette& palette, unsigned passes, unsigned shift = 3);

// Persistent classic VRAM for the explicitly partial EP1 M3b renderer. Lamp
// records are opaque; flippers survive lamp resets and balls are composited
// afresh on every output frame rather than accumulating in VRAM.
class GamePresentationRenderer {
public:
    GamePresentationRenderer(const engine::SpriteSet& sprites,
                             std::vector<std::uint8_t> playfield_pixels,
                             ColorPalette palette,
                             const game::ClassicPhysics& physics);

    // Not full: the rows and the panel split the rules ask for (320x240), or without a
    // TableView the older 240 rows from camera_y with the whole panel under them.
    IndexedFrame render(const game::ClassicPhysics& physics, bool full, int camera_y);
    void reset();

    const std::vector<std::uint8_t>& lamp_records() const noexcept { return lamp_records_; }
    const std::vector<int>& flipper_records() const noexcept { return flipper_records_; }
    const std::vector<std::uint8_t>& vram_pixels() const noexcept { return vram_; }

private:
    const engine::Sprite& lamp_sprite(std::size_t slot, std::uint8_t record) const;
    void blit_lamp(std::size_t slot, std::uint8_t record);
    bool sync_lamps(const game::PresentationState& presentation);
    void sync_animations(const game::PresentationState& presentation);
    void sync_flippers(const game::ClassicPhysics& physics);
    void sync_plunger(const game::ClassicPhysics& physics);
    void draw_message(IndexedFrame& window, const game::PresentationState& presentation) const;
    IndexedFrame append_strip(IndexedFrame window, const game::PresentationState& presentation) const;
    static IndexedFrame append_dot_panel(IndexedFrame window, const game::DotPanel& panel);

    const engine::SpriteSet* sprites_ = nullptr;
    ColorPalette palette_{};
    std::vector<std::uint8_t> base_;
    std::vector<std::uint8_t> vram_;
    std::vector<const engine::Sprite*> lamp_a_{};
    std::vector<const engine::Sprite*> lamp_b_{};
    std::vector<std::uint8_t> lamp_records_{};
    std::uint64_t lamp_update_serial_ = 0;
    bool lamp_update_serial_valid_ = false;
    std::vector<std::vector<const engine::Sprite*>> flipper_frames_{};
    std::vector<std::size_t> flipper_groups_{}; // The physics group that moves each of them.
    std::vector<game::PlayfieldDigit> playfield_digits_{};
    std::vector<int> flipper_records_{};
    // The frames of each animation sequence and the one last drawn.
    std::vector<std::vector<const engine::Sprite*>> animation_frames_{};
    std::vector<int> animation_records_{};
    std::array<std::vector<const engine::Sprite*>, 2> centre_sprites_{}; // Hidden, then shown.
    std::optional<bool> centre_record_{};
    const engine::Sprite* ball_template_ = nullptr;
    const engine::Sprite* plunger_ = nullptr;
    int plunger_record_ = 0; // Rows it was last drawn below its rest.
};

} // namespace epic::platform
