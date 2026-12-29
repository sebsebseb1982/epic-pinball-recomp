#include "audio/psm_music.h"

#include <libopenmpt/libopenmpt.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace epic::audio {
namespace {

struct ModuleGuard {
    openmpt_module* module = nullptr;
    ~ModuleGuard() {
        if (module != nullptr) {
            openmpt_module_destroy(module);
        }
    }
};

struct StringGuard {
    const char* value = nullptr;
    ~StringGuard() {
        if (value != nullptr) {
            openmpt_free_string(value);
        }
    }
};

std::string copy_string(const char* value) {
    StringGuard guard{value};
    return value == nullptr ? std::string() : std::string(value);
}

[[noreturn]] void metadata_error(const char* field) {
    throw std::runtime_error(std::string("libopenmpt returned invalid ") + field);
}

} // namespace

PsmMusic::PsmMusic(const std::span<const std::byte> file_data, const PsmMusicOptions options)
    : options_(options) {
    if (file_data.empty()) {
        throw std::invalid_argument("PSM module data is empty");
    }
    if (options_.sample_rate == 0 ||
        options_.sample_rate > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
        throw std::invalid_argument("PSM sample rate is outside the C API range");
    }
    if (options_.block_frames == 0 ||
        options_.block_frames > std::numeric_limits<std::size_t>::max() / sizeof(float)) {
        throw std::invalid_argument("PSM render block capacity is invalid");
    }
    if (options_.interpolation_filter_length < 0) {
        throw std::invalid_argument("PSM interpolation filter length cannot be negative");
    }

    // All allocation and module creation happens here, on the caller's control
    // thread, before any render call can be made.
    scratch_left_.resize(options_.block_frames);
    scratch_right_.resize(options_.block_frames);

    int error = OPENMPT_ERROR_OK;
    const char* error_message = nullptr;
    openmpt_module* created = openmpt_module_create_from_memory2(
        file_data.data(), file_data.size(), nullptr, nullptr, nullptr, nullptr,
        &error, &error_message, nullptr);
    ModuleGuard guard{created};
    const std::string error_text = copy_string(error_message);
    if (created == nullptr) {
        throw std::runtime_error("Cannot create PSM module (libopenmpt error " +
                                 std::to_string(error) + "): " +
                                 (error_text.empty() ? "unknown error" : error_text));
    }

    configure(created);
    metadata_ = query_metadata(created);
    module_ = created;
    guard.module = nullptr;
}

PsmMusic::~PsmMusic() {
    stop();
}

void PsmMusic::configure(openmpt_module* module) const {
    if (openmpt_module_set_repeat_count(module, -1) != 1) {
        throw std::runtime_error("Cannot enable infinite PSM repeat");
    }
    if (openmpt_module_set_render_param(
            module, OPENMPT_MODULE_RENDER_INTERPOLATIONFILTER_LENGTH,
            options_.interpolation_filter_length) != 1) {
        throw std::runtime_error("Cannot set PSM interpolation filter length");
    }
}

PsmMetadata PsmMusic::query_metadata(openmpt_module* module) {
    if (module == nullptr) {
        throw std::invalid_argument("Cannot query a null PSM module");
    }
    PsmMetadata result;
    // Copy every string before checking numeric results so all error paths
    // release the corresponding libopenmpt allocation as well.
    result.type = copy_string(openmpt_module_get_metadata(module, "type"));
    result.title = copy_string(openmpt_module_get_metadata(module, "title"));
    result.subsong_name = copy_string(openmpt_module_get_subsong_name(module, 0));
    result.channels = openmpt_module_get_num_channels(module);
    result.orders = openmpt_module_get_num_orders(module);
    result.subsongs = openmpt_module_get_num_subsongs(module);
    result.duration_seconds = openmpt_module_get_duration_seconds(module);
    if (result.channels < 0) {
        metadata_error("channel count");
    }
    if (result.orders < 0) {
        metadata_error("order count");
    }
    if (result.subsongs < 0) {
        metadata_error("subsong count");
    }
    if (std::isnan(result.duration_seconds) || result.duration_seconds < 0.0) {
        metadata_error("duration");
    }
    return result;
}

PsmMetadata PsmMusic::query_metadata() const {
    if (module_ == nullptr) {
        throw std::logic_error("Cannot query a stopped PSM module");
    }
    return query_metadata(module_);
}

std::size_t PsmMusic::render(const std::span<float> left, const std::span<float> right) {
    if (left.size() != right.size()) {
        throw std::invalid_argument("PSM stereo render spans must have equal lengths");
    }
    std::fill(left.begin(), left.end(), 0.0F);
    std::fill(right.begin(), right.end(), 0.0F);
    if (left.empty() || module_ == nullptr || paused_) {
        return 0;
    }

    std::size_t total = 0;
    while (total < left.size()) {
        const std::size_t count = std::min(options_.block_frames, left.size() - total);
        const std::size_t produced = openmpt_module_read_float_stereo(
            module_, static_cast<std::int32_t>(options_.sample_rate), count,
            scratch_left_.data(), scratch_right_.data());
        if (produced > count) {
            throw std::runtime_error("libopenmpt returned an impossible PSM frame count");
        }
        if (produced != 0) {
            std::copy_n(scratch_left_.begin(), produced, left.begin() + static_cast<std::ptrdiff_t>(total));
            std::copy_n(scratch_right_.begin(), produced,
                        right.begin() + static_cast<std::ptrdiff_t>(total));
            total += produced;
            rendered_frames_ += produced;
        }
        if (produced < count) {
            break;
        }
    }
    return total;
}

void PsmMusic::stop() noexcept {
    paused_ = true;
    openmpt_module* module = std::exchange(module_, nullptr);
    if (module != nullptr) {
        openmpt_module_destroy(module);
    }
}

double PsmMusic::position_seconds() const {
    return module_ == nullptr ? 0.0 : openmpt_module_get_position_seconds(module_);
}

double PsmMusic::seek_seconds(const double seconds) {
    if (module_ == nullptr) {
        throw std::logic_error("Cannot seek a stopped PSM module");
    }
    if (!std::isfinite(seconds)) {
        throw std::invalid_argument("PSM seek position must be finite");
    }
    return openmpt_module_set_position_seconds(module_, seconds);
}

std::int32_t PsmMusic::repeat_count() const {
    return module_ == nullptr ? 0 : openmpt_module_get_repeat_count(module_);
}

} // namespace epic::audio
