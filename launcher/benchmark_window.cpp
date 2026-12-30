#include "benchmark_window.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace native {
using namespace std;

struct BenchmarkShot {
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HGDIOBJ previous=nullptr;
    void* bits=nullptr;
    int w=0,h=0;
    BenchmarkShot()=default;
    BenchmarkShot(const BenchmarkShot&)=delete;
    BenchmarkShot& operator=(const BenchmarkShot&)=delete;
    ~BenchmarkShot(){reset();}
    void reset(){
        if(dc){if(previous)SelectObject(dc,previous);DeleteDC(dc);}
        if(bitmap)DeleteObject(bitmap);
        dc=nullptr;bitmap=nullptr;previous=nullptr;bits=nullptr;w=h=0;
    }
    // Only the client surface, including when another application covers it.
    bool grab(HWND window,int width,int height){
        if(w!=width||h!=height){
            reset();
            HDC screen=GetDC(window);
            if(!screen)return false;
            dc=CreateCompatibleDC(screen);
            BITMAPINFO info{};
            info.bmiHeader.biSize=sizeof info.bmiHeader;
            info.bmiHeader.biWidth=width;
            info.bmiHeader.biHeight=-height;
            info.bmiHeader.biPlanes=1;
            info.bmiHeader.biBitCount=32;
            info.bmiHeader.biCompression=BI_RGB;
            if(dc)bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            ReleaseDC(window,screen);
            if(!dc||!bitmap||!bits){reset();return false;}
            previous=SelectObject(dc,bitmap);
            w=width;h=height;
        }
        constexpr UINT renderFullContent=2;
        const BOOL ok=PrintWindow(window,dc,PW_CLIENTONLY|renderFullContent);
        GdiFlush();
        return ok!=FALSE;
    }
    // Reference coordinates are for a 1249x720 client.
    uint32_t at(int x,int y) const {
        const int ix=(std::min)(w-1,x*w/1249),iy=(std::min)(h-1,y*h/720);
        return static_cast<const uint32_t*>(bits)[size_t(iy)*size_t(w)+size_t(ix)];
    }
};

namespace {
constexpr int refWidth=1249,refHeight=720;
constexpr unsigned long long windowWaitMs=120000,titleWaitMs=90000,lobbyWaitMs=90000,loadWaitMs=240000;
constexpr unsigned long long closeWaitMs=120000;

unsigned long long now(){return GetTickCount64();}

// Coordinates, hit tests and captures are all physical pixels; the target size is
// scaled for clients that are not DPI aware.
using DpiSet=void*(WINAPI*)(void*);
using DpiWindow=void*(WINAPI*)(HWND);
using DpiAwareness=int(WINAPI*)(void*);
using DpiSystem=UINT(WINAPI*)();
template<class T> T user32(const char* name){
    return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"),name)));
}
struct DpiScope {
    DpiSet set=user32<DpiSet>("SetThreadDpiAwarenessContext");
    void* old=nullptr;
    DpiScope(){if(set)old=set(reinterpret_cast<void*>(static_cast<intptr_t>(-4)));} // per-monitor v2
    ~DpiScope(){if(set&&old)set(old);}
    DpiScope(const DpiScope&)=delete;
    DpiScope& operator=(const DpiScope&)=delete;
};
double dpiScale(HWND window){
    const auto context=user32<DpiWindow>("GetWindowDpiAwarenessContext");
    const auto awareness=user32<DpiAwareness>("GetAwarenessFromDpiAwarenessContext");
    const auto system=user32<DpiSystem>("GetDpiForSystem");
    if(!context||!awareness||!system)return 1;
    const int value=awareness(context(window));
    return value==0||value==1?system()/96.0:1.0; // unaware/system-aware windows are bitmap scaled
}

bool classMatches(HWND window,bool retail){
    wchar_t buffer[96];
    const int n=GetClassNameW(window,buffer,96);
    if(n<=0)return false;
    const wstring name(buffer,size_t(n));
    if(retail)return name==L"FFXIVGAME"||(name.size()>10&&name.ends_with(L":FFXIVGAME"));
    return name==L"XivOfflineTitlePrototype";
}
struct Search { DWORD pid; bool retail; HWND best; long long area; };
BOOL CALLBACK collect(HWND window,LPARAM value){
    auto& search=*reinterpret_cast<Search*>(value);
    DWORD owner=0;
    GetWindowThreadProcessId(window,&owner);
    if(owner!=search.pid||!IsWindowVisible(window)||GetWindow(window,GW_OWNER)||!classMatches(window,search.retail))return TRUE;
    RECT client{};
    GetClientRect(window,&client);
    const long long area=(long long)client.right*client.bottom;
    if(area>search.area){search.area=area;search.best=window;}
    return TRUE;
}

struct Pix { int r,g,b,l; };
Pix pix(uint32_t v){
    const int r=(v>>16)&255,g=(v>>8)&255,b=v&255;
    return {r,g,b,(r*54+g*183+b*19)>>8};
}
template<class F> int count(const BenchmarkShot& s,int x0,int y0,int x1,int y1,F f){
    int n=0;
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)if(f(pix(s.at(x,y))))++n;
    return n;
}
// Fraction of low-saturation pixels inside a luma band: an opaque dialog panel, not scenery.
double flat(const BenchmarkShot& s,int x0,int y0,int x1,int y1,int lo,int hi){
    const int n=count(s,x0,y0,x1,y1,[&](Pix p){
        return p.l>=lo&&p.l<=hi&&(std::max)({p.r,p.g,p.b})-(std::min)({p.r,p.g,p.b})<=14;});
    return n/double((x1-x0)*(y1-y0));
}
double mean(const BenchmarkShot& s,int x0,int y0,int x1,int y1){
    long long total=0;
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)total+=pix(s.at(x,y)).l;
    return double(total)/double((x1-x0)*(y1-y0));
}
bool cyan(Pix p){return p.l>=170&&p.b>=p.r+20;}
bool bright(Pix p){return p.l>=170;}
bool white(Pix p){return p.l>=200;}

