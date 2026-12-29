#include "platform/game_presentation.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace epic::platform {
namespace {

constexpr std::uint32_t playfield_width = 320;
constexpr std::uint32_t playfield_height = 400;
constexpr std::uint32_t camera_height = 240;
constexpr std::uint32_t strip_rows = 20;
constexpr std::uint32_t dot_panel_rows = 30;

void put_pixel(IndexedFrame& frame, const std::int64_t x, const std::int64_t y,
               const std::uint8_t colour) {
    if (x >= 0 && y >= 0 && x < frame.width && y < frame.height) {
        frame.pixels[static_cast<std::size_t>(y) * frame.width + static_cast<std::size_t>(x)] = colour;
    }
}

void validate_font(const engine::Font& font) {
    const std::uint64_t expected = static_cast<std::uint64_t>(font.glyph_count) * font.width * font.height;
    if (font.first_character != 0x20 || font.width == 0 || font.height == 0 || font.glyph_count == 0 ||
        expected > maximum_frame_pixels || font.pixels.size() != static_cast<std::size_t>(expected)) {
        throw std::invalid_argument("Invalid EP1 dot-font geometry");
    }
}

const engine::Font* find_font(const engine::SpriteSet& sprites, const engine::FontKind kind) noexcept {
    for (const auto& font : sprites.fonts) {
        if (font.kind == kind) {
            return &font;
        }
    }
    return nullptr;
}

std::size_t terminated_length(const std::vector<std::uint8_t>& bytes) {
    const auto found = std::find(bytes.begin(), bytes.end(), 0);
    return static_cast<std::size_t>(found - bytes.begin());
}

DotTextResult plot_text(const std::vector<std::uint8_t>& text, const engine::Font* font,
                        const std::uint32_t rows, const std::uint32_t columns,
                        const std::uint32_t advance, const std::int64_t start) {
    DotTextResult result;
    if (font == nullptr) {
        result.rejection = DotTextRejection::missing_font;
        return result;
    }
    try {
        validate_font(*font);
    } catch (const std::invalid_argument&) {
        result.rejection = DotTextRejection::invalid_font;
        return result;
    }
    if (font->width < columns || font->height < rows) {
        result.rejection = DotTextRejection::invalid_font;
        return result;
    }

    std::int64_t di = start;
    for (const std::uint8_t raw : text) {
        if (raw == 0) {
            break;
        }
        const auto folded = static_cast<std::uint8_t>(raw > 0x60 ? raw - 0x20U : raw);
        const auto glyph = static_cast<std::uint8_t>(folded - 0x20U);
        if (glyph < font->glyph_count) {
            // Plotting order is column first, then row, as in DotText.swift.
            for (std::uint32_t column = 0; column < columns; ++column) {
                for (std::uint32_t row = 0; row < rows; ++row) {
                    const std::size_t source =
                        (static_cast<std::size_t>(glyph) * font->height + row) * font->width + column;
                    if (font->pixels[source] != 0) {
                        result.dots.push_back(di + static_cast<std::int64_t>(column) * 2 +
                                              static_cast<std::int64_t>(row) * 0x280);
                    }
                }
            }
        }
        // Unknown bytes are blank glyphs but still consume the full advance.
        di += advance;
    }
    return result;
}

std::string lamp_name(const std::size_t slot, const char record) {
    char name[32]{};
    std::snprintf(name, sizeof(name), "lamp%03u_%c", static_cast<unsigned>(slot), record);
    return name;
}

void blit_opaque(std::vector<std::uint8_t>& destination, const std::uint32_t width,
                 const std::uint32_t height, const engine::Sprite& sprite,
                 const int x, const int y, const bool lamp_blitter = false) {
    const std::uint64_t expected = static_cast<std::uint64_t>(sprite.width) * sprite.height;
    if (sprite.width == 0 || sprite.height == 0 || expected > maximum_frame_pixels ||
        sprite.pixels.size() != static_cast<std::size_t>(expected)) {
        throw std::invalid_argument("Invalid planar sprite geometry: " + sprite.name);
    }
    if (destination.size() != static_cast<std::size_t>(width) * height) {
        throw std::invalid_argument("Invalid persistent VRAM geometry");
    }
    // cs:472F has no colour key and refuses w4>30 or h>100.
    if (lamp_blitter && (sprite.width % 4 != 0 || sprite.width / 4 > 30 || sprite.height > 100)) {
        return;
    }
    for (std::uint32_t row = 0; row < sprite.height; ++row) {
        const std::int64_t target_y = static_cast<std::int64_t>(y) + row;
        if (target_y < 0 || target_y >= height) {
            continue;
        }
        for (std::uint32_t column = 0; column < sprite.width; ++column) {
            const std::int64_t target_x = static_cast<std::int64_t>(x) + column;
            if (target_x < 0 || target_x >= width) {
                continue;
            }
            destination[static_cast<std::size_t>(target_y) * width + static_cast<std::size_t>(target_x)] =
                sprite.pixels[static_cast<std::size_t>(row) * sprite.width + column];
        }
    }
}

// cs:5A34: font8 cells, one pixel per bit and no case folding.
void draw_panel_text(IndexedFrame& strip, const engine::SpriteSet& sprites,
                     const std::vector<std::uint8_t>& text, const std::uint32_t x) {
    const auto* font = find_font(sprites, engine::FontKind::font8);
    if (font == nullptr || text.empty()) {
        return;
    }
    for (std::size_t cell = 1; cell < text.size() && text[cell] != 0; ++cell) {
        const unsigned glyph = text[cell] - 0x20U;
        if (text[cell] < 0x20U || glyph >= font->glyph_count) {
            continue;
        }
        for (std::uint32_t row = 0; row < 7; ++row) {
            for (std::uint32_t column = 0; column < 8; ++column) {
                if (font->pixels.at((static_cast<std::size_t>(glyph) * font->height + row) * font->width + column) != 0) {
                    put_pixel(strip, x + static_cast<std::int64_t>(cell - 1U) * 8 + column, 10 + static_cast<std::int64_t>(row), text[0]);
                }
            }
        }
    }
}

void plot_offsets(IndexedFrame& frame, const std::vector<DotOffset>& dots) {
    for (const auto offset : dots) {
        if (offset < 0) {
            continue;
        }
        const auto x = offset % playfield_width;
        const auto y = offset / playfield_width;
        put_pixel(frame, x, y, 255);
    }
}

} // namespace

