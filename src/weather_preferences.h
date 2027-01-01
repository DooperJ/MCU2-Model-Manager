#pragma once

#include "util.h"

namespace models {

// A preference is not consent. ParkingWeather also verifies a separate opt-in record.
struct WeatherPreferences {
    enum class Mode { Off, Automatic, Sun, Rain, Snow };
    struct Choice { Mode id; const char* key; const char* title; };
    inline static constexpr Choice choices[] = {
        {Mode::Off, "off", "关闭"}, {Mode::Automatic, "auto", "自动"},
        {Mode::Sun, "sun", "晴天"}, {Mode::Rain, "rain", "下雨"}, {Mode::Snow, "snow", "下雪"}
    };

    Mode mode = Mode::Off;
    bool particles = true;

    const char* key() const {
        for (const auto& c : choices) if (mode == c.id) return c.key;
        return "off";
    }

    bool select(const std::string& key) {
        for (const auto& c : choices) {
            if (key == c.key) { mode = c.id; return true; }
        }
        return false;
    }

    static WeatherPreferences load(const std::string& path) {
        Json j;
        WeatherPreferences p;
        const auto raw = read_file(path, 1025);
        if (raw.size() > 1024 || !Json::parse(raw, j) || !j.is(Json::Type::Object)
            || j.items().size() != 2 || !j["particles"].is(Json::Type::Bool) || !p.select(j["mode"].str())) return {};
        p.particles = j["particles"].flag();
        return p;
    }

    bool save(const std::string& path) const {
        Json j = Json::object();
        j.set("mode", key()).set("particles", particles);
        return write_file(path, j.dump() + "\n");
    }
};

} // namespace models
