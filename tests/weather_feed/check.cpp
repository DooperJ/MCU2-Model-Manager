// Exercise the same JSON, file I/O, cache and curl arguments as the manager, without starting it.
#include "weather_feed.h"
#include "util.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <unistd.h>

using namespace models;

namespace {
std::string response;
int status = 0, calls = 0;
std::atomic<bool>* interrupt = nullptr;
std::vector<std::string> request;

std::string observation(const std::string& code, const std::string& time, const std::string& day = "1") {
    return "{\"current\":{\"weather_code\":" + code + ",\"time\":" + time + ",\"is_day\":" + day + "}}\n200";
}
}

namespace models {
int run(const std::vector<std::string>& args, const std::string& input, std::string* output, int timeout_ms,
        const std::atomic<bool>* cancel, const std::function<void()>&, bool with_errors) {
    assert(input.empty() && output && !with_errors && timeout_ms == 9000);
    assert(args.at(0) == "curl" && args.at(1) == "-q");
    for (const auto* bad : {"-k", "--insecure", "-L", "--location", "--location-trusted", "--config"})
        assert(std::find(args.begin(), args.end(), bad) == args.end());
    const auto param = [&](const char* k) {
        const auto at = std::find(args.begin(), args.end(), k);
        assert(at != args.end() && at + 1 != args.end());
        return at[1];
    };
    assert(param("--proto") == "=https" && param("--max-filesize") == "65536");
    assert(param("--connect-timeout") == "4" && param("--max-time") == "8");
    assert(param("--url") == "https://api.open-meteo.com/v1/forecast?latitude=31.30&longitude=120.58"
                             "&current=weather_code,is_day&timeformat=unixtime&timezone=GMT&forecast_days=1");
    *output = response;
    request = args;
    ++calls;
    if (interrupt) { assert(cancel == interrupt); *interrupt = true; }
    return status;
}
} // namespace models

int main(int argc, char** argv) {
    assert(argc == 2 || argc == 3);
    const std::string dir = argv[1], cache = dir + "/parking-current.json";
    if (argc == 3) {
        response = read_file(argv[2]);
        auto sample = WeatherFeed(dir).update(true);
        std::cout << read_file(cache);
        return sample.kind == "off" ? 1 : 0;
    }
    int64_t now = 1760000000;
    const auto clock = [&] { return now; };
    WeatherFeed feed(dir, clock);
    assert(feed.update(false).kind == "off" && calls == 0 && !exists(cache));
    std::atomic<bool> cancel{true};
    assert(feed.update(true, &cancel).kind == "off" && calls == 0);
    cancel = false;
    response = observation("61", std::to_string(now), "0");
    auto sample = feed.update(true, &cancel);
    assert(sample.kind == "rain" && !sample.is_day && sample.observed_at == now && calls == 1);
    assert(read_file(cache) == "{\"kind\":\"rain\",\"is_day\":false,\"observed_at\":1760000000,\"source\":\"open-meteo\"}\n");
    assert(WeatherFeed::read(dir, now + 1800).kind == "rain");
    assert(WeatherFeed::read(dir, now + 1801).kind == "off" && WeatherFeed::read(dir, now - 1).kind == "off");
    now += 899;
    assert(WeatherFeed(dir, clock).update(true).kind == "rain" && calls == 1);
    ++now;
    status = 60; // TLS failure
    assert(feed.update(true).kind == "off" && calls == 2);
    assert(WeatherFeed::read(dir, now).kind == "off");
    assert(WeatherFeed(dir, clock).update(true).kind == "off" && calls == 2);
    status = 0;
    const auto check = [&](const std::string& raw, const std::string& expected) {
        const int before = calls;
        now += 900;
        response = raw;
        const auto result = feed.update(true);
        assert(result.kind == expected && calls == before + 1);
        assert(WeatherFeed::read(dir, now).kind == expected);
        if (expected == "off") assert(!result.is_day && result.observed_at == 0);
        else assert(result.is_day && result.observed_at == now);
    };
    const std::map<std::string, std::vector<int>> codes = {
        {"sun", {0, 1}}, {"cloud", {2, 3, 45, 48}}, {"snow", {71, 73, 75, 77, 85, 86}},
        {"rain", {51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82, 95, 96, 97, 99}}
    };
    for (const auto& [kind, ids] : codes)
        for (int code : ids) check(observation(std::to_string(code), std::to_string(now + 900)), kind);
    assert(feed.update(false).kind == "off" && WeatherFeed::read(dir, now).kind == "off");
    const int stopped = calls;
    assert(feed.update(true).kind == "off" && calls == stopped); // no burst on re-enable
    for (const auto* code : {"true", "1.5", "\"1\"", "null", "99e900", "-1", "4", "98"})
        check(observation(code, std::to_string(now + 900)), "off");
    for (const auto* day : {"false", "0.5", "2", "null", "\"0\""})
        check(observation("0", std::to_string(now + 900), day), "off");
    for (const auto* t : {"false", "0", "null", "\"0\""}) check(observation("0", t), "off");
    check(observation("0", std::to_string(now + 901)), "off");
    check(observation("0", std::to_string(now - 901)), "off");
    check(observation("0", std::to_string(now + 900) + ".5"), "off");
    check(observation("0", std::to_string(now + 900)).substr(0, 2), "off");
    check(std::string(65536, ' ') + observation("1", std::to_string(now + 900)), "off");
    check("{\"error\":true," + observation("0", std::to_string(now + 900)).substr(1), "off");
    for (const auto* code : {"301", "204", "500", "429"}) {
        auto raw = observation("0", std::to_string(now + 900));
        check(raw.replace(raw.size() - 3, 3, code), "off");
    }
    status = -1;
    check(observation("0", std::to_string(now + 900)), "off");
    status = 0;
    interrupt = &cancel;
    now += 900;
    response = observation("71", std::to_string(now));
    assert(feed.update(true, &cancel).kind == "off" && cancel);
    assert(WeatherFeed::read(dir, now).kind == "off");
    interrupt = nullptr;
    // Loss of a usable clock, malformed cache and rate-limit marker.
    --now;
    const int count = calls;
    assert(feed.update(true).kind == "off" && calls == count);
    assert(write_file(dir + "/parking-weather-attempt", "invalid"));
    assert(feed.update(true).kind == "off" && calls == count);
    assert(write_file(cache, std::string(1025, ' ')));
    assert(feed.update(true).kind == "off" && calls == count);
    assert(WeatherFeed(dir + "/not-a-directory", clock).update(true).kind == "off" && calls == count);
    Json args = Json::array();
    for (const auto& arg : request) args.push(arg);
    assert(write_file(dir + "/curl.json", args.dump()));
    std::cout << "Weather: WMO codes, consent, transport, cache, restart, timestamps, cancellation and failure paths passed.\n";
}