std::vector<DotOffset> animate_effect9_dots(const std::vector<DotOffset>& dots,
                                            const std::int32_t counter,
                                            const std::int32_t start_counter) {
    std::vector<DotOffset> result;
    if (counter <= 0 || counter > 180) {
        return result;
    }
    result.reserve(dots.size());
    const std::int32_t first_frame = std::max<std::int32_t>(100, start_counter);
    for (const auto initial : dots) {
        auto current = static_cast<std::uint16_t>(initial);
        if (current == 1) {
            continue;
        }
        for (std::int32_t frame = first_frame; frame <= counter; ++frame) {
            current = static_cast<std::uint16_t>(current + 4U);
            if (current % playfield_width >= 315U) {
                current = 1;
                break;
            }
        }
        if (current != 1) {
            result.push_back(current);
        }
    }
    return result;
}

DotTextResult generate_dot_text(const game::MessageRef& message, const engine::SpriteSet& sprites) {
    DotTextResult rejected;
    auto ah = static_cast<std::uint32_t>(message.mode_word >> 8U);
    std::int64_t di = message.position;
    const std::size_t length = terminated_length(message.bytes);
    if (ah <= 2) {
        // cs:15DE gives up on character 31 (0x1E is the last accepted count).
        if (length > 0x1eU) {
            rejected.rejection = DotTextRejection::too_long;
            return rejected;
        }
        const std::uint32_t character_width = ah == 2 ? 8U : (ah == 0 ? 11U : 16U);
        if (character_width * length > 0x140U) {
            rejected.rejection = DotTextRejection::too_wide;
            return rejected;
        }
        const std::int64_t centring = 0x140 - character_width * length;
        di += centring / 2 + 1;
    } else {
        ah -= 3;
    }

    engine::FontKind kind = engine::FontKind::font5;
    std::uint32_t rows = 5;
    std::uint32_t columns = 5;
    std::uint32_t advance = 11;
    switch (ah) {
        case 0:
            kind = engine::FontKind::font5;
            break;
        case 1:
            kind = engine::FontKind::font8;
            rows = 7;
            columns = 7;
            advance = 16;
            break;
        case 2:
            // EP1-8 cs:5925 is a bare retf; there is no font5b fallback.
            rejected.rejection = DotTextRejection::unsupported_font;
            return rejected;
        default:
            rejected.rejection = DotTextRejection::unsupported_font;
            return rejected;
    }
    return plot_text(message.bytes, find_font(sprites, kind), rows, columns, advance, di);
}