// Thresholds are calibrated on real captures: retail and native title, character
// list, retail login/exit dialog, native exit dialog and the retail playguide.
BenchmarkScreen classify(const BenchmarkShot& s){
    BenchmarkScreen r;
    // The white keypad hand covers the lower-left margin, not the band above the buttons.
    r.retailDialog=flat(s,536,354,746,362,30,105)>=.9&&flat(s,600,324,800,336,30,100)>=.9&&
        count(s,556,366,582,382,white)>=30&&count(s,655,366,705,382,bright)>=60&&
        count(s,426,335,431,385,[](Pix p){return p.r-p.b>=20&&p.l>=60&&p.l<=170;})>=100;
    r.nativeDialog=flat(s,440,350,500,390,30,85)>=.9&&flat(s,600,300,800,330,30,100)>=.9&&
        count(s,560,394,580,410,bright)>=50&&count(s,655,392,710,408,bright)>=80;
    r.playguide=count(s,90,411,220,426,[](Pix p){return p.b>=p.r+40&&p.b>=110;})>=1000&&
        flat(s,262,411,348,427,40,110)>=.7&&flat(s,62,340,350,352,30,90)>=.6;
    r.okSelected=r.retailDialog&&count(s,460,359,517,392,bright)>150;
    // "Log in with Benchmark Observer?" extends into this band. "Exit
    // the game?" does not. Never answer a login prompt while cleaning up.
    r.login=r.retailDialog&&count(s,559,335,724,355,bright)>=100;
    if(r.retailDialog||r.nativeDialog)return r;
    r.title=count(s,500,516,750,538,cyan)>=120&&count(s,500,548,750,570,cyan)>=250&&
        mean(s,100,100,1100,250)<=60&&count(s,420,682,830,698,bright)>=150;
    r.lobby=count(s,540,52,710,82,cyan)>=300&&count(s,790,125,1000,160,[](Pix p){return p.l>=150;})>=800;
    return r;
}
}

BenchmarkWindow::BenchmarkWindow(DWORD pid,bool retail):pid_(pid),retail_(retail){
    process_=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
}
BenchmarkWindow::~BenchmarkWindow(){
    release();
    if(process_)CloseHandle(process_);
}

