#include "parking_weather.h"
#include "weather_feed.h"

#include <chrono>
#include <ctime>
#include <unistd.h>

namespace models {
namespace {
using Mode = WeatherPreferences::Mode;
using namespace std::chrono_literals;
constexpr const char* kConsent = "open-meteo-suzhou-v1\n";

std::string describe(const WeatherSample& sample) {
    if (sample.kind == "off") return "苏州 · 暂无有效天气";
    const char* kind = sample.kind == "sun" ? "晴" : sample.kind == "snow" ? "雪" :
                       sample.kind == "rain" ? "雨" : "阴";
    return std::string("苏州 · ") + kind + (sample.is_day ? " · 白天" : " · 夜间");
}
} // namespace

ParkingWeather::ParkingWeather(std::string data_dir, std::string run_dir, std::function<bool()> in_park)
    : data_(std::move(data_dir)), state_(run_dir + "/parking-state.json"),
      prefs_(data_ + "/parking-weather.json"), consent_(data_ + "/parking-online-consent"),
      in_park_(std::move(in_park)), choice_(WeatherPreferences::load(prefs_)) {
    ::unlink(state_.c_str());
    // Importing a preference file from the desktop preview cannot grant network access.
    if (choice_.mode == Mode::Automatic && read_file(consent_, 64) != kConsent) choice_ = {};
    if (choice_.mode != Mode::Automatic) ::unlink(consent_.c_str());
    gear_thread_ = std::thread(&ParkingWeather::sample_gear, this);
    feed_thread_ = std::thread(&ParkingWeather::fetch_weather, this);
}

ParkingWeather::~ParkingWeather() { stop(); }

void ParkingWeather::revoke() {
    parked_ = false;
    cancel_ = true;
    report_.clear();
    ::unlink(state_.c_str());
    changed_.notify_all();
}

void ParkingWeather::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        revoke();
    }
    if (gear_thread_.joinable()) gear_thread_.join();
    if (feed_thread_.joinable()) feed_thread_.join();
}

WeatherPreferences ParkingWeather::preferences() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return choice_;
}

bool ParkingWeather::save(const WeatherPreferences& next) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) return false;
    const bool opt_in = next.mode == Mode::Automatic && choice_.mode != Mode::Automatic;
    if (opt_in && !write_file(consent_, kConsent)) return false;
    if (!next.save(prefs_)) {
        if (opt_in) ::unlink(consent_.c_str());
        return false;
    }
    if (next.mode != Mode::Automatic) ::unlink(consent_.c_str());
    // Keep a current Park sample across manual presets for a continuous crossfade.
    const auto manual = [](Mode mode) { return mode != Mode::Automatic && mode != Mode::Off; };
    if (choice_.mode != next.mode && !(manual(choice_.mode) && manual(next.mode))) {
        ++revision_;
        revoke();
    }
    choice_ = next;
    return true;
}

std::string ParkingWeather::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (choice_.mode == Mode::Off || stopping_) return "已关闭";
    if (!parked_) return "等待确认 P 挡";
    if (choice_.mode == Mode::Automatic) return report_.empty() ? "苏州 · 正在读取天气" : report_;
    return "已驻车 · 手动预览";
}

void ParkingWeather::sample_gear() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        changed_.wait(lock, [&] { return stopping_ || choice_.mode != Mode::Off; });
        if (stopping_) break;
        const auto revision = revision_;
        lock.unlock();
        const bool park = in_park_ && in_park_();
        const auto now = static_cast<int64_t>(std::time(nullptr));
        lock.lock();
        if (stopping_ || revision != revision_) continue;
        if (!park || now <= 0 || !write_file(state_, Json::object().set("parked", true).set("at", now).dump() + "\n")) {
            if (parked_) revoke();
        } else if (!parked_) {
            parked_ = true;
            changed_.notify_all();
        }
        changed_.wait_for(lock, 1500ms, [&] { return stopping_ || revision != revision_; });
    }
}

// A slow HTTPS response must never prevent revocation of a parking signal.
void ParkingWeather::fetch_weather() {
    WeatherFeed feed(data_);
    std::unique_lock<std::mutex> lock(mutex_);
    const auto enabled = [&] { return parked_ && choice_.mode == Mode::Automatic; };
    while (!stopping_) {
        changed_.wait(lock, [&] { return stopping_ || enabled(); });
        if (stopping_) break;
        cancel_ = false;
        lock.unlock();
        const auto sample = feed.update(true, &cancel_);
        lock.lock();
        if (cancel_) continue;
        report_ = describe(sample);
        changed_.wait_for(lock, 15s, [&] { return cancel_.load(); });
    }
}
} // namespace models
