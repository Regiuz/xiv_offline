#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cwchar>
#include <cstdlib>

struct PickCtx { HWND best; long long area; DWORD requirePid; };

static bool IsGame(HWND h) {
    DWORD p = 0; GetWindowThreadProcessId(h, &p); if (!p) return false;
    if (!IsWindowVisible(h)) return false;
    RECT r; GetClientRect(h, &r); if (r.right <= 0 || r.bottom <= 0) return false;
    HANDLE f = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p);
    if (!f) return false;
    WCHAR b[MAX_PATH]; DWORD n = MAX_PATH; bool ok = false;
    if (QueryFullProcessImageNameW(f, 0, b, &n)) {
        const WCHAR* e = wcsrchr(b, L'\\'); e = e ? e + 1 : b;
        ok = _wcsicmp(e, L"ffxiv_dx11.exe") == 0;
    }
    CloseHandle(f); return ok;
}
static BOOL CALLBACK Pick(HWND h, LPARAM lp) {
    PickCtx* c = (PickCtx*)lp;
    if (!IsGame(h)) return TRUE;
    RECT r; GetClientRect(h, &r);
    long long a = (long long)r.right * r.bottom;
    if (a > c->area) { c->area = a; c->best = h; }
    return TRUE;
}
static bool HasSbieDll(DWORD pid) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (s == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me{}; me.dwSize = sizeof(me);
    bool found = false;
    for (BOOL ok = Module32FirstW(s, &me); ok; ok = Module32NextW(s, &me)) {
        if (_wcsicmp(me.szModule, L"SbieDll.dll") == 0) { found = true; break; }
    }
    CloseHandle(s); return found;
}
static bool DesktopIsHidden(DWORD tid) {
    HDESK wd = GetThreadDesktop(tid);
    if (!wd) { fwprintf(stderr, L"GetThreadDesktop(tid=%lu) failed %lu\n", tid, GetLastError()); return false; }
    WCHAR name[256]; DWORD n = 0;
    if (!GetUserObjectInformationW(wd, UOI_NAME, name, sizeof(name), &n)) {
        fwprintf(stderr, L"GetUserObjectInformationW(tid=%lu, UOI_NAME) failed %lu\n", tid, GetLastError());
        return false;
    }
    DWORD cch = n / sizeof(WCHAR);
    name[cch < 256 ? cch : 255] = 0;
    if (_wcsicmp(name, L"XIVPalaceLabHidden") != 0) {
        fwprintf(stderr, L"tid=%lu desktop is \"%ls\", want \"XIVPalaceLabHidden\"\n", tid, name);
        return false;
    }
    return true;
}
int wmain(int argc, wchar_t** argv) {
    DWORD wantPid = 0; UINT vk = 0; bool sendKey = false;
    if (argc >= 2 && argv[1][0]) {
        wchar_t* end = nullptr; wantPid = (DWORD)wcstoul(argv[1], &end, 10);
        if (!end || *end || !wantPid) { fwprintf(stderr, L"bad pid arg\n"); return 2; }
    }
    if (argc >= 3 && argv[2][0]) {
        wchar_t* end = nullptr; unsigned long v = wcstoul(argv[2], &end, 10);
        if (!end || *end || v == 0 || v > 0xFE) { fwprintf(stderr, L"bad vk arg\n"); return 2; }
        vk = (UINT)v; sendKey = true;
    }
    if (!GetModuleHandleW(L"SbieDll.dll")) { fwprintf(stderr, L"SbieDll.dll not loaded\n"); return 1; }
    HDESK d = OpenDesktopW(L"XIVPalaceLabHidden", 0, FALSE, GENERIC_ALL);
    if (!d) { fwprintf(stderr, L"OpenDesktopW failed %lu\n", GetLastError()); return 1; }
    if (!SetThreadDesktop(d)) { fwprintf(stderr, L"SetThreadDesktop failed %lu\n", GetLastError()); return 1; }
    PickCtx ctx{ nullptr, -1, wantPid };
    EnumDesktopWindows(d, Pick, (LPARAM)&ctx);
    HWND h = ctx.best;
    if (!h) { fwprintf(stderr, L"ffxiv_dx11.exe window not found\n"); return 1; }
    DWORD pid = 0, tid = GetWindowThreadProcessId(h, &pid);
    if (wantPid && pid != wantPid) { fwprintf(stderr, L"pid mismatch: window=%lu want=%lu\n", pid, wantPid); return 1; }
    bool ownHidden = DesktopIsHidden(GetCurrentThreadId());
    if (!ownHidden) fwprintf(stderr, L"own thread (tid=%lu) desktop check failed\n", GetCurrentThreadId());
    if (!DesktopIsHidden(tid)) {
        WCHAR cls[128]; cls[0] = 0;
        if (!GetClassNameW(h, cls, 128)) cls[0] = 0;
        fwprintf(stderr, L"window thread not on XIVPalaceLabHidden: hwnd=%p class=%ls tid=%lu ownHidden=%d\n",
                 (void*)h, cls, tid, ownHidden ? 1 : 0);
        return 1;
    }
    if (!HasSbieDll(pid)) { fwprintf(stderr, L"SbieDll.dll not loaded in target pid %lu\n", pid); return 1; }
    if (sendKey) {
        UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) & 0xFF;
        if (!scan) { fwprintf(stderr, L"no scan code for vk %u\n", vk); return 1; }
        if (!PostMessageW(h, WM_KEYDOWN, vk, 1 | (scan << 16))) { fwprintf(stderr, L"PostMessage keydown failed %lu\n", GetLastError()); return 1; }
        if (!PostMessageW(h, WM_KEYUP, vk, 1 | (scan << 16) | 0xC0000000u)) { fwprintf(stderr, L"PostMessage keyup failed %lu\n", GetLastError()); return 1; }
        Sleep(900);
    }
    RECT r; GetClientRect(h, &r); int w = r.right, ht = r.bottom;
    HDC src = GetDC(nullptr), mem = CreateCompatibleDC(src);
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = ht;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr; HBITMAP bm = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bm || !bits) { fwprintf(stderr, L"CreateDIBSection failed\n"); return 1; }
    SelectObject(mem, bm);
    if (!PrintWindow(h, mem, 3)) { fwprintf(stderr, L"PrintWindow failed %lu\n", GetLastError()); return 1; }
    DWORD sz = (DWORD)w * ht * 4;
    BITMAPFILEHEADER fh{}; fh.bfType = 0x4D42; fh.bfOffBits = sizeof(fh) + sizeof(BITMAPINFOHEADER); fh.bfSize = fh.bfOffBits + sz;
    FILE* f = nullptr; _wfopen_s(&f, L"E:\\XIV_OFFLINE\\build\\palace-stage\\lab.bmp", L"wb");
    if (!f) { fwprintf(stderr, L"open lab.bmp failed\n"); return 1; }
    fwrite(&fh, 1, sizeof(fh), f);
    fwrite(&bi.bmiHeader, 1, sizeof(BITMAPINFOHEADER), f);
    fwrite(bits, 1, sz, f);
    fclose(f);
    wprintf(L"pid=%lu dims=%dx%d\n", pid, w, ht);
    return 0;
}
