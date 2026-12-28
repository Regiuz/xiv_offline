#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

namespace script_zone_detail {

inline bool isAsciiSpace(unsigned char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n'
        || c == '\f' || c == '\v';
}

inline std::string_view trimAscii(std::string_view s) noexcept
{
    while (!s.empty() && isAsciiSpace(static_cast<unsigned char>(s.front())))
        s.remove_prefix(1);
    while (!s.empty() && isAsciiSpace(static_cast<unsigned char>(s.back())))
        s.remove_suffix(1);
    return s;
}

inline bool equalsAsciiIgnoreCase(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
        return false;

    for (std::size_t i = 0; i < a.size(); ++i) {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z')
            ca = static_cast<unsigned char>(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z')
            cb = static_cast<unsigned char>(cb + ('a' - 'A'));
        if (ca != cb)
            return false;
    }
    return true;
}

inline std::string_view decodeText(const unsigned char* data, std::size_t size,
                                   char* out, std::size_t outCapacity) noexcept
{
    if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
        return {reinterpret_cast<const char*>(data + 3), size - 3};

    const bool utf16Le = size >= 2 && data[0] == 0xFF && data[1] == 0xFE;
    const bool utf16Be = size >= 2 && data[0] == 0xFE && data[1] == 0xFF;
    if (!utf16Le && !utf16Be)
        return {reinterpret_cast<const char*>(data), size};

    std::size_t n = 0;
    for (std::size_t i = 2; i + 1 < size && n < outCapacity; i += 2) {
        const unsigned int c = utf16Le
            ? static_cast<unsigned int>(data[i] | (data[i + 1] << 8))
            : static_cast<unsigned int>((data[i] << 8) | data[i + 1]);
        out[n++] = c < 0x80 ? static_cast<char>(c) : '?';
    }
    return {out, n};
}

inline bool hasInternetZoneId(std::string_view text) noexcept
{
    bool inZoneTransfer = false;
    std::size_t pos = 0;

    while (pos < text.size()) {
        std::size_t end = pos;
        while (end < text.size() && text[end] != '\r' && text[end] != '\n')
            ++end;

        const std::string_view line = trimAscii(text.substr(pos, end - pos));

        if (!line.empty() && line.front() == '[') {
            const std::size_t close = line.find(']');
            if (close == std::string_view::npos) {
                inZoneTransfer = false;
            } else {
                const std::string_view tail = trimAscii(line.substr(close + 1));
                const bool tailOk = tail.empty() || tail.front() == ';' || tail.front() == '#';
                inZoneTransfer = tailOk
                    && equalsAsciiIgnoreCase(trimAscii(line.substr(1, close - 1)), "ZoneTransfer");
            }
        } else if (inZoneTransfer && !line.empty()
                   && line.front() != ';' && line.front() != '#') {
            const std::size_t eq = line.find('=');
            if (eq != std::string_view::npos
                && equalsAsciiIgnoreCase(trimAscii(line.substr(0, eq)), "ZoneId")) {
                std::string_view value = trimAscii(line.substr(eq + 1));
                const std::size_t comment = value.find_first_of(";#");
                if (comment != std::string_view::npos)
                    value = trimAscii(value.substr(0, comment));
                if (value == "3" || value == "4")
                    return true;
            }
        }

        if (end == text.size())
            break;
        pos = end + 1;
        if (text[end] == '\r' && pos < text.size() && text[pos] == '\n')
            ++pos;
    }
    return false;
}

} // namespace script_zone_detail

inline bool hasInternetMark(const std::filesystem::path& script)
{
    std::filesystem::path stream = script;
    stream += L":Zone.Identifier";

    const HANDLE handle = CreateFileW(stream.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;

    constexpr std::size_t kMaxRead = 8192;
    std::array<unsigned char, kMaxRead> bytes;
    DWORD bytesRead = 0;
    const BOOL ok = ReadFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()),
                             &bytesRead, nullptr);
    CloseHandle(handle);
    if (!ok || bytesRead == 0)
        return false;

    std::array<char, kMaxRead> decoded;
    const std::string_view text = script_zone_detail::decodeText(
        bytes.data(), bytesRead, decoded.data(), decoded.size());
    return script_zone_detail::hasInternetZoneId(text);
}

// Lowercase SHA-256 of a file's bytes. Returns false if the file cannot be read.
inline bool sha256Hex(const std::filesystem::path& file, std::string& hex)
{
    hex.clear();

    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;

    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = false;

    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        DWORD objectSize = 0;
        DWORD digestSize = 0;
        DWORD written = 0;
        if (BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                 reinterpret_cast<PUCHAR>(&objectSize), sizeof(objectSize), &written, 0) == 0
            && BCryptGetProperty(algorithm, BCRYPT_HASH_LENGTH,
                 reinterpret_cast<PUCHAR>(&digestSize), sizeof(digestSize), &written, 0) == 0
            && digestSize <= 64) {
            std::vector<unsigned char> object(objectSize > 0 ? objectSize : 1);
            if (BCryptCreateHash(algorithm, &hash, object.data(), objectSize,
                                 nullptr, 0, 0) == 0) {
                std::array<unsigned char, 8192> chunk;
                bool readOk = true;
                for (;;) {
                    DWORD count = 0;
                    if (!ReadFile(handle, chunk.data(),
                                  static_cast<DWORD>(chunk.size()), &count, nullptr)) {
                        readOk = false;
                        break;
                    }
                    if (count == 0)
                        break;
                    if (BCryptHashData(hash, chunk.data(), count, 0) != 0) {
                        readOk = false;
                        break;
                    }
                }

                std::array<unsigned char, 64> digest{};
                if (readOk && BCryptFinishHash(hash, digest.data(), digestSize, 0) == 0) {
                    static constexpr char digits[] = "0123456789abcdef";
                    hex.reserve(digestSize * 2);
                    for (DWORD i = 0; i < digestSize; ++i) {
                        hex.push_back(digits[digest[i] >> 4]);
                        hex.push_back(digits[digest[i] & 0x0F]);
                    }
                    ok = true;
                }
            }
        }
    }

    if (hash)
        BCryptDestroyHash(hash);
    if (algorithm)
        BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(handle);
    return ok;
}

// A script this build may unblock, with the SHA-256 generated at build time.
struct KnownScript
{
    const wchar_t* name;
    const char* sha256;
};

// Removes the download mark from script only when its bytes match the hash
// embedded for that exact path. Returns true when there is nothing to do
// (no mark) or when the mark was removed. Returns false when a mark exists but
// the script is unknown, was modified, or the mark cannot be deleted.
inline bool unblockScript(const std::filesystem::path& script,
                          const KnownScript* scripts, std::size_t count)
{
    if (!hasInternetMark(script))
        return true;

    const std::filesystem::path name = script.lexically_normal();
    for (std::size_t i = 0; i < count; ++i) {
        if (name != std::filesystem::path(scripts[i].name))
            continue;

        std::string actual;
        if (!sha256Hex(script, actual)
            || !script_zone_detail::equalsAsciiIgnoreCase(actual, scripts[i].sha256))
            return false;

        std::filesystem::path stream = script;
        stream += L":Zone.Identifier";
        return DeleteFileW(stream.c_str()) != 0;
    }
    return false;
}

template <std::size_t N>
inline bool unblockScript(const std::filesystem::path& script,
                          const KnownScript (&scripts)[N])
{
    return unblockScript(script, scripts, N);
}