DotTextResult generate_dot_line(const game::TextRef& text, const engine::SpriteSet& sprites) {
    DotTextResult rejected;
    if (text.routine == 0x59ac) {
        return plot_text(text.bytes, find_font(sprites, engine::FontKind::font5), 5, 5, 11,
                         text.position);
    }
    if (text.routine == 0x5926) {
        return plot_text(text.bytes, find_font(sprites, engine::FontKind::font8), 7, 7, 16,
                         text.position);
    }
    rejected.rejection = DotTextRejection::unsupported_font;
    return rejected;
}

namespace {

std::array<const engine::Sprite*, 11> big_digits(const engine::SpriteSet& sprites) {
    std::array<const engine::Sprite*, 11> digits{};
    for (std::size_t index = 0; index < digits.size(); ++index) {
        const std::string expected = index < 10 ? "digit_" + std::to_string(index) : "digit_blank";
        const auto found = std::find_if(sprites.sprites.begin(), sprites.sprites.end(),
                                        [&](const engine::Sprite& sprite) {
                                            return sprite.kind == engine::SpriteKind::digit &&
                                                   sprite.name == expected;
                                        });
        if (found == sprites.sprites.end() ||
            std::count_if(sprites.sprites.begin(), sprites.sprites.end(),
                          [&](const engine::Sprite& sprite) {
                              return sprite.kind == engine::SpriteKind::digit && sprite.name == expected;
                          }) != 1) {
            throw std::runtime_error("EP1 game score requires exactly one " + expected + " sprite");
        }
        if (found->width != 12 || (found->height != 17 && found->height != 14)) { // 14 in EP4.
            throw std::runtime_error("Big-digit geometry must be 12x17 or 12x14: " + expected);
        }
        digits[index] = &*found;
    }
    return digits;
}

} // namespace

void draw_score_digits(IndexedFrame& frame, const engine::SpriteSet& sprites,
                       const std::uint32_t score, const int overlay_y) {
    validate_indexed_frame(frame);
    const auto digits = big_digits(sprites);

    std::string text = std::to_string(score);
    if (text.size() > digits.size() - 1U) {
        text = text.substr(text.size() - (digits.size() - 1U));
    }
    const std::size_t cells = digits.size() - 1U;
    const std::size_t leading = cells - text.size();
    for (std::size_t cell = 0; cell < cells; ++cell) {
        std::size_t digit = 10;
        if (cell >= leading) {
            const char value = text[cell - leading];
            if (value < '0' || value > '9') {
                throw std::logic_error("Invalid decimal score digit");
            }
            digit = static_cast<std::size_t>(value - '0');
        }
        const std::size_t position = std::min<std::size_t>(10U + cell, 20U);
        blit_sprite(frame, *digits[digit], static_cast<int>(0x4cU + 12U * position), overlay_y);
    }
}

ColorPalette dim_palette(const ColorPalette& palette, const unsigned passes) {
    if (passes == 0) {
        return palette; // The undimmed picture keeps the EXE's eight-bit values.
    }
    ColorPalette result = palette;
    for (auto& component : result) {
        unsigned dac = component >> 2U;
        for (unsigned pass = 0; pass < passes && dac != 0; ++pass) {
            dac -= (dac >> 3U) + 1U;
        }
        component = static_cast<std::uint8_t>((dac << 2U) | (dac >> 4U));
    }
    return result;
}

ColorPalette rise_palette(const ColorPalette& palette, const unsigned passes, const unsigned shift) {
    ColorPalette result = palette;
    for (auto& component : result) {
        const unsigned target = component >> 2U;
        unsigned dac = 0;
        for (unsigned pass = 0; pass < passes && dac < target; ++pass) {
            dac += ((target - dac) >> shift) + 1U;
        }
        component = static_cast<std::uint8_t>((dac << 2U) | (dac >> 4U));
    }
    return result;
}

