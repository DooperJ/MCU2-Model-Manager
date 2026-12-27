#include "car.h"

#include "util.h"

#include "common/log.h"

#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace models {

namespace {
constexpr const char* kTag = "car";

std::vector<std::string> with(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
std::string word_after(const std::string& log, const std::string& key) {
    const size_t p = log.rfind(key);
    if (p == std::string::npos) return "";
    size_t b = p + key.size();
    while (b < log.size() && log[b] == ' ') ++b;
    size_t e = b;
    while (e < log.size() && (std::isalnum(static_cast<unsigned char>(log[e])) || log[e] == '_')) ++e;
    return log.substr(b, e - b);
}
} // namespace

Gear parse_gear(const std::string& text) {
    std::string t;
    for (const char c : text) if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') t += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        else if (!t.empty() && t.back() != ' ') t += ' ';
    while (!t.empty() && t.back() == ' ') t.pop_back();
    const size_t sp = t.rfind(' ');
    if (sp != std::string::npos) t.erase(0, sp + 1); // the value is the last word
    const size_t us = t.rfind('_');
    if (us != std::string::npos) t.erase(0, us + 1);
    if (t == "P" || t == "PARK") return Gear::Park;
    if (t == "R" || t == "N" || t == "D" || t == "REVERSE" || t == "NEUTRAL" || t == "DRIVE") return Gear::Other;
    return Gear::Unknown;
}

void read_vehicle(const std::string& log, Vehicle& v) {
    const std::string c = word_after(log, "load_ego:"), w = word_after(log, "set_wheel_type_by_gtw_name:");
    if (!c.empty()) v.car = c;
    if (!w.empty()) v.wheel = w;
}

void StartCheck::add(const std::string& text) {
    rest_ += text;
    for (size_t e; (e = rest_.find('\n')) != std::string::npos; rest_.erase(0, e + 1)) line(rest_.substr(0, e));
}

void StartCheck::line(const std::string& l) {
    if (l.find("Loading ego model") != std::string::npos) loaded_ = true;
    if (loaded_ && l.find("drawn frames") != std::string::npos) frames_ = true;
    if (!trouble_.empty()) return;
    std::string low = l;
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (low.find("error") == std::string::npos && low.find("fail") == std::string::npos && low.find("can't") == std::string::npos &&
        low.find("cannot") == std::string::npos && low.find("no loader") == std::string::npos) return;
    for (const auto& f : ours_) if (l.find(f) != std::string::npos) { trouble_ = l; return; }
}

std::string Car::factory() const { return cfg_.factory_dir + cfg_.package.substr(cfg_.package.rfind('/')); }

bool Car::prepare() {
    // A plain bind mount of the folder does not take along what is mounted on files inside it.
    if (exists(factory())) return true;
    make_dirs(cfg_.factory_dir);
    const std::string dir = cfg_.package.substr(0, cfg_.package.rfind('/'));
    if (run(with(cfg_.mount, {"--bind", dir, cfg_.factory_dir}), "", nullptr, 10000) == 0 && exists(factory())) return true;
    LOGE(kTag, "the car's own package cannot be reached");
    return false;
}

bool Car::covered() const { return exists(factory()) && !same_file(cfg_.package, factory()); }
bool Car::shows(const std::string& pack) const { return same_file(cfg_.package, pack); }

Gear Car::gear() const {
    std::string out;
    if (cfg_.gear.empty() || run(cfg_.gear, "", &out, 2000) != 0) return Gear::Unknown;
    return parse_gear(out);
}

Vehicle Car::vehicle() const {
    Vehicle v;
    std::string all;
    for (const auto& f : list_dir(cfg_.log_dir)) if (f[0] == '@') all += read_file(cfg_.log_dir + "/" + f, 4 << 20); // older ones, in order
    read_vehicle(all, v);
    read_vehicle(read_file(cfg_.log_dir + "/current", 8 << 20), v);
    return v;
}

bool Car::uncover() {
    for (int i = 0; i < 8 && covered(); ++i) {
        // The renderer still has the old one open: it is taken away now and goes when it is closed.
        if (run(with(cfg_.umount, {"-l", cfg_.package}), "", nullptr, 10000) != 0) break;
    }
    return !covered();
}

bool Car::cover(const std::string& pack) {
    if (!uncover()) return false;
    return run(with(cfg_.mount, {"--bind", pack, cfg_.package}), "", nullptr, 10000) == 0 && shows(pack);
}

std::string Car::restart(const std::vector<std::string>& ours, const std::function<bool()>& stop, const std::function<void()>& paused) const {
    const std::string log = cfg_.log_dir + "/current";
    int fd = ::open(log.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0) ::lseek(fd, 0, SEEK_END);
    std::string out;
    if (run(cfg_.restart, "", &out, 30000) != 0) LOGW(kTag, "restart of the renderer: %s", out.c_str()); // the log decides
    StartCheck check(ours);
    uint64_t begin = carplay::now_ms(), shown = 0, asked = 0, last = begin;
    bool frozen = false;
    std::string problem;
    for (;;) {
        char buf[16384];
        ssize_t n;
        while (fd >= 0 && (n = ::read(fd, buf, sizeof(buf))) > 0) check.add(std::string(buf, static_cast<size_t>(n)));
        struct stat a{}, b{};
        if (::stat(log.c_str(), &b) == 0 && (fd < 0 || (::fstat(fd, &a) == 0 && a.st_ino != b.st_ino))) { // a new log was begun
            if (fd >= 0) ::close(fd);
            fd = ::open(log.c_str(), O_RDONLY | O_CLOEXEC);
            continue;
        }
        const uint64_t now = carplay::now_ms();
        if (now - asked >= 1000) {
            asked = now;
            std::string s;
            const bool was = frozen;
            frozen = !cfg_.status.empty() && run(cfg_.status, "", &s, 2000) == 0 && s.find("paused") != std::string::npos;
            if (frozen && !was) {
                LOGI(kTag, "the renderer is paused, the screen is off");
                if (paused) paused();
            }
        }
        if (frozen) {
            begin += now - last;
            if (shown) shown += now - last;
        }
        last = now;
        if (!check.trouble().empty()) { problem = check.trouble(); break; }
        if (check.shown() && !shown) shown = now;
        if (shown && now - shown >= static_cast<uint64_t>(cfg_.settle_ms)) break;
        if (!shown && now - begin >= static_cast<uint64_t>(cfg_.start_ms)) { problem = "the renderer did not show the car"; break; }
        if (stop && stop()) { problem = "stopped"; break; }
        ::usleep(100000);
    }
    if (fd >= 0) ::close(fd);
    if (!problem.empty()) LOGE(kTag, "%s", problem.c_str());
    else LOGI(kTag, "the car is shown, %llu ms after the restart", static_cast<unsigned long long>(shown - begin));
    return problem;
}

} // namespace models
