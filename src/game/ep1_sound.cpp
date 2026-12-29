#include "game/ep1_sound.h"

#include <utility>

namespace epic::game {

void Ep1SoundDriver::queue_without_delay(const std::uint16_t ax) noexcept {
    queued_ = ax;
    delay_ = 0;
}

void Ep1SoundDriver::play_once(const std::uint16_t ax, const std::uint16_t rate) noexcept {
    rate_ = rate;
    once_ax_ = ax;
}

void Ep1SoundDriver::sweep_up(const std::uint16_t step_ax, const std::uint16_t end_ax,
                              const std::uint16_t rate) noexcept {
    up_counter_ = 1;
    up_step_ax_ = step_ax;
    up_end_ax_ = end_ax;
    rate_ = rate;
}

void Ep1SoundDriver::sweep_down(const std::uint16_t step_ax, const std::uint16_t rate) noexcept {
    down_counter_ = 1;
    down_step_ax_ = step_ax;
    rate_ = rate;
}

void Ep1SoundDriver::activation(const std::uint16_t rate) noexcept {
    up_counter_ = 0;
    down_counter_ = 0;
    activation_counter_ = 1;
    rate_ = rate;
}

std::vector<Ep1SoundCall> Ep1SoundDriver::tick() {
    std::vector<Ep1SoundCall> calls;

    // cs:0898..08DD. A flipper sound (AL=4) is dropped during a sweep. The delay
    // counts down only while a sound is waiting, as in the original.
    if (queued_ != no_sound) {
        const bool drop = (up_counter_ != 0 || down_counter_ != 0) && (queued_ & 0xffU) == 4U;
        if (drop || delay_ == 0) {
            if (!drop) {
                calls.push_back({queued_, default_rate});
            }
            delay_ = 5;
            queued_ = no_sound;
        }
        --delay_;
    }

    // cs:08E1..0922.
    if (activation_counter_ != 0) {
        ++activation_counter_;
        down_counter_ = 0;
        up_counter_ = 0;
        if ((activation_counter_ & 31U) == 1U) {
            rate_ = static_cast<std::uint16_t>(rate_ + 500U);
            if (rate_ >= 10500U) {
                rate_ = default_rate;
                activation_counter_ = 0;
            } else {
                calls.push_back({18, rate_});
            }
        }
    }

    // cs:0923..0970.
    if (up_counter_ != 0) {
        ++up_counter_;
        if ((up_counter_ & 7U) == 1U) {
            rate_ = static_cast<std::uint16_t>(rate_ + 2000U);
            if (rate_ >= 24000U) {
                rate_ = default_rate;
                up_counter_ = 0;
                if (up_end_ax_ != 0) {
                    calls.push_back({std::exchange(up_end_ax_, std::uint16_t{0}), rate_});
                }
            } else {
                calls.push_back({up_step_ax_, rate_});
            }
        }
    }

    // cs:0975..09C2. Every producer clears the end sound DS 0x0AE9.
    if (down_counter_ != 0) {
        ++down_counter_;
        if ((down_counter_ & 15U) == 1U) {
            rate_ = static_cast<std::uint16_t>(rate_ - 1000U);
            if (rate_ > 3000U) {
                calls.push_back({down_step_ax_, rate_});
            } else {
                rate_ = default_rate;
                down_counter_ = 0;
            }
        }
    }

    // cs:09C7..09D6.
    if (once_ax_ != 0) {
        calls.push_back({std::exchange(once_ax_, std::uint16_t{0}), rate_});
    }
    return calls;
}

} // namespace epic::game