GamePresentationRenderer::GamePresentationRenderer(const engine::SpriteSet& sprites,
                                                   std::vector<std::uint8_t> playfield_pixels,
                                                   const ColorPalette palette,
                                                   const game::ClassicPhysics& physics)
    : sprites_(&sprites), palette_(palette), base_(std::move(playfield_pixels)), vram_(base_) {
    if (base_.size() != static_cast<std::size_t>(playfield_width) * playfield_height) {
        throw std::invalid_argument("EP1 presentation playfield must be 320x400");
    }
    const std::size_t lamp_records = sprites.count_kind(engine::SpriteKind::lamp);
    if (lamp_records == 0 || lamp_records % 2 != 0) {
        throw std::invalid_argument("EP1 presentation requires lamp A/B record pairs");
    }
    const std::size_t lamp_count = lamp_records / 2U;
    lamp_a_.resize(lamp_count);
    lamp_b_.resize(lamp_count);
    for (std::size_t slot = 0; slot < lamp_count; ++slot) {
        for (const auto record : {std::pair<std::size_t, char>{slot, 'a'}, {slot, 'b'}}) {
            const std::string expected = lamp_name(record.first, record.second);
            const auto found = std::find_if(sprites.sprites.begin(), sprites.sprites.end(),
                                            [&](const engine::Sprite& sprite) {
                                                return sprite.kind == engine::SpriteKind::lamp &&
                                                       sprite.name == expected;
                                            });
            if (found == sprites.sprites.end() ||
                std::count_if(sprites.sprites.begin(), sprites.sprites.end(),
                              [&](const engine::Sprite& sprite) {
                                  return sprite.kind == engine::SpriteKind::lamp &&
                                         sprite.name == expected;
                              }) != 1) {
                throw std::runtime_error("Missing or duplicate EP1 lamp record " + expected);
            }
            (record.second == 'a' ? lamp_a_[slot] : lamp_b_[slot]) = &*found;
        }
    }
    lamp_records_.assign(lamp_count, std::uint8_t{0});

    // EP4 and EP12 have more flippers than keys: those of one side turn together.
    const auto& groups = physics.data().flipper_groups;
    const auto has_flipper = [&](const std::string& prefix) {
        return std::any_of(sprites.sprites.begin(), sprites.sprites.end(), [&](const engine::Sprite& sprite) {
            return sprite.kind == engine::SpriteKind::flipper && std::string_view(sprite.name).starts_with(prefix);
        });
    };
    std::vector<std::string> flipper_names;
    for (std::size_t flipper = 0;; ++flipper) {
        const std::string name = "flipper" + std::to_string(flipper);
        const bool left = flipper < groups.size() ? groups[flipper].left : has_flipper(name + "L_");
        if (flipper >= groups.size() && !left && !has_flipper(name + "R_")) {
            break;
        }
        const auto side = std::find_if(groups.begin(), groups.end(),
                                       [left](const engine::FlipperGroupData& group) { return group.left == left; });
        flipper_groups_.push_back(flipper < groups.size() ? flipper : static_cast<std::size_t>(side - groups.begin()));
        flipper_names.push_back(name + (left ? "L_" : "R_"));
    }
    flipper_frames_.resize(flipper_names.size());
    flipper_records_.assign(flipper_frames_.size(), -1);
    for (std::size_t group = 0; group < flipper_frames_.size(); ++group) {
        const std::string& prefix = flipper_names[group];
        std::vector<std::pair<int, const engine::Sprite*>> frames;
        for (const auto& sprite : sprites.sprites) {
            if (sprite.kind != engine::SpriteKind::flipper ||
                !std::string_view(sprite.name).starts_with(prefix)) {
                continue;
            }
            const std::string_view suffix(std::string_view(sprite.name).substr(prefix.size()));
            int number = -1;
            const auto parsed = std::from_chars(suffix.data(), suffix.data() + suffix.size(), number);
            if (parsed.ec != std::errc{} || parsed.ptr != suffix.data() + suffix.size() || number < 0 ||
                number > 9) {
                throw std::runtime_error("Invalid flipper sprite frame name: " + sprite.name);
            }
            frames.emplace_back(number, &sprite);
        }
        std::sort(frames.begin(), frames.end(), [](const auto& left, const auto& right) {
            return left.first < right.first;
        });
        for (std::size_t index = 0; index < frames.size(); ++index) {
            if (frames[index].first != static_cast<int>(index) ||
                (index != 0 && frames[index].first == frames[index - 1U].first)) {
                throw std::runtime_error("Flipper sprite frames are not contiguous and unique");
            }
            flipper_frames_[group].push_back(frames[index].second);
        }
        if (flipper_frames_[group].empty()) {
            throw std::runtime_error("Missing flipper sprites for EP1 presentation");
        }
    }

    for (const auto& sequence : sprites.sequences) {
        if (sequence.kind != engine::SpriteKind::animation) {
            continue;
        }
        auto& frames = animation_frames_.emplace_back();
        for (const auto index : sequence.sprite_indices) {
            frames.push_back(&sprites.sprites.at(index));
        }
    }
    for (const auto& sprite : sprites.sprites) {
        if (sprite.kind == engine::SpriteKind::centre) {
            centre_sprites_[std::string_view(sprite.name).starts_with("centre_on_") ? 1 : 0].push_back(&sprite);
        }
    }
    animation_records_.assign(animation_frames_.size(), -1);
    if (physics.data().plunger.sprite_row != 0) {
        const auto found = std::find_if(
            sprites.sprites.begin(), sprites.sprites.end(),
            [](const engine::Sprite& sprite) { return sprite.kind == engine::SpriteKind::plunger; });
        plunger_ = found == sprites.sprites.end() ? nullptr : &*found;
    }

    for (const auto& sprite : sprites.sprites) {
        if (sprite.kind == engine::SpriteKind::ball && sprite.width == physics.data().ball.width &&
            sprite.height == physics.data().ball.height) {
            if (ball_template_ != nullptr && !physics.data().ball.pixels_by_ball.empty()) {
                continue; // Its pixels come from the physics, whatever the ball.
            }
            if (ball_template_ != nullptr) {
                throw std::runtime_error("Ambiguous EP1 presentation ball template");
            }
            ball_template_ = &sprite;
        }
    }
    if (ball_template_ == nullptr) {
        throw std::runtime_error("Missing EP1 presentation ball template");
    }
}

