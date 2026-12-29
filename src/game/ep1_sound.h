#pragma once

// EP1's sound words and their per-frame block cs:0898..09D6, reconstructed from
// static disassembly. Rules request sounds; tick() decides when, and at which live
// rate (DS 0x0ADC), the original would call its play routine cs:014A.

#include <cstdint>
#include <vector>

namespace epic::game {

// One cs:014A call: the full AX word (AL sample, AH high nibble explicit pan).
struct Ep1SoundCall {
    std::uint16_t ax = 0;
    std::uint16_t rate = 0;
    bool operator==(const Ep1SoundCall&) const = default;
};

class Ep1SoundDriver {
public:
    static constexpr std::uint16_t default_rate = 11000; // 0x2AF8.

    // mov [0x12],ax: one pending sound; a later request replaces it.
    void queue(std::uint16_t ax) noexcept { queued_ = ax; }
    // The flippers also clear the delay word [0x14] (cs:3D1F/3DBD).
    void queue_without_delay(std::uint16_t ax) noexcept;
    bool queue_empty() const noexcept { return queued_ == no_sound; }
    // [0x0ADC]=rate, [0x0ADF]=ax: played by the next tick. The rate then stays.
    void play_once(std::uint16_t ax, std::uint16_t rate) noexcept;
    // Every 8 frames +2000 Hz and step_ax; at 24000 back to 11000 and end_ax (0: none).
    void sweep_up(std::uint16_t step_ax, std::uint16_t end_ax, std::uint16_t rate) noexcept;
    // Every 16 frames -1000 Hz and step_ax; silently back to 11000 at 3000. The
    // counter is a byte: a sweep lasting past 255 frames stops there and leaves
    // its rate, which happens from 19000 Hz up (drop-target bank).
    void sweep_down(std::uint16_t step_ax, std::uint16_t rate) noexcept;

    // cs:2D28..2D37, the android activation: ends both sweeps, then sound 18 every
    // 32 frames at +500 Hz, silently back to 11000 at 10500. While it runs it also
    // cancels any sweep started meanwhile, but keeps the rate that sweep wrote.
    void activation(std::uint16_t rate) noexcept;

    // Live DS 0x0ADC, also used by the direct calls of the dot-matrix effects.
    std::uint16_t rate() const noexcept { return rate_; }

    // One pass of cs:0898..09D6, once per frame before the sensors.
    std::vector<Ep1SoundCall> tick();

private:
    static constexpr std::uint16_t no_sound = 0xffff;

    std::uint16_t queued_ = no_sound;  // 0x12
    std::uint16_t delay_ = 0;          // 0x14
    std::uint16_t rate_ = default_rate; // 0x0ADC
    std::uint8_t up_counter_ = 0;      // 0x0ADE
    std::uint16_t once_ax_ = 0;        // 0x0ADF
    std::uint16_t up_step_ax_ = 0;     // 0x0AE1
    std::uint16_t up_end_ax_ = 0;      // 0x0AE3
    std::uint8_t activation_counter_ = 0; // 0x0AE5
    std::uint8_t down_counter_ = 0;    // 0x0AE6
    std::uint16_t down_step_ax_ = 0;   // 0x0AE7
};

} // namespace epic::game
