#include "page.h"
#include <algorithm>
#include <cassert>
#include <cstdlib>

namespace models {
// Do not read images, start worker threads, or communicate with repositories.
Picture load_jpeg(const std::string&, int, int) { return {}; }
void draw_picture(carplay::Canvas&, const Picture&, const carplay::RectF&, float, const carplay::RectF&) {}
const Picture& PictureCache::get(const std::string&, int, int) { static Picture p; return p; }
Spinner::~Spinner() = default;
std::shared_ptr<const Picture> Spinner::get(const std::vector<std::string>&, int, bool*) { return {}; }
void Spinner::clear() {}
bool Repo::parse(const std::string&, Repo&, std::string&) { return false; }
std::string Repo::link() const { return {}; }
}

using namespace models;
using Mode = WeatherPreferences::Mode;
using Hit = Page::Hit;
const std::string path = "parking-weather.json";

static void expect(Mode mode, bool particles) {
    const auto read = WeatherPreferences::load(path);
    assert(read.mode == mode && read.particles == particles);
}

static void check_page(int w, int h, Fullscreen kind) {
    assert(WeatherPreferences{}.save(path));
    bool fail = false;
    int fullscreen_calls = 0, loads = 0, saves = 0, polls = 0;
    std::string status = "等待 P 挡";
    Page::Actions actions{};
    actions.load_weather = [&] { ++loads; return WeatherPreferences::load(path); };
    actions.weather_status = [&] { ++polls; return status; };
    actions.save_weather = [&](const WeatherPreferences& p) { ++saves; return !fail && p.save(path); };
    actions.set_fullscreen = [&](bool on) { assert(on); ++fullscreen_calls; };
    Page page(actions, {}, {});
    Snapshot s;
    s.fullscreen_kind = kind;
    page.draw(w, h, s);
    auto rect = [&](Hit id, const std::string& key = "") {
        for (const auto& b : page.boxes()) if (b.id == id && b.arg == key) return b.rect;
        return carplay::RectF{};
    };
    auto tap = [&](Hit id, const std::string& key = "") {
        auto b = rect(id, key);
        assert(b.x >= 0 && b.y >= 0 && b.w > 0 && b.h > 0 && b.right() <= w && b.bottom() <= h);
        page.touch(b.cx(), b.cy(), true);
        page.touch(b.cx(), b.cy(), false);
        page.draw(w, h, s);
    };
    assert(!loads && !saves && !polls);
    tap(Hit::TabSettings);
    assert(loads == 1 && !saves && polls == 1);
    const auto& labels = page.canvas().labels;
    auto shows = [&](const std::string& label) { return std::find(labels.begin(), labels.end(), label) != labels.end(); };
    assert(shows("停车天气") && shows("雨雪粒子"));
    assert(shows("仅预览，未接入原车背景") && shows(status));
    assert(!page.draw(w, h, s));
    status = "苏州 · 小雨 · 夜间";
    assert(page.draw(w, h, s) && shows(status));
    assert(!page.draw(w, h, s));
    float right = 0;
    for (const auto& choice : WeatherPreferences::choices) {
        auto b = rect(Hit::WeatherMode, choice.key);
        assert(shows(choice.title) && b.x >= right && b.y > rect(Hit::Fullscreen).bottom());
        right = b.right();
        tap(Hit::WeatherMode, choice.key);
        if (choice.id == Mode::Automatic) {
            assert(!saves && shows("同意并开启"));
            assert(shows("确认 P 挡后，每 15 分钟向 Open-Meteo 查询。"));
            assert(shows("仅发送苏州固定坐标，不读取车辆位置。"));
            assert(shows("https://open-meteo.com/ · CC BY 4.0"));
            expect(Mode::Off, true);
            tap(Hit::DialogNo);
            assert(!saves && !shows("同意并开启"));
            tap(Hit::WeatherMode, choice.key);
            tap(Hit::DialogOk);
            assert(saves == 1 && shows("天气数据来自 Open-Meteo · https://open-meteo.com/ · CC BY 4.0"));
        }
        expect(choice.id, true);
        const int count = saves;
        tap(Hit::WeatherMode, choice.key);
        assert(count == saves && !shows("同意并开启"));
    }
    tap(Hit::WeatherParticles);
    expect(Mode::Snow, false);
    fail = true;
    tap(Hit::WeatherMode, "rain");
    assert(shows("保存失败，保留上次设置"));
    expect(Mode::Snow, false);
    tap(Hit::WeatherMode, "auto");
    assert(shows("同意并开启"));
    tap(Hit::DialogOk);
    assert(shows("保存失败，保留上次设置"));
    expect(Mode::Snow, false);
    fail = false;
    tap(Hit::WeatherMode, "auto");
    assert(shows("同意并开启")); // A failed save did not implicitly enable the service.
    tap(Hit::DialogOk);
    expect(Mode::Automatic, false);
    tap(Hit::WeatherMode, "snow");
    tap(Hit::WeatherParticles);
    expect(Mode::Snow, true);
    assert(!shows("保存失败，保留上次设置"));
    assert(fullscreen_calls == 0);
    if (kind != Fullscreen::Unsupported) {
        tap(Hit::Fullscreen);
        assert(fullscreen_calls == 1);
    } else assert(rect(Hit::Fullscreen).w == 0);
    expect(Mode::Snow, true);
    const int last_poll = polls;
    tap(Hit::TabModels);
    status = "天气已过期";
    assert(!page.draw(w, h, s) && polls == last_poll);
    tap(Hit::TabSettings);
    assert(shows(status) && loads == 2);
}

