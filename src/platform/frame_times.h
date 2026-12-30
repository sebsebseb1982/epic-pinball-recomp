#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string_view>

namespace epic::platform {

// Time spent on each picture, without the waiting time. On a handheld, the log is all there
// is to understand a problem.
class FrameTimes {
public:
    void add(const std::chrono::steady_clock::duration time) {
        const auto milliseconds = std::chrono::duration<double, std::milli>(time).count();
        ++count_;
        total_ += milliseconds;
        longest_ = std::max(longest_, milliseconds);
        slow_ += milliseconds > slow_limit ? 1U : 0U;
    }

    void log(const std::string_view name) const {
        if (count_ != 0) {
            std::cout << name << ": " << count_ << " pictures, average " << total_ / static_cast<double>(count_)
                      << " ms, longest " << longest_ << " ms, over 33 ms: " << slow_ << std::endl;
        }
    }

private:
    static constexpr double slow_limit = 1000.0 / 30;
    std::uint64_t count_ = 0;
    std::uint64_t slow_ = 0;
    double total_ = 0;
    double longest_ = 0;
};

} // namespace epic::platform