bool BenchmarkWindow::alive() const {
    return process_&&WaitForSingleObject(process_,0)==WAIT_TIMEOUT;
}
// Identity: the owned PID, a visible unowned top-level window and the expected class.
bool BenchmarkWindow::locate(){
    if(window_&&IsWindow(window_)&&IsWindowVisible(window_)){
        DWORD owner=0;
        GetWindowThreadProcessId(window_,&owner);
        if(owner==pid_&&classMatches(window_,retail_))return true;
    }
    Search search{pid_,retail_,nullptr,-1};
    EnumWindows(collect,reinterpret_cast<LPARAM>(&search));
    window_=search.best;
    return window_!=nullptr;
}
bool BenchmarkWindow::local() const {
    DWORD owner=0;
    return alive()&&window_&&GetWindowThreadProcessId(window_,&owner)&&owner==pid_&&classMatches(window_,retail_);
}

bool BenchmarkWindow::layout(){
    if(!local()||IsIconic(window_))return false;
    const auto scale=dpiScale(window_);
    const int width=int(lround(refWidth*scale)),height=int(lround(refHeight*scale));
    RECT client{},outer{};
    if(!GetClientRect(window_,&client)||!GetWindowRect(window_,&outer))return false;
    if(client.right==width&&client.bottom==height)return true;
    SetWindowPos(window_,nullptr,0,0,width+outer.right-outer.left-client.right,
                 height+outer.bottom-outer.top-client.bottom,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER|SWP_ASYNCWINDOWPOS);
    return false;
}

bool BenchmarkWindow::look(BenchmarkScreen& screen){
    RECT r{};
    if(!local()||IsIconic(window_)||!GetClientRect(window_,&r)||r.right<=0||r.bottom<=0)return false;
    if(!shot_)shot_=make_unique<BenchmarkShot>();
    if(!shot_->grab(window_,r.right,r.bottom))return false;
    screen=classify(*shot_);
    return true;
}

// Retail DX11 D24770 -> D242F0 consumes the virtual key and scan code from
// the game window's messages. AtkServer uses the same key-down/up boundary.
// Never generate mouse messages: the games may capture or recenter the OS cursor.
bool BenchmarkWindow::key(WORD code,bool down){
    if(!local())return false;
    const auto scan=MapVirtualKeyW(code,MAPVK_VK_TO_VSC_EX);
    const DWORD bits=1|((scan&255)<<16)|((scan&0xff00)?1u<<24:0)|(down?0:0xc0000000u);
    // Go through the game's ordinary message pump (DX11 2070), not a
    // synchronous window-procedure call re-entering the game mid-update.
    return PostMessageW(window_,down?WM_KEYDOWN:WM_KEYUP,code,LPARAM(bits))!=FALSE;
}
bool BenchmarkWindow::tap(WORD code){
    const bool down=key(code,true);
    if(down)Sleep(retail_?240:120);
    const bool up=key(code,false);
    Sleep(150);
    return down&&up;
}
bool BenchmarkWindow::confirm(const BenchmarkScreen& screen){
    if(retail_){
        // Reobserve the hand after changing the selection. In a throttled
        // window both key edges can otherwise land in the same UI update.
        if(!screen.okSelected){
            if(!tap(VK_NUMPAD4))return false;
            const auto deadline=now()+2500;
            while(now()<deadline){
                Sleep(100);
                BenchmarkScreen selected;
                if(look(selected)&&selected.okSelected)return tap(VK_NUMPAD0);
            }
            return false;
        }
        return tap(VK_NUMPAD0);
    }
    return tap(VK_LEFT)&&tap(VK_RETURN);
}
void BenchmarkWindow::fail(const string& message){
    if(failure_.empty())failure_=message;
}
string BenchmarkWindow::where(const char* stage) const {
    string text=string("stage ")+stage;
    RECT client{};
    if(window_&&GetClientRect(window_,&client))text+=", client "+to_string(client.right)+"x"+to_string(client.bottom);
    else text+=", no client window";
    return text;
}

