#include "source.h"

#include "common/log.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <sstream>
#include <unistd.h>

namespace models {

namespace {
constexpr const char* kTag = "source";

bool only(const std::string& s, const char* more) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [&](char c) { return std::isalnum(static_cast<unsigned char>(c)) || (c && std::strchr(more, c)); });
}
bool ends(const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }
bool is_hash(const std::string& s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }

// Text from a repository: one line's worth, whole characters only.
std::string clip(const std::string& s, size_t max) {
    std::string o;
    for (const char c : s) o += static_cast<unsigned char>(c) < 0x20 || c == 0x7f ? ' ' : c;
    if (o.size() > max) {
        o.resize(max);
        while (!o.empty() && (static_cast<unsigned char>(o.back()) & 0xC0) == 0x80) o.pop_back();
        if (!o.empty() && static_cast<unsigned char>(o.back()) >= 0xC0) o.pop_back();
    }
    return o;
}

Json strings(const std::vector<std::string>& v) {
    Json a = Json::array();
    for (const auto& s : v) a.push(s);
    return a;
}
std::vector<std::string> strings(const Json& a) {
    std::vector<std::string> v;
    for (const auto& i : a.items()) if (i.is(Json::Type::String) && v.size() < 50) v.push_back(clip(i.str(), 100));
    return v;
}
Json file_json(const ModelFile& f) {
    Json j = Json::object();
    j.set("path", f.path).set("size", f.size).set("sha256", f.sha256);
    return j;
}
bool parse_file(const Json& j, ModelFile& f, int64_t max) {
    f.path = j["path"].str();
    f.sha256 = j["sha256"].str();
    const double n = j["size"].num(-1);
    if (!safe_path(f.path) || !is_hash(f.sha256) || !(n >= 0) || n > static_cast<double>(max)) return false;
    f.size = static_cast<int64_t>(n);
    return true;
}
bool parse_picture(const Json& j, ModelFile& f) {
    return parse_file(j, f, 1 << 20) && (ends(f.path, ".jpg") || ends(f.path, ".jpeg"));
}
} // namespace

bool Repo::parse(const std::string& link, Repo& out, std::string& error) {
    std::string s = link;
    s.erase(0, s.find_first_not_of(" \t\r\n"));
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
    std::string kind;
    for (const char* k : {"github+", "gitlab+"}) if (s.rfind(k, 0) == 0) { kind = std::string(k, 6); s.erase(0, 7); }
    if (s.rfind("https://", 0) == 0) s.erase(0, 8);
    else if (s.find("://") != std::string::npos || s.rfind("git@", 0) == 0) { error = "只支持 https:// 开头的链接"; return false; }
    Repo r;
    const size_t at = s.rfind('@');
    if (at != std::string::npos) { r.ref = s.substr(at + 1); s.erase(at); }
    while (!s.empty() && s.back() == '/') s.pop_back();
    for (const char* t : {"/-/tree/", "/tree/"}) {
        const size_t p = s.find(t);
        if (p == std::string::npos) continue;
        if (r.ref.empty()) r.ref = s.substr(p + std::strlen(t));
        s.erase(p);
    }
    if (ends(s, ".git")) s.erase(s.size() - 4);
    const size_t slash = s.find('/');
    if (slash == std::string::npos) { error = "链接里要有用户名和仓库名"; return false; }
    std::string host = s.substr(0, slash), path = s.substr(slash + 1);
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (host == "www.github.com") host = "github.com";
    if (!only(host, ".-:") || host.find('.') == std::string::npos || !only(path, "._-/") || !safe_path(path)) { error = "链接里有不能用的字符"; return false; }
    if (!r.ref.empty() && (!only(r.ref, "._-/") || !safe_path(r.ref))) { error = "分支或标签的名称不能用"; return false; }
    const long parts = 1 + std::count(path.begin(), path.end(), '/');
    if (kind == "gitlab" || (kind.empty() && (host == "gitlab.com" || host.rfind("gitlab.", 0) == 0))) r.host = Host::GitLab;
    else if (host == "github.com") r.host = Host::GitHub;
    else { error = kind.empty() ? "自建 GitLab 请在链接前加 gitlab+" : "只支持 github.com 和 GitLab"; return false; }
    if (parts < 2 || (r.host == Host::GitHub && parts != 2)) { error = "链接应该是 用户名/仓库名 的形式"; return false; }
    r.base = "https://" + host + "/" + path;
    out = r;
    return true;
}

std::string Repo::link() const {
    const std::string host_name = base.substr(8, base.find('/', 8) - 8);
    const bool known = host == Host::GitHub || host_name == "gitlab.com" || host_name.rfind("gitlab.", 0) == 0;
    return (known ? "" : "gitlab+") + base + (ref.empty() ? "" : "@" + ref);
}
std::string Repo::title() const { return base.substr(base.find('/', 8) + 1) + (ref.empty() ? "" : " @" + ref); }
std::string Repo::id() const { return sha256(link()).substr(0, 12); }
std::string Repo::refs_url() const { return base + ".git/info/refs?service=git-upload-pack"; }

