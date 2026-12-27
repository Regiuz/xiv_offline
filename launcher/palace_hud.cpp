// Windowed and borderless clients. No game hooks or global input.
#include <windows.h>
#include <objidl.h>
#include <algorithm>
// Older Windows SDK GDI+ headers use unqualified min/max under NOMINMAX.
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <cmath>
#include <iterator>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#include "../server/Sapphire/src/xiv_offline/PalaceChannel.h"

namespace {
using namespace Gdiplus;
using namespace Sapphire::World::Palace;
using std::wstring;
using std::to_wstring;

const Color gold(255,235,202,138), ink(255,19,21,45), white(255,250,247,237);
const Color dim(255,188,195,222), blue(255,112,227,255);
const Color warn(255,247,112,95);

void text(Graphics& g, const wstring& s, float x,float y,float size, Color color,
          bool bold=false, StringAlignment align=StringAlignmentNear) {
    Font f(L"Segoe UI",size,bold ? FontStyleBold : FontStyleRegular,UnitPixel);
    SolidBrush fill(color);
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(s.c_str(),-1,&f,PointF(x,y),&format,&fill);
}

void box(Graphics& g, float x,float y,float w,float h,float r, Color fill,Color edge) {
    GraphicsPath path;
    path.AddArc(x,y,r,r,180,90);
    path.AddArc(x+w-r,y,r,r,270,90);
    path.AddArc(x+w-r,y+h-r,r,r,0,90);
    path.AddArc(x,y+h-r,r,r,90,90);
    path.CloseFigure();
    SolidBrush b(fill);
    Pen p(edge);
    g.FillPath(&b,&path);
    g.DrawPath(&p,&path);
}

void frame(Graphics& g, float w,float h) {
    box(g,1,2,w-2,h-3,12,Color(110,0,0,10),Color(100,0,0,0));
    box(g,2,1,w-4,h-4,10,Color(207,26,29,65),Color(240,219,199,151));
    box(g,4,3,w-8,h-8,8,Color(0,0,0,0),Color(100,123,136,188));
    Pen rule(Color(140,193,166,121));
    g.DrawLine(&rule,10.f,30.f,w-10,30.f);
}

void diamond(Graphics& g,float x,float y,float r,Color fill,Color outline) {
    PointF pts[]={{x,y-r},{x+r,y},{x,y+r},{x-r,y}};
    SolidBrush brush(fill);
    Pen pen(outline,1.3f);
    g.FillPolygon(&brush,pts,4);
    g.DrawPolygon(&pen,pts,4);
}

// Small red hazard triangle, drawn clear of the room box it warns about.
void trapMark(Graphics& g,float x,float y) {
    PointF tri[]={{x,y-4.8f},{x+4.8f,y+4.2f},{x-4.8f,y+4.2f}};
    SolidBrush face(Color(255,224,71,68));
    Pen edge(white,1.2f);
    g.FillPolygon(&face,tri,3);
    g.DrawPolygon(&edge,tri,3);
    Pen bang(white,1.5f);
    g.DrawLine(&bang,x,y-2.f,x,y+1.f);
    SolidBrush dot(white);
    g.FillEllipse(&dot,x-.85f,y+2.2f,1.7f,1.7f);
}

void sword(Graphics& g,float x,float y,Color c) {
    SolidBrush b(c);
    PointF blade[]={{x,y-8},{x-2,y-4},{x-2,y+1},{x+2,y+1},{x+2,y-4}};
    g.FillPolygon(&b,blade,5);
    Pen p(c,1.5f);
    g.DrawLine(&p,x-5,y+2,x+5,y+2);
    g.DrawLine(&p,x,y+3,x,y+6);
    g.DrawLine(&p,x-2,y+7,x+2,y+7);
}

void shield(Graphics& g,float x,float y,Color c) {
    PointF pts[]={{x-6,y-6},{x+6,y-6},{x+6,y+1},{x,y+7},{x-6,y+1}};
    SolidBrush b(Color(65,235,202,138));
    Pen p(c,1.5f);
    g.FillPolygon(&b,pts,5);
    g.DrawPolygon(&p,pts,5);
}

wstring mmss(unsigned seconds) {
    wchar_t out[16];
    swprintf_s(out,L"%02u:%02u",seconds/60,seconds%60);
    return out;
}

wstring jobName(unsigned job) {
    static const wchar_t* jobs[]={
        L"", L"Gladiator", L"Pugilist", L"Marauder", L"Lancer", L"Archer", L"Conjurer",
        L"Thaumaturge", L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",
        L"Paladin", L"Monk", L"Warrior", L"Dragoon", L"Bard", L"White Mage", L"Black Mage",
        L"Arcanist", L"Summoner", L"Scholar", L"Rogue", L"Ninja", L"Machinist",
        L"Dark Knight", L"Astrologian"
    };
    return job<std::size(jobs) && *jobs[job] ? jobs[job] : L"Adventurer";
}

// Wording for the transient trap events reported by the server.
wstring alertName(HazardEvent alert) {
    switch(alert) {
    case HazardEvent::Mine: return L"Landmine triggered!";
    case HazardEvent::Weakness: return L"Enfeebling trap!";
    case HazardEvent::Impeding: return L"Impeding trap!";
    case HazardEvent::Luring: return L"Luring trap!";
    case HazardEvent::Ambush: return L"Mimic!";
    case HazardEvent::Pox: return L"Accursed Pox!";
    case HazardEvent::Interrupted: return L"Interrupted!";
    case HazardEvent::Potion: return L"Potion + Purity";
    case HazardEvent::Victory: return L"Mimic defeated!";
    case HazardEvent::Bombination: return L"Bombination · Back away";
    case HazardEvent::Aeroblast: return L"Aero Blast · Roomwide";
    case HazardEvent::Stormwind: return L"Stormwind · Sidestep";
    case HazardEvent::Lumisphere: return L"Lumisphere · Move away";
    case HazardEvent::Whipcrack: return L"Whipcrack";
    case HazardEvent::Windburn: return L"Windburn · 15s";
    case HazardEvent::Slowed: return L"Slowed · 12s";
    case HazardEvent::Dodged: return L"Dodged!";
    default: return {};
    }
}

constexpr int InfoW=218, InfoH=307, MapW=192, MapH=225;
void character(Graphics& g, const HudState& s) {
    frame(g,InfoW,InfoH);
    text(g,L"PALACE OF THE DEAD",14,16,12,gold,true);
    const auto guards=objectiveCount(s.floorNumber);
    text(g,to_wstring(s.kills)+L" / "+to_wstring(guards),204,16,12,blue,true,StringAlignmentFar);
    text(g,L"Lv. "+to_wstring(s.level),14,49,15,gold,true);
    text(g,jobName(s.job),72,49,16,white,true);
    text(g,L"HP",14,71,12,dim,true);
    text(g,to_wstring(s.hp)+L" / "+to_wstring(s.maxHp),204,71,13,white,true,StringAlignmentFar);
    box(g,15,84,188,5,4,ink,Color(180,103,109,151));
    if(s.maxHp && s.hp) {
        const float fraction=std::min(1.f,float(s.hp)/s.maxHp);
        Color hp=fraction<.25f ? Color(255,247,112,95) : Color(255,142,213,147);
        box(g,16,85,std::max(3.f,186*fraction),3,2,hp,hp);
    }
    text(g,L"AETHERPOOL",14,104,11,dim,true);
    sword(g,21,121,gold);
    text(g,L"Arm +"+to_wstring(s.arm),30,121,12,white,true);
    shield(g,112,121,gold);
    text(g,L"Armor +"+to_wstring(s.armor),122,121,12,white,true);
    text(g,L"POMANDERS",14,145,11,dim,true);
    text(g,L"EFFECT",204,145,11,dim,true,StringAlignmentFar);
    auto slot=[&](float y,const wchar_t* name,unsigned count,Color color,const wstring& effect) {
        const auto tone=count || !effect.empty() ? color : dim;
        SolidBrush face(count || !effect.empty() ? color : ink);
        Pen rim(tone,1.3f);
        g.FillEllipse(&face,15.f,y-7,14.f,14.f);
        g.DrawEllipse(&rim,15.f,y-7,14.f,14.f);
        diamond(g,22,y,3.8f,ink,count || !effect.empty()?white:dim);
        text(g,name,34,y,13,count?white:dim,true);
        text(g,L"× "+to_wstring(count),110,y,13,count?gold:dim,true);
        text(g,effect,204,y,12,blue,true,StringAlignmentFar);
    };
    slot(164,L"Sight",s.sight,gold,s.sightActive?L"Map lit":L"");
    slot(184,L"Strength",s.strength,Color(255,255,140,110),s.strengthSeconds?mmss(s.strengthSeconds):L"");
    slot(204,L"Steel",s.steel,blue,s.steelSeconds?mmss(s.steelSeconds):L"");
    text(g,s.purity?L"!palace use purity   × 1":L"!palace use <name>",14,226,12,
         s.purity && s.poxSeconds?gold:dim);
    text(g,L"!palace open",14,243,12,s.nearby?gold:dim,s.nearby!=0);
    if(s.nearby) text(g,to_wstring(s.nearby)+(s.nearby==1?L" coffer":L" coffers"),
                      204,243,12,blue,true,StringAlignmentFar);
    Pen line(Color(120,193,166,121));
    g.DrawLine(&line,12,256,206,256);
    const auto& goal=target(s.route,s.kills);
    float dx=goal.x-s.x, dz=goal.z-s.z;
    auto distance=std::lround(std::hypot(dx,dz));
    wstring direction;
    if(std::abs(dz)>.4f*std::abs(dx)) direction+=dz<0?L"N":L"S";
    if(std::abs(dx)>.4f*std::abs(dz)) direction+=dx<0?L"W":L"E";
    text(g,L"OBJECTIVE",14,269,11,dim,true);
    if(!s.cleared)
        text(g,distance<=4 ? L"Nearby" : to_wstring(distance)+L" m  "+direction,
             204,269,12,blue,true,StringAlignmentFar);
    wstring objective=s.cleared ? (s.inSet ? L"Set cleared" : L"Floor cleared") :
        s.kills==guards ? (s.inSet && !checkpointFloor(s.floorNumber) ? L"Reach the passage" : L"Reach the exit") :
        deathgazeFloor(s.floorNumber) ? L"Defeat the Palace Deathgaze" :
        s.kills+1==guards && checkpointFloor(s.floorNumber) ? L"Defeat the elite guard" :
        L"Defeat guard "+to_wstring(s.kills+1);
    text(g,objective,14,287,14,white,true);
}

void floorMap(Graphics& g,const HudState& s) {
    frame(g,MapW,MapH);
    text(g,L"FLOOR "+to_wstring(s.floorNumber),14,16,14,gold,true);
    wchar_t time[24];
    swprintf_s(time,L"%02u:%02u",s.seconds/60,s.seconds%60);
    text(g,time,178,16,14,white,true,StringAlignmentFar);

    // Hazard feedback uses the free band between the header rule and the rooms.
    // Keep an interruptible cast visible ahead of transient messages.
    std::vector<std::pair<wstring,Color>> notes;
    if(s.castSeconds) {
        if(deathgazeFloor(s.floorNumber)) notes.emplace_back(alertName(s.alert),warn);
        const wstring cast=deathgazeFloor(s.floorNumber) ? L"Impact in "+to_wstring(s.castSeconds)+L"s"
                                                         : L"Infatuation "+to_wstring(s.castSeconds)+L"s";
        notes.emplace_back(cast,warn);
    } else if(auto line=alertName(s.alert); !line.empty())
        notes.emplace_back(line,s.alert==HazardEvent::Potion || s.alert==HazardEvent::Victory ||
                                s.alert==HazardEvent::Interrupted || s.alert==HazardEvent::Dodged?blue:warn);
    if(s.impedeSeconds) notes.emplace_back(L"Impeded "+to_wstring(s.impedeSeconds)+L"s",warn);
    if(s.lures) notes.emplace_back(L"Lured foes "+to_wstring(s.lures)+
        (s.lureSeconds ? L" in "+to_wstring(s.lureSeconds)+L"s" : L""),warn);
    if(s.poxSeconds) notes.emplace_back(L"Pox "+mmss(s.poxSeconds),warn);
    if(s.weakSeconds) notes.emplace_back(L"Enfeebled "+to_wstring(s.weakSeconds)+L"s",warn);
    if(notes.size()>3) notes.resize(3);
    const auto guards=objectiveCount(s.floorNumber);
    for(unsigned i=0;i<guards*SitesPerRoom && notes.size()<3;++i) {
        if(!(s.traps & (1u<<i))) continue;
        const auto trap=trapPosition(s.route,i);
        const float dx=trap.x-s.x, dz=trap.z-s.z;
        const auto distance=std::hypot(dx,dz);
        if(distance>15.f) continue;
        wstring direction;
        if(std::abs(dz)>.4f*std::abs(dx)) direction+=dz<0?L"N":L"S";
        if(std::abs(dx)>.4f*std::abs(dz)) direction+=dx<0?L"W":L"E";
        notes.emplace_back(L"Trap "+to_wstring(std::lround(distance))+L" m "+direction,warn);
    }
    const auto rows=float(notes.size());
    for(std::size_t i=0;i<notes.size();++i)
        text(g,notes[i].first,14,50+(float(i)-(rows-1)*.5f)*12,11,notes[i].second,true);

    // Keep north up and the entry centered, just as on the discovery grid.
    constexpr float step=30.f, ox=MapW/2.f, oy=110.f;
    auto point=[](uint8_t r){return PointF(ox+step*Cells[r].x,oy+step*Cells[r].z);};
    SolidBrush dot(Color(85,169,179,215));
    for(int z=-2;z<=2;++z) for(int x=-2;x<=2;++x)
        g.FillEllipse(&dot,ox+x*step-1,oy+z*step-1,2.f,2.f);
    text(g,L"N",MapW-18,44,10,dim,true,StringAlignmentCenter);
    const auto& path=Routes[s.route];
    const unsigned rooms=guards+2;
    auto seen=[&](uint8_t r){return (s.seen & (1u<<r))!=0;};
    Pen bridge(gold,5.f), inner(Color(255,129,91,57),3.f);
    for(unsigned i=1;i<rooms;++i) {
        auto a=path[i-1], b=path[i];
        if(!seen(a) && !seen(b)) continue;
        if(!seen(a)) std::swap(a,b);
        auto u=point(a),v=point(b);
        if(!seen(b)) {
            v.X=u.X+(v.X-u.X)*.55f;
            v.Y=u.Y+(v.Y-u.Y)*.55f;
        }
        g.DrawLine(&bridge,u,v);
        g.DrawLine(&inner,u,v);
    }
    for(unsigned i=0;i<rooms;++i) {
        if(!seen(path[i])) continue;
        auto p=point(path[i]);
        const bool exit=i==guards+1, active=exit && s.kills==guards;
        const Color edge=active?blue:gold;
        box(g,p.X-11,p.Y-11,22,22,7,Color(255,85,58,43),edge);
        box(g,p.X-9,p.Y-9,18,18,5,Color(255,139,98,57),Color(230,194,151,87));
        if(exit) {
            Pen ring(active?blue:dim,2.f);
            g.DrawEllipse(&ring,p.X-6,p.Y-6,12.f,12.f);
        } else if(i==s.kills+1) {
            // Keep the objective visible when the player is in melee range.
            diamond(g,p.X+10,p.Y-10,6,Color(255,201,58,59),white);
        }
        if(i>=1 && i<=guards) {
            constexpr unsigned roomMask=(1u<<SitesPerRoom)-1;
            if(s.traps & (roomMask<<((i-1)*SitesPerRoom))) trapMark(g,p.X-16.8f,p.Y);
        }
    }
    auto pos=locate(s.route,s.x,s.z,s.floorNumber);
    const auto saved=g.Save();
    g.TranslateTransform(ox+step*pos.x,oy+step*pos.z);
    g.RotateTransform(180.f-s.facing*57.29578f);
    PointF arrow[]={{0,-9},{6,6},{0,3},{-6,6}};
    SolidBrush player(blue);
    Pen border(ink,2.4f);
    g.DrawPolygon(&border,arrow,4);
    g.FillPolygon(&player,arrow,4);
    g.Restore(saved);

    const bool open=s.kills==guards;
    for(unsigned i=0;i<guards;++i)
        diamond(g,20.f+15*i,202,5,i<s.kills?blue:ink,i<s.kills?white:dim);
    text(g,s.cleared?L"Floor cleared":open?L"Passage open":L"Passage locked",
         178,202,13,open?blue:white,true,StringAlignmentFar);
}

struct Client {
    DWORD pid;
    HWND window{};
    static BOOL CALLBACK find(HWND h,LPARAM data) {
        auto& self=*reinterpret_cast<Client*>(data);
        DWORD owner=0;
        GetWindowThreadProcessId(h,&owner);
        if(owner!=self.pid || !IsWindowVisible(h)) return TRUE;
        wchar_t name[128]{};
        GetClassNameW(h,name,128);
        std::wstring_view cls(name);
        if(cls!=L"FFXIVGAME" && !cls.ends_with(L":FFXIVGAME")) return TRUE;
        self.window=h;
        return FALSE;
    }
    bool ready() {
        DWORD owner=0;
        if(window) GetWindowThreadProcessId(window,&owner);
        if(owner!=pid) {
            window=nullptr;
            EnumDesktopWindows(GetThreadDesktop(GetCurrentThreadId()),find,reinterpret_cast<LPARAM>(this));
        }
        return window && IsWindowVisible(window) && !IsIconic(window);
    }
};

// A small owned window per panel keeps the middle of the screen completely free.
// The windows stay above their owner without using the desktop-wide topmost band.
struct Panel {
    HWND h{};
    void hide() {
        if(h && IsWindowVisible(h)) ShowWindow(h,SW_HIDE);
    }
    ~Panel() { if(h && IsWindow(h)) DestroyWindow(h); }
    void paint(HWND owner,POINT at,int w,int height,float scale,
               const HudState& s,void (*draw)(Graphics&,const HudState&)) {
        if(!h || !IsWindow(h)) {
            h=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
                              L"XIVOfflinePalace",L"",WS_POPUP,0,0,0,0,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!h) return;
        }
        SIZE size{LONG(std::ceil(w*scale)),LONG(std::ceil(height*scale))};
        BITMAPINFO info{};
        auto& b=info.bmiHeader;
        b.biSize=sizeof(b); b.biWidth=size.cx; b.biHeight=-size.cy;
        b.biPlanes=1; b.biBitCount=32; b.biCompression=BI_RGB;
        void* bits=nullptr;
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc) return;
        HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(image) {
            HGDIOBJ old=SelectObject(dc,image);
            {
                Bitmap bitmap(size.cx,size.cy,size.cx*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
                Graphics g(&bitmap);
                g.Clear(Color(0,0,0,0));
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                g.ScaleTransform(scale,scale);
                draw(g,s);
            }
            POINT zero{};
            BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
            if(UpdateLayeredWindow(h,nullptr,&at,&size,dc,&zero,0,&blend,ULW_ALPHA) && !IsWindowVisible(h))
                SetWindowPos(h,nullptr,0,0,0,0,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE|SWP_NOSIZE);
            SelectObject(dc,old);
            DeleteObject(image);
        }
        DeleteDC(dc);
    }
};