void GamePresentationRenderer::reset() {
    std::copy(base_.begin(), base_.end(), vram_.begin());
    std::fill(lamp_records_.begin(), lamp_records_.end(), std::uint8_t{0});
    std::fill(flipper_records_.begin(), flipper_records_.end(), -1);
    std::fill(animation_records_.begin(), animation_records_.end(), -1);
    centre_record_.reset();
    playfield_digits_.clear();
    plunger_record_ = 0;
    lamp_update_serial_ = 0;
    lamp_update_serial_valid_ = false;
}

const engine::Sprite& GamePresentationRenderer::lamp_sprite(const std::size_t slot,
                                                             const std::uint8_t record) const {
    if (slot >= lamp_a_.size() || (record != 1 && record != 2)) {
        throw std::out_of_range("EP1 lamp A/B record is out of range");
    }
    return *(record == 1 ? lamp_a_[slot] : lamp_b_[slot]);
}

void GamePresentationRenderer::blit_lamp(const std::size_t slot, const std::uint8_t record) {
    const auto& sprite = lamp_sprite(slot, record);
    lamp_records_[slot] = record;
    if (sprite.dummy) {
        return;
    }
    blit_opaque(vram_, playfield_width, playfield_height, sprite, sprite.x, sprite.y, true);
}

bool GamePresentationRenderer::sync_lamps(const game::PresentationState& presentation) {
    // EP2 has lamp states without a sprite after its last drawn slot, and EP13
    // three sprites after its last state: nothing ever lights those.
    const std::size_t lamps = std::min(presentation.lamp_sprites.size(), lamp_records_.size());
    if (lamps == 0) {
        throw std::invalid_argument("The presentation has no lamp state");
    }
    bool back_to_playfield = false;
    for (std::size_t slot = 0; slot < lamps; ++slot) {
        const auto drawn = presentation.lamp_sprites[slot];
        if (drawn > 2) {
            throw std::invalid_argument("EP1 lampSprites must be 0, 1 or 2");
        }
        back_to_playfield = back_to_playfield || (drawn == 0 && lamp_records_[slot] != 0);
    }
    if (back_to_playfield) {
        reset();
        // A new-game/reset restores the bare playfield, then the surviving
        // records in slot order. sync_flippers sees -1 and restores every flipper.
        for (std::size_t slot = 0; slot < lamps; ++slot) {
            if (presentation.lamp_sprites[slot] != 0) {
                blit_lamp(slot, presentation.lamp_sprites[slot]);
            }
        }
        lamp_update_serial_ = presentation.lamp_update_serial;
        lamp_update_serial_valid_ = true;
        return true;
    }

    if (!lamp_update_serial_valid_ || lamp_update_serial_ != presentation.lamp_update_serial) {
        // Consume each producer batch once. Full/camera/repeated renders of the
        // same frame must not blit old lamps over an unchanged flipper again.
        for (const auto& draw : presentation.lamp_draws) {
            if (draw.slot >= presentation.lamp_sprites.size()) {
                throw std::out_of_range("Lamp draw slot is out of range");
            }
            if (draw.slot >= lamp_records_.size()) {
                continue;
            }
            blit_lamp(draw.slot, draw.sprite);
        }
    }
    // Also covers state loads and direct synthetic PresentationState changes.
    for (std::size_t slot = 0; slot < lamps; ++slot) {
        const auto drawn = presentation.lamp_sprites[slot];
        if (drawn != 0 && lamp_records_[slot] != drawn) {
            blit_lamp(slot, drawn);
        }
    }
    lamp_update_serial_ = presentation.lamp_update_serial;
    lamp_update_serial_valid_ = true;
    return false;
}

