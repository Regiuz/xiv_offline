// Windows C++17 Palace lab client adapter (GUI subsystem).
// Unsandboxed -> Start.exe /box:XIVPalaceLab ... /wait "self" <original args>
// Sandboxed (SbieDll) -> create hidden desktop, run self --inside there
// --inside (SbieDll + hidden desktop verified) -> run game on that desktop

#include <windows.h>
#include <cwchar>
#include <string>

namespace {

constexpr wchar_t kDesktopName[] = L"XIVPalaceLabHidden";
constexpr wchar_t kStartExe[] = L"C:\\Program Files\\Sandboxie-Plus\\Start.exe";
constexpr wchar_t kGameExe[] = L"F:\\client3.3\\game\\ffxiv_dx11.exe";
constexpr wchar_t kGameDir[] = L"F:\\client3.3\\game";

std::wstring SelfPath() {
    std::wstring buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) return std::wstring();
    buf.resize(n);
    return buf;
}

// Append the raw original lpCmdLine, adding only a separator if one is absent.
void AppendRaw(std::wstring& target, const wchar_t* raw) {
    if (!raw || !*raw) return;
    if (raw[0] != L' ' && raw[0] != L'\t') target.push_back(L' ');
    target += raw;
}

bool StripInsidePrefix(const wchar_t* cmd, std::wstring& originalArgs) {
    const wchar_t* p = cmd ? cmd : L"";
    while (*p == L' ' || *p == L'\t') ++p;
    if (std::wcsncmp(p, L"--inside", 8) != 0) return false;
    p += 8;
    if (*p != L'\0' && *p != L' ' && *p != L'\t') return false;
    originalArgs.assign(p);
    return true;
}

bool CurrentDesktopIsHidden() {
    HDESK desk = GetThreadDesktop(GetCurrentThreadId());
    if (!desk) return false;
    wchar_t name[256] = {};
    DWORD needed = 0;
    if (!GetUserObjectInformationW(desk, UOI_NAME, name, sizeof(name), &needed)) return false;
    return lstrcmpiW(name, kDesktopName) == 0;
}

DWORD RunAndWait(const std::wstring& app, const std::wstring& cmdLine, DWORD flags,
                 const wchar_t* desktop, const wchar_t* cwd) {
    std::wstring mutableCmd = cmdLine;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.lpDesktop = const_cast<wchar_t*>(desktop);
    if (app == kStartExe) {
        si.dwFlags |= STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
    }
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(app.c_str(), mutableCmd.data(), nullptr, nullptr, FALSE, flags,
                        nullptr, cwd, &si, &pi)) {
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR lpCmdLine, int) {
    std::wstring originalArgs;
    if (StripInsidePrefix(lpCmdLine, originalArgs)) {
        if (!GetModuleHandleW(L"SbieDll.dll")) return 1;
        if (!CurrentDesktopIsHidden()) return 1;

        std::wstring gameCmd = L"\"";
        gameCmd += kGameExe;
        gameCmd += L"\"";
        if (!originalArgs.empty()) {
            if (originalArgs[0] != L' ' && originalArgs[0] != L'\t') gameCmd.push_back(L' ');
            gameCmd += originalArgs;
        }
        return static_cast<int>(RunAndWait(kGameExe, gameCmd, 0, kDesktopName, kGameDir));
    }

    std::wstring self = SelfPath();
    if (self.empty()) return 1;

    if (GetModuleHandleW(L"SbieDll.dll")) {
        HDESK desk = CreateDesktopW(kDesktopName, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        if (!desk) desk = OpenDesktopW(kDesktopName, 0, FALSE, GENERIC_ALL);
        if (!desk) return 1;

        std::wstring cmd = L"\"";
        cmd += self;
        cmd += L"\" --inside";
        AppendRaw(cmd, lpCmdLine);
        DWORD code = RunAndWait(self, cmd, CREATE_NO_WINDOW, kDesktopName, nullptr);
        CloseDesktop(desk);
        return static_cast<int>(code);
    }

    std::wstring cmd = L"\"";
    cmd += kStartExe;
    cmd += L"\" /box:XIVPalaceLab /silent /hide_window /wait \"";
    cmd += self;
    cmd += L"\"";
    AppendRaw(cmd, lpCmdLine);
    return static_cast<int>(RunAndWait(kStartExe, cmd, 0, nullptr, nullptr));
}
