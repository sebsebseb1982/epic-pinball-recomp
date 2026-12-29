#include "audio/sfx_mixer.h"
#include "core/data_locator.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::uint64_t expected_length(const std::size_t samples, const std::int32_t rate_hz,
                              const std::uint32_t output_rate) {
    const std::uint64_t step = (static_cast<std::uint64_t>(rate_hz) << 16U) / output_rate;
    const std::uint64_t end = static_cast<std::uint64_t>(samples) << 16U;
    return (end + step - 1U) / step;
}

} // namespace

int main() {
    const char* environment = std::getenv("EPIC_PINBALL_DATA");
    const std::filesystem::path root = environment != nullptr && *environment != '\0'
                                           ? std::filesystem::path(environment)
                                           : std::filesystem::path(EPIC_SOURCE_DATA_DIR);
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) {
        std::cout << "SKIP: no real SFX data directory\n";
        return 77;
    }

    try {
        const epic::core::DataDirectory data(root);
        for (int bank = 0; bank <= 13; ++bank) {
            if (data.find("SFX" + std::to_string(bank) + ".PIN") == nullptr) {
                std::cout << "SKIP: SFX" << bank << ".PIN is absent\n";
                return 77;
            }
        }

        std::uint64_t renders = 0;
        int validated_banks = 0;
        for (int bank_index = 0; bank_index <= 13; ++bank_index) {
            const std::string filename = "SFX" + std::to_string(bank_index) + ".PIN";
            const epic::engine::SfxBank bank(data.read(filename));
            expect(!bank.samples().empty(), filename + " has no samples");
            std::uint64_t bank_renders = 0;
            for (const std::uint32_t output_rate : {11025U, 48000U}) {
                epic::audio::MixerOptions options;
                options.master_volume = 1.0F;
                options.sfx_volume = 1.0F;
                epic::audio::SfxMixer mixer(bank, output_rate, options);
                for (std::size_t sample = 0; sample < bank.samples().size(); ++sample) {
                    const auto signed_samples = bank.signed_samples(sample);
                    expect(!signed_samples.empty(), filename + " has an empty sample");
                    for (const std::int32_t rate : {3000, 11000, 24000}) {
                        mixer.stop_all();
                        epic::audio::SfxCommand command;
                        command.sample = static_cast<std::int32_t>(sample);
                        command.rate_hz = rate;
                        expect(mixer.start(command), filename + " refused a valid sample/rate");
                        const auto length = expected_length(signed_samples.size(), rate, output_rate);
                        expect(length <= std::numeric_limits<std::size_t>::max() - 2U,
                               filename + " render is too large");
                        std::vector<float> left(static_cast<std::size_t>(length) + 2U);
                        std::vector<float> right(left.size());
                        mixer.render(left, right);
                        const bool nonzero = std::any_of(left.begin(), left.end(), [](const float value) {
                            return value != 0.0F;
                        }) || std::any_of(right.begin(), right.end(), [](const float value) {
                            return value != 0.0F;
                        });
                        expect(nonzero, filename + " sample " + std::to_string(sample) +
                                            " produced silence at output " + std::to_string(output_rate) +
                                            " and rate " + std::to_string(rate));
                        ++bank_renders;
                        ++renders;
                    }
                }
            }
            ++validated_banks;
            std::cout << "[PASS] " << filename << ": " << bank.samples().size()
                      << " samples, " << bank_renders << " nonzero sample/output-rate renders\n";
        }
        expect(validated_banks == 14, "Not all 14 SFX banks were validated");
        std::cout << "Real SFX validation passed: " << validated_banks << " banks, " << renders
                  << " nonzero renders; output rates 11025/48000, sample rates 3000/11000/24000\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Real SFX validation failed: " << exception.what() << '\n';
        return 1;
    }
}