// A server heartbeat alone doesn't change the pixels.
auto contents(const HudState& s) {
    return std::tie(s.route,s.seen,s.kills,s.seconds,s.level,s.job,s.hp,s.maxHp,s.cleared,s.x,s.z,s.facing,
                    s.arm,s.armor,s.sight,s.strength,s.steel,s.strengthSeconds,s.steelSeconds,s.sightActive,s.nearby,
                    s.traps,s.weakSeconds,s.poxSeconds,s.castSeconds,s.alert,
                    s.floorNumber,s.inSet,s.impedeSeconds,s.lureSeconds,s.lures);
}

void follow(Client client,HANDLE process) {
    HudChannel channel;
    HudState state{}, painted{};
    POINT lastOrigin{};
    RECT lastSize{};
    Panel left,right;
    MSG msg;
    for(;;) {
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT) return;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        channel.read(state);
        RECT r{};
        POINT origin{};
        bool show=visible(state,GetTickCount64()) && client.ready() &&
            GetClientRect(client.window,&r) && r.right>=640 && r.bottom>=400 &&
            ClientToScreen(client.window,&origin);
        if(!show) {
            left.hide(); right.hide();
        } else if(!IsWindowVisible(left.h) || !IsWindowVisible(right.h) ||
                  origin.x!=lastOrigin.x || origin.y!=lastOrigin.y || !EqualRect(&r,&lastSize) ||
                  contents(state)!=contents(painted)) {
            lastOrigin=origin;
            lastSize=r;
            painted=state;
            float scale=std::clamp(std::min(r.right/1280.f,r.bottom/800.f),.76f,1.8f);
            LONG gap=LONG(16*scale);
            // Leave room for the default enemy list below the expanded panel.
            POINT a{origin.x+gap,origin.y+std::max(gap,LONG(r.bottom*.5f-InfoH*scale))};
            POINT b{origin.x+r.right-gap-LONG(std::ceil(MapW*scale)),origin.y+LONG(r.bottom*.36f)};
            left.paint(client.window,a,InfoW,InfoH,scale,state,character);
            right.paint(client.window,b,MapW,MapH,scale,state,floorMap);
        }
        auto wait=MsgWaitForMultipleObjects(1,&process,FALSE,show?80:350,QS_ALLINPUT);
        if(wait==WAIT_OBJECT_0 || wait==WAIT_FAILED) return;
    }
}
} // namespace

int runPalaceHud(DWORD gamePid) {
    if(!GetEnvironmentVariableW(L"XIV_OFFLINE_SESSION",nullptr,0)) return 2;
    HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,gamePid);
    if(!process) return 2;
    auto dpi=reinterpret_cast<decltype(&SetProcessDpiAwarenessContext)>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext"));
    if(!dpi || !dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        SetProcessDPIAware();
    WNDCLASSW cls{};
    cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=L"XIVOfflinePalace";
    ULONG_PTR token{};
    GdiplusStartupInput input;
    if(RegisterClassW(&cls) && GdiplusStartup(&token,&input,nullptr)==Ok) {
        follow(Client{gamePid},process);
        GdiplusShutdown(token);
    }
    CloseHandle(process);
    return 0;
}
