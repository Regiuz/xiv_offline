#include "native.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <system_error>

namespace native {
namespace {

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool validMarker(const std::string& v) {
    if (v.size() != 20) return false;
    static const int dots[] = {4, 7, 10, 15};
    for (int i = 0; i < 20; ++i) {
        bool dot = false;
        for (int d : dots) if (i == d) dot = true;
        if (dot) {
            if (v[i] != '.') return false;
        } else if (!isDigit(v[i])) {
            return false;
        }
    }
    int year = (v[0] - '0') * 1000 + (v[1] - '0') * 100 + (v[2] - '0') * 10 + (v[3] - '0');
    int month = (v[5] - '0') * 10 + (v[6] - '0');
    int day = (v[8] - '0') * 10 + (v[9] - '0');
    if (year < 1 || month < 1 || month > 12 || day < 1) return false;
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = days[month - 1];
    bool leap = (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
    if (month == 2 && leap) maxDay = 29;
    return day <= maxDay;
}

std::string readMarker(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Invalid version in " + utf8(path.wstring()));
    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad()) throw std::runtime_error("Invalid version in " + utf8(path.wstring()));
    std::string s = ss.str();
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF &&
        (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) {
        s.erase(0, 3);
    }
    auto ws = [](unsigned char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
    };
    size_t b = 0, e = s.size();
    while (b < e && ws((unsigned char)s[b])) ++b;
    while (e > b && ws((unsigned char)s[e - 1])) --e;
    s = s.substr(b, e - b);
    if (!validMarker(s)) throw std::runtime_error("Invalid version in " + utf8(path.wstring()));
    return s;
}

const json& requireSteps(const json& manifest, const char* name) {
    auto it = manifest.find(name);
    if (it == manifest.end() || !it->is_array() || it->empty())
        throw std::runtime_error("Invalid patches.json.");
    for (const auto& step : *it) {
        if (!step.is_object()) throw std::runtime_error("Invalid patches.json.");
        auto v = step.find("version");
        if (v == step.end() || !v->is_string() || v->get_ref<const std::string&>().empty())
            throw std::runtime_error("Invalid patches.json.");
    }
    return *it;
}

bool equalsIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'A' && x <= 'Z') x = (unsigned char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (unsigned char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

bool testIndexFiles(const fs::path& dir, const std::map<std::string, std::string>& files, bool bad) {
    if (bad) return false;
    for (const auto& kv : files) {
        std::error_code ec;
        fs::path p = dir / kv.first;
        if (!fs::is_regular_file(p, ec) || ec) return false;
        std::string got;
        try {
            got = native::sha256(p);
        } catch (...) {
            return false;
        }
        if (!equalsIgnoreCase(got, kv.second)) return false;
    }
    return true;
}

} // namespace

json clientPlan(const fs::path& game,const json& manifest) {
    std::error_code ec;
    if (!fs::is_directory(game / "sqpack" / "ffxiv", ec) || ec)
        throw std::runtime_error("Select the client folder containing game, ffxivgame.ver and sqpack.");
    if (!fs::is_regular_file(game / "ffxivgame.ver", ec) || ec)
        throw std::runtime_error("Select the client folder containing game, ffxivgame.ver and sqpack.");
    if (!manifest.is_object()) throw std::runtime_error("Invalid patches.json.");
    auto baseIt = manifest.find("base");
    if (baseIt == manifest.end() || !baseIt->is_string() ||
        baseIt->get_ref<const std::string&>().empty()) {
        throw std::runtime_error("Invalid patches.json.");
    }
    const json& gameSteps = requireSteps(manifest, "game");
    const json& exSteps = requireSteps(manifest, "ex1");
    std::string releaseBase = baseIt->get<std::string>();
    std::string gameTarget = gameSteps.back().at("version").get<std::string>();
    std::string exTarget = exSteps.back().at("version").get<std::string>();
    std::string exFirst = exSteps.front().at("version").get<std::string>();

    std::string base = readMarker(game / "ffxivgame.ver");
    std::string ex;
    fs::path exVers = game / "sqpack" / "ex1" / "ex1.ver";
    std::error_code e2;
    bool hasExMarker = fs::is_regular_file(exVers, e2);
    if (hasExMarker && !e2) {
        ex = readMarker(exVers);
    } else {
        fs::path exDir = game / "sqpack" / "ex1";
        std::error_code e3;
        if (fs::is_directory(exDir, e3) && !e3) {
            fs::directory_iterator it(exDir, e3), end;
            if (e3 || it != end)
                throw std::runtime_error("EX1 data has no version. Restore its marker before updating.");
        }
    }

    std::string from = (base == "2014.06.25.0000.0001")
        ? "2014.06.25.0000.0000" : base;
    if (from.compare(releaseBase) < 0 || from.compare(gameTarget) > 0)
        throw std::runtime_error("Unsupported game version " + base +
            ". Supported range is " + releaseBase + " to " + gameTarget + ".");
    if (!ex.empty() && (ex.compare(exFirst) < 0 || ex.compare(exTarget) > 0))
        throw std::runtime_error("Unsupported EX1 version " + ex + ".");
    if (ex == "2015.07.03.0000.0002") {
        std::map<std::string, std::string> indexes;
        bool bad = false;
        for (const auto& step : exSteps) {
            auto files = step.find("files");
            if (files == step.end() || !files->is_object()) continue;
            for (auto it = files->begin(); it != files->end(); ++it) {
                if (lowerAscii(it.key()).find(".index") == std::string::npos) continue;
                if (it.value().is_string()) {
                    indexes[it.key()] = it.value().get<std::string>();
                } else {
                    bad = true;
                }
            }
        }
        if (!indexes.empty() && testIndexFiles(game, indexes, bad)) ex = exTarget;
    }

    json plan = json::array();
    for (const auto& step : gameSteps) {
        if (step.at("version").get<std::string>().compare(from) > 0)
            {plan.push_back(step);plan.back()["repository"]="game";}
    }
    for (const auto& step : exSteps) {
        if (step.at("version").get<std::string>().compare(ex) > 0)
            {plan.push_back(step);plan.back()["repository"]="ex1";}
    }
    return plan;
}

} // namespace native
