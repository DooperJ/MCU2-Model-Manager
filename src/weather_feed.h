#pragma once

#include <atomic>
#include <cstdint>
#include <ctime>
#include <functional>
#include <string>
#include <utility>

namespace models {

struct WeatherSample {
    std::string kind = "off";
    bool is_day = false;
    int64_t observed_at = 0; // UTC seconds, from current.time in the weather report
};

// A single background writer per data directory. No timers or network activity on construction.
class WeatherFeed {
public:
    using Clock = std::function<int64_t()>;
    explicit WeatherFeed(std::string data_dir, Clock clock = [] { return std::time(nullptr); })
        : dir_(std::move(data_dir)), now_(std::move(clock)) {}

    // Must be explicitly opted in. Takes up to 9 seconds, so never call on the UI thread.
    WeatherSample update(bool opted_in, const std::atomic<bool>* cancel = nullptr);
    bool disable(); // clear the result, preserving the rate limit

    // Local only. Readers must check age even when the writer isn't running.
    static WeatherSample read(const std::string& data_dir, int64_t now = std::time(nullptr));

private:
    std::string dir_;
    Clock now_;
};

} // namespace models
