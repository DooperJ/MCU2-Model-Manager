#pragma once

#include "weather_preferences.h"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace models {

// Publishes an expiring preview signal. No authority over the vehicle or its display.
class ParkingWeather {
public:
    ParkingWeather(std::string data_dir, std::string run_dir, std::function<bool()> in_park);
    ~ParkingWeather();
    WeatherPreferences preferences() const;
    bool save(const WeatherPreferences& next);
    std::string status() const;
    void stop();

private:
    void sample_gear();
    void fetch_weather();
    void revoke(); // caller holds mutex_
    const std::string data_, state_, prefs_, consent_;
    const std::function<bool()> in_park_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    WeatherPreferences choice_;
    std::string report_;
    bool stopping_ = false, parked_ = false;
    uint64_t revision_ = 0;
    std::atomic<bool> cancel_{true};
    std::thread gear_thread_, feed_thread_;
};

} // namespace models
