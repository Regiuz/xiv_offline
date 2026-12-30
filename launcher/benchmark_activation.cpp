#include <windows.h>

// Only during the newly launched retail UI thread's startup. Windows sets
// fMouse for a real mouse activation. Never veto the user's click.
extern "C" __declspec(dllexport) LRESULT CALLBACK BenchmarkActivation(int code,WPARAM w,LPARAM l){
    if(code==HCBT_ACTIVATE&&l&&!reinterpret_cast<const CBTACTIVATESTRUCT*>(l)->fMouse)return 1;
    return CallNextHookEx(nullptr,code,w,l);
}