std::vector<std::string> Repo::file_urls(const std::string& commit, const std::string& path) const {
    if (host == Host::GitLab) return {base + "/-/raw/" + commit + "/" + path};
    return {"https://raw.githubusercontent.com" + base.substr(18) + "/" + commit + "/" + path, base + "/raw/" + commit + "/" + path};
}
std::vector<std::string> Repo::archive_urls(const std::string& commit) const {
    if (host == Host::GitLab) return {base + "/-/archive/" + commit + "/model.zip"};
    return {"https://codeload.github.com" + base.substr(18) + "/zip/" + commit, base + "/archive/" + commit + ".zip"};
}

std::string find_commit(const std::string& refs, const std::string& ref) {
    std::string branch, tag, peeled;
    for (size_t i = 0; i + 4 <= refs.size();) {
        const std::string len = refs.substr(i, 4);
        if (len.find_first_not_of("0123456789abcdef") != std::string::npos) return "";
        const size_t n = std::stoul(len, nullptr, 16);
        if (n < 4) { i += 4; continue; } // end of a part
        if (i + n > refs.size()) break;
        std::string line = refs.substr(i + 4, n - 4);
        i += n;
        const size_t zero = line.find('\0');
        if (zero != std::string::npos) line.erase(zero);
        while (!line.empty() && line.back() == '\n') line.pop_back();
        const size_t sp = line.find(' ');
        if (sp != 40 && sp != 64) continue;
        const std::string hash = line.substr(0, sp), name = line.substr(sp + 1);
        if (hash.find_first_not_of("0123456789abcdef") != std::string::npos) continue;
        if (ref.empty() ? name == "HEAD" : name == "refs/heads/" + ref) branch = hash;
        else if (!ref.empty() && name == "refs/tags/" + ref) tag = hash;
        else if (!ref.empty() && name == "refs/tags/" + ref + "^{}") peeled = hash;
    }
    return !branch.empty() ? branch : !peeled.empty() ? peeled : tag;
}

// --- Models ---

std::string Model::content() const {
    std::vector<std::string> lines;
    for (const auto& f : files) lines.push_back(f.path + " " + f.sha256);
    for (const auto& f : spin) lines.push_back("spin " + f.sha256);
    for (const auto& s : shots) lines.push_back("shot " + s.title + " " + s.file.sha256);
    std::sort(lines.begin(), lines.begin() + static_cast<long>(files.size()));
    std::string all;
    for (const auto& l : lines) all += l + "\n";
    return sha256(all).substr(0, 24);
}

Json Model::json() const {
    Json req = Json::object(), prev = Json::object(), f = Json::array(), sp = Json::array(), sh = Json::array();
    req.set("cars", strings(cars)).set("wheels", strings(wheels)).set("base_sha256", strings(bases));
    for (const auto& x : files) f.push(file_json(x));
    for (const auto& x : spin) sp.push(file_json(x));
    for (const auto& x : shots) { Json j = file_json(x.file); j.set("title", x.title); sh.push(j); }
    prev.set("spin", sp).set("shots", sh);
    Json j = Json::object();
    j.set("id", id).set("name", name).set("version", version).set("author", author).set("description", text).set("changes", news)
        .set("requires", req).set("root", root).set("download_size", download).set("preview", prev).set("files", f);
    return j;
}

bool Model::parse(const Json& j, Model& m, std::string& error) {
    m = {};
    m.id = j["id"].str();
    m.name = clip(j["name"].str(), 60);
    m.version = clip(j["version"].str(), 24);
    m.author = clip(j["author"].str(), 60);
    m.text = clip(j["description"].str(), 600);
    m.news = clip(j["changes"].str(), 300);
    m.root = j["root"].str();
    m.download = static_cast<int64_t>(std::clamp(j["download_size"].num(), 0.0, 1e10));
    if (!only(m.id, "._-") || m.id.size() > 40 || m.id[0] == '.' || m.name.empty() || m.version.empty()) { error = "模型缺少编号、名称或版本"; return false; }
    if (!m.root.empty() && !safe_path(m.root)) { error = "模型的文件夹名称不能用"; return false; }
    const Json& req = j["requires"];
    m.cars = strings(req["cars"]);
    m.wheels = strings(req["wheels"]);
    m.bases = strings(req["base_sha256"]);
    if (m.bases.empty()) { error = "模型没有注明适用的原厂包"; return false; }
    std::set<std::string> names;
    for (const auto& x : j["files"].items()) {
        ModelFile f;
        if (!parse_file(x, f, 100 << 20) || !names.insert(f.path).second) { error = "模型的文件清单有错误"; return false; }
        if (f.path.rfind("Ego/", 0) != 0 && f.path.rfind(".import/", 0) != 0) { error = "模型想改动车辆以外的文件，已拒绝"; return false; }
        m.scripts = m.scripts || ends(f.path, ".gd") || ends(f.path, ".gdc") || ends(f.path, ".gdns") || ends(f.path, ".gdnlib");
        m.size += f.size;
        m.files.push_back(f);
    }
    if (m.files.empty() || m.files.size() > 3000 || m.size > (200LL << 20)) { error = "模型没有文件，或者太大"; return false; }
    for (const auto& x : j["preview"]["spin"].items()) {
        ModelFile f;
        if (!parse_picture(x, f) || m.spin.size() >= 72) { error = "预览图清单有错误"; return false; }
        m.spin.push_back(f);
    }
    for (const auto& x : j["preview"]["shots"].items()) {
        Shot s;
        s.title = clip(x["title"].str(), 24);
        if (!parse_picture(x, s.file) || m.shots.size() >= 12) { error = "预览图清单有错误"; return false; }
        m.shots.push_back(s);
    }
    return true;
}