void GamePresentationRenderer::sync_animations(const game::PresentationState& presentation) {
    for (std::size_t index = 0; index < presentation.animations.size(); ++index) {
        const auto& frame = presentation.animations[index];
        if (!frame || animation_records_.at(index) == *frame) {
            continue;
        }
        const auto& sprite = *animation_frames_[index].at(*frame);
        blit_opaque(vram_, playfield_width, playfield_height, sprite, sprite.x, sprite.y);
        animation_records_[index] = *frame;
    }
    if (presentation.centre_shown && presentation.centre_shown != centre_record_) {
        centre_record_ = presentation.centre_shown;
        for (const auto* sprite : centre_sprites_[*centre_record_ ? 1 : 0]) {
            blit_opaque(vram_, playfield_width, playfield_height, *sprite, sprite->x, sprite->y);
        }
    }
    if (presentation.playfield_digits != playfield_digits_) {
        const auto digits = big_digits(*sprites_);
        for (const auto& digit : presentation.playfield_digits) {
            const auto& sprite = *digits.at(digit.glyph);
            blit_opaque(vram_, playfield_width, playfield_height, sprite, digit.x, digit.y);
        }
        playfield_digits_ = presentation.playfield_digits;
    }
}

// The plunger sinks by one row at a time, over its own previous drawings (EP1 cs:0B70).
void GamePresentationRenderer::sync_plunger(const game::ClassicPhysics& physics) {
    const auto& data = physics.data().plunger;
    if (plunger_ == nullptr) {
        return;
    }
    const int target = physics.plunger_charge() >> data.sprite_shift;
    if (target == plunger_record_) {
        return;
    }
    for (int row = target < plunger_record_ ? target == 0 ? 0 : plunger_record_ : plunger_record_ + 1; row <= target;
         ++row) {
        blit_opaque(vram_, playfield_width, playfield_height, *plunger_, plunger_->x, data.sprite_row + row);
    }
    plunger_record_ = target;
}

void GamePresentationRenderer::sync_flippers(const game::ClassicPhysics& physics) {
    for (std::size_t group = 0; group < flipper_frames_.size(); ++group) {
        const auto& frames = flipper_frames_[group];
        const int selected = game::ClassicPhysics::sprite_frame(physics.flippers()[flipper_groups_[group]].angle,
                                                                static_cast<int>(frames.size()));
        if (flipper_records_[group] == selected) {
            continue;
        }
        const auto& sprite = *frames[static_cast<std::size_t>(selected)];
        blit_opaque(vram_, playfield_width, playfield_height, sprite, sprite.x, sprite.y);
        flipper_records_[group] = selected;
    }
}

