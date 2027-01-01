#include "weather_feed.h"
#include "util.h"

#include <cmath>
#include <unistd.h>

namespace models {
namespace {
constexpr int64_t kInterval = 900, kMaxAge = 1800;
constexpr size_t kMaxBody = 64 * 1024;
constexpr const char* kCache = "/parking-current.json";
// Fixed city centre. Do not add vehicle data, credentials or device identifiers to this request.
constexpr const char* kUrl = "https://api.open-meteo.com/v1/forecast?latitude=31.30&longitude=120.58"
                             "&current=weather_code,is_day&timeformat=unixtime&timezone=GMT&forecast_days=1";

// https://open-meteo.com/en/docs#weather_variable_documentation
const char* condition(int code) {
    switch (code) {
        case 0: case 1: return "sun";
        case 2: case 3: case 45: case 48: return "cloud";
        case 51: case 53: case 55: case 56: case 57:
        case 61: case 63: case 65: case 66: case 67:
        case 80: case 81: case 82: case 95: case 96: case 97: case 99: return "rain";
        case 71: case 73: case 75: case 77: case 85: case 86: return "snow";
        default: return "off";
    }
}

bool fresh(double t, int64_t now) {
    return t > 0 && t <= now && now - t <= kMaxAge && std::floor(t) == t;
}

WeatherSample decode(const std::string& body, int64_t now) {
    Json data;
    if (body.size() > kMaxBody || !Json::parse(body, data) || !data.is(Json::Type::Object)) return {};
    if (!data["error"].is(Json::Type::Null) && data["error"].flag(true)) return {};
    const Json& sample = data["current"];
    const double stamp = sample["time"].num(), code = sample["weather_code"].num(-1), day = sample["is_day"].num(-1);
    if (!fresh(stamp, now) || !(code >= 0 && code <= 99 && std::floor(code) == code) || (day != 0 && day != 1)) return {};
    const std::string kind = condition(static_cast<int>(code));
    if (kind == "off") return {};
    return {kind, day == 1, static_cast<int64_t>(stamp)};
}

bool publish(const std::string& path, const WeatherSample& sample) {
    // Keep only the four fields the offline renderer consumes.
    const std::string text = Json::object().set("kind", sample.kind).set("is_day", sample.is_day)
        .set("observed_at", sample.observed_at).set("source", "open-meteo").dump() + "\n";
    if (read_file(path, 1025) == text || write_file(path, text)) return true;
    ::unlink(path.c_str()); // don't leave a previously valid observation after a failed update
    return false;
}
} // namespace

WeatherSample WeatherFeed::read(const std::string& data_dir, int64_t now) {
    if (data_dir.empty()) return {};
    const std::string raw = read_file(data_dir + kCache, 1025);
    Json data;
    if (raw.size() > 1024 || !Json::parse(raw, data) || data.items().size() != 4 ||
        data["source"].str() != "open-meteo" || !data["is_day"].is(Json::Type::Bool)) return {};
    const auto kind = data["kind"].str();
    if (kind != "sun" && kind != "rain" && kind != "snow" && kind != "cloud") return {};
    const double t = data["observed_at"].num();
    if (!fresh(t, now)) return {};
    return {kind, data["is_day"].flag(), static_cast<int64_t>(t)};
}

bool WeatherFeed::disable() {
    return dir_.empty() || !exists(dir_ + kCache) || publish(dir_ + kCache, {});
}

WeatherSample WeatherFeed::update(bool opted_in, const std::atomic<bool>* cancel) {
    const auto cancelled = [&] { return cancel && cancel->load(); };
    if (!opted_in || cancelled() || dir_.empty()) {
        disable();
        return {};
    }
    const int64_t now = now_();
    const std::string attempt = dir_ + "/parking-weather-attempt";
    if (now <= 0) { disable(); return {}; }
    if (exists(attempt)) {
        Json last;
        if (!Json::parse(read_file(attempt, 32), last) || !(last.num() > 0 && last.num() <= now && std::floor(last.num()) == last.num())) {
            // Damaged marker or a clock step backwards. Start a fresh cooldown without a request.
            write_file(attempt, std::to_string(now));
            disable();
            return {};
        }
        if (now - last.num() < kInterval) {
            const WeatherSample cached = read(dir_, now);
            if (cached.kind == "off") disable();
            return cached;
        }
    }

    // Account for the request before starting it. Failures and restarts use the same budget.
    if (!write_file(attempt, std::to_string(now)) || cancelled()) {
        disable();
        return {};
    }
    std::string reply;
    // -q must come first. Use curl's normal CA and host checks. Reject, never follow, redirects.
    const int rc = run({"curl", "-q", "--silent", "--fail", "--proto", "=https", "--connect-timeout", "4",
                        "--max-time", "8", "--max-filesize", std::to_string(kMaxBody), "--write-out", "\n%{http_code}",
                        "--url", kUrl}, "", &reply, 9000, cancel);
    WeatherSample sample;
    if (rc == 0 && !cancelled() && reply.size() >= 4 && reply.size() <= kMaxBody + 4 &&
        reply.compare(reply.size() - 4, 4, "\n200") == 0) {
        reply.resize(reply.size() - 4);
        sample = decode(reply, now_());
    }
    if (cancelled() || !publish(dir_ + kCache, sample)) {
        disable();
        return {};
    }
    return sample;
}

} // namespace models
