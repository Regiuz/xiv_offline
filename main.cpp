#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commdlg.h>
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include "server/Sapphire/src/xiv_offline/OfflineRoster.h"
#include "RmlUi_Backend.h"
#include "launcher/artwork.h"
#include "launcher/resource.h"
#include "launcher/script_zone.h"
#include "script_hashes.h"
#include "launcher/gear.h"
#include "launcher/zipatch.h"
#include "version.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>
#include <array>
#include <charconv>
namespace fs=std::filesystem;
namespace OfflineRoster=Sapphire::Common::OfflineRoster;
using namespace std;

static bool onWine(){
    return GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version")!=nullptr;
}
static bool nativeWorker(){
    wchar_t choice[8]{};
    if(GetEnvironmentVariableW(L"XIV_OFFLINE_NATIVE",choice,8)==1){
        if(choice[0]==L'1')return true;
        if(choice[0]==L'0')return false;
    }
    wchar_t dir[MAX_PATH]{};
    GetSystemDirectoryW(dir,MAX_PATH);
    return onWine()||GetFileAttributesW((wstring(dir)+L"\\WindowsPowerShell\\v1.0\\powershell.exe").c_str())==INVALID_FILE_ATTRIBUTES;
}
static wstring workerCommand(wstring& command,const wstring& action,const wstring& script){
    wstring shell;
    if(nativeWorker()){
        shell=fs::absolute(L"launcher/XIV_worker.exe").wstring();
        command=L"\""+shell+L"\" "+action;
    }else{
        wchar_t dir[MAX_PATH];GetSystemDirectoryW(dir,MAX_PATH);
        shell=wstring(dir)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        command=L"\""+shell+L"\" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File launcher\\"+script;
    }
    return shell;
}