void BenchmarkWindow::enter(const function<void()>& endStartup,const function<bool()>& arrived){
    DpiScope dpi;
    if(!process_)throw runtime_error("Benchmark input cannot open the client process.");
    const auto nap=[&](DWORD ms){
        if(WaitForSingleObject(process_,ms)!=WAIT_TIMEOUT)throw runtime_error("The client exited before the benchmark world was ready.");
    };
    unsigned long long begin=now();
    while(!locate()){
        if(arrived())return;
        if(now()-begin>windowWaitMs)throw runtime_error("Timed out waiting for the client window.");
        nap(250);
    }
    begin=now();
    for(int settled=0;settled<2;){
        if(arrived())return;
        settled=locate()&&layout()?settled+1:0;
        if(settled>=2)break;
        if(now()-begin>60000)throw runtime_error("Cannot size the client window ("+where("window")+").");
        nap(250);
    }
    // The first black window can precede DX11's activation request by
    // several seconds. Keep the startup guard until the menu actually draws.
    // Mouse activation is allowed even before that.
    bool starting=true;

    enum Stage { Title,Lobby,Dialog,Loading } stage=Title;
    const char* const names[]={"title","character list","login confirmation","loading"};
    unsigned long long phase=now(),lastAct=0,titleSince=0,lobbySince=0,dialogSince=0,playguideSince=0;
    unsigned long long dismissedSince=0;
    int starts=0,rows=0,oks=0,guides=0;
    const auto held=[](unsigned long long& since,bool value)->unsigned long long{
        if(!value){since=0;return 0;}
        if(!since)since=now();
        return now()-since;
    };
    const auto idle=[&](unsigned long long ms){return !lastAct||now()-lastAct>=ms;};
    const auto enterStage=[&](Stage next){
        if((stage==Title)!=(next==Title)||(stage==Loading)!=(next==Loading))phase=now();
        stage=next;
    };
    for(;;){
        if(arrived())break;
        nap(150);
        if(!locate())throw runtime_error("The benchmark window disappeared.");
        BenchmarkScreen screen;
        const bool observed=look(screen);
        const auto titleFor=held(titleSince,screen.title),lobbyFor=held(lobbySince,screen.lobby);
        if(starting&&(titleFor>=600||lobbyFor>=600||screen.login)){
            endStartup();
            starting=false;
        }
        const auto dialogFor=held(dialogSince,screen.login),guideFor=held(playguideSince,screen.playguide);
        const unsigned long long limit=stage==Title?titleWaitMs:stage==Loading?loadWaitMs:lobbyWaitMs;
        if(now()-phase>limit)throw runtime_error("Timed out ("+where(names[stage])+").");
        // A user can also select the character while the driver is in
        // Title or Lobby. A surviving dialog takes precedence over Loading.
        if(retail_&&screen.login){
            dismissedSince=0;
            if(stage!=Dialog){
                oks=0;
                enterStage(Dialog);
            }
            if(dialogFor>=600&&idle(1500)){
                if(oks>=5)throw runtime_error("The retail login prompt remained open after confirmation.");
                ++oks;
                confirm(screen);
                lastAct=now();
            }
            continue;
        }
        if(stage==Dialog){
            // Delivery isn't acknowledgement. Only a stable series of
            // successful captures without the dialog confirms dismissal.
            if(held(dismissedSince,observed)>=800){
                if(lobbyFor>=800)enterStage(Lobby);
                else enterStage(Loading);
            }
            continue;
        }
        if(stage==Title){
            if(screen.nativeDialog)throw runtime_error("Unexpected dialog on the title screen ("+where("title")+").");
            if(lobbyFor>=1500){enterStage(Lobby);continue;}
            if(titleFor>=1500&&idle(6000)){
                if(starts>=6)throw runtime_error("Start did not leave the title screen ("+where("title")+").");
                if(tap(retail_?VK_NUMPAD0:VK_RETURN)){++starts;lastAct=now();}
            }
        }else if(stage==Lobby){
            if(screen.nativeDialog)throw runtime_error("Unexpected dialog in the character list ("+where("character list")+").");
            if(titleFor>=4000){enterStage(Title);continue;}
            if(lobbyFor>=1500&&idle(2500)){
                if(rows>=5)throw runtime_error("The character was not selected ("+where("character list")+").");
                if(tap(retail_?VK_NUMPAD0:VK_RETURN)){
                    ++rows;
                    lastAct=now();
                    if(!retail_)enterStage(Loading); // native has no confirmation dialog
                }
            }
        }else{
            if(titleFor>=4000)throw runtime_error("The client returned to the title screen while logging in ("+where("loading")+").");
            if(lobbyFor>=8000&&idle(8000)&&rows<5)enterStage(Lobby);
            else if(retail_&&guideFor>=700&&idle(1500)&&guides<6&&tap(VK_ESCAPE)){++guides;lastAct=now();}
        }
    }
    if(starting)endStartup();
    // The retail playguide prompt follows world entry; dismiss it before the hold.
    if(retail_){
        const unsigned long long end=now()+12000;
        unsigned long long gone=0;
        bool dismissed=false;
        while(now()<end){
            BenchmarkScreen screen;
            if(locate()&&look(screen)){
                const auto seen=held(playguideSince,screen.playguide);
                if(screen.playguide){
                    gone=0;
                    if(seen>=500&&idle(1500)&&guides<6&&tap(VK_ESCAPE)){++guides;lastAct=now();dismissed=true;}
                }else if(dismissed){
                    if(!gone)gone=now();
                    if(now()-gone>=1200)break;
                }
            }
            nap(150);
        }
    }
}

