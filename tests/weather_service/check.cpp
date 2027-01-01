#include "parking_weather.h"
#include "weather_feed.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

using namespace models;
using namespace std::chrono_literals;
using Mode = WeatherPreferences::Mode;

namespace {
constexpr char kPrefs[] = "data/parking-weather.json";
constexpr char kConsent[] = "data/parking-online-consent";
constexpr char kState[] = "run/parking-state.json";
std::atomic<int> reads{0}, requests{0}, replies{0};
std::atomic<bool> hold_gear{false}, park{false}, hold_reply{false};

template<class Condition> void until(Condition test) {
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (!test()) {
        assert(std::chrono::steady_clock::now() < end);
        std::this_thread::sleep_for(2ms);
    }
}

bool sample() {
    const bool result = park;
    ++reads;
    until([] { return !hold_gear.load(); });
    return result;
}
} // namespace

// Link this stub instead of the network adapter. Deliberately return valid data even on cancellation.
WeatherSample WeatherFeed::update(bool enabled, const std::atomic<bool>* cancel) {
    assert(enabled && cancel);
    ++requests;
    until([&] { return !hold_reply.load() || cancel->load(); });
    ++replies;
    return {"rain", false, std::time(nullptr)};
}

static void check_consent_and_gear() {
    assert(write_file(kPrefs, R"({"mode":"auto","particles":true})"));
    assert(write_file(kState, "stale"));
    ParkingWeather weather("data", "run", sample);
    assert(weather.preferences().mode == Mode::Off && weather.status() == "已关闭");
    assert(!exists(kState) && !requests && !reads);

    // An earlier P result must not survive disabling the feature while the read is in flight.
    park = true;
    hold_gear = true;
    assert(weather.save({Mode::Automatic, false}));
    until([] { return reads.load() == 1; });
    assert(weather.save({Mode::Off, true}));
    assert(!exists(kConsent));
    park = false;
    assert(weather.save({Mode::Automatic, true}));
    hold_gear = false;
    until([] { return reads.load() >= 2; });
    assert(weather.status() == "等待确认 P 挡" && !exists(kState) && !requests);

    // Leave P while an update is blocked. Cancellation must not depend on the network returning.
    hold_reply = true;
    park = true;
    until([] { return requests.load() == 1; });
    assert(exists(kState) && exists(kConsent));
    park = false;
    until([] { return replies.load() == 1; });
    assert(!exists(kState) && weather.status() == "等待确认 P 挡");

    hold_reply = false;
    park = true;
    until([&] { return weather.status() == "苏州 · 雨 · 夜间"; });
    assert(exists(kState));
    assert(weather.save({Mode::Automatic, false}));
    assert(exists(kState) && weather.status() == "苏州 · 雨 · 夜间");
    weather.stop();
    assert(!exists(kState) && !weather.save({Mode::Off, true}));
}

static void check_restart_and_stop() {
    const int before = requests;
    hold_reply = true;
    ParkingWeather weather("data", "run", sample);
    until([&] { return requests.load() > before; });
    assert(weather.preferences().mode == Mode::Automatic && !weather.preferences().particles);
    assert(weather.save({Mode::Snow, true}));
    until([&] { return replies.load() > before && weather.status() == "已驻车 · 手动预览"; });
    assert(!exists(kConsent));

    // Exercise concurrent reads during mode changes and shutdown.
    std::atomic<bool> done{false};
    std::thread reader([&] {
        while (!done) {
            weather.status();
            weather.preferences();
            std::this_thread::yield();
        }
    });
    for (int i = 0; i < 30; ++i) {
        park = i % 2;
        assert(weather.save({i % 3 ? Mode::Sun : Mode::Off, true}));
    }
    park = true;
    const int pending = requests;
    assert(weather.save({Mode::Automatic, true}));
    until([&] { return requests.load() > pending; });
    weather.stop();
    done = true;
    reader.join();
    assert(!exists(kState) && weather.status() == "已关闭" && replies == requests);
}

int main() {
    check_consent_and_gear();
    check_restart_and_stop();
    std::cout << "OK: opt-in, stale P, cancellation, non-P, restart, concurrent reads and shutdown\n";
}
