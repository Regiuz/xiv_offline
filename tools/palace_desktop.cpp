#include <windows.h>
#include <stdio.h>
#include <wchar.h>

static const wchar_t* kDesk = L"XIVPalaceLabHidden";
static const wchar_t* kScript = L"E:\\XIV_OFFLINE\\build\\palace-lab\\launcher\\session.ps1";

static int Child() {
    HDESK hd = GetThreadDesktop(GetCurrentThreadId());
    wchar_t name[64] = {};
    DWORD need = 0;
    BOOL ok = GetUserObjectInformationW(hd, UOI_NAME, name, sizeof(name), &need);
    wprintf(L"child: thread desktop=%ls ok=%d\n", ok ? name : L"?", ok);
    return (ok && _wcsicmp(name, kDesk) == 0) ? 42 : 43;
}

static int Session() {
    int dc = Child();
    if (dc != 42) { wprintf(L"session: not on hidden desktop, skipping launch\n"); return dc; }
    wchar_t cmd[512];
    swprintf(cmd, 512, L"powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File \"%ls\"", kScript);
    STARTUPINFOW si = {}; si.cb = sizeof(si); si.lpDesktop = (LPWSTR)kDesk;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe", cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    if (!ok) { wprintf(L"FAIL: session CreateProcessW err=%lu\n", GetLastError()); return 6; }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    wprintf(L"session: powershell exit=%lu\n", code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return (int)code;
}

static int Run() {
    HDESK hd = CreateDesktopW(kDesk, NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!hd) { wprintf(L"FAIL: CreateDesktopW err=%lu\n", GetLastError()); return 3; }
    wprintf(L"run: created desktop %ls hd=%p (no switch)\n", kDesk, (void*)hd);
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    wchar_t cmd[MAX_PATH + 32];
    swprintf(cmd, MAX_PATH + 32, L"\"%ls\" --session", exe);
    STARTUPINFOW si = {}; si.cb = sizeof(si); si.lpDesktop = (LPWSTR)kDesk;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    if (!ok) { wprintf(L"FAIL: CreateProcessW err=%lu\n", GetLastError()); return 4; }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    wprintf(L"run: session exit=%lu\n", code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return (int)code;
}

int wmain(int argc, wchar_t** argv) {
    if (!GetModuleHandleW(L"SbieDll.dll")) { wprintf(L"FAIL: SbieDll.dll not loaded\n"); return 2; }
    if (argc > 1 && _wcsicmp(argv[1], L"--child") == 0) return Child();
    if (argc > 1 && _wcsicmp(argv[1], L"--session") == 0) return Session();
    if (argc > 1 && _wcsicmp(argv[1], L"--run") == 0) return Run();
    HDESK hd = CreateDesktopW(kDesk, NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!hd) { wprintf(L"FAIL: CreateDesktopW err=%lu\n", GetLastError()); return 3; }
    wprintf(L"parent: created desktop %ls hd=%p (no switch)\n", kDesk, (void*)hd);
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    wchar_t cmd[MAX_PATH + 32];
    swprintf(cmd, MAX_PATH + 32, L"\"%ls\" --child", exe);
    STARTUPINFOW si = {}; si.cb = sizeof(si); si.lpDesktop = (LPWSTR)kDesk;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    if (!ok) { wprintf(L"FAIL: CreateProcessW err=%lu\n", GetLastError()); return 4; }
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    wprintf(L"parent: child exit=%lu expect=42\n", code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code == 42 ? 0 : 5;
}