bool BenchmarkWindow::ready(){
    return local()&&IsWindowVisible(window_)&&!IsIconic(window_);
}

bool BenchmarkWindow::autoMove(bool enabled){
    // Use the ordinary retail movement command. Gamepad profiles put W in
    // direct chat and an individual profile need not bind any auto-run key.
    if(!tap(VK_RETURN))return false;
    for(const wchar_t c:std::wstring_view(enabled?L"/automove on":L"/automove off")){
        if(!local()||!PostMessageW(window_,WM_CHAR,c,1))return false;
    }
    Sleep(200);
    return tap(VK_RETURN);
}

void BenchmarkWindow::drive(const string& scenario,unsigned){
    if(!ready()){fail("The benchmark window closed or was minimized.");release();return;}
    if(retail_&&scenario=="traversal"){
        if(!autoRun_){
            if(!autoMove(true))fail("Cannot start retail auto-run.");
            else autoRun_=true;
        }
        return;
    }
    const WORD code=scenario=="traversal"?'W':scenario=="camera-orbit"?VK_RIGHT:0;
    if(code&&!held_){
        if(!key(code,true))fail("Cannot post a key to the game.");
        else held_=code;
    }
}

void BenchmarkWindow::release(){
    if(held_)key(held_,false);
    held_=0;
    if(autoRun_&&local())autoMove(false);
    autoRun_=false;
}

void BenchmarkWindow::close(){
    DpiScope dpi;
    release();
    if(!process_||!alive())return;
    const unsigned long long begin=now();
    unsigned long long lastClose=0,lastClick=0,dialogSince=0;
    int closes=0,clicks=0;
    bool sawDialog=false;
    while(now()-begin<closeWaitMs){
        if(WaitForSingleObject(process_,150)!=WAIT_TIMEOUT)return;
        if(!locate())continue;
        BenchmarkScreen screen;
        const bool seen=look(screen);
        if(seen&&retail_&&screen.login){
            tap(VK_ESCAPE);
            continue;
        }
        const bool dialog=seen&&(retail_?screen.retailDialog:screen.nativeDialog);
        if(dialog){
            sawDialog=true;
            if(!dialogSince)dialogSince=now();
            if(now()-dialogSince>=600&&(!lastClick||now()-lastClick>=5000)){
                if(clicks>=5){fail("The exit dialog did not close.");return;}
                if(confirm(screen)){
                    ++clicks;
                    lastClick=now();
                    // Do not reenter the client with WM_PRINT while it tears
                    // down its UI and device after accepting the exit.
                    if(WaitForSingleObject(process_,10000)!=WAIT_TIMEOUT)return;
                }
            }
        }else{
            dialogSince=0;
            if(sawDialog&&lastClick&&now()-lastClick>20000)sawDialog=false;
        }
        if(!sawDialog&&(!lastClose||now()-lastClose>=10000)){
            if(closes>=3){fail("The client showed no exit dialog after WM_CLOSE ("+where("close")+").");return;}
            PostMessageW(window_,WM_CLOSE,0,0);
            ++closes;
            lastClose=now();
        }
    }
    fail("The client did not exit after the exit dialog ("+where("close")+").");
}

}
