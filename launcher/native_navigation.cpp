#include "native.h"

#include <tlhelp32.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <set>
#include <set>

namespace native {
namespace {
struct CaseLess {
    bool operator()(const std::string& a,const std::string& b)const{
        return _stricmp(a.c_str(),b.c_str())<0;
    }
};

const wchar_t* const navExtensions[] = {L"nav", L"ground", L"navmesh_cache"};

fs::path navRoot(const Context& ctx) { return ctx.bin / L"navi"; }
fs::path navReceipt(const Context& ctx) { return ctx.save / L"navigation.tsv"; }
fs::path navOut(const Context& ctx) { return ctx.save / L"navigation.out"; }
fs::path navErr(const Context& ctx) { return ctx.save / L"navigation.err"; }

bool validMapName(const std::string& map) {
    if (map.empty()) return false;
    for (unsigned char c : map) {
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

bool fileExists(const fs::path& path) {
    const DWORD attrs = GetFileAttributesW(path.wstring().c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        start = 3;
    }
    while (start < text.size()) {
        size_t end = start;
        while (end < text.size() && text[end] != '\r' && text[end] != '\n') ++end;
        lines.push_back(text.substr(start, end - start));
        if (end == text.size()) break;
        if (text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n') start = end + 2;
        else start = end + 1;
    }
    return lines;
}

std::vector<std::string> splitTabs(const std::string& line) {
    std::vector<std::string> fields;
    size_t start = 0;
    while (true) {
        size_t end = line.find('\t', start);
        fields.push_back(line.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return fields;
}

bool parsePositive(const std::string& s) {
    if (s.empty() || s[0] < '1' || s[0] > '9') return false;
    for (unsigned char c : s) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

bool parseDigits(const std::string& s, uint64_t& value) {
    if (s.empty()) return false;
    value = 0;
    for (unsigned char c : s) {
        if (c < '0' || c > '9') return false;
        if (value > (UINT64_MAX - (c - '0')) / 10) return false;
        value = value * 10 + (c - '0');
    }
    return true;
}

bool parsePowerShellInt(const std::string& raw, int& value) {
    size_t a = 0, b = raw.size();
    while (a < b && (raw[a] == ' ' || raw[a] == '\t' || raw[a] == '\r' || raw[a] == '\n')) ++a;
    while (b > a && (raw[b - 1] == ' ' || raw[b - 1] == '\t' || raw[b - 1] == '\r' || raw[b - 1] == '\n')) --b;
    if (a == b) return false;
    bool neg = false;
    if (raw[a] == '+' || raw[a] == '-') { neg = raw[a] == '-'; ++a; }
    if (a == b) return false;
    uint64_t n = 0;
    for (size_t i = a; i < b; ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c < '0' || c > '9') return false;
        n = n * 10 + (c - '0');
        if (n > 2147483648ULL) return false;
    }
    int64_t signedValue = neg ? -static_cast<int64_t>(n) : static_cast<int64_t>(n);
    if (signedValue < INT32_MIN || signedValue > INT32_MAX) return false;
    value = static_cast<int>(signedValue);
    return true;
}

std::string clientName(const Context& ctx) {
    auto it = ctx.settings.find("client");
    if (it == ctx.settings.end()) throw std::runtime_error("Missing client setting.");
    return it->second;
}

std::string getMapStamp(const std::string& map, const fs::path& directory) {
    if (!validMapName(map)) throw std::runtime_error("Invalid navigation map name.");
    std::string stamp = map;
    const fs::path mapDir = directory / fs::path(wide(map));
    auto appendFile = [&](const std::wstring& ext) {
        fs::path file = mapDir / (wide(map) + L"." + ext);
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(file.wstring().c_str(), GetFileExInfoStandard, &data) ||
            (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (data.nFileSizeHigh == 0 && data.nFileSizeLow == 0)) {
            throw std::runtime_error("Missing " + map + "." + utf8(ext));
        }
        uint64_t size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        uint64_t ticks = (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) |
                         data.ftLastWriteTime.dwLowDateTime;
        stamp += "\t" + std::to_string(size) + "\t" + std::to_string(ticks);
    };
    for (const wchar_t* ext : navExtensions) appendFile(ext);
    return stamp;
}

int invokeNavExport(const Context& ctx, const fs::path& directory, const std::string& action) {
    if (!fileExists(ctx.bin / L"tools" / L"nav_export.exe")) {
        throw std::runtime_error("Missing nav_export.exe. Run build.cmd with the launcher closed.");
    }
    std::wstring args = quote((ctx.game / L"sqpack").wstring()) + L" 4 " + wide(action);
    Process process = spawn(ctx.bin / L"tools" / L"nav_export.exe", args, directory,
                            navOut(ctx), navErr(ctx), true);
    const DWORD exitCode = process.wait();
    if (exitCode != 0 && !(action == "--verify" && exitCode == 1)) {
        throw std::runtime_error("Navigation " + action + " failed (" +
                                 std::to_string(exitCode) + "). See local/navigation.out and .err.");
    }
    return static_cast<int>(exitCode);
}

std::set<std::string,CaseLess> getVerifiedMaps(const Context& ctx, int total) {
    const int result = invokeNavExport(ctx, ctx.bin, "--verify");
    std::set<std::string,CaseLess> valid;
    bool summary = false;
    const std::string expected = " of " + std::to_string(total) + " maps for ";
    for (const std::string& line : splitLines(read(navOut(ctx)))) {
        const auto fields = splitTabs(line);
        if (fields.size() == 3 && validMapName(fields[0]) &&
            parsePositive(fields[1]) && parsePositive(fields[2])) {
            valid.insert(fields[0]);
        }
        const std::string prefix = "Verified ";
        if (!line.rfind(prefix, 0)) {
            size_t pos = prefix.size();
            size_t digits = pos;
            while (digits < line.size() && line[digits] >= '0' && line[digits] <= '9') ++digits;
            if (digits > pos && line.compare(digits, expected.size(), expected) == 0) {
                uint64_t count = 0;
                if (parseDigits(line.substr(pos, digits - pos), count)) {
                    summary = count == valid.size();
                }
            }
        }
    }
    if (!summary || ((result == 0) != (valid.size() == static_cast<size_t>(total)))) {
        throw std::runtime_error("Navigation verification failed. See local/navigation.out and .err.");
    }
    return valid;
}

fs::path fullPath(const fs::path& path) {
    std::error_code ec;
    fs::path absolute = fs::absolute(path, ec);
    if (ec) absolute = path;
    return absolute.lexically_normal();
}

bool samePath(const fs::path& a, const fs::path& b) {
    return _wcsicmp(fullPath(a).wstring().c_str(), fullPath(b).wstring().c_str()) == 0;
}

void checkNoServerRunning(const Context& ctx) {
    std::vector<fs::path> worldPaths{fullPath(ctx.bin / L"server.exe")};
    if (fileExists(ctx.root / L"build.cmd")) {
        worldPaths.push_back(fullPath(ctx.root / L"server" / L"Sapphire" / L"bin" / L"server.exe"));
        worldPaths.push_back(fullPath(ctx.root / L"build" / L"release-server" / L"bin" / L"server.exe"));
    }
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("Unable to enumerate processes.");
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool ok = Process32FirstW(snapshot, &entry) != FALSE;
    while (ok) {
        if (_wcsicmp(entry.szExeFile, L"server.exe") == 0) {
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                                         FALSE, entry.th32ProcessID);
            if (!process) {
                const DWORD err = GetLastError();
                if (err != ERROR_INVALID_PARAMETER) {
                    CloseHandle(snapshot);
                    throw std::runtime_error("Cannot identify server.exe (PID " +
                                             std::to_string(entry.th32ProcessID) +
                                             "). Check its location in Task Manager before retrying.");
                }
            } else {
                std::wstring image(32768, L'\0');
                DWORD length = static_cast<DWORD>(image.size());
                const bool named = QueryFullProcessImageNameW(process, 0, image.data(), &length) != FALSE;
                if (!named || length == 0) {
                    const bool exited = WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
                    CloseHandle(process);
                    if (!exited) {
                        CloseHandle(snapshot);
                        throw std::runtime_error("Cannot identify server.exe (PID " +
                                                 std::to_string(entry.th32ProcessID) +
                                                 "). Check its location in Task Manager before retrying.");
                    }
                } else {
                    CloseHandle(process);
                    image.resize(length);
                    const fs::path actual(image);
                    for (const fs::path& world : worldPaths) {
                        if (samePath(actual, world)) {
                            CloseHandle(snapshot);
                            throw std::runtime_error("This installation's server is running (PID " +
                                                     std::to_string(entry.th32ProcessID) +
                                                     "). Close its session and retry Build navigation.");
                        }
                    }
                }
            }
        }
        ok = Process32NextW(snapshot, &entry) != FALSE;
    }
    CloseHandle(snapshot);
}

// Only clean the fresh, private export folder. Filesystem removal does
// not follow directory symlinks. An exporter failure must retain the old maps.
void cleanExport(const fs::path& work){
    std::error_code ec;
    fs::remove_all(work,ec);
}

void copyInto(const fs::path& source, const fs::path& dest) {
    if (!MoveFileExW(source.wstring().c_str(), dest.wstring().c_str(), MOVEFILE_REPLACE_EXISTING)) {
        throw std::runtime_error("Unable to install " + utf8(dest.filename().wstring()) +
                                 " (" + std::to_string(GetLastError()) + ").");
    }
}

} // namespace

bool navigationReady(Context& ctx) {
    try {
        const fs::path receipt = navReceipt(ctx);
        if (!fileExists(receipt)) return false;
        const auto lines = splitLines(read(receipt));
        if (lines.size() < 3 || lines[0] != clientName(ctx)) return false;
        int count = 0;
        if (!parsePowerShellInt(lines[1], count)) return false;
        if (count != static_cast<int>(lines.size() - 2)) return false;
        std::set<std::string,CaseLess> seen;
        const fs::path root = navRoot(ctx);
        for (size_t i = 2; i < lines.size(); ++i) {
            const std::string map = splitTabs(lines[i])[0];
            if (seen.count(map)) return false;
            if (lines[i] != getMapStamp(map, root)) return false;
            seen.insert(map);
        }
        return true;
    } catch (...) {
        return false;
    }
}

void buildNavigation(Context& ctx) {
    checkNoServerRunning(ctx);
    if (!fileExists(ctx.bin / L"tools" / L"nav_export.exe")) {
        throw std::runtime_error("Missing nav_export.exe. Run build.cmd with the launcher closed.");
    }
    ctx.status("Reading client maps", 1);
    const fs::path root = navRoot(ctx);
    const fs::path receipt = navReceipt(ctx);
    fs::create_directories(root);

    const int listResult = invokeNavExport(ctx, ctx.bin, "--list");
    (void)listResult;
    std::map<std::string, std::string,CaseLess> zones;
    for (const std::string& line : splitLines(read(navOut(ctx)))) {
        if (line.size() < 10 || line.compare(line.size() - 10, 10, "\tavailable") != 0) continue;
        const auto fields = splitTabs(line);
        uint64_t listId = 0;
        if (fields.size() != 4 || !parseDigits(fields[0], listId) || !validMapName(fields[1])) {
            throw std::runtime_error("Unexpected client map list.");
        }
        const std::string& path = fields[2];
        auto normalized=path;
        for(auto& ch:normalized)if(ch>='A'&&ch<='Z')ch+='a'-'A';
        const size_t marker = normalized.rfind("/level/");
        if (marker == std::string::npos || marker == 0 || marker + 7 >= path.size()) {
            throw std::runtime_error("Unexpected client map list.");
        }
        const std::string map = path.substr(marker + 7);
        if (!validMapName(map) || fields[3] != "available") {
            throw std::runtime_error("Unexpected client map list.");
        }
        const std::string& zone = fields[1];
        if (!zones.count(map) || !_stricmp(zone.c_str(),map.c_str())) zones[map] = zone;
    }
    if (zones.empty()) throw std::runtime_error("No available maps found in the selected client.");

    std::vector<std::string> maps;
    maps.reserve(zones.size());
    for (const auto& item : zones) maps.push_back(item.first);
    const int total = static_cast<int>(maps.size());

    fs::remove(receipt);
    ctx.status("Checking " + std::to_string(total) + " maps", 2);
    auto valid = getVerifiedMaps(ctx, total);

    std::vector<std::string> pending;
    for (const std::string& map : maps) {
        if (!valid.count(map) || !fileExists(root / wide(map) / (wide(map) + L".visibility"))) {
            pending.push_back(map);
        }
    }
    if (!pending.empty()) {
        const fs::path work = ctx.root / L"build" / wide("navigation-" + secret());
        fs::create_directories(work.parent_path());
        if(!fs::create_directory(work))throw std::runtime_error("Cannot create private navigation folder.");
        try {
            int done = total - static_cast<int>(pending.size());
            for (const std::string& map : pending) {
                const int percent = 3 + static_cast<int>(std::nearbyint(92.0 * done / total));
                ctx.status("Building " + map + " (" + std::to_string(done + 1) + "/" +
                           std::to_string(total) + ")", percent);
                std::vector<std::wstring> extensions{L"visibility"};
                if (valid.count(map)) {
                    invokeNavExport(ctx, work, "--visibility " + zones.at(map));
                } else {
                    invokeNavExport(ctx, work, zones.at(map));
                    getMapStamp(map, work / L"navi");
                    extensions.push_back(L"nav");
                    extensions.push_back(L"ground");
                    extensions.push_back(L"navmesh_cache");
                }
                const fs::path built = work / L"navi" / wide(map);
                WIN32_FILE_ATTRIBUTE_DATA visibility{};
                if (!GetFileAttributesExW((built / (wide(map) + L".visibility")).wstring().c_str(),
                                          GetFileExInfoStandard, &visibility) ||
                    (visibility.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                    (visibility.nFileSizeHigh == 0 && visibility.nFileSizeLow == 0)) {
                    throw std::runtime_error("Missing " + map + ".visibility");
                }
                const fs::path target = root / wide(map);
                fs::create_directories(target);
                for (const std::wstring& ext : extensions) {
                    const fs::path source = built / (wide(map) + L"." + ext);
                    const fs::path dest = target / (wide(map) + L"." + ext);
                    copyInto(source, dest);
                }
                const fs::path obj = built / (wide(map) + L".obj");
                if (!DeleteFileW(obj.wstring().c_str())) {
                    const DWORD err = GetLastError();
                    if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND) {
                        throw std::runtime_error("Unable to remove " + map + ".obj (" +
                                                 std::to_string(err) + ").");
                    }
                }
                ++done;
            }
        } catch (...) {
            cleanExport(work);
            throw;
        }
        cleanExport(work);
        ctx.status("Verifying " + std::to_string(total) + " maps", 96);
        valid = getVerifiedMaps(ctx, total);
    }

    std::string receiptText = clientName(ctx) + "\n" + std::to_string(total);
    for (const std::string& map : maps) {
        if (!valid.count(map)) {
            throw std::runtime_error("Map " + map +
                                     " failed verification. See local/navigation.err and retry.");
        }
        receiptText += "\n" + getMapStamp(map, root);
    }
    write(receipt, receiptText);
    ctx.status("Navigation verified. Ready to play.");
}

} // namespace native
