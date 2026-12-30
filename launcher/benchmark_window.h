#pragma once
#include <winsock2.h>
#include <windows.h>
#include <functional>
#include <memory>
#include <string>

namespace native {
struct BenchmarkScreen {
    bool title=false,lobby=false,retailDialog=false,nativeDialog=false,playguide=false,okSelected=false,login=false;
};
struct BenchmarkShot;

// No system input. Hold and release keys only on the owned game's message queue.
class BenchmarkWindow {
public:
    BenchmarkWindow(DWORD pid,bool retail);
    ~BenchmarkWindow();
    BenchmarkWindow(const BenchmarkWindow&)=delete;
    BenchmarkWindow& operator=(const BenchmarkWindow&)=delete;
    void enter(const std::function<void()>& endStartup,const std::function<bool()>& arrived);
    bool ready();
    void drive(const std::string& scenario,unsigned elapsedMs);
    void release();
    void close();
    const std::string& failure() const { return failure_; }
private:
    bool alive() const;
    bool locate();
    bool local() const;
    bool layout();
    bool look(BenchmarkScreen&);
    bool key(WORD code,bool down);
    bool tap(WORD code);
    bool autoMove(bool enabled);
    bool confirm(const BenchmarkScreen& screen);
    void fail(const std::string& message);
    std::string where(const char* stage) const;
    DWORD pid_;
    bool retail_;
    HANDLE process_=nullptr;
    HWND window_=nullptr;
    WORD held_=0;
    bool autoRun_=false;
    std::string failure_;
    std::unique_ptr<BenchmarkShot> shot_;
};
}