void GamePresentationRenderer::draw_message(IndexedFrame& window,
                                             const game::PresentationState& presentation) const {
    if (presentation.strict_dmd) {
        // The kernel's last plot is authoritative: never fall back to, or mix in,
        // the legacy text approximation below.
        const auto& strict = *presentation.strict_dmd;
        if (strict.visible) {
            const auto color = strict.color.value_or(std::array{strict.grey, strict.grey, strict.grey});
            std::transform(color.begin(), color.end(), window.palette.begin() + 255 * 3, [](const std::uint8_t part) {
                return static_cast<std::uint8_t>((part << 2U) | (part >> 4U));
            });
            for (const auto dot : strict.dots) {
                put_pixel(window, dot % playfield_width, dot / playfield_width, 255);
            }
        }
        return;
    }
    if (!presentation.message ||
        (presentation.message->effect_support != game::MessageEffectSupport::static_only &&
         presentation.message->effect_support != game::MessageEffectSupport::animated)) {
        return;
    }
    const auto& message = *presentation.message;
    auto main = generate_dot_text(message, *sprites_);
    if (main.rejection != DotTextRejection::none) {
        return;
    }
    const bool main_was_empty = main.dots.empty();
    std::vector<DotOffset> dots = std::move(main.dots);
    const bool effect9 = message.mode == 9 &&
                         message.effect_support == game::MessageEffectSupport::animated;
    if (effect9) {
        dots = animate_effect9_dots(dots, message.counter);
    }
    for (const auto& text : presentation.texts) {
        // after_renders is the first eligible rules-render ordinal (append at
        // completed render k stamps k+1), not the number of platform render calls.
        if (text.message_serial != message.serial || text.after_renders < 0 ||
            text.after_renders > message.render_frames) {
            continue;
        }
        auto line = generate_dot_line(text, *sprites_);
        if (line.rejection != DotTextRejection::none) {
            continue;
        }
        if (effect9) {
            if (message.counter <= 0 || message.counter > 180) {
                // Match animate_effect9_dots without evaluating line_start first:
                // extreme synthetic counter/render values must not overflow int64.
                line.dots.clear();
            } else {
                // Eligibility gives 0 <= after_renders <= render_frames. With the
                // counter restricted to 1..180, this expression and the final cast
                // are representable even for extreme synthetic render_frames.
                const auto line_start = static_cast<std::int32_t>(std::max<std::int64_t>(
                    100, text.after_renders + (message.counter - message.render_frames)));
                line.dots = animate_effect9_dots(line.dots, message.counter, line_start);
            }
        }
        dots.insert(dots.end(), line.dots.begin(), line.dots.end());
    }
    // Preserve the previous no-output palette/BMP behavior when an empty main had
    // no appended dots either (before clipping). A nonempty main keeps its historical DAC write
    // even if animation subsequently kills every dot.
    if (main_was_empty && dots.empty()) {
        return;
    }
    // dmd_message sets DAC 255 to white for EP1's window plotter.
    window.palette[255U * 3U] = 255;
    window.palette[255U * 3U + 1U] = 255;
    window.palette[255U * 3U + 2U] = 255;
    plot_offsets(window, dots);
}

IndexedFrame GamePresentationRenderer::append_strip(IndexedFrame window,
                                                     const game::PresentationState& presentation) const {
    IndexedFrame strip{playfield_width, strip_rows,
                       std::vector<std::uint8_t>(playfield_width * strip_rows, std::uint8_t{0x2f}),
                       window.palette};
    for (std::uint32_t x = 0; x < playfield_width; ++x) {
        strip.pixels[x] = std::uint8_t{0x23};
    }
    // EP1 dmd_clear: rows 1..18, first 196 pixels. The fill is also 0x2f.
    for (std::uint32_t y = 1; y <= 18; ++y) {
        std::fill_n(strip.pixels.begin() + static_cast<std::size_t>(y) * playfield_width, 196,
                    std::uint8_t{0x2f});
    }
    const std::uint32_t score = presentation.current_player < presentation.scores.size()
                                    ? presentation.panel_score.value_or(presentation.scores[presentation.current_player])
                                    : 0;
    if (!presentation.demo) {
        draw_score_digits(strip, *sprites_, score, 2);
    }
    if (presentation.status_panel) {
        // cs:3B3B..3B5A: cells 0 and 8 of the text row that starts at scan line 10.
        draw_panel_text(strip, *sprites_, presentation.status_panel->ball, 0);
        draw_panel_text(strip, *sprites_, presentation.status_panel->player, 64);
    }
    if (presentation.pause_banner) {
        // cs:49DE copies every pixel, background included, at the banner's own place.
        for (const auto& sprite : sprites_->sprites) {
            if (sprite.kind != engine::SpriteKind::pause_banner) {
                continue;
            }
            for (std::uint32_t row = 0; row < sprite.height; ++row) {
                for (std::uint32_t column = 0; column < sprite.width; ++column) {
                    put_pixel(strip, sprite.x + static_cast<std::int64_t>(column),
                              sprite.y + static_cast<std::int64_t>(row),
                              sprite.pixels.at(static_cast<std::size_t>(row) * sprite.width + column));
                }
            }
        }
    }

    IndexedFrame output{window.width, window.height + strip.height, {}, window.palette};
    output.pixels.reserve(static_cast<std::size_t>(output.width) * output.height);
    output.pixels.insert(output.pixels.end(), window.pixels.begin(), window.pixels.end());
    output.pixels.insert(output.pixels.end(), strip.pixels.begin(), strip.pixels.end());
    return output;
}

