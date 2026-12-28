#include "car.h"

#include "util.h"

#include "common/log.h"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <elf.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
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

bool parse_cluster_fullscreen(const std::string& text) {
    std::string t;
    for (const char c : text) if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') t += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        else if (!t.empty() && t.back() != ' ') t += ' ';
    while (!t.empty() && t.back() == ' ') t.pop_back();
    const size_t sp = t.rfind(' ');
    if (sp != std::string::npos) t.erase(0, sp + 1);
    return t == "EXPANDED";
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

bool Car::fullscreen() const {
    std::string out;
    if (cfg_.cluster_state.empty() || run(cfg_.cluster_state, "", &out, 2000) != 0) return false;
    return parse_cluster_fullscreen(out);
}

bool Car::set_fullscreen(bool on) const {
    if (cfg_.cluster_request.empty()) return false;
    std::string out;
    const int rc = run(with(cfg_.cluster_request, {on ? "Expanded" : "Collapsed"}), "", &out, 2000);
    if (rc != 0) LOGW(kTag, "set fullscreen(%d) failed (%d): %s", on ? 1 : 0, rc, out.c_str());
    return rc == 0;
}

namespace {
uint64_t elf_vaddr_to_off(const uint8_t* base, const Elf64_Ehdr* eh, uint64_t va) {
    const auto* ph = reinterpret_cast<const Elf64_Phdr*>(base + eh->e_phoff);
    for (int i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_LOAD && va >= ph[i].p_vaddr && va < ph[i].p_vaddr + ph[i].p_filesz)
            return ph[i].p_offset + (va - ph[i].p_vaddr);
    }
    return ~0ull;
}

// Locates the static (initialized, cached_value) bytes in a ConfigBoolValue-backed VehicleUtils function.
bool find_static_bool_cache(const uint8_t* base, size_t sz, const char* sym_name, uint64_t& init_va, uint64_t& val_va) {
    const auto* eh = reinterpret_cast<const Elf64_Ehdr*>(base);
    if (sz < sizeof(Elf64_Ehdr) || eh->e_shoff + eh->e_shnum * sizeof(Elf64_Shdr) > sz) return false;
    const auto* sh = reinterpret_cast<const Elf64_Shdr*>(base + eh->e_shoff);
    const Elf64_Sym* dynsym = nullptr;
    size_t dynsym_cnt = 0;
    const char* dynstr = nullptr;
    for (int i = 0; i < eh->e_shnum; ++i) {
        if (sh[i].sh_type == SHT_DYNSYM && sh[i].sh_link < eh->e_shnum) {
            dynsym = reinterpret_cast<const Elf64_Sym*>(base + sh[i].sh_offset);
            dynsym_cnt = sh[i].sh_size / sizeof(Elf64_Sym);
            dynstr = reinterpret_cast<const char*>(base + sh[sh[i].sh_link].sh_offset);
            break;
        }
    }
    if (!dynsym || !dynstr) return false;
    for (size_t i = 0; i < dynsym_cnt; ++i) {
        if (std::strcmp(dynstr + dynsym[i].st_name, sym_name) != 0 || !dynsym[i].st_value || dynsym[i].st_size < 32) continue;
        const uint64_t fn_va = dynsym[i].st_value, fn_sz = dynsym[i].st_size;
        const uint64_t off = elf_vaddr_to_off(base, eh, fn_va);
        if (off == ~0ull || off + fn_sz > sz) return false;
        const uint8_t* code = base + off;
        for (uint64_t k = 0; k + 18 <= fn_sz; ++k) {
            if (code[k] == 0x80 && code[k + 1] == 0x3d && code[k + 6] == 0x00 &&
                code[k + 7] == 0x74 &&
                code[k + 9] == 0x0f && code[k + 10] == 0xb6 && code[k + 11] == 0x05 &&
                code[k + 16] == 0x84 && code[k + 17] == 0xc0) {
                int32_t d1 = 0, d2 = 0;
                std::memcpy(&d1, code + k + 2, 4);
                std::memcpy(&d2, code + k + 12, 4);
                init_va = fn_va + k + 7 + d1;
                val_va = fn_va + k + 16 + d2;
                return true;
            }
        }
        return false;
    }
    return false;
}

pid_t find_qtcar_pid() {
    DIR* d = ::opendir("/proc");
    if (!d) return -1;
    pid_t found = -1;
    while (const dirent* e = ::readdir(d)) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        const std::string comm = read_file(std::string("/proc/") + e->d_name + "/comm", 64);
        if (comm == "QtCar\n" || comm == "QtCar") {
            found = static_cast<pid_t>(std::atoi(e->d_name));
            break;
        }
    }
    ::closedir(d);
    return found;
}

