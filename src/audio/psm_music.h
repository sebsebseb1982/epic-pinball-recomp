#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

struct openmpt_module;

namespace epic::audio {

// Numeric and string metadata are copied while the module is owned by the
// control thread.  In particular, no libopenmpt string pointer is retained.
struct PsmMetadata {
    std::string type;
    std::string title;
    std::string subsong_name;
    std::int32_t channels = 0;
    std::int32_t orders = 0;
    std::int32_t subsongs = 0;
    double duration_seconds = 0.0;
};

struct PsmMusicOptions {
    std::uint32_t sample_rate = 48000;
    std::size_t block_frames = 1024;
    // OPENMPT_MODULE_RENDER_INTERPOLATIONFILTER_LENGTH: 0 selects the
    // library default; 1 selects classic zero-order-hold/no interpolation.
    std::int32_t interpolation_filter_length = 0;
};

// Small C-API wrapper for offline and serialized real-time PSM rendering.
// Construction, metadata queries, seeking and terminal stop/destruction are
// control-thread operations. Pause/resume may instead run inside the SDL callback
// when commands are serialized and the control thread does not access the instance.
// render() only reads into the already allocated scratch/output buffers; it never
// creates or destroys a module. As with libopenmpt itself, one instance must not
// be accessed concurrently. stop() must be called after any audio callback using
// the instance has stopped.
class PsmMusic {
public:
    explicit PsmMusic(std::span<const std::byte> file_data,
                      PsmMusicOptions options = {});
    ~PsmMusic();

    PsmMusic(const PsmMusic&) = delete;
    PsmMusic& operator=(const PsmMusic&) = delete;
    PsmMusic(PsmMusic&&) = delete;
    PsmMusic& operator=(PsmMusic&&) = delete;

    // Render at most left.size() stereo frames.  The complete output spans are
    // zero-filled first, including any tail not produced by libopenmpt.  The
    // return value is the number of frames actually produced; paused or stopped
    // instances return zero and leave silence.  No allocation is performed on
    // this path.
    std::size_t render(std::span<float> left, std::span<float> right);

    void pause() noexcept { paused_ = true; }
    void resume() noexcept { paused_ = false; }
    bool paused() const noexcept { return paused_; }

    // Stop and destroy the module.  This is deliberately separate from pause:
    // pause preserves the current position, while stop is terminal.
    void stop() noexcept;
    bool stopped() const noexcept { return module_ == nullptr; }

    // Control-thread metadata query.  Every returned C string is copied and
    // released with openmpt_free_string before this function returns.
    PsmMetadata query_metadata() const;
    const PsmMetadata& metadata() const noexcept { return metadata_; }

    double position_seconds() const;
    double seek_seconds(double seconds);
    std::uint64_t rendered_frames() const noexcept { return rendered_frames_; }
    std::uint32_t output_rate() const noexcept { return options_.sample_rate; }
    std::size_t block_capacity() const noexcept { return options_.block_frames; }
    std::int32_t interpolation_filter_length() const noexcept {
        return options_.interpolation_filter_length;
    }
    std::int32_t repeat_count() const;

private:
    static PsmMetadata query_metadata(openmpt_module* module);
    void configure(openmpt_module* module) const;

    openmpt_module* module_ = nullptr;
    PsmMusicOptions options_{};
    PsmMetadata metadata_{};
    std::vector<float> scratch_left_;
    std::vector<float> scratch_right_;
    bool paused_ = false;
    std::uint64_t rendered_frames_ = 0;
};

} // namespace epic::audio