bool parse_manifest(const std::string& text, std::vector<Model>& out, std::string& error) {
    out.clear();
    Json j;
    if (!Json::parse(text, j) || !j["format"].is(Json::Type::Number)) { error = "apviz.json 不是有效的清单"; return false; }
    if (j["format"].num() != 1) { error = "清单格式较新，需要先更新本应用"; return false; }
    std::set<std::string> ids;
    for (const auto& x : j["models"].items()) {
        Model m;
        if (!Model::parse(x, m, error)) return false;
        if (!ids.insert(m.id).second || out.size() >= 100) { error = "apviz.json 里的模型有重复"; return false; }
        out.push_back(std::move(m));
    }
    if (out.empty()) { error = "这个仓库里还没有模型"; return false; }
    return true;
}

// --- Downloads ---

Fetch::Result Fetch::get(const std::vector<Item>& items, const std::atomic<bool>& cancel, const std::function<void(int64_t)>& progress) const {
    std::vector<const Item*> todo;
    for (const auto& i : items) todo.push_back(&i);
    Result last = Result::Ok;
    size_t most = 1;
    for (const auto& i : items) most = std::max(most, i.urls.size());
    // One call for all of them keeps the connection; what is missing is asked for at its other address.
    for (size_t round = 0; round < most + 1 && !todo.empty(); ++round) {
        // Plain arguments: the car's curl is built without -K and its settings file.
        std::vector<std::string> args = curl_;
        args.push_back("-q"); // no settings from elsewhere; has to be the first
        if (todo.size() > 1) args.insert(args.end(), {"--parallel", "--parallel-max", "8"});
        size_t number = 0;
        for (const Item* i : todo) {
            ::unlink(i->to.c_str());
            if (i != todo.front()) args.push_back("--next");
            args.insert(args.end(), {"--silent", "--show-error", "--location", "--fail", "--globoff", "--retry", "2", "--retry-delay", "1",
                                     "--connect-timeout", "12", "--speed-limit", "300", "--speed-time", "20", "--user-agent", "apviz-models",
                                     "--proto", "=https", "--proto-redir", "=https", "--max-filesize", std::to_string(i->max),
                                     "--write-out", std::to_string(number++) + " %{http_code}\\n", "--url", i->urls[round % i->urls.size()], "--output", i->to});
        }
        std::string codes;
        const int code = run(args, "", &codes, 15 * 60 * 1000, &cancel, [&] {
            if (!progress) return;
            int64_t n = 0;
            for (const auto& i : items) n += std::max<int64_t>(0, file_size(i.to));
            progress(n);
        });
        if (cancel) return Result::Cancelled;
        if (code == 2 || code == 126 || code == 127) { // it does not know an option, or is not there
            LOGE(kTag, "curl cannot be used here: exit code %d", code);
            return Result::Broken;
        }
        std::vector<std::string> http(todo.size(), "000"); // they end in any order
        std::istringstream lines(codes);
        std::string c;
        for (size_t k; lines >> k >> c;) if (k < http.size()) http[k] = c;
        std::vector<const Item*> left;
        last = Result::Ok;
        for (size_t k = 0; k < todo.size(); ++k) {
            c = http[k];
            const int64_t n = file_size(todo[k]->to);
            if (c == "200" && n >= 0 && n <= todo[k]->max && (todo[k]->size < 0 ? code == 0 || todo.size() > 1 : n == todo[k]->size)) continue;
            left.push_back(todo[k]);
            last = c == "000" ? Result::Offline : c == "404" || c == "401" || c == "403" ? Result::NotFound : Result::Failed;
            LOGW(kTag, "HTTP %s, curl %d: %s", c.c_str(), code, todo[k]->urls[round % todo[k]->urls.size()].c_str());
        }
        todo = left;
    }
    return todo.empty() ? Result::Ok : last;
}

} // namespace models