static void saveFile(fs::path path,const string& data) {
    auto tmp=path;tmp+=L".new";
    ofstream out(tmp);out<<data;out.close();
    // Sapphire may briefly hold the previous roster open while reading it.
    for(int attempt=0;out&&attempt<5;++attempt){
        if(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return;
        if(GetLastError()!=ERROR_SHARING_VIOLATION)break;
        Sleep(5);
    }
    throw runtime_error("Unable to save settings. Check the local folder.");
}
static istringstream snapshot(const fs::path& path) {
    // Allow atomic replacement of character and party snapshots on Windows.
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return istringstream{};
    string data;
    char buffer[4096];DWORD count;
    while(ReadFile(file,buffer,sizeof(buffer),&count,nullptr)&&count)data.append(buffer,count);
    CloseHandle(file);
    erase(data,'\r');
    return istringstream(move(data));
}
// The session worker publishes this receipt only after nav_export --verify.
// Mirror its inexpensive file check for the Home button, never run the exporter on the UI thread.
static int verifiedMaps(const string& client) {
    auto in=snapshot("local/navigation.tsv");
    string source,map;
    int count=0;
    if(!getline(in,source)||source!=client||!(in>>count)||count<1)return 0;
    // Keep the Home check on the same maps as launcher/session.ps1.
    std::error_code ec;
    const fs::path nav=fs::is_regular_file("build.cmd",ec) && fs::is_regular_file("local/use-release-server",ec)
        ? "build/release-server/bin/navi" : "server/Sapphire/bin/navi";
    for(int i=0;i<count;++i){
        if(!(in>>map)||map.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=string::npos)return 0;
        for(const char* ext:{".nav",".ground",".navmesh_cache"}){
            auto path=nav/map/(map+ext);
            WIN32_FILE_ATTRIBUTE_DATA file{};
            uint64_t size,stamp;
            if(!(in>>size>>stamp)||!size||!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&file))return 0;
            if(size!=((uint64_t(file.nFileSizeHigh)<<32)|file.nFileSizeLow) ||
               stamp!=((uint64_t(file.ftLastWriteTime.dwHighDateTime)<<32)|file.ftLastWriteTime.dwLowDateTime))return 0;
        }
    }
    return (in>>map)?0:count;
}
enum class ClientPath { Folder, Executable };
// Some Wine prefixes do not provide the modern shell file dialog.
static string classicPicker(ClientPath type,const string& client){
    wchar_t path[MAX_PATH]{};
    if(type==ClientPath::Executable){
        auto game=fs::u8path(client)/L"game";
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner=GetActiveWindow();
        dialog.lpstrFilter=L"Game executable (*.exe)\0*.exe\0";
        dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;dialog.lpstrInitialDir=game.c_str();
        dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetOpenFileNameW(&dialog))return {};
    }else{
        BROWSEINFOW dialog{};
        dialog.hwndOwner=GetActiveWindow();
        dialog.lpszTitle=L"Select the client folder containing game";
        dialog.ulFlags=BIF_RETURNONLYFSDIRS|BIF_EDITBOX|BIF_NEWDIALOGSTYLE;
        auto item=SHBrowseForFolderW(&dialog);
        if(!item)return {};
        bool ok=SHGetPathFromIDListW(item,path);
        CoTaskMemFree(item);
        if(!ok)return {};
    }
    auto text=fs::path(path).u8string();
    return {text.begin(),text.end()};
}
static string pickClientPath(ClientPath type,const string& client) {
    IFileOpenDialog* dlg=nullptr;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dlg))))return classicPicker(type,client);
    const bool executable=type==ClientPath::Executable;
    dlg->SetOptions(FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR|
                    (executable?FOS_FILEMUSTEXIST:FOS_PICKFOLDERS));
    dlg->SetTitle(executable?L"Select the game client executable":L"Select the client folder containing game");
    if(executable){
        const COMDLG_FILTERSPEC filter{L"Game executable (*.exe)",L"*.exe"};
        dlg->SetFileTypes(1,&filter);
        IShellItem* folder=nullptr;
        auto game=fs::u8path(client)/"game";
        if(SUCCEEDED(SHCreateItemFromParsingName(game.c_str(),nullptr,IID_PPV_ARGS(&folder)))){
            dlg->SetFolder(folder);
            folder->Release();
        }
    }
    IShellItem* item=nullptr;
    string result;
    HRESULT shown=dlg->Show(GetActiveWindow());
    if(SUCCEEDED(shown) && SUCCEEDED(dlg->GetResult(&item))){
        PWSTR path=nullptr;
        if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){
            auto s=fs::path(path).u8string();result.assign(s.begin(),s.end());
            CoTaskMemFree(path);
        }
        item->Release();
    }
    dlg->Release();
    if(result.empty()&&shown!=HRESULT_FROM_WIN32(ERROR_CANCELLED))return classicPicker(type,client);
    return result;
}
struct Rate {
    string key,title,group;
    int initial=100,limit=2000,step=25;
    bool multiplier() const {return step==25;}
    bool presetExp() const {return group=="sourcerows";}
    string format(int value) const {
        if(!multiplier())return to_string(value);
        auto result=to_string(value/100);
        if(value%100){
            result+="."+to_string(value%100+100).substr(1);
            if(result.back()=='0')result.pop_back();
        }
        return result;
    }
    // Keep percentages exact, including decimal commas on localized keyboards.
    int parse(string text) const {
        replace(text.begin(),text.end(),',','.');
        auto point=text.find('.');
        if(text.empty()||text.size()>8||text==".")return -1;
        if(point!=string::npos){
            if(!multiplier()||text.size()-point>3)return -1;
            text.resize(point+3,'0');
            text.erase(point,1);
        }else if(multiplier())text+="00";
        int value=0;
        for(char c:text){
            if(c<'0'||c>'9')return -1;
            value=value*10+c-'0';
            if(value>limit)return -1;
        }
        return value;
    }
};
static const vector<Rate> rates{
    {"questxp","Quests","sourcerows"},{"killxp","Monster kills","sourcerows"},
    {"mapxp","Exploration","sourcerows"},{"logxp","Hunting log","sourcerows"},
    {"fatexp","FATEs","sourcerows"},{"levexp","Battle leves","sourcerows"},
    {"gatherxp","Gathering EXP","jobrows"},{"craftxp","Crafting EXP","jobrows"},
    {"questgil","Quest gil","rewardrows"},{"killgil","Gil per kill","rewardrows",0,9999,1},
    {"lootrolls","Loot rolls per kill","rewardrows",1,10,1},{"levegil","Battle leve gil","rewardrows"},
    {"fategil","FATE gil","rewardrows"},{"fateseals","FATE seals","rewardrows"},
    {"towncount","In towns","visitorrows",5,7,1},
    {"fieldcount","In the field","visitorrows",5,7,1}
};
static const map<string,string> visitorDefaults{
    {"greetings","false"},{"greetseconds","90"},{"visitorquests","true"},{"visitorduties","true"},
    {"visitorcombat","true"},{"visitorpairs","true"},{"visitorfates","true"},{"visitorgrowth","true"}
};
struct Launcher : Rml::EventListener {
    Rml::ElementDocument* doc;
    HANDLE worker=nullptr;
    DWORD workerId=0;
    enum class Task { Play, Refresh, Navigation, Patch };
    Task task=Task::Play;
    Task patchNext=Task::Play;
    bool patchFollowup=false;
    int mapCount=0;
    bool canBuild=false;
    string clientError,navigationError;
    ULONGLONG refreshDeadline=0;
    fs::path characterList="local/characters.tsv";
    int loadingPercent=-1;
    string lastStatus;
    map<string,string> cfg{{"client","F:\\client3.3"},{"clientexe",""},{"dx","11"},{"language","1"},{"opening","true"}};
    int currentPage=0;
    const array<string,6> pages{"home","rules","party","settings","system","updates"};
    map<string,vector<string>> choices{{"dx",{"11","9"}},{"language",{"0","1","2","3"}},{"opening",{"true","false"}},
                                       {"greetseconds",{"30","90","180","300"}}};
    bool livingPage=false;
    struct Character {
        string id,name;
        int gmRank=-1; // Older snapshots only contain ID and name.
    };
    vector<Character> characters;
    string pendingGmId;
    int pendingGmRank=-1;
    size_t selected=0;
    OfflineRoster::Lineup slots{};
    OfflineRoster::Parties parties{};
    OfflineRoster::Member draft;
    size_t editing=0;
    string rosterRoot="local/party/";
    fs::path settingsPath="local/settings.txt";
    vector<int> jobs;
    bool syncing=false;
    const map<int,string> names{{0,"Empty"},{1,"Gladiator"},{2,"Pugilist"},{3,"Marauder"},{4,"Lancer"},{5,"Archer"},{6,"Conjurer"},{7,"Thaumaturge"},{19,"Paladin"},{20,"Monk"},{21,"Warrior"},{22,"Dragoon"},{23,"Bard"},{24,"White Mage"},{25,"Black Mage"},{26,"Arcanist"},{27,"Summoner"},{28,"Scholar"},{29,"Rogue"},{30,"Ninja"},{31,"Machinist"},{32,"Dark Knight"},{33,"Astrologian"}};
    Rml::Element* el(const string& id){return doc->GetElementById(id);}
    Rml::ElementFormControlSelect* combo(const string& id){
        return static_cast<Rml::ElementFormControlSelect*>(el(id));
    }
    void selectValue(const string& id,const string& value){
        auto menu=combo(id);
        if(menu->GetValue()==value)return;
        // RmlUi also dispatches Change for programmatic updates.
        bool previous=syncing;
        syncing=true;
        menu->SetValue(value);
        syncing=previous;
    }
    static constexpr const char* languages[]={"Japanese","English","German","French"};
    void populateMenus(){
        for(const auto& [id,values]:choices){
            for(const auto& value:values){
                string title;
                if(id=="dx")title="DirectX "+value;
                else if(id=="language")title=languages[stoi(value)];
                else if(id=="opening")title=value=="true"?"Yes":"No";
                else if(id=="greetseconds")title=value+" sec";
                else title=value=="true"?"On":"Off";
                combo(id)->Add(title,value);
            }
        }
        auto addOptions=[this](const string& id,const auto& titles,int first=0){
            auto menu=combo(id);
            for(auto title:titles)menu->Add(Rml::StringUtilities::EncodeRml(title),to_string(first++));
        };
        addOptions("race",OfflineRoster::races,1);
        addOptions("role",OfflineRoster::roles);
        addOptions("spacing",OfflineRoster::spacing);
        addOptions("targetrange",OfflineRoster::ranges);
        for(int i=0;i<3;i++){
            addOptions("when"+to_string(i),OfflineRoster::conditions);
            addOptions("then"+to_string(i),OfflineRoster::actions);
        }
    }
    void label(const string& id,const string& value){el(id)->SetInnerRML(Rml::StringUtilities::EncodeRml(value));}
    void show(const string& id,bool visible){el(id)->SetProperty("display",visible?"block":"none");}
    void page(string id){
        const string panels[]={"landing","rulespage","roster","options","systempage","updatepage"};
        for(size_t i=0;i<pages.size();i++){
            bool active=id==pages[i];
            el(pages[i])->SetClass("chosen",active);
            show(panels[i],active);
            if(active)currentPage=i;
        }
        if(worker)renderStatusLine();
    }
    void tab(const string& id){
        gearOpen=id=="gear";
        el("editor")->SetClass("dressing",gearOpen);
        el("editor")->SetClass("picking",id=="lineups");
        show("actions",!gearOpen && id!="lineups");
        if(id=="lineups"&&!characters.empty())loadLineups();
        for(string key:{"profile","tactics","gear","lineups"}){
            el(key)->SetClass("chosen",id==key);
            show(key+"pane",id==key);
        }
        if(gearOpen)loadGear(true);
    }
    static fs::path blockedScript(const vector<fs::path>& scripts){
        if(nativeWorker())return {};
        // Just before PowerShell starts, remove the download mark from each
        // script that matches this build's embedded hash. Anything else keeps
        // its mark and is reported so the user gets the unblock instructions.
        for(const auto& script:scripts)if(!unblockScript(script,launcherScriptHashes))return script;
        return {};
    }
    static void warnBlockedScript(const fs::path& script){
        const auto message=L"Windows marked "+script.wstring()+L" as downloaded. PowerShell may block it.\n\n"
            L"Use the official Setup installer, or verify the portable ZIP against checksums.sha256 from the release.\n\n"
            L"If the checksum matches, right-click the ZIP, choose Properties > Unblock > Apply, "
            L"then extract it again into a fresh folder. Keep your existing local folder for your saves.";
        MessageBoxW(GetActiveWindow(),message.c_str(),L"XIV Offline - Downloaded script",MB_OK|MB_ICONWARNING);
    }
    void showConsole(){
        if(const auto blocked=blockedScript({"launcher/console.ps1"});!blocked.empty()){
            warnBlockedScript(blocked);return;
        }
        wstring cmd;
        auto shell=workerCommand(cmd,L"console",L"console.ps1");
        STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
        if(!CreateProcessW(shell.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NEW_CONSOLE,nullptr,nullptr,&si,&pi))
            throw runtime_error("Unable to open the server console.");
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    }
    Rml::ElementFormControlInput* rateInput(const string& key){
        return static_cast<Rml::ElementFormControlInput*>(el("value-"+key));
    }
    void initRates(const map<string,string>& stored){
        auto load=[&](const string& key,int fallback,int limit){
            auto it=stored.find(key);
            if(it==stored.end()||it->second.empty()||it->second.size()>4||
               it->second.find_first_not_of("0123456789")!=string::npos)return fallback;
            int n=stoi(it->second);
            return n<=limit?n:fallback;
        };
        int old=load("xp",100,2000);
        map<string,string> groups;
        for(const auto& r:rates){
            int fallback=r.initial;
            if(r.key=="levexp")fallback=load("questxp",old,2000);
            else if(r.key=="levegil")fallback=load("questgil",100,2000);
            else if(r.presetExp()&&r.key!="fatexp")fallback=old;
            else if(r.group=="visitorrows")fallback=load("population",r.initial,r.limit);
            int value=load(r.key,fallback,r.limit);
            cfg[r.key]=to_string(value);
            groups[r.group]+="<div class='rate'>"+Rml::StringUtilities::EncodeRml(r.title)+
                "<div class='stepper'><button id='less-"+r.key+"'>−</button>"+
                "<input type='text' id='value-"+r.key+"'/><button id='more-"+r.key+"'>+</button>"+
                (r.multiplier()?"<span>×</span>":"")+"</div></div>";
        }
        for(auto& [id,html]:groups)el(id)->SetInnerRML(html);
        for(const auto& r:rates){
            for(string prefix:{"less-","more-"})el(prefix+r.key)->AddEventListener(Rml::EventId::Click,this);
            for(auto event:{Rml::EventId::Keydown,Rml::EventId::Blur})
                rateInput(r.key)->AddEventListener(event,this);
        }
    }
    int rateValue(const Rate& r) const {
        return stoi(cfg.at(r.key));
    }
    void rateHint(const string& error={}){
        el("ratehint")->SetClass("error",!error.empty());
        if(!error.empty())label("ratehint",error);
        else if(worker)label("ratehint","Close the game to change world rules.");
        else label("ratehint",livingPage?"Applies to adventurers outside your party on the next launch.":
            "Multipliers range from 0 to 20 with up to two decimals. Set a reward to 0 to disable it.");
    }
    void rulePage(bool living){
        livingPage=living;
        show("livingpane",living);
        show("rewardpane",!living);
        el("livingtab")->SetClass("chosen",living);
        el("rewardtab")->SetClass("chosen",!living);
        rateHint();
    }
    void renderVisitors(){
        for(auto n:{0,3,5,7}){
            const auto v=to_string(n);
            el("crowd-"+v)->SetClass("chosen",cfg.at("towncount")==v&&cfg.at("fieldcount")==v);
        }
        bool quiet=cfg.at("towncount")=="0"&&cfg.at("fieldcount")=="0";
        bool fields=cfg.at("fieldcount")!="0";
        for(const auto& [key,initial]:visitorDefaults){
            bool inactive=worker||quiet;
            if(key=="visitorcombat")inactive|=!fields;
            if(key=="visitorpairs"||key=="visitorfates")inactive|=!fields||cfg.at("visitorcombat")!="true";
            if(key=="visitorpairs")inactive|=cfg.at("fieldcount")=="1";
            if(key=="greetseconds")inactive|=cfg.at("greetings")!="true";
            combo(key)->SetDisabled(inactive);
        }
    }
    void renderRates(){
        bool uniform=true;
        for(const auto& r:rates){
            int n=rateValue(r);
            auto input=rateInput(r.key);
            input->SetValue(r.format(n));
            input->SetDisabled(worker!=nullptr);
            auto disable=[&](const string& prefix,bool off){
                el(prefix+r.key)->SetClass("inactive",worker||off);
            };
            disable("less-",n==0);
            disable("more-",n==r.limit);
            if(r.presetExp()&&cfg[r.key]!=cfg["killxp"])uniform=false;
        }
        renderVisitors();
        el("classic")->SetClass("chosen",uniform&&cfg["killxp"]=="100");
        el("relaxed")->SetClass("chosen",uniform&&cfg["killxp"]=="200");
        el("fast")->SetClass("chosen",uniform&&cfg["killxp"]=="500");
        rateHint();
    }
    void rateEvent(Rml::Event& e,const string& id){
        if(worker||syncing)return;
        auto key=id.substr(id.find('-')+1);
        const auto it=find_if(rates.begin(),rates.end(),[&](const Rate& r){return r.key==key;});
        if(it==rates.end())return;
        const auto& r=*it;
        auto input=rateInput(key);
        int old=rateValue(r),value=old;
        int direction=id.starts_with("less-")?-1:id.starts_with("more-")?1:0;
        if(e.GetId()==Rml::EventId::Keydown){
            auto k=e.GetParameter<int>("key_identifier",0);
            if(k==Rml::Input::KI_ESCAPE||k==Rml::Input::KI_RETURN||k==Rml::Input::KI_NUMPADENTER){
                if(k==Rml::Input::KI_ESCAPE)input->SetValue(r.format(old));
                input->Blur();
                e.StopPropagation();
                return;
            }
            if(k!=Rml::Input::KI_UP&&k!=Rml::Input::KI_DOWN)return;
            direction=k==Rml::Input::KI_UP?1:-1;
            e.StopPropagation();
        }
        if(e.GetId()!=Rml::EventId::Click)value=r.parse(input->GetValue());
        if(value<0){
            input->SetValue(r.format(old));
            rateHint(r.title+" must be "+(r.multiplier()?"between 0 and 20 with up to two decimals.":"a whole number from 0 to "+to_string(r.limit)+".")+" Previous value restored.");
            return;
        }
        value=clamp(value+direction*r.step,0,r.limit);
        if(old!=value){
            cfg[key]=to_string(value);
            save();
        }else input->SetValue(r.format(old));
    }
    // Keep both the drive or file prefix and the final folder or extension visible.
    void pathLabel(const string& id,const string& path,int width){
        auto button=el(id);
        auto fits=[&](const string& text){return Rml::ElementUtilities::GetStringWidth(button,text)<=width*button->GetContext()->GetDensityIndependentPixelRatio();};
        if(fits(path)){label(id,path);return;}
        auto length=Rml::StringUtilities::LengthUTF8(path);
        for(int n=int(min<size_t>(length/2,64));n>0;--n){
            auto left=Rml::StringUtilities::ConvertCharacterOffsetToByteOffset(path,n);
            auto right=Rml::StringUtilities::ConvertCharacterOffsetToByteOffset(path,int(length)-n);
            auto text=path.substr(0,left)+"…"+path.substr(right);
            if(fits(text)){label(id,text);return;}
        }
        label(id,"…");
    }
    void renderClient(){
        const auto& exe=cfg.at("clientexe");
        const bool custom=!exe.empty();
        pathLabel("client",cfg.at("client"),612);
        label("renderer",custom?"Custom .exe":"DirectX "+cfg.at("dx"));
        label("locale",languages[stoi(cfg.at("language"))]);
        pathLabel("clientexe",custom?exe.substr(exe.find_last_of("\\/")+1):"Choose .exe...",244);
        label("graphicslabel",custom?"Graphics (set by executable)":"Graphics");
        show("resetexe",custom);
        for(const char* id:{"client","clientexe","resetexe"})el(id)->SetClass("inactive",worker!=nullptr);
        combo("dx")->SetDisabled(worker||custom);
    }
    void renderSettings(){
        for(const auto& [id,values]:choices)selectValue(id,cfg.at(id));
        renderClient();
        renderRates();
    }
    void save(){
        string text;for(auto& [key,v]:cfg)text+=key+"="+v+"\n";
        saveFile(settingsPath,text);renderSettings();
    }
    string base(){return rosterRoot+characters[selected].id;}
    Rml::ElementFormControl* nameInput(){
        return static_cast<Rml::ElementFormControl*>(el("companion"));
    }
    static string roleClass(int role){
        return role==OfflineRoster::Tank?"tank":role==OfflineRoster::Healer?"healer":"damage";
    }
    static string roleName(int role){
        return role==OfflineRoster::Damage?"DPS":OfflineRoster::roles[role];
    }
    static string symbol(int job,int role){
        if(!job)return {};
        // Party Symbols maps each ClassJob to U+E000 + its ID.
        auto glyph=Rml::StringUtilities::ToUTF8(static_cast<Rml::Character>(0xe000+job));
        return "<span class='symbol "+roleClass(role)+"'>"+glyph+"</span>";
    }
    static int jobRole(int job){
        OfflineRoster::Member member;
        member.job=job;
        return OfflineRoster::effectiveRole(member);
    }
    string jobOption(int job){
        auto role=jobRole(job);
        return symbol(job,role)+names.at(job)+"<span class='jobtype'>"+roleName(role)+"</span>";
    }
    bool available(int job){return find(jobs.begin(),jobs.end(),job)!=jobs.end();}
    OfflineGear::Catalogue equipment;
    unique_ptr<GearView> view;
    bool gearOpen=false,allItems=true;
    int gearSlot=0;
    uint16_t inspecting=0;
    string gearKey,gearInput;
    ULONGLONG nextGearCheck=0;
    const array<string,14> gearNames{"Weapon","Off-hand","Head","Body","Hands","Waist","Legs","Feet",
                                     "Ears","Neck","Wrist","Ring 1","Ring 2","Crystal"};
    string inventoryPath(){return base()+"-"+to_string(editing)+".gear";}
    string outfitPath(){return inventoryPath()+"-"+to_string(draft.job)+".outfit";}
    void loadGear(bool force=false){
        if(!gearOpen||characters.empty())return;
        auto& member=slots[editing];
        bool ready=member.job&&member.job==draft.job&&member.race==draft.race;
        string key=outfitPath()+"-"+to_string(draft.race);
        if(key!=gearKey){
            gearKey=key;gearSlot=0;inspecting=0;allItems=true;
            el("wornlist")->SetScrollTop(0);el("baglist")->SetScrollTop(0);
            force=true;
        }
        auto inventory=snapshot(inventoryPath()),choices=snapshot(outfitPath());
        int level=lastPlayedLevel();
        string input=to_string(ready)+" "+to_string(level)+" "+inventory.str()+"|"+choices.str();
        if(!force && view && input==gearInput)return;
        view.reset();
        show("gearnotice",true);show("gearcontent",false);
        label("gearidentity",member.job?names.at(member.job):"Equipment");
        if(!ready){
            label("gearnotice",member.job?"Save the job or race change on the Profile tab to view this outfit.":
                                       "Create a companion on the Profile tab to see their gear.");
            return;
        }
        if(equipment.kits.empty()){
            auto file=snapshot("local/party/equipment-33.tsv");
            if(!equipment.load(file)){
                label("gearnotice","Start the world once with Play to load the equipment catalogue from your client.");
                return;
            }
        }
        auto next=make_unique<GearView>(equipment);
        if(!next->load(inventory,choices,member.job,member.race,int(editing%2),level)){
            label("gearnotice","Could not read the inventory or outfit. The saved files have been left untouched.");
            return;
        }
        el("gearidentity")->SetInnerRML(symbol(member.job,OfflineRoster::effectiveRole(member))+names.at(member.job));
        if(inspecting>next->items.size()||next->worn(inspecting))inspecting=0;
        gearInput=input;
        view=move(next);
        show("gearnotice",false);show("gearcontent",true);
        renderGear();
    }
    void renderGear(){
        if(!view)return;
        const auto& g=*view;
        size_t spare=0,shown=0;
        string worn,bag;
        auto row=[&](string id,int slot,uint16_t n,bool chosen,bool fixed,bool fits){
            string title=n?g.piece(n).name:slot==1?"Two-handed weapon":"No job crystal";
            string level=n?"i"+to_string(g.piece(n).itemLevel):"";
            if(n && slot==0 && g.piece(n).level>g.level)level="i"+to_string(g.level);
            string kind=id.starts_with("bag-")&&(slot==11||slot==12)?"Ring":gearNames[slot];
            return "<button id='"+id+"' class='"+(chosen?"chosen ":"")+(fixed?"fixed ":"")+(fits?"":"unfit")+"'>"
                "<span class='piecekind'>"+kind+(fixed?" *":"")+"</span><span class='piecetitle'>"+
                Rml::StringUtilities::EncodeRml(title)+"</span><span class='piecelevel'>"+level+"</span></button>";
        };
        for(int i=0;i<14;++i){
            auto n=g.equipped[i];
            worn+=row("worn-"+to_string(i),i,n,gearSlot==i,g.pins[i]!=0,n!=0);
        }
        for(uint16_t i=uint16_t(g.items.size());i>0;--i){
            if(g.worn(i))continue;
            ++spare;
            int slot=g.piece(i).slot;
            if(slot==11 && gearSlot==12)slot=12;
            if(!allItems&&slot!=gearSlot)continue;
            ++shown;
            bag+=row("bag-"+to_string(i),slot,i,inspecting==i,false,g.fits(i,slot));
        }
        if(!shown)bag=string("<div class='bagempty'>")+(spare?"No spare items for this slot. Choose All items to browse the bag.":
            "No spare gear yet. Replaced items will appear here as your character levels up.")+"</div>";
        auto list=[&](string id,const string& html){
            auto list=el(id);
            auto scroll=list->GetScrollTop();
            list->SetInnerRML(html);
            for(int i=0;i<list->GetNumChildren();++i){
                auto child=list->GetChild(i);
                if(!child->GetId().empty())child->AddEventListener(Rml::EventId::Click,this);
            }
            list->SetScrollTop(scroll);
        };
        list("wornlist",worn);list("baglist",bag);
        label("wornheading",g.pins!=g.saved?"Equipment   /   Pending":"Equipment");
        label("bagheading","Inventory   /   "+to_string(shown));
        label("bagfilter",allItems?"Filter by slot":"All items");
        uint16_t n=inspecting?inspecting:g.equipped[gearSlot];
        bool allowed=n&&g.fits(n,gearSlot)&&(gearSlot!=1||g.equipped[1]);
        bool fixed=n&&n==g.pins[gearSlot];
        label("itemname",n?"#"+to_string(n)+"    "+g.piece(n).name+"    /    i"+to_string(g.piece(n).itemLevel):gearNames[gearSlot]);
        label("itemstats",n?(gearSlot==0&&g.piece(n).level>g.level?"Weapon stats scale to your companion’s level.":
              g.piece(n).stats.empty()?"No additional attributes":g.piece(n).stats):"This slot is unavailable for the current loadout.");
        string hint;
        if(!allowed&&n)hint=g.piece(n).level>g.level?"Requires level "+to_string(g.piece(n).level)+".":"Unavailable for this job or weapon.";
        else if(inspecting){
            auto current=g.equipped[gearSlot];
            if(current){
                int delta=g.piece(n).itemLevel-g.piece(current).itemLevel;
                hint="Equipped i"+to_string(g.piece(current).itemLevel)+"   /   "+(delta>0?"+":"")+to_string(delta)+" item levels";
                if(g.piece(n).rank[g.job]>g.piece(current).rank[g.job])hint+="   /   Upgrade for this job";
            }else hint="Empty "+gearNames[gearSlot]+" slot. Equip to keep for this job.";
        }
        else if(g.pins[gearSlot]&&!fixed)hint="The saved item will return when eligible.";
        else if(fixed)hint="Kept for this job. Auto slot resumes upgrades.";
        else if(n)hint="Automatic upgrades. Keep item locks this slot.";
        label("itemhint",hint);
        label("wear",inspecting?"Equip":fixed?"Kept":"Keep item");
        el("wear")->SetClass("inactive",!allowed||fixed);
        el("freepiece")->SetClass("inactive",!g.pins[gearSlot]);
        el("freejob")->SetClass("inactive",g.pins==OfflineGear::Outfit{});
    }
    void gearEvent(const string& id){
        if(!view||characters.empty())return;
        if(id.starts_with("worn-")){
            gearSlot=stoi(id.substr(5));inspecting=0;allItems=false;
            el("baglist")->SetScrollTop(0);
        }else if(id=="bagfilter"){
            allItems=!allItems;inspecting=0;el("baglist")->SetScrollTop(0);
        }else if(id.starts_with("bag-")){
            inspecting=uint16_t(stoi(id.substr(4)));
            int slot=view->piece(inspecting).slot;
            if(slot!=11||gearSlot!=12)gearSlot=slot;
        }else{
            if(el(id)->IsClassSet("inactive"))return;
            auto before=gearInput;
            loadGear();
            if(!view||before!=gearInput){
                label("status","Gear has changed. Check the updated items before equipping.");return;
            }
            auto next=*view;
            if(id=="freejob")next.pins={};
            else if(!next.choose(gearSlot,id=="freepiece"?0:inspecting?inspecting:view->equipped[gearSlot]))return;
            saveFile(outfitPath(),next.preferences());
            inspecting=0;
            loadGear(true);
            label("status",slots[editing].name+" • Outfit saved. Applies outside combat when called.");
            return;
        }
        renderGear();
    }
    void renderDraft(){
        if(gearOpen)loadGear(true);
        selectValue("race",to_string(draft.race));
        renderTactics();
        renderJob();
    }
    int lastPlayedLevel(){
        int level=0;
        auto file=snapshot(base()+".level");
        return (file>>level)&&level>=1&&level<=60?level:0;
    }
    void renderJob(){
        selectValue("job",to_string(draft.job));
        auto role=OfflineRoster::effectiveRole(draft);
        label("jobrole",roleName(role)+(draft.role?" (custom)":""));
    }
    void changeRoleOrJob(const string& id,int choice){
        using namespace OfflineRoster;
        const bool preset=draft.rules==roleRules(draft);
        const bool autoRange=draft.targetRange==defaultRange(draft);
        if(id=="job")draft.job=choice;
        else draft.role=choice;
        if(preset)draft.rules=roleRules(draft);
        if(autoRange)draft.targetRange=defaultRange(draft);
        renderJob();
    }
    void renderTactics(){
        using namespace OfflineRoster;
        selectValue("role",to_string(draft.role));selectValue("spacing",to_string(draft.distance));
        selectValue("targetrange",to_string(draft.targetRange));
        auto role=effectiveRole(draft);
        ostringstream hint;
        hint<<roles[role]<<(draft.rules==roleRules(draft)?" gambits":"  /  Custom gambits")
            <<"    ·    "<<targetDistance(draft)<<"y from target";
        label("rolehint",hint.str());
        for(int i=0;i<3;i++){
            auto& rule=draft.rules[i];
            selectValue("when"+to_string(i),to_string(rule.condition));
            selectValue("then"+to_string(i),to_string(rule.action));
            combo("then"+to_string(i))->SetDisabled(!rule.condition);
            auto box=static_cast<Rml::ElementFormControlInput*>(el("outside"+to_string(i)));
            box->SetDisabled(!rule.condition);
            syncing=true;
            if(rule.outsideCombat)box->SetAttribute("checked","");
            else box->RemoveAttribute("checked");
            syncing=false;
            show("tick"+to_string(i),rule.outsideCombat);
        }
    }
    void loadLineups(){
        auto input=snapshot(base()+".parties");
        parties=OfflineRoster::Parties::read(input);
        if(!el("editor")->IsClassSet("picking"))return;
        auto light=OfflineRoster::Parties::count(parties.light);
        auto full=OfflineRoster::Parties::count(parties.full);
        label("lightcount","Light party   "+to_string(light)+" / 3");
        label("fullcount","Full party   "+to_string(full)+" / 7");
        for(size_t i=0;i<slots.size();++i){
            auto suffix=to_string(i);
            const auto& member=slots[i];
            auto role=OfflineRoster::effectiveRole(member);
            bool ready=member.job!=0;
            auto cell=el("pickname"+suffix);
            string row="<span class='number'>0"+to_string(i+1)+"</span>";
            if(member.job){
                row+=symbol(member.job,role)+"<span class='picktitle'>"+Rml::StringUtilities::EncodeRml(member.name)+
                     "</span><span class='pickjob'>"+names.at(member.job)+"</span><span class='pickrole "+roleClass(role)+
                     "'>"+roleName(role)+"</span>"+(member.active?"":"Reserve");
            }else row+="—";
            cell->SetInnerRML(row);
            for(string size:{"light","full"}){
                auto id=size+suffix;
                bool chosen=(size=="light"?parties.light:parties.full)&(1u<<i);
                bool limit=size=="light"&&light>=3;
                auto button=el(id);
                button->SetClass("chosen",chosen);
                button->SetClass("vacant",!chosen&&(!ready||limit));
                label(id,chosen?"Selected":!ready?"-":limit?"At limit":"+ Add");
            }
        }
    }
    void togglePick(const string& id){
        if(characters.empty())return;
        const size_t slot=id.back()-'0';
        if(slot>=slots.size())return;
        loadLineups();
        bool light=id.starts_with("light");
        auto& mask=light?parties.light:parties.full;
        const unsigned bit=1u<<slot;
        if(!(mask&bit)){
            if(!slots[slot].job){
                label("status","Choose a companion first.");
                return;
            }
            if(light&&OfflineRoster::Parties::count(mask)>=3){
                label("status","Remove a light party member before adding another.");
                return;
            }
        }
        mask^=bit;
        saveFile(base()+".parties",parties.write());
        loadLineups();
        label("status","Lineups saved. Use !vparty call light or !vparty call full in game.");
    }
    void renderParty(bool keepDraft=false){
        loadLineups();
        int count=0;
        array<int,OfflineRoster::roles.size()> totals{};
        for(size_t i=0;i<slots.size();i++){
            const auto& m=slots[i];
            auto row=el("slot"+to_string(i));
            row->SetClass("chosen",i==editing);
            row->SetClass("vacant",!m.job);
            row->SetClass("resting",m.job&&!m.active);
            string content="<span class='number'>0"+to_string(i+1)+"</span>";
            if(m.job){
                int role=OfflineRoster::effectiveRole(m);
                if(m.active){++count;++totals[role];}
                string rank=m.active?"":"Reserve";
                content+=symbol(m.job,role)+"<span class='identity'>"+Rml::StringUtilities::EncodeRml(m.name)+"</span>"
                         "<span class='class'>"+names.at(m.job)+"</span><span class='rank' id='rank"+to_string(i)+"'>"+rank+"</span>";
            }else content+=i==editing?"+   New companion":"+";
            row->SetInnerRML(content);
        }
        label("count","ACTIVE   "+to_string(count)+" / 7");
        string summary;
        for(int role:{OfflineRoster::Tank,OfflineRoster::Healer,OfflineRoster::Damage}){
            string title=roleName(role);
            if(totals[role]!=1&&role!=OfflineRoster::Damage)title+="s";
            summary+="<span class='"+roleClass(role)+"'>"+to_string(totals[role])+" "+title+"</span>";
        }
        el("composition")->SetInnerRML(summary);
        bool create=!slots[editing].job;
        if(!keepDraft){
            draft=slots[editing];
            if(create){
                draft={jobs.front(),int(editing%OfflineRoster::races.size())+1,true,OfflineRoster::suggestions[editing]};
                OfflineRoster::applyDefaults(draft);
            }
            nameInput()->SetValue(draft.name);
        }
        label("caption","SLOT  0"+to_string(editing+1));
        label("commit",create?"Create companion":"Save changes");
        label("reserve",create?"Reset":draft.active?"To reserve":"Rejoin party");
        renderDraft();
    }
    void saveMember(bool toggle){
        auto candidate=draft;
        candidate.name=nameInput()->GetValue();
        if(toggle){
            if(!slots[editing].job){renderParty();return;}
            candidate.active=!candidate.active;
        }
        if(!OfflineRoster::validName(candidate.name)){
            label("status","Use 2-20 letters with single spaces, apostrophes or hyphens between letters.");return;
        }
        auto key=OfflineRoster::key(candidate.name);
        bool duplicate=key==OfflineRoster::key(characters[selected].name);
        for(size_t i=0;i<slots.size();++i)
            if(i!=editing && key==OfflineRoster::key(slots[i].name))duplicate=true;
        if(duplicate){label("status","That name is already in this party. Choose another name.");return;}
        if(candidate.active && !available(candidate.job)){label("status","Choose an available job first.");return;}
        auto updated=slots;
        updated[editing]=candidate;
        saveFile(base()+".party",OfflineRoster::write(updated));
        slots=updated;
        label("status",candidate.name+(candidate.active?" saved to the party.":" saved in reserve."));
        if(worker&&toggle)label("status","Roster saved. If you're in a duty, changes apply after you leave.");
        renderParty();
    }
    const Character* gmCharacter(){
        const auto id=combo("gmcharacter")->GetValue();
        for(const auto& character:characters)
            if(character.id==id)return &character;
        return nullptr;
    }
    int requestedRank(){
        auto character=gmCharacter();
        if(worker||!character||character->gmRank<0)return -1;
        const auto role=combo("gmrole")->GetValue();
        if(role=="gm"&&character->gmRank==0)return 90;
        if(role=="player"&&character->gmRank>0)return 0;
        return -1;
    }
    void renderAccess(bool reset=false){
        auto character=gmCharacter();
        bool known=character&&character->gmRank>=0;
        if(reset&&pendingGmId.empty())
            selectValue("gmrole",!known?"":character->gmRank>0?"gm":"player");
        combo("gmcharacter")->SetDisabled(characters.empty()||task==Task::Refresh);
        combo("gmrole")->SetDisabled(!known||worker);
        el("gmapply")->SetClass("inactive",requestedRank()<0);
        el("gmrefresh")->SetClass("inactive",task!=Task::Play||refreshDeadline);
        label("gmrefresh",task==Task::Refresh||refreshDeadline?"Refreshing...":"Refresh characters");
        if(!pendingGmId.empty()){
            label("gmhint","Saving character access...");
        }else if(!character){
            label("gmhint","Create a character in the game, then refresh the character list.");
        }else if(!known){
            label("gmhint","Refresh to check this character's rank.");
        }else{
            string hint="Current rank "+to_string(character->gmRank)+". ";
            if(worker)hint+="Close the game before changing GM access.";
            else if(requestedRank()==90)hint+="Apply to grant "+character->name+" GM commands and server tools (rank 90).";
            else if(requestedRank()==0)hint+="Apply to remove GM access from "+character->name+" (rank 0).";
            else hint+="Game Masters have access to server tools.";
            label("gmhint",hint);
        }
    }
    void refreshOwners(const string& previous={}){
        selected=0;
        syncing=true;
        auto owner=combo("owner");
        auto access=combo("gmcharacter");
        const auto accessId=access->GetValue();
        access->RemoveAll();
        owner->RemoveAll();
        for(size_t i=0;i<characters.size();++i){
            if(characters[i].id==previous)selected=i;
            auto name=Rml::StringUtilities::EncodeRml(characters[i].name);
            owner->Add(name,to_string(i));
            access->Add(name,characters[i].id);
        }
        if(!characters.empty()){
            selectValue("owner",to_string(selected));
            selectValue("gmcharacter",accessId);
            if(!gmCharacter())selectValue("gmcharacter",characters[selected].id);
        }
        syncing=false;
        renderAccess(true);
        loadParty(!characters.empty()&&characters[selected].id==previous);
    }
    void loadParty(bool preserve=false){
        show("empty",characters.empty());show("editor",!characters.empty());
        if(characters.empty())return;
        jobs.assign(OfflineRoster::starters.begin(),OfflineRoster::starters.end());
        for(const auto& [id,title]:names)
            if(id&&!OfflineRoster::starter(id))jobs.push_back(id);
        auto active=snapshot(base()+".party");
        auto oldSlots=slots;
        slots=OfflineRoster::read(active);
        for(auto& slot:slots)if(!names.count(slot.job))slot={};
        auto menu=combo("job");
        syncing=true;
        menu->RemoveAll();
        for(int id:jobs)menu->Add(jobOption(id),to_string(id));
        syncing=false;
        if(!preserve)editing=0;
        renderParty(preserve && available(draft.job) && OfflineRoster::write(oldSlots)==OfflineRoster::write(slots));
    }
    void refresh(){
        auto previous=characters.empty()?string{}:characters[selected].id;
        characters.clear();
        auto in=snapshot(characterList);string line;
        while(getline(in,line)){
            auto tab=line.find('\t');
            if(tab==string::npos||!tab||line.find_first_not_of("0123456789")!=tab)continue;
            auto split=line.find('\t',tab+1);
            Character character{line.substr(0,tab),line.substr(tab+1,split-tab-1)};
            if(character.name.empty())continue;
            if(split!=string::npos){
                int rank;
                const auto end=line.data()+line.size();
                auto parsed=from_chars(line.data()+split+1,end,rank);
                if(parsed.ec==errc{}&&parsed.ptr==end&&rank>=0&&rank<=255)character.gmRank=rank;
            }
            characters.push_back(move(character));
        }
        refreshOwners(previous);
    }
    void renderStatusLine(){
        if(loadingPercent<0 || task==Task::Refresh)label("status",lastStatus);
        else if(task==Task::Navigation && pages[currentPage]=="settings")label("status","Keep the launcher open until the build finishes.");
        else if(currentPage)label("status",lastStatus+"   /   "+to_string(loadingPercent)+"%");
        else label("status",task==Task::Navigation?"Building maps from the game files.":
                   task==Task::Patch?"Updates run on a copy. Cancellation waits for the current installation step.":"The game will open automatically.");
    }
    void displayStatus(const string& message,int percent){
        if(percent==loadingPercent && message==lastStatus)return;
        lastStatus=message;
        loadingPercent=percent;
        bool loading=percent>=0 && task!=Task::Refresh;
        if(task==Task::Navigation && loading)label("navhint",message+"   /   "+to_string(percent)+"%");
        show("startup",loading);
        show("cancelpatch",loading&&task==Task::Patch);
        show("play",!loading);
        show("summary",!loading);
        if(loading){
            label("stage",message);
            label("percent",to_string(percent)+"%");
            el("fill")->SetProperty("width",to_string(percent)+"%");
        }
        renderStatusLine();
    }
    wstring signalName(const wchar_t* name) const {
        return L"Local\\XIVOffline."+to_wstring(workerId)+L"."+name;
    }
    bool takeSignal(const wchar_t* name){
        HANDLE signal=OpenEventW(SYNCHRONIZE,FALSE,signalName(name).c_str());
        if(!signal)return false;
        bool ready=WaitForSingleObject(signal,0)==WAIT_OBJECT_0;
        CloseHandle(signal);
        return ready;
    }
    void requestRefresh(){
        if(refreshDeadline||task!=Task::Play)return;
        HANDLE signal=OpenEventW(EVENT_MODIFY_STATE,FALSE,signalName(L"refresh").c_str());
        if(!signal){label("status","Character refresh is available once the game opens.");return;}
        takeSignal(L"done");takeSignal(L"error");
        bool sent=SetEvent(signal)!=0;
        CloseHandle(signal);
        if(!sent){label("status","Unable to request a character refresh.");return;}
        refreshDeadline=GetTickCount64()+10000;
        label("refresh","Refreshing...");
        renderAccess();
        label("status","Refreshing characters from the running world.");
    }
    void pollRefresh(){
        if(!refreshDeadline)return;
        bool done=takeSignal(L"done");
        if(!done&&!takeSignal(L"error")&&GetTickCount64()<refreshDeadline)return;
        refreshDeadline=0;
        label("refresh","Refresh characters");
        if(done)refresh();else renderAccess();
        label("status",done?"Characters and party refreshed.":"Character refresh failed. Try again or check the session log.");
    }
    void selectClient(const string& path){
        if(path!=cfg.at("client"))navigationError.clear();
        cfg["client"]=path;
        clientError.clear();
    }
    void renderNavigation(){
        if(!worker){
            // This only chooses the next action. Building still runs the full client check.
            const auto& client=cfg.at("client");
            const auto game=fs::u8path(client)/"game";
            error_code ec;
            const bool found=!client.empty() && fs::is_regular_file(game/"ffxivgame.ver",ec)
                && fs::is_directory(game/"sqpack"/"ffxiv",ec);
            mapCount=found?verifiedMaps(client):0;
            canBuild=found&&!mapCount;
        }
        renderSetup();
    }
    void renderSetup(){
        const bool building=task==Task::Navigation;
        const bool patching=task==Task::Patch;
        label("tasktitle",building?"BUILDING NAVIGATION":patching?"CLIENT UPDATE":"STARTING SAPPHIRE");
        label("cancelpatch","Cancel update");
        label("buildnav",building?"Building...":mapCount?"Verify and repair":"Build navigation");
        el("buildnav")->SetClass("inactive",worker!=nullptr);
        const auto& error=clientError.empty()?navigationError:clientError;
        const bool failed=!worker&&!error.empty();
        const string guide=failed?error:canBuild?"Game folder found. Choose Build navigation to prepare the maps for your first session.":
            "Choose the folder containing the game subfolder in Options.";
        label("setupguide",guide);
        label("navhint",building?"Preparing navigation...":mapCount&&!failed?to_string(mapCount)+" maps verified.":guide);
        for(auto id:{"navhint","setupguide"})el(id)->SetClass("failed",failed);
        label("play",worker?(building?"Building":patching?"Updating":task==Task::Refresh?"Refreshing":"In session"):
            mapCount?"Play":canBuild?"Build navigation":"Set up");
        el("play")->SetClass("navigation",!worker&&canBuild);
        label("mapstate",mapCount?to_string(mapCount)+" maps":"No maps");
        el("mapstate")->SetClass("missing",!mapCount);
        show("setupguide",!worker&&(!mapCount||failed));
    }
    void finishSetup(Task action,DWORD result,const string& status){
        if(action==Task::Navigation){
            navigationError=result||!mapCount?status:"";
        }else if(action==Task::Patch){
            // A successful client check (20) says nothing about a previous map failure.
            clientError=result!=0&&result!=20?status:"";
        }
        renderSetup();
    }
    void setSessionControls(){
        renderAccess(true);
        if(!characters.empty())renderJob();
        for(const auto& [id,values]:choices)combo(id)->SetDisabled(worker!=nullptr);
        renderClient();
        renderRates();
        renderNavigation();
    }
    void reconnect(){
        // Both long-running workers can outlive the launcher. Require their named event.
        ifstream file("local/status.txt");
        string status;int percent;
        if(!getline(file,status)||!(file>>workerId>>percent))return;
        Task running=Task::Play;
        HANDLE signal=OpenEventW(SYNCHRONIZE,FALSE,signalName(L"navigation").c_str());
        if(signal)running=Task::Navigation;
        else if((signal=OpenEventW(SYNCHRONIZE,FALSE,signalName(L"patch").c_str())))running=Task::Patch;
        else{
            signal=OpenEventW(SYNCHRONIZE,FALSE,signalName(L"refresh").c_str());
            if(!signal)return;
        }
        CloseHandle(signal);
        worker=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,workerId);
        if(!worker)return;
        task=running;
        patchFollowup=false;
        if(task==Task::Patch)page("home");
        setSessionControls();
        displayStatus(status,percent);
    }
    void launch(Task action,int rank=-1,bool preflight=true){
        const auto character=gmCharacter();
        if(worker)return;
        vector<fs::path> scripts{"launcher/session.ps1","launcher/patch.ps1","launcher/download.ps1"};
        if(action!=Task::Patch)scripts.emplace_back("launcher/navigation.ps1");
        if(const auto blocked=blockedScript(scripts);!blocked.empty()){
            patchFollowup=false;
            warnBlockedScript(blocked);
            return;
        }
        if(preflight && rank<0 && (action==Task::Play || action==Task::Navigation)){
            patchNext=action;
            patchFollowup=true;
            launch(Task::Patch,-1,false);
            return;
        }
        if(action==Task::Play){
            renderNavigation();
            if(!mapCount){
                page("settings");
                label("status","Check the client folder, then choose Build navigation.");
                return;
            }
        }
        if(rank>=0){
            if(action!=Task::Refresh||rank!=requestedRank()||!character)return;
        }else save();
        wstring cmd;
        auto shell=workerCommand(cmd,L"session",L"session.ps1");
        if(rank>=0){
            // The ID comes from the numeric column of the snapshot. Never pass a display name to PowerShell.
            cmd+=L" -GmCharacterId "+wstring(character->id.begin(),character->id.end());
            cmd+=rank==90?L" -GmAccess Enable":L" -GmAccess Disable";
        }else if(action==Task::Refresh)cmd+=L" -Refresh";
        else if(action==Task::Navigation)cmd+=L" -BuildNavigation";
        else if(action==Task::Patch)cmd+=L" -PatchClient";
        STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
        if(!CreateProcessW(shell.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))
            throw runtime_error("Unable to start the service manager.");
        CloseHandle(pi.hThread);worker=pi.hProcess;workerId=pi.dwProcessId;
        if(rank>=0){
            pendingGmId=character->id;
            pendingGmRank=rank;
        }
        task=action;
        if(task==Task::Patch)page("home");
        setSessionControls();
        displayStatus(task==Task::Navigation?"Preparing navigation":rank>=0?"Saving GM access":
                      task==Task::Refresh?"Refreshing characters":
                      task==Task::Patch?"Checking the game client":"Preparing Sapphire",0);
    }
    // Checks and downloads are independent of Play. Only the final handoff closes the UI.
    HANDLE updater=nullptr;
    DWORD updaterId=0;
    bool downloading=false,downloaded=false,quitting=false,packaged=false;
    string offer;
    void startUpdate(const wstring& action,bool automatic=false){
        if(updater||quitting)return;
        const bool handoff=action==L"Apply"||action==L"Restore";
        if(handoff&&worker){label("updatemessage","Close the game and wait for the session to finish first.");return;}
        vector<fs::path> scripts{"launcher/updates.ps1"};
        if(action==L"Restore")scripts.emplace_back("launcher/maintenance.ps1");
        if(const auto blocked=blockedScript(scripts);!blocked.empty()){
            if(automatic)label("updatemessage","Windows marked the update script as downloaded. Choose Check now for help.");
            else warnBlockedScript(blocked);
            return;
        }
        wstring cmd;
        auto shell=workerCommand(cmd,L"update",L"updates.ps1");
        cmd+=L" -Action "+action;
        if(action==L"Download"||action==L"Apply"){
            if(offer.empty()||offer.find_first_not_of("0123456789.")!=string::npos)return;
            cmd+=L" -Version "+wstring(offer.begin(),offer.end());
        }
        if(handoff)cmd+=L" -LauncherPid "+to_wstring(GetCurrentProcessId());
        STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
        if(!CreateProcessW(shell.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
            label("updatemessage","Could not start the update helper.");return;
        }
        CloseHandle(pi.hThread);
        if(handoff){CloseHandle(pi.hProcess);quitting=true;return;}
        updater=pi.hProcess;updaterId=pi.dwProcessId;
        downloading=action==L"Download";
        show("upgrade",false);
        label("updatemessage",downloading?"Downloading and verifying the installer...":"Checking GitHub for stable releases...");
    }
    void pollUpdate(){
        if(!updater||WaitForSingleObject(updater,0)!=WAIT_OBJECT_0)return;
        DWORD result=1;GetExitCodeProcess(updater,&result);
        CloseHandle(updater);updater=nullptr;
        if(downloading){
            downloaded=result==0;
            label("updatemessage",downloaded?"Verified. Close your game, then install to back up your save and restart.":"Download or signature verification failed. See local/update-error.txt.");
            label("upgrade",downloaded?"Install and restart":"Retry download");
            show("upgrade",true);
            return;
        }
        fs::path file="local/offer-"+to_string(updaterId)+".txt";
        auto data=snapshot(file);
        error_code ec;fs::remove(file,ec);
        if(result){
            label("updatemessage",result==4?"No public stable release is available on GitHub yet.":"Could not check GitHub. You can continue playing offline.");
            show("upgrade",!offer.empty()&&packaged);
            return;
        }
        renderOffer(data);
    }
    void updateNotes(string notes){
        label("notestitle","What's new in v"+(offer.empty()?string(XIV_VERSION):offer));
        while(!notes.empty() && notes.back()=='\n')notes.pop_back();
        // Release text is untrusted. label() escapes RML, including tags and links.
        label("updatenotes",notes.empty()?"Open Release notes for details.":notes);
    }
    void renderOffer(istream& data){
        downloaded=false;
        offer.clear();
        string header,notes,extra;
        getline(data,header);
        unsigned long long bytes=0;
        istringstream fields(header);
        if(!(fields>>offer>>bytes)||fields>>extra||!bytes||bytes>2147483648ULL||
           offer.size()>17||offer.find_first_not_of("0123456789.")!=string::npos||
           count(offer.begin(),offer.end(),'.')!=2||offer.starts_with('.')||offer.ends_with('.')||
           offer.find("..")!=string::npos)offer.clear();
        if(offer.empty())notes=snapshot("launcher/changelog.txt").str();
        else getline(data,notes,'\0');
        updateNotes(move(notes));
        el("updates")->SetClass("available",!offer.empty());
        label("updates",offer.empty()?"Updates":"Update ready");
        label("updatemessage",offer.empty()?"You have the latest stable release.":
            "Version "+offer+" is available ("+to_string((bytes+1048575)/1048576)+" MiB)."+
            (packaged?"":" Use a packaged installation to upgrade."));
        label("upgrade","Download update");
        show("upgrade",!offer.empty()&&packaged);
    }
    void initUpdates(bool preview){
        packaged=fs::exists("package.txt");
        const bool automatic=!fs::exists("local/updates-off");
        label("autocheck",automatic?"On":"Off");
        label("version","XIV OFFLINE   /   v" XIV_VERSION);
        label("installed","INSTALLED VERSION    " XIV_VERSION);
        updateNotes(snapshot("launcher/changelog.txt").str());
        label("updatemessage","Updates are optional. Playing offline is always available.");
        show("upgrade",false);
        if(preview)return;
        if(fs::exists("local/upgraded.txt")){
            error_code ec;fs::remove("local/upgraded.txt",ec);
            label("updatemessage","Updated to v" XIV_VERSION ".");
            page("updates");
        }else if(packaged&&automatic)startUpdate(L"Check",true);
    }
    void poll(){
        pollUpdate();
        if(currentPage==2&&gearOpen&&GetTickCount64()>=nextGearCheck){
            nextGearCheck=GetTickCount64()+650;
            loadGear();
        }
        if(!worker)return;
        bool finished=WaitForSingleObject(worker,0)==WAIT_OBJECT_0;
        ifstream file("local/status.txt");
        string status;
        DWORD source=0;
        int percent=-1;
        bool valid=getline(file,status) && (file>>source>>percent) && source==workerId;
        if(finished){
            DWORD result=0;GetExitCodeProcess(worker,&result);
            CloseHandle(worker);worker=nullptr;
            const bool built=task==Task::Navigation;
            const bool patching=task==Task::Patch;
            const bool resume=patching && result==20 && patchFollowup;
            const auto next=patchNext;
            patchFollowup=false;
            task=Task::Play;
            refreshDeadline=0;
            label("refresh","Refresh characters");
            const auto savedId=move(pendingGmId);
            pendingGmId.clear();
            refresh();
            setSessionControls();
            if(patching){
                if(!valid||percent>=0)status=result==20?"Client is up to date.":"Check the client update in local/session.log.";
                finishSetup(Task::Patch,result,status);
                if(result==20&&!mapCount&&!resume)status="Client is up to date. Navigation still needs to be built.";
                displayStatus(status,-1);
                if(resume){
                    try {launch(next,-1,false);}
                    catch(const exception& x){label("status",x.what());}
                }
                return;
            }
            if(!valid || percent>=0)status=result?"Startup failed. See local logs.":"Offline.";
            if(built && (!valid||percent>=0||(!result&&!mapCount)))
                status="Navigation not confirmed. See local/session.log and retry.";
            if(built)finishSetup(Task::Navigation,result,status);
            if(!savedId.empty()){
                const auto character=gmCharacter();
                if(!result&&character&&character->id==savedId&&character->gmRank==pendingGmRank)
                    status=character->name+(pendingGmRank?" now has GM access.":" now has player access.");
                else if(!result||!valid)status="GM change could not be verified. Refresh characters and check the session log.";
                pendingGmRank=-1;
            }
            displayStatus(status,-1);
        }else{
            if(valid)displayStatus(status,percent);
            pollRefresh();
        }
    }
    void changeChoice(const string& id,const string& value){
        if(syncing || value.empty())return;
        if(choices.count(id)){
            if(!worker&&cfg.at(id)!=value){cfg[id]=value;save();}
            return;
        }
        if(characters.empty())return;
        if(id=="gmcharacter"||id=="gmrole"){
            renderAccess(id=="gmcharacter");
            return;
        }
        int choice=stoi(value);
        if(id=="owner"){
            if(selected!=size_t(choice)){selected=choice;loadParty();}
        }else if(id=="race"){
            draft.race=choice;
        }else{
            if(id=="role"||id=="job")changeRoleOrJob(id,choice);
            else if(id=="spacing")draft.distance=choice;
            else if(id=="targetrange")draft.targetRange=choice;
            else{
                auto& rule=draft.rules.at(id.at(4)-'0');
                if(id[0]=='w'){
                    rule.condition=choice;
                    if(!choice)rule.outsideCombat=false;
                }
                else if(rule.condition)rule.action=choice;
            }
            renderTactics();
        }
    }
    void ProcessEvent(Rml::Event& e) override {
        auto id=e.GetCurrentElement()->GetId();
        try {
            if(id.starts_with("value-")||id.starts_with("less-")||id.starts_with("more-")){rateEvent(e,id);return;}
            if(e.GetId()==Rml::EventId::Keydown){
                if(e.GetParameter<int>("key_identifier",0)==Rml::Input::KI_ESCAPE && combo(id)->IsSelectBoxVisible()){
                    combo(id)->CancelSelectBox();
                    e.StopPropagation();
                }
                return;
            }
            if(e.GetId()==Rml::EventId::Change){
                if(id.starts_with("outside")){
                    if(!syncing&&!characters.empty()){
                        auto& rule=draft.rules.at(id.back()-'0');
                        rule.outsideCombat=el(id)->HasAttribute("checked");
                        renderTactics();
                    }
                }else changeChoice(id,combo(id)->GetValue());
                return;
            }
            if(id=="logs"){ShellExecuteW(nullptr,L"open",L"local",nullptr,nullptr,SW_SHOW);return;}
            if(id=="releasenotes"){
                string repo; snapshot("launcher/repository.txt")>>repo;
                if(repo.empty()||repo.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/")!=string::npos
                    ||count(repo.begin(),repo.end(),'/')!=1)throw runtime_error("Invalid GitHub release repository.");
                wstring url=L"https://github.com/"+wstring(repo.begin(),repo.end())+L"/releases/tag/v";
                string tag=offer.empty()?XIV_VERSION:offer;
                url.append(tag.begin(),tag.end());
                ShellExecuteW(nullptr,L"open",url.c_str(),nullptr,nullptr,SW_SHOW);return;
            }
            if(id=="autocheck"){
                if(fs::exists("local/updates-off"))fs::remove("local/updates-off");
                else saveFile("local/updates-off","1");
                label("autocheck",fs::exists("local/updates-off")?"Off":"On");return;
            }
            if(id=="checknow"){startUpdate(L"Check");return;}
            if(id=="upgrade"){
                if(packaged&&!offer.empty())startUpdate(downloaded?L"Apply":L"Download");
                return;
            }
            if(id=="rollback"){
                if(!packaged||!fs::exists("backups")){label("updatemessage","No previous release backup found.");return;}
                if(!updater&&MessageBoxW(nullptr,L"Restore the previous release and its saved game? Your current progress will be backed up first.",
                    L"XIV Offline",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES)startUpdate(L"Restore");
                return;
            }
            if(id=="console"){showConsole();return;}
            if(find(pages.begin(),pages.end(),id)!=pages.end()){page(id);return;}
            if(id=="livingtab"||id=="rewardtab"||id=="worldoptions"){
                if(id=="worldoptions")page("rules");
                rulePage(id!="rewardtab");
                return;
            }
            if(id=="profile"||id=="tactics"||id=="gear"||id=="lineups"){tab(id);return;}
            if(id.starts_with("worn-")||id.starts_with("bag-")||id=="bagfilter"||id=="wear"||id=="freepiece"||id=="freejob"){
                gearEvent(id);return;
            }
            if(id.starts_with("light")||id.starts_with("full")){togglePick(id);return;}
            if(id=="defaults"){
                draft.rules=OfflineRoster::roleRules(draft);
                renderTactics();
                return;
            }
            if(id=="gmapply"){
                int rank=requestedRank();
                if(rank>=0)launch(Task::Refresh,rank);
                return;
            }
            if(id=="refresh"||id=="gmrefresh"){
                if(worker)requestRefresh();
                else launch(Task::Refresh);
                return;
            }
            if(id.starts_with("slot")||id=="commit"||id=="reserve"){
                if(characters.empty())return;
                if(id.starts_with("slot")){
                    editing=id.at(4)-'0';
                    if(!slots[editing].job&&gearOpen)tab("profile");
                    renderParty();
                }
                else saveMember(id=="reserve");
                return;
            }
            if(id=="cancelpatch"&&worker&&task==Task::Patch){
                HANDLE signal=OpenEventW(EVENT_MODIFY_STATE,FALSE,signalName(L"patch").c_str());
                if(signal){
                    if(SetEvent(signal))label("cancelpatch","Cancelling...");
                    CloseHandle(signal);
                }
                return;
            }
            if(worker){
                if(loadingPercent<0)label("status","Close the game before changing this setting.");
                return;
            }
            if(id=="play"){
                if(canBuild){launch(Task::Navigation);return;}
                if(!mapCount){
                    page("settings");
                    label("status","Choose the folder containing game, then Build navigation. The launcher checks for patches first.");
                    return;
                }
                launch(Task::Play);return;
            }
            if(id=="buildnav"){launch(Task::Navigation);return;}
            if(id.starts_with("crowd-")){
                cfg["towncount"]=cfg["fieldcount"]=id.substr(6);
                save();
            }else if(id=="classic"||id=="relaxed"||id=="fast"||id=="resetrules"){
                for(const auto& r:rates){
                    if(r.presetExp())cfg[r.key]=id=="relaxed"?"200":id=="fast"?"500":"100";
                    else if(id=="resetrules")cfg[r.key]=to_string(r.initial);
                }
                if(id=="resetrules")for(const auto& [key,initial]:visitorDefaults)cfg[key]=initial;
                save();
            }else if(id=="clientexe"){
                auto path=pickClientPath(ClientPath::Executable,cfg.at("client"));
                if(path.empty())return;
                if(path.size()<7 || path[1]!=':' || path[2]!='\\' || _stricmp(path.c_str()+path.size()-4,".exe")!=0 ||
                   path.find_first_of("\r\n")!=string::npos)
                    throw runtime_error("Select a local game executable (.exe).");
                cfg[id]=path;save();
                label("status","Client executable: "+path);
            }else if(id=="resetexe"){
                cfg["clientexe"].clear();save();
                label("status","Client executable now follows the Graphics setting.");
            }else if(id=="client"){
                auto path=pickClientPath(ClientPath::Folder,cfg.at("client"));
                if(!path.empty()){
                    selectClient(path);save();
                    patchNext=Task::Play;patchFollowup=false;
                    launch(Task::Patch,-1,false);
                }
            }
        } catch(const exception& x){label("status",x.what());}
    }
    void init(Rml::ElementDocument* d){
        doc=d;fs::create_directories("local/party");
        for(const auto& [key,initial]:visitorDefaults){
            cfg[key]=initial;
            if(!choices.count(key))choices[key]={"true","false"};
        }
        map<string,string> stored;
        ifstream settings(settingsPath);string line;
        while(getline(settings,line)){
            auto split=line.find('=');if(split==string::npos)continue;
            string k=line.substr(0,split),v=line.substr(split+1);
            stored[k]=v;
            if(k=="client" || k=="clientexe" || (choices.count(k)&&find(choices[k].begin(),choices[k].end(),v)!=choices[k].end()))cfg[k]=v;
        }
        initRates(stored);
        populateMenus();
        el("defaults")->AddEventListener(Rml::EventId::Click,this);
        for(int i=0;i<3;++i)el("outside"+to_string(i))->AddEventListener(Rml::EventId::Change,this);
        for(string id:{"home","settings","party","play","client","clientexe","resetexe","buildnav","cancelpatch","logs","refresh","commit","reserve","rules",
                       "livingtab","rewardtab","worldoptions","crowd-0","crowd-3","crowd-5","crowd-7",
                       "updates","autocheck","checknow","upgrade","releasenotes","rollback",
                       "system","console","gmrefresh","gmapply","classic","relaxed","fast","resetrules","profile","tactics",
                       "gear","lineups","bagfilter","wear","freepiece","freejob"})
            el(id)->AddEventListener(Rml::EventId::Click,this);
        for(size_t i=0;i<slots.size();++i)
            for(string prefix:{"slot","light","full"})
                el(prefix+to_string(i))->AddEventListener(Rml::EventId::Click,this);
        page("home");tab("profile");rulePage(false);renderSettings();refresh();renderNavigation();
        if(!mapCount)label("status",canBuild?"Build navigation before your first launch.":"Select your game folder to begin setup.");
        doc->Show();
        Rml::ElementList selects;
        doc->GetElementsByTagName(selects,"select");
        for(auto element:selects){
            element->AddEventListener(Rml::EventId::Change,this);
            element->AddEventListener(Rml::EventId::Keydown,this);
        }
    }
};
static void capture(int width,int height,int index){
    vector<unsigned char> pixels(width*height*4);
    glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    for(size_t i=0;i<pixels.size();i+=4)swap(pixels[i],pixels[i+2]);
    BITMAPFILEHEADER f{0x4d42,DWORD(54+pixels.size()),0,0,54};
    BITMAPINFOHEADER h{40,width,height,1,32,BI_RGB};
    ofstream out("build/preview"+to_string(index)+".bmp",ios::binary);
    out.write((char*)&f,sizeof(f));out.write((char*)&h,sizeof(h));out.write((char*)pixels.data(),pixels.size());
}
int WINAPI WinMain(HINSTANCE module,HINSTANCE,LPSTR args,int){
    if(string_view(args).starts_with("--benchmark")){
        // Preserve the original Unicode command line, including quoted paths.
        // The helper locates its installation by module path, not argv[0].
        wchar_t path[32768]{};
        if(!GetModuleFileNameW(nullptr,path,32768))return 1;
        auto worker=fs::path(path).parent_path()/L"launcher/XIV_worker.exe";
        wstring command=GetCommandLineW();
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if(!CreateProcessW(worker.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                           nullptr,nullptr,&startup,&process))return 1;
        CloseHandle(process.hThread);
        DWORD result=1;
        if(WaitForSingleObject(process.hProcess,INFINITE)==WAIT_OBJECT_0)
            GetExitCodeProcess(process.hProcess,&result);
        CloseHandle(process.hProcess);
        return static_cast<int>(result);
    }
    // The launcher already holds the UI mutex while the worker applies a patch.
    if(string_view(args).starts_with("--apply-zipatch")){
        int argc=0;
        auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        if(!argv)return 2;
        int result=argc==4 && wstring_view(argv[1])==L"--apply-zipatch"
            ?zipatch::run(argv[2],argv[3]):2;
        LocalFree(argv);
        return result;
    }
    wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,32768);fs::current_path(fs::path(exe).parent_path());
    bool preview=string(args).find("--preview")==0;
    // A post-install launch can overlap the last moments of the setup wizard.
    for(int attempt=0;!preview;++attempt){
        HANDLE lock=OpenMutexW(SYNCHRONIZE,FALSE,L"Local\\XIV_Offline_Maintenance");
        if(!lock)break;
        CloseHandle(lock);
        if(attempt==100)return 1;
        Sleep(100);
    }
    HANDLE instance=CreateMutexW(nullptr,TRUE,preview?L"Local\\XIV_Offline_Preview":L"Local\\XIV_Offline_Launcher");
    if(!instance||GetLastError()==ERROR_ALREADY_EXISTS)return 1;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    fs::create_directories("local");
    ofstream renderLog("local/renderer.log");
    renderLog<<"Wine="<<onWine()<<" native worker="<<nativeWorker()<<endl;
    bool largePreview=preview&&string_view(args).find("-125")!=string_view::npos;
    if(!Backend::Initialize("XIV Offline",largePreview?1350:1080,largePreview?880:704,false)){
        renderLog<<"OpenGL context initialization failed"<<endl;
        if(!preview)MessageBoxW(nullptr,L"Cannot initialize OpenGL. Check your graphics driver and local/renderer.log.",L"XIV Offline",MB_ICONERROR);
        return 2;
    }
    for(auto key:{GL_VENDOR,GL_RENDERER,GL_VERSION}){
        auto value=glGetString(key);
        renderLog<<(value?reinterpret_cast<const char*>(value):"unknown")<<endl;
    }
    // RmlUi's Win32 backend makes the launcher GL context current on this thread.
    HWND window=WindowFromDC(wglGetCurrentDC());
    auto setIcon=[&](WPARAM type,int width,int height){
        auto icon=static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(IDI_LAUNCHER),IMAGE_ICON,
                                                GetSystemMetrics(width),GetSystemMetrics(height),0));
        if(window && icon)SendMessageW(window,WM_SETICON,type,reinterpret_cast<LPARAM>(icon));
        return icon;
    };
    auto largeIcon=setIcon(ICON_BIG,SM_CXICON,SM_CYICON);
    auto smallIcon=setIcon(ICON_SMALL,SM_CXSMICON,SM_CYSMICON);
    Rml::SetSystemInterface(Backend::GetSystemInterface());Rml::SetRenderInterface(Backend::GetRenderInterface());
    if(!Rml::Initialise())return 3;
    // Keep the memory faces alive until Rml::Shutdown. Alias them to the
    // stylesheet's family names so a missing Windows font never hides labels.
    vector<Rml::byte> sans,serif;
    const bool portable=onWine()||string_view(args).starts_with("--preview-wine");
    auto font=[&](const char* family,const char* system,const char* bundled,vector<Rml::byte>& bytes){
        if(!portable&&Rml::LoadFontFace(system)){renderLog<<family<<" system"<<endl;return true;}
        ifstream input(bundled,ios::binary);
        bytes.assign(istreambuf_iterator<char>(input),{});
        bool ok=!bytes.empty()&&Rml::LoadFontFace({bytes.data(),bytes.size()},family,
            Rml::Style::FontStyle::Normal,Rml::Style::FontWeight::Normal);
        renderLog<<bundled<<" loaded="<<ok<<endl;
        return ok||(portable&&Rml::LoadFontFace(system));
    };
    if(!font("Segoe UI","C:/Windows/Fonts/segoeui.ttf","launcher/NotoSans-Regular.ttf",sans)||
       !font("Georgia","C:/Windows/Fonts/georgia.ttf","launcher/NotoSerif-Regular.ttf",serif)){
        if(!preview)MessageBoxW(nullptr,L"Missing launcher fonts. Reinstall the launcher folder.",L"XIV Offline",MB_ICONERROR);
        Rml::Shutdown();Backend::Shutdown();return 5;
    }
    renderLog<<"Job icons="<<Rml::LoadFontFace("launcher/jobs.ttf")<<endl;
    RECT client{};
    GetClientRect(window,&client);
    if(largePreview&&client.right<1350)return 108;
    // Keep the footer reachable on small desktops with high DPI scaling.
    MONITORINFO monitor{sizeof(monitor)};
    RECT outer{};
    if(!preview&&GetWindowRect(window,&outer)&&GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)){
        auto work=monitor.rcWork;
        int w=work.right-work.left,h=work.bottom-work.top;
        int borderX=outer.right-outer.left-client.right,borderY=outer.bottom-outer.top-client.bottom;
        if(w<client.right+borderX||h<client.bottom+borderY){
            float scale=min((w-borderX)/1080.f,(h-borderY)/704.f);
            if(scale>0){
                int width=int(1080*scale)+borderX,height=int(704*scale)+borderY;
                SetWindowPos(window,nullptr,work.left+(w-width)/2,work.top+(h-height)/2,
                             width,height,SWP_NOZORDER|SWP_NOACTIVATE);
                GetClientRect(window,&client);
            }
        }
    }
    auto ctx=Rml::CreateContext("main",{client.right,client.bottom});
    auto fit=[&]{
        auto size=ctx->GetDimensions();
        if(size.x>0&&size.y>0)
            ctx->SetDensityIndependentPixelRatio(min(size.x/1080.f,size.y/704.f));
    };
    fit();
    renderLog<<"Client="<<client.right<<"x"<<client.bottom<<" scale="<<ctx->GetDensityIndependentPixelRatio()<<endl;
    auto doc=ctx->LoadDocument("launcher/index.rml");
    if(!doc || !doc->GetElementById("summary") || !doc->GetElementById("cancelpatch")||!doc->GetElementById("upgrade")){
        MessageBoxW(nullptr,L"Missing or outdated launcher files. Update the launcher folder and executable together.",L"XIV Offline",MB_ICONERROR);
        return 4;
    }
    Launcher app;app.init(doc);
    if(!preview)app.reconnect();
    app.initUpdates(preview);
    auto banner=artwork::load(L"launcher/patch33.jpg");
    auto city=artwork::load(L"launcher/ishgard.png");
    renderLog<<"Banner="<<bool(banner)<<" city="<<bool(city)<<endl;
    if(!banner||!city)app.label("status","Missing launcher artwork. Check the launcher folder.");
    if(string(args).find("--play")==0)app.el("play")->Click();
    int frame=0;
    while(!app.quitting&&Backend::ProcessEvents(ctx)){
        fit();
        if(preview && frame==2){
            for(const auto& id:app.pages){
                auto button=app.el(id);
                if(ctx->GetElementAtPoint(button->GetAbsoluteOffset()+button->GetBox().GetSize()*0.5f)!=button)return 99;
            }
            app.page("settings");
        }
        if(preview && frame==4){
            app.rosterRoot="build/preview-party-"+to_string(GetTickCount64())+"/";
            fs::create_directories(app.rosterRoot);
            app.settingsPath=app.rosterRoot+"settings.txt";
            const auto graphics=app.cfg.at("dx");
            app.cfg["clientexe"]="C:\\Test client\\custom.exe";
            app.save();ctx->Update();
            if(!app.combo("dx")->IsDisabled()||!app.el("resetexe")->IsVisible())return 97;
            app.el("resetexe")->Click();ctx->Update();
            if(!app.cfg.at("clientexe").empty()||app.combo("dx")->IsDisabled()||app.cfg.at("dx")!=graphics)return 98;
            app.characters={{"1","Alden Frost"},{"2","Cora Vale"}};
            app.refreshOwners();app.page("party");
            if(!app.combo("gmrole")->IsDisabled()||!app.combo("gmrole")->GetValue().empty()||app.requestedRank()!=-1)return 81;
            // The owner dropdown's second option must remain clickable above every tab.
            for(auto name:{"profile","tactics","gear","lineups"}){
                app.tab(name);
                ctx->Update();
                auto owner=app.combo("owner");
                owner->Click();
                ctx->Update();
                // RmlUi lays out the option list during rendering.
                Backend::BeginFrame();
                ctx->Render();
                auto option=owner->GetOption(1);
                if(!owner->IsSelectBoxVisible()||!option)return 113;
                auto point=option->GetAbsoluteOffset()+option->GetBox().GetSize()*0.5f;
                if(ctx->GetElementAtPoint(point)!=option)return 114;
                option->Click();
                if(owner->IsSelectBoxVisible()||app.selected!=1)return 115;
                owner->SetSelection(0);
            }
            app.tab("profile");
        }
        if(preview && frame==6){
            for(size_t i=0;i<app.slots.size();++i){
                app.el("slot"+to_string(i))->Click();
                app.combo("job")->SetSelection(int(i)+1);
                if(i==6){
                    app.combo("race")->SetSelection(5);
                    app.nameInput()->SetValue("");
                    app.nameInput()->Focus();
                    ctx->ProcessTextInput("K'ara Moon");
                    app.nameInput()->Blur();
                }
                app.el("commit")->Click();
            }
            app.el("reserve")->Click();
            app.loadParty();
            if(app.slots[6].active || app.slots[6].name!="K'ara Moon")return 5;
            app.el("slot6")->Click();app.el("reserve")->Click();
            app.combo("owner")->SetSelection(1);
            if(app.slots[6].job)return 6;
            app.combo("owner")->SetSelection(0);app.el("slot6")->Click();
            for(size_t i=0;i<app.slots.size();++i)
                if(!app.slots[i].active || app.slots[i].job!=OfflineRoster::starters[i+1])return 7;
            if(app.slots[6].race!=6)return 8;
            app.el("lineups")->Click();
            for(int i:{1,3,6,0})app.el("light"+to_string(i))->Click();
            app.el("full5")->Click();
            app.loadParty();
            if(app.parties.light!=74||app.parties.full!=32)return 71;
            app.combo("owner")->SetSelection(1);
            if(app.parties.light||app.parties.full)return 72;
            app.combo("owner")->SetSelection(0);
            app.el("profile")->Click();app.el("slot6")->Click();
            app.nameInput()->SetValue("edric valmont");
            app.el("commit")->Click();
            if(app.slots[6].name!="K'ara Moon")return 9;
            app.el("slot6")->Click();
            app.el("commit")->Click();
        }
        if(preview && frame==8){
            // Exercise the same live controls and signal names without touching the actual session.
            app.worker=GetCurrentProcess();app.workerId=GetCurrentProcessId();
            app.setSessionControls();
            if(!app.combo("dx")->IsDisabled() || app.nameInput()->IsDisabled() || app.combo("owner")->IsDisabled())return 30;
            app.el("tactics")->Click();
            if(app.draft.rules!=OfflineRoster::roleRules(app.draft)||
               app.draft.rules[0].action!=OfflineRoster::AutoAttackPartyTarget)return 12;
            app.combo("role")->SetSelection(OfflineRoster::Healer);
            if(!app.el("outside0")->HasAttribute("checked")||app.draft.rules[0].action!=OfflineRoster::HealParty||
               app.draft.rules[0].condition!=OfflineRoster::PartyLow)return 36;
            app.el("outside0")->Click();
            if(app.draft.rules[0].outsideCombat)return 37;
            app.el("defaults")->Click();
            if(!app.draft.rules[0].outsideCombat)return 38;
            app.combo("role")->SetSelection(OfflineRoster::Tank);
            if(app.draft.rules[0].action!=OfflineRoster::Guard||
               app.draft.rules[1].action!=OfflineRoster::AutoAttackPartyTarget||!app.combo("then2")->IsDisabled())return 39;
            app.combo("targetrange")->SetSelection(OfflineRoster::Max);
            for(string id:{"role","spacing","when0","then0","when1","then1"})
                app.combo(id)->SetSelection(id.back()=='1'?2:1);
            app.el("outside0")->Click();
            app.combo("when2")->SetSelection(OfflineRoster::Always);
            app.combo("then2")->SetSelection(OfflineRoster::AutoAttackPartyTarget);
            if(app.combo("then0")->IsDisabled())return 13;
            app.el("commit")->Click();
            app.combo("owner")->SetSelection(1);
            if(app.slots[6].job || app.draft.role || app.draft.rules!=OfflineRoster::roleRules(app.draft))return 11;
            app.combo("owner")->SetSelection(0);app.el("slot6")->Click();
            if(app.draft.role!=1 || app.draft.distance!=1 || app.draft.rules[1].action!=2 ||
               app.draft.targetRange!=OfflineRoster::Max || !app.draft.rules[0].outsideCombat ||
               app.draft.rules[1].outsideCombat||app.draft.rules[2].action!=OfflineRoster::AutoAttackPartyTarget)return 10;
            auto request=CreateEventW(nullptr,FALSE,FALSE,app.signalName(L"refresh").c_str());
            auto done=CreateEventW(nullptr,FALSE,FALSE,app.signalName(L"done").c_str());
            app.characterList=app.rosterRoot+"characters.tsv";
            app.nameInput()->SetValue("Pending Edit");
            app.el("refresh")->Click();
            if(!app.refreshDeadline || WaitForSingleObject(request,0)!=WAIT_OBJECT_0)return 31;
            saveFile(app.characterList,"3\tAela Vale\t0\n1\tAlden Frost\t90\n18294859873910785\tCora Vale\t0");
            SetEvent(done);app.pollRefresh();
            CloseHandle(done);CloseHandle(request);
            if(app.refreshDeadline || app.selected!=1 || app.editing!=6 || app.nameInput()->GetValue()!="Pending Edit")return 32;
            app.combo("owner")->SetSelection(0);
            app.el("slot2")->Click();app.el("commit")->Click();
            if(!app.slots[2].job || app.base()!=app.rosterRoot+"3")return 33;
            app.el("reserve")->Click();
            if(app.slots[2].active)return 34;
            app.combo("owner")->SetSelection(1);app.el("slot6")->Click();
            if(app.slots[6].name!="K'ara Moon")return 35;
            if(!app.combo("gmrole")->IsDisabled()||app.requestedRank()!=-1)return 82;
            app.worker=nullptr;app.workerId=0;app.setSessionControls();
        }
        if(preview && frame==10){
            if(app.jobs.size()!=22 || app.el("levels") || app.el("matchkills"))return 91;
            for(const auto& [id,title]:app.names)if(id&&!app.available(id))return 92;
            app.renderParty(true);
        }
        if(preview && frame==12){app.page("rules");app.label("status","Ready to play");}
        if(preview && frame==14){
            app.page("system");
            if(app.combo("gmcharacter")->GetValue()!="1"||app.combo("gmrole")->GetValue()!="gm"||app.requestedRank()!=-1)return 83;
            app.combo("gmrole")->SetSelection(0);
            if(app.requestedRank()!=0)return 84;
            app.combo("gmcharacter")->SetSelection(2);
            if(app.combo("gmcharacter")->GetValue()!="18294859873910785"||app.selected!=1||app.requestedRank()!=-1)return 85;
            app.combo("gmrole")->SetSelection(1);
            if(app.requestedRank()!=90||app.el("gmapply")->IsClassSet("inactive"))return 86;
        }
        if(preview && frame==16){
            app.page("party");app.tab("profile");
            app.combo("job")->Click();
        }
        if(preview && frame==18){
            if(!app.combo("job")->IsSelectBoxVisible())return 14;
            app.combo("job")->GetOption(5)->Click();
            if(app.draft.job!=6 || app.combo("job")->IsSelectBoxVisible())return 15;
            app.tab("tactics");app.combo("when0")->Click();
        }
        if(preview && frame==20){
            app.combo("when0")->GetOption(3)->Click();
            if(app.draft.rules[0].condition!=3 || app.slots[6].rules[0].condition!=1)return 16;
            app.page("rules");app.el("relaxed")->Click();
            if(app.cfg["questxp"]!="200"||app.cfg["levexp"]!="200"||app.cfg["fatexp"]!="200")return 17;
            app.el("more-killxp")->Click();
            if(app.cfg["killxp"]!="225" || app.rateInput("killxp")->GetValue()!="2.25")return 24;
            auto input=app.rateInput("questxp");
            input->Focus();input->Select();ctx->ProcessTextInput("3,75");
            ctx->ProcessKeyDown(Rml::Input::KI_RETURN,0);
            ctx->ProcessKeyUp(Rml::Input::KI_RETURN,0);
            if(app.cfg["questxp"]!="375")return 25;
            app.el("more-gatherxp")->Click();
            app.el("less-craftxp")->Click();
            app.el("more-lootrolls")->Click();
            app.rateInput("killgil")->Focus();app.rateInput("killgil")->SetValue("50");app.rateInput("killgil")->Blur();
            if(app.cfg["killgil"]!="50" || app.cfg["lootrolls"]!="2" ||
               app.cfg["gatherxp"]!="125" || app.cfg["craftxp"]!="75")return 26;
        }
        if(preview && frame==22){
            auto input=app.rateInput("killgil");
            input->Focus();input->SetValue("1.2");input->Blur();
            if(input->GetValue()!="50")return 27;
            app.el("fast")->Click();
            if(app.cfg["killgil"]!="50"||app.cfg["logxp"]!="500"||
               app.cfg["craftxp"]!="75"||app.cfg["gatherxp"]!="125")return 28;
            app.el("resetrules")->Click();
            if(app.cfg["killgil"]!="0"||app.cfg["lootrolls"]!="1"||app.cfg["killxp"]!="100"||
               app.cfg["craftxp"]!="100"||app.cfg["gatherxp"]!="100")return 29;
            app.page("settings");app.combo("language")->Click();
        }
        if(preview && frame==24){
            app.combo("language")->GetOption(2)->Click();
            if(app.cfg["language"]!="2" || app.el("locale")->GetInnerRML()!="German")return 19;
            auto key=[ctx](Rml::Input::KeyIdentifier k){
                ctx->Update();
                ctx->ProcessKeyDown(k,0);
                ctx->ProcessKeyUp(k,0);
            };
            key(Rml::Input::KI_RETURN);
            key(Rml::Input::KI_DOWN);
            if(!app.combo("language")->IsSelectBoxVisible() || app.cfg["language"]!="3")return 20;
            key(Rml::Input::KI_ESCAPE);
            if(app.combo("language")->IsSelectBoxVisible() || app.cfg["language"]!="2")return 21;
            app.el("worldoptions")->Click();
            app.el("crowd-7")->Click();
            app.el("less-fieldcount")->Click();
            if(app.cfg["fieldcount"]!="6"||app.cfg["towncount"]!="7"||!app.combo("greetseconds")->IsDisabled())return 30;
            app.combo("greetings")->SetSelection(0);
            if(app.cfg["greetings"]!="true"||app.combo("greetseconds")->IsDisabled())return 31;
            app.combo("visitorcombat")->SetSelection(1);
            if(!app.combo("visitorpairs")->IsDisabled()||!app.combo("visitorfates")->IsDisabled())return 92;
            app.el("resetrules")->Click();
            if(app.cfg["fieldcount"]!="5"||app.cfg["visitorcombat"]!="true"||app.cfg["greetings"]!="false")return 93;
            app.page("home");
            app.displayStatus("Loading zones and navigation",80);
        }
        if(preview && frame==34){
            if(!app.el("startup")->IsVisible() || app.el("play")->IsVisible())return 22;
            app.task=Launcher::Task::Patch;
            app.renderNavigation();
            app.displayStatus("Downloading EX1 3/8  241/973 MiB",25);
            ctx->Update();
            if(!app.el("cancelpatch")->IsVisible() || app.el("tasktitle")->GetInnerRML()!="CLIENT UPDATE")return 103;
            app.task=Launcher::Task::Play;
            app.displayStatus("Offline. Ready to play.",-1);
            ctx->Update();
            if(!app.el("play")->IsVisible() || app.el("startup")->IsVisible())return 23;
            app.page("party");app.el("slot6")->Click();
            saveFile(app.base()+".level","30");
            app.el("gear")->Click();
            if(!app.view||app.view->level!=30||app.view->equipped[0]==1)return 40;
        }
        if(preview && frame==36){
            auto tactics=app.el("tactics");
            auto hit=ctx->GetElementAtPoint(tactics->GetAbsoluteOffset()+tactics->GetBox().GetSize()*0.5f);
            if(!hit||hit->GetId()!="tactics")return 49;
            app.el("worn-0")->Click();
            if(!app.el("bag-1"))return 41;
            app.el("bag-1")->Click();
            if(app.el("itemhint")->GetInnerRML().find("Equipped i")==string::npos)return 70;
            app.el("wear")->Click();
            if(app.view->equipped[0]!=1||app.view->pins[0]!=1)return 42;
            app.el("slot0")->Click();
            if(!app.view||app.view->pins[0])return 43;
            app.el("slot6")->Click();
            if(!app.view||app.view->equipped[0]!=1||app.view->pins[0]!=1)return 44;
            app.el("worn-0")->Click();
        }
        if(preview && frame==38){
            app.el("freepiece")->Click();
            if(app.view->pins[0]||app.view->equipped[0]==1)return 45;
            app.el("worn-12")->Click();
            app.el("wear")->Click();
            if(!app.view->pins[12]||app.view->equipped[11]==app.view->equipped[12])return 46;
            app.el("freejob")->Click();
            if(app.view->pins!=OfflineGear::Outfit{})return 47;
            app.el("slot0")->Click();
        }
        if(preview && frame==40){
            app.el("lineups")->Click();
        }
        if(preview && frame==42){
            app.el("profile")->Click();
            app.combo("job")->SetSelection(5);
            if(app.draft.job!=6||app.slots[0].job==6)return 87;
        }
        if(preview && frame==44){
            app.el("tactics")->Click();
            ctx->Update();
            if(app.gearOpen||!app.el("actions")->IsVisible())return 48;
            app.loadParty();app.el("profile")->Click();
            app.combo("job")->SetSelection(int(app.jobs.size())-1);
            if(app.draft.job!=33||app.combo("job")->GetValue()!="33")return 89;
        }
        if(preview && frame==46){
            app.el("profile")->Click();
            app.combo("job")->Click();
        }
        if(preview && frame==48){
            if(!app.combo("job")->IsSelectBoxVisible())return 90;
            app.combo("job")->CancelSelectBox();
            app.page("rules");app.el("livingtab")->Click();
            app.combo("greetings")->SetSelection(0);
            app.el("more-towncount")->Click();
        }
        if(preview && frame==50){
            app.el("crowd-0")->Click();
            if(!app.combo("visitorquests")->IsDisabled()||!app.combo("greetings")->IsDisabled())return 94;
            app.el("rewardtab")->Click();
            app.el("more-fateseals")->Click();
            app.el("less-levegil")->Click();
            if(app.cfg["fateseals"]!="125"||app.cfg["levegil"]!="75"||app.cfg["questgil"]!="100")return 95;
            app.el("resetrules")->Click();
            app.initRates({{"population","3"},{"questxp","325"},{"questgil","75"}});
            if(app.cfg["fieldcount"]!="3"||app.cfg["towncount"]!="3"||app.cfg["levexp"]!="325"||
               app.cfg["levegil"]!="75"||app.cfg["fatexp"]!="100")return 96;

            // Exercise first-run layout without touching the configured installation.
            app.cfg["client"]="C:\\Games\\"+string(95,'x');
            app.cfg["clientexe"]=app.cfg["client"]+"\\"+string(50,'y')+".exe";
            app.renderClient();
            app.renderNavigation();
            app.page("home");
            app.label("status","Build navigation before your first launch.");
            if(app.el("client")->GetInnerRML().find("…")==string::npos ||
               !app.el("clientexe")->GetInnerRML().ends_with(".exe"))return 102;
            if(app.mapCount || app.el("play")->GetInnerRML()!="Set up" ||
               app.el("renderer")->GetInnerRML()!="Custom .exe")return 100;
        }
        if(preview && frame==52){
            // A valid client without a receipt needs a build, even after a successful recheck.
            const auto client=app.rosterRoot+"client";
            fs::create_directories(client+"/game/sqpack/ffxiv");
            saveFile(client+"/game/ffxivgame.ver","2016.07.05.0000.0001");
            app.selectClient(client);
            app.renderNavigation();
            app.finishSetup(Launcher::Task::Patch,20,"Client is up to date.");
            if(!app.canBuild||app.mapCount||app.el("play")->GetInnerRML()!="Build navigation")return 104;
            const string busy="This installation's server is running (PID 1234). Close its session and retry Build navigation.";
            app.finishSetup(Launcher::Task::Navigation,1,busy);
            app.selectClient(client);
            app.finishSetup(Launcher::Task::Patch,20,"Client is up to date.");
            for(auto id:{"setupguide","navhint"})
                if(app.el(id)->GetInnerRML()!=busy||!app.el(id)->IsClassSet("failed"))return 105;
        }
        if(preview && frame==54){
            auto play=app.el("play");
            if(ctx->GetElementAtPoint(play->GetAbsoluteOffset()+play->GetBox().GetSize()*0.5f)!=play ||
               play->GetBox().GetSize().y>75*ctx->GetDensityIndependentPixelRatio() || !app.el("setupguide")->IsVisible())return 106;
            app.page("settings");
            ctx->Update();
            auto bottom=[&](const char* id){
                auto element=app.el(id);
                return element->GetAbsoluteOffset().y+element->GetBox().GetSize().y;
            };
            if(bottom("navhint")>bottom("options"))return 101;
            app.selectClient("C:\\Games\\missing");
            app.renderNavigation();
            if(app.canBuild||app.el("navhint")->IsClassSet("failed"))return 107;
            app.page("updates");
            app.packaged=true;
            istringstream invalid("1..2 123\nInvalid offer");
            app.renderOffer(invalid);
            if(!app.offer.empty())return 112;
            istringstream empty("0.3.0 88080384");
            app.renderOffer(empty);
            if(app.offer!="0.3.0"||app.el("updatenotes")->GetInnerRML()!="Open Release notes for details.")return 108;
            istringstream markup("0.3.0 88080384\n<button>test</button> & more");
            app.renderOffer(markup);
            if(app.el("updatenotes")->GetInnerRML().find("<button>")!=string::npos)return 109;
            istringstream current;
            app.renderOffer(current);
            auto notes=snapshot("launcher/changelog.txt").str();
            if(!app.offer.empty()||notes.empty()||app.el("updatenotes")->GetInnerRML().empty())return 110;
            istringstream available("0.3.0 88080384\n"+notes);
            app.renderOffer(available);
            if(app.offer!="0.3.0"||app.el("notestitle")->GetInnerRML().find("0.3.0")==string::npos)return 111;
        }
        if(preview && frame==56){
            for(auto id:{"autocheck","checknow","upgrade","releasenotes","rollback"}){
                auto button=app.el(id);
                if(ctx->GetElementAtPoint(button->GetAbsoluteOffset()+button->GetBox().GetSize()*0.5f)!=button)return 103;
            }
            break;
        }
        if(frame%2==0)app.poll();
        ctx->Update();
        Backend::BeginFrame();
        auto size=ctx->GetDimensions();
        artwork::paint(size.x,size.y,app.currentPage?city:banner,!app.currentPage);
        ctx->Render();
        if(preview && frame<24 && frame%2==1)capture(size.x,size.y,frame/2);
        if(preview && frame==33)capture(size.x,size.y,12);
        if(preview && frame>34 && frame%2==1)capture(size.x,size.y,13+(frame-35)/2);
        Backend::PresentFrame();
        ++frame;
        Sleep(app.worker?80:32);
    }
    if(app.worker)CloseHandle(app.worker);
    if(app.updater)CloseHandle(app.updater);
    glDeleteTextures(1,&city);glDeleteTextures(1,&banner);
    Rml::Shutdown();Backend::Shutdown();
    if(smallIcon)DestroyIcon(smallIcon);
    if(largeIcon)DestroyIcon(largeIcon);
    CoUninitialize();CloseHandle(instance);return 0;
}
