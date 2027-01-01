// Local test harness only. Link the actual parking service, but never the vehicle or shell runner.
#include "parking_weather.h"
#include "weather_feed.h"

#include <chrono>
#include <cstdlib>
#include <iostream>

using namespace models;
using namespace std::chrono_literals;

namespace models {
int run(const std::vector<std::string>&, const std::string&, std::string* text, int,
        const std::atomic<bool>*, const std::function<void()>&, bool) {
    // Feed the actual WMO decoder a synthetic snow observation. No sockets or child processes.
    *text = "{\"current\":{\"weather_code\":73,\"is_day\":1,\"time\":" +
            std::to_string(std::time(nullptr)) + "}}\n200";
    return 0;
}
} // namespace models

int main(int argc, char** argv) {
    if (argc != 2 || std::string(argv[1]) != "--simulation" || !exists("data") || !exists("run")) return 2;
    std::atomic<bool> park{true};
    ParkingWeather weather("data", "run", [&] { return park.load(); });
    WeatherPreferences p;
    for (std::string key; std::cin >> key && key != "q";) {
        if (key == "p") park = !park;
        else {
            if (key == "i") p.particles = !p.particles;
            else if (!p.select(key)) return 3;
            if (!weather.save(p)) return 4;
        }
        const auto timeout = std::chrono::steady_clock::now() + 5s;
        const bool expected = park && p.mode != WeatherPreferences::Mode::Off;
        while (exists("run/parking-state.json") != expected ||
               (expected && p.mode == WeatherPreferences::Mode::Automatic &&
                WeatherFeed::read("data").kind != "snow")) {
            if (std::chrono::steady_clock::now() >= timeout) return 5;
            std::this_thread::sleep_for(20ms);
        }
        std::cout << p.key() << " " << weather.status() << (p.particles ? " · 粒子开" : " · 粒子关") << std::endl;
    }
}