static void check_original_page(const Page::Actions& actions) {
    Page page(actions, {}, {});
    Snapshot s;
    s.fullscreen_kind = Fullscreen::Opens;
    page.draw(960, 600, s);
    auto find = [&](Hit hit) {
        for (const auto& box : page.boxes()) if (box.id == hit) return box.rect;
        return carplay::RectF{};
    };
    auto tab = find(Hit::TabSettings);
    assert(tab.w > 0);
    page.touch(tab.cx(), tab.cy(), true);
    page.touch(tab.cx(), tab.cy(), false);
    page.draw(960, 600, s);
    assert(find(Hit::Fullscreen).w > 0);
    assert(find(Hit::WeatherMode).w == 0 && find(Hit::WeatherParticles).w == 0);
}

int main() {
    expect(Mode::Off, true);
    const std::string example = R"({"mode":"rain","particles":true})";
    assert(write_file(path, example));
    auto sample = WeatherPreferences::load(path);
    assert(sample.mode == Mode::Rain && sample.particles);
    assert(!sample.save("missing/directory/file"));
    for (const auto& c : WeatherPreferences::choices) {
        for (bool particles : {false, true}) {
            WeatherPreferences p{c.id, particles};
            assert(std::string(p.key()) == c.key);
            assert(p.save(path));
            expect(c.id, particles);
            Json j;
            assert(Json::parse(read_file(path), j));
            assert(j.items().size() == 2);
            assert(j["mode"].str() == c.key && j["particles"].is(Json::Type::Bool));
        }
    }
    for (const auto& invalid : {"{", "{}", R"({"mode":"snow"})", R"({"mode":"invalid","particles":false})",
                                 R"({"mode":"auto","particles":false,"other":true})",
                                 R"({"mode":"auto","particles":false,"mode":"off"})",
                                 R"({"mode":3,"particles":true})", R"({"mode":"rain","particles":"false"})"}) {
        assert(write_file(path, invalid));
        expect(Mode::Off, true);
    }
    assert(write_file(path, std::string(1024, ' ') + example));
    expect(Mode::Off, true);
    check_original_page({});
    Page::Actions partial{};
    partial.load_weather = []() -> WeatherPreferences { std::abort(); };
    partial.weather_status = []() -> std::string { std::abort(); };
    check_original_page(partial);
    check_page(960, 600, Fullscreen::Opens);
    check_page(1180, 1040, Fullscreen::ByHand);
    check_page(600, 520, Fullscreen::Unsupported);
}