uint64_t find_lib_base(pid_t pid, const char* substr) {
    const std::string maps = read_file("/proc/" + std::to_string(pid) + "/maps", 2 << 20);
    size_t pos = 0;
    while (pos < maps.size()) {
        size_t end = maps.find('\n', pos);
        if (end == std::string::npos) end = maps.size();
        const std::string line = maps.substr(pos, end - pos);
        if (line.find(substr) != std::string::npos) return std::strtoull(line.c_str(), nullptr, 16);
        pos = end + 1;
    }
    return 0;
}

bool write_proc_byte(pid_t pid, uint64_t addr, uint8_t val) {
    const std::string p = "/proc/" + std::to_string(pid) + "/mem";
    const int fd = ::open(p.c_str(), O_RDWR | O_CLOEXEC);
    if (fd >= 0) {
        const ssize_t n = ::pwrite(fd, &val, 1, static_cast<off_t>(addr));
        ::close(fd);
        if (n == 1) return true;
    }
    iovec local{&val, 1};
    iovec remote{reinterpret_cast<void*>(addr), 1};
    return ::process_vm_writev(pid, &local, 1, &remote, 1, 0) == 1;
}
} // namespace

bool Car::set_fullscreen_unlock(bool on) const {
    if (cfg_.unlock_hook) return cfg_.unlock_hook(on);
    if (cfg_.qtcar_lib.empty()) return false;

    const pid_t pid = find_qtcar_pid();
    if (pid <= 0) { LOGW(kTag, "QtCar process not found"); return false; }
    const uint64_t lbase = find_lib_base(pid, "libQtCarGUI.so");
    if (!lbase) { LOGW(kTag, "libQtCarGUI.so not mapped in QtCar (%d)", static_cast<int>(pid)); return false; }

    struct Slot { uint64_t init_va = 0, val_va = 0; };
    static Slot slots[2];
    static bool resolved = false;
    if (!resolved) {
        const int fd = ::open(cfg_.qtcar_lib.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) { LOGW(kTag, "cannot open %s", cfg_.qtcar_lib.c_str()); return false; }
        struct stat st{};
        if (::fstat(fd, &st) != 0 || st.st_size <= 0) { ::close(fd); return false; }
        void* map = ::mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
        ::close(fd);
        if (map == MAP_FAILED) return false;
        const auto* base = static_cast<const uint8_t*>(map);
        const bool ok0 = find_static_bool_cache(base, static_cast<size_t>(st.st_size),
            "_ZN12VehicleUtils45allowExtendedAutopilotVizForCurrentShiftStateEv", slots[0].init_va, slots[0].val_va);
        const bool ok1 = find_static_bool_cache(base, static_cast<size_t>(st.st_size),
            "_ZN12VehicleUtils28supportsExtendedAutopilotVizEv", slots[1].init_va, slots[1].val_va);
        ::munmap(map, static_cast<size_t>(st.st_size));
        if (!ok0 || !ok1) {
            LOGW(kTag, "fullscreen cache pattern not found in %s (ok=%d,%d)", cfg_.qtcar_lib.c_str(), ok0 ? 1 : 0, ok1 ? 1 : 0);
            return false;
        }
        resolved = true;
        LOGI(kTag, "fullscreen cache resolved: (0x%llx/0x%llx), (0x%llx/0x%llx)",
             static_cast<unsigned long long>(slots[0].init_va), static_cast<unsigned long long>(slots[0].val_va),
             static_cast<unsigned long long>(slots[1].init_va), static_cast<unsigned long long>(slots[1].val_va));
    }

    const uint8_t v = on ? 1 : 0;
    for (const auto& sl : slots) {
        if (!write_proc_byte(pid, lbase + sl.init_va, 1) || !write_proc_byte(pid, lbase + sl.val_va, v)) {
            LOGW(kTag, "failed to update QtCar fullscreen cache (pid=%d)", static_cast<int>(pid));
            return false;
        }
    }
    LOGI(kTag, "QtCar fullscreen unlock: %s (pid=%d)", on ? "on" : "off", static_cast<int>(pid));
    return true;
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