// EP11 cs:3EFD..3F77.
IndexedFrame GamePresentationRenderer::append_dot_panel(IndexedFrame window, const game::DotPanel& panel) {
    IndexedFrame strip{playfield_width, dot_panel_rows,
                       std::vector<std::uint8_t>(playfield_width * dot_panel_rows, panel.visible ? panel.ground : std::uint8_t{0}),
                       window.palette};
    if (panel.visible) {
        std::fill_n(strip.pixels.begin(), playfield_width, panel.first_row);
        for (std::size_t index = 0; index < panel.dots.size(); ++index) {
            put_pixel(strip, panel.dots[index] % playfield_width, panel.dots[index] / playfield_width,
                      panel.colors.at(index));
        }
    }
    window.pixels.insert(window.pixels.end(), strip.pixels.begin(), strip.pixels.end());
    window.height += dot_panel_rows;
    if (panel.red) {
        window.palette[255U * 3U] = static_cast<std::uint8_t>((*panel.red << 2U) | (*panel.red >> 4U));
        window.palette[255U * 3U + 1U] = 0;
        window.palette[255U * 3U + 2U] = 0;
    }
    return window;
}

IndexedFrame GamePresentationRenderer::render(const game::ClassicPhysics& physics,
                                               const bool full, const int camera_y) {
    const auto* rules = physics.rules();
    const auto* presentation = rules == nullptr ? nullptr : rules->presentation();
    if (presentation == nullptr) {
        throw std::logic_error("GamePresentationRenderer requires an additive PresentationState");
    }
    sync_lamps(*presentation);
    sync_animations(*presentation);
    sync_plunger(physics);
    sync_flippers(physics);

    const auto undimmed = presentation->palette_rise_passes
                              ? rise_palette(palette_, *presentation->palette_rise_passes, presentation->palette_rise_shift)
                              : palette_;
    IndexedFrame composed{playfield_width, playfield_height, vram_,
                          dim_palette(undimmed, presentation->palette_dim_passes)};
    for (const auto& color : presentation->palette_colors) {
        const std::array<std::uint8_t, 3> dac{color.red, color.green, color.blue};
        for (std::size_t part = 0; part < dac.size(); ++part) {
            composed.palette[color.index * 3U + part] =
                static_cast<std::uint8_t>((dac[part] << 2U) | (dac[part] >> 4U));
        }
    }
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        if (physics.balls()[index].active != 1) {
            continue;
        }
        auto ball = *ball_template_;
        ball.pixels = physics.composited_ball_pixels(index);
        blit_sprite(composed, ball, physics.balls()[index].x, physics.balls()[index].y);
    }
    if (!full && presentation->view) {
        // The panel starts on the video line after the split, two lines making a row.
        const auto rows = std::min<std::uint32_t>((presentation->view->split_line + 1U) / 2U, camera_height);
        auto window = extract_camera(composed, rows, presentation->view->scroll);
        IndexedFrame screen;
        if (presentation->dot_panel) {
            screen = append_dot_panel(std::move(window), *presentation->dot_panel);
        } else {
            draw_message(window, *presentation);
            screen = append_strip(std::move(window), *presentation);
        }
        screen.height = camera_height;
        screen.pixels.resize(static_cast<std::size_t>(screen.width) * camera_height);
        return screen;
    }
    IndexedFrame window = full ? std::move(composed)
                               : extract_camera(composed, camera_height, camera_y);
    if (presentation->dot_panel) {
        return append_dot_panel(std::move(window), *presentation->dot_panel);
    }
    draw_message(window, *presentation);
    return append_strip(std::move(window), *presentation);
}

} // namespace epic::platform
