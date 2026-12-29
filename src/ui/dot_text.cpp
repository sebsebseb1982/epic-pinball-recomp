#include "ui/dot_text.h"

#include "ui/menu_host.h"

#include <algorithm>
#include <stdexcept>

namespace epic::ui {
namespace {

constexpr std::int16_t departure = 0xaa;
constexpr std::int16_t departure_sound = 0xad;
constexpr std::uint16_t row = screen_width;

} // namespace

DotText::DotText(const core::IntroFile& fonts, const std::span<const std::uint16_t, 50> scatter) : fonts_(fonts) {
    std::copy(scatter.begin(), scatter.end(), scatter_.begin());
}

void DotText::write(const Font font, const std::string_view text, std::uint16_t position, const Colours colours) {
    if (lines_.size() == maximum_lines) {
        throw std::logic_error("Too many lines of dots");
    }
    const std::size_t before = dots_.size();
    std::uint8_t colour = colours.first;
    const unsigned columns = font == Font::large ? 7 : 5;
    for (const char character : text) {
        const auto glyph = font == Font::large ? fonts_.large_glyph(character) : fonts_.small_glyph(character);
        for (unsigned column = 0; column < columns; ++column) {
            auto at = position;
            for (const auto bits : glyph) {
                if ((std::to_integer<unsigned>(bits) & (0x80U >> column)) != 0) {
                    dots_.push_back({at, colour, false});
                    colour = colour >= colours.last ? colours.first : static_cast<std::uint8_t>(colour + 1U);
                }
                at = static_cast<std::uint16_t>(at + 2 * row);
            }
            position = static_cast<std::uint16_t>(position + 2);
        }
        position = static_cast<std::uint16_t>(position + 2);
    }
    lines_.push_back(dots_.size() - before);
}

void DotText::start(const Font font, const std::string_view text, const std::uint16_t position,
                    const Colours colours, const DotEffect effect) {
    dots_.clear();
    lines_.clear();
    effects_[0] = effect;
    write(font, text, position, colours);
    clock_ = 1;
}

void DotText::append(const Font font, const std::string_view text, const std::uint16_t position,
                     const Colours colours) {
    write(font, text, position, colours);
}

void DotText::start_logo(const std::uint8_t colour) {
    dots_.clear();
    lines_.clear();
    for (const auto position : fonts_.logo()) {
        dots_.push_back({position, colour, false});
    }
    lines_.push_back(dots_.size());
    effects_[0] = DotEffect::still;
    clock_ = 1;
}

void DotText::set_effects(const std::initializer_list<DotEffect> effects) {
    std::copy(effects.begin(), effects.end(), effects_.begin());
}

void DotText::set_effects(const std::size_t count, const DotEffect effect) {
    std::fill_n(effects_.begin(), std::min(count, effects_.size()), effect);
}

void DotText::clear() noexcept {
    for (auto& dot : dots_) {
        dot.gone = true;
    }
}

std::size_t DotText::visible_dots() const noexcept {
    return static_cast<std::size_t>(std::count_if(dots_.begin(), dots_.end(), [](const Dot& dot) { return !dot.gone; }));
}

bool DotText::inside(const std::uint16_t position) const noexcept {
    const unsigned x = position % row;
    const unsigned y = position / row;
    return x >= window_.left && x <= window_.right && y >= window_.top && y < window_.bottom;
}

void DotText::move(const std::function<void(int)>& play_sound) {
    std::size_t first = 0;
    for (std::size_t line = 0; line < lines_.size(); ++line) {
        const auto dots = std::span<Dot>(dots_).subspan(first, lines_[line]);
        first += dots.size();
        const auto effect = effects_[line];
        if (effect == DotEffect::still) {
            continue;
        }
        // Every moving line advances the shared clock, so the last ones leave first.
        ++clock_;
        if (clock_ < departure) {
            continue;
        }
        if (clock_ == departure_sound) {
            play_sound(effect == DotEffect::scatter ? 2 : 1);
        }
        std::size_t speed = 0;
        for (auto& dot : dots) {
            const auto scatter = scatter_[speed];
            speed = (speed + 1) % scatter_.size();
            if (dot.gone) {
                continue;
            }
            const auto move_by = [&](const int delta) {
                dot.position = static_cast<std::uint16_t>(dot.position + delta);
            };
            const auto x = [&]() { return dot.position % row; };
            const auto y = [&]() { return dot.position / row; };
            switch (effect) {
            case DotEffect::scatter:
                move_by(scatter);
                dot.gone = !inside(dot.position);
                break;
            case DotEffect::up:
                move_by(-4 * static_cast<int>(row));
                dot.gone = y() <= window_.top;
                break;
            case DotEffect::left:
                move_by(-4);
                dot.gone = x() <= window_.left;
                break;
            case DotEffect::right:
                move_by(4);
                dot.gone = x() >= window_.right;
                break;
            case DotEffect::down:
                move_by(4 * static_cast<int>(row));
                dot.gone = y() >= window_.bottom;
                break;
            case DotEffect::still:
                break;
            }
        }
    }
}

void DotText::draw(const std::span<std::uint8_t> page, std::vector<std::uint16_t>& drawn) const {
    for (const auto position : drawn) {
        page[position] = ground;
    }
    drawn.clear();
    for (const auto& dot : dots_) {
        if (!dot.gone && dot.position < page.size()) {
            page[dot.position] = dot.colour;
            drawn.push_back(dot.position);
        }
    }
}

} // namespace epic::ui
