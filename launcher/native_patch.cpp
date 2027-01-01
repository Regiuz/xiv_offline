#include "native.h"
#include <algorithm>
#include <regex>

namespace native {
using namespace std;
namespace {
struct Guard {
    HANDLE value;
    ~Guard(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};
void active(HANDLE cancel){
    if(WaitForSingleObject(cancel,0)==WAIT_OBJECT_0)throw runtime_error("Update cancelled. Original game preserved.");
}
void requireLocal(fs::path p){
    if(!p.is_absolute()||p.root_name().wstring().size()!=2)throw runtime_error("Choose a local client folder.");
    for(;p!=p.root_path();p=p.parent_path()){
        DWORD attrs=GetFileAttributesW(p.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))
            throw runtime_error("Choose a client folder without redirected files.");
    }
}
void verifyFiles(const fs::path& dir,const json& files,HANDLE cancel){
    if(!files.is_object())throw runtime_error("Invalid client manifest.");
    for(auto& [name,hash]:files.items()){
        active(cancel);
        if(name.empty()||name.find("..")!=string::npos||name[0]=='/'||name.find_first_of("\\:")!=string::npos)
            throw runtime_error("Invalid client manifest path.");
        auto file=dir/wide(name);
        requireLocal(file);
        if(!hash.is_string()||_stricmp(sha256(file).c_str(),hash.get_ref<const string&>().c_str()))
            throw runtime_error("Client verification failed for "+name+". Original preserved.");
    }
}
void baseline(const fs::path& dir,const json& manifest,const json& pending,HANDLE cancel){
    for(string repo:{"game","ex1"}){
        auto marker=dir/(repo=="game"?"ffxivgame.ver":"sqpack/ex1/ex1.ver");
        if(!fs::exists(marker))continue;
        string current=read(marker);
        current.erase(current.find_last_not_of(" \n\r\t")+1);
        if(current=="2014.06.25.0000.0001")current="2014.06.25.0000.0000";
        auto& steps=manifest.at(repo);
        bool complete=none_of(pending.begin(),pending.end(),[&](auto& step){return step.at("repository")==repo;});
        bool listed=complete||current==manifest.at("base")||
            any_of(steps.begin(),steps.end(),[&](auto& step){return step.at("version")==current;});
        auto expected=repo=="game"?manifest.at("initial"):json::object();
        for(auto& step:steps){
            if(complete||step.at("version").get<string>()<=current)expected.update(step.at("files"));
            else if(!listed)for(auto& file:step.at("files").items())expected.erase(file.key());
        }
        verifyFiles(dir,expected,cancel);
    }
}
struct Copy {
    fs::path work;
    bool own=false;
    ~Copy(){
        if(own){
            error_code ec;
            fs::remove_all(work,ec);
        }
    }
};
void moveFolder(const fs::path& from,const fs::path& to){
    if(!MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH))
        throw runtime_error("Cannot switch game folders. Close applications using the client and retry.");
}
void recover(Context& c,const fs::path& journal,const json& manifest){
    string id=read(journal);
    if(id.size()!=32||id.find_first_not_of("0123456789abcdef")!=string::npos)
        throw runtime_error("Invalid client recovery record.");
    auto parent=c.game.parent_path(),work=parent/(".xivoffline-"+id),backup=parent/("game.before-"+id);
    if(fs::exists(work/"moving-original")||fs::exists(work/"moving-update"))
        throw runtime_error("Finish the interrupted file recovery with the Windows launcher.");
    if(!fs::exists(c.game)){
        requireLocal(backup);moveFolder(backup,c.game);
    }
    if(!fs::exists(work/"game")&&fs::exists(backup)){
        if(!clientPlan(c.game,manifest).empty())throw runtime_error("Check the installed game and its backup before continuing.");
        fs::remove(c.save/"navigation.tsv");
    }else if(fs::exists(work/"game")){
        // Never install a previously staged tree without revalidating all local extras.
        if(!fs::exists(work/"native-swap")||read(work/"native-swap")!=id||fs::exists(backup))
            throw runtime_error("A Windows update remains staged. Resume it with the Windows launcher.");
        clientPlan(c.game,manifest);
        c.log("Original client restored. Interrupted staging copy retained in .xivoffline-"+id);
    }
    fs::remove(journal);
}
}

int patchClient(Context& c,bool update){
    const auto manifest=json::parse(read(c.root/"launcher/patches.json"));
    auto parent=c.game.parent_path(),journal=parent/".xivoffline-recovery";
    auto acquire=[&]{
        HANDLE h=CreateFileW((parent/".xivoffline-update.lock").c_str(),GENERIC_WRITE,0,nullptr,
                             CREATE_NEW,FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if(h==INVALID_HANDLE_VALUE)throw runtime_error("Cannot lock client folder for update.");
        return h;
    };
    if(fs::exists(journal)){
        if(!update)throw runtime_error("Run the launcher client update to recover the game folder.");
        Guard lock{acquire()};
        if(fs::exists(journal))recover(c,journal,manifest);
    }
    auto steps=clientPlan(c.game,manifest);
    if(steps.empty()){
        if(update)c.status("Client is up to date.");
        return 20;
    }
    if(!update)throw runtime_error("Update this client in the launcher before starting a session.");
    requireLocal(c.game);
    auto check=[&]{ensureIdle(c.game,wide(c.settings["clientexe"]),true);};
    check();
    Guard cancel{OpenEventW(SYNCHRONIZE,FALSE,(L"Local\\XIVOffline."+to_wstring(GetCurrentProcessId())+L".patch").c_str())};
    if(!cancel.value)throw runtime_error("Cannot initialize client update.");
    uint64_t bytes=0,largest=0,size=0,extras=0;
    for(auto& row:steps){
        uint64_t count=row.at("bytes").get<uint64_t>();
        bytes+=count;largest=max(largest,count);
    }
    for(auto& f:fs::recursive_directory_iterator(c.game)){
        active(cancel.value);requireLocal(f.path());
        if(f.is_regular_file()){
            size+=f.file_size();
            if(f.path().filename().wstring().find(L".win32.")==wstring::npos)extras+=f.file_size();
        }
    }
    constexpr uint64_t GiB=1ULL<<30;
    auto needed=max(size,22*GiB+extras)+largest+GiB;
    auto prompt=L"Update this installation to 3.3?\n\n"+c.game.wstring()+L"\n"+
        to_wstring(steps.size())+L" patches, "+to_wstring((bytes+1048575)/1048576)+L" MiB download. Allow "+
        to_wstring((needed+GiB-1)/GiB)+L" GiB free.\n\nThe original game folder will be kept as a backup. Rebuild navigation afterwards.";
    if(MessageBoxW(nullptr,prompt.c_str(),L"XIVHW Offline",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES){
        c.status("Update declined. Game files unchanged.");return 0;
    }
    Guard lock{acquire()};
    if(fs::exists(journal)||fs::space(parent).available<needed)throw runtime_error("Check client recovery and available disk space.");
    check();
    string id=secret();
    Copy staging{parent/(".xivoffline-"+id)};
    auto stage=staging.work/"game",backup=parent/("game.before-"+id);
    if(!fs::create_directory(staging.work))throw runtime_error("Cannot create update folder.");
    staging.own=true;fs::create_directory(stage);
    uint64_t copied=0;
    for(auto& f:fs::recursive_directory_iterator(c.game)){
        active(cancel.value);requireLocal(f.path());
        auto destination=stage/f.path().lexically_relative(c.game);
        if(f.is_directory())fs::create_directory(destination);
        else{
            c.status("Copying game files",int(copied*100/max<uint64_t>(1,size)));
            fs::copy_file(f.path(),destination);copied+=f.file_size();
        }
    }
    if(clientPlan(stage,manifest)!=steps)throw runtime_error("Client changed while copying. Retry the update.");
    baseline(stage,manifest,steps,cancel.value);
    int index=0;
    for(auto& row:steps){
        active(cancel.value);
        string repo=row.at("repository"),version=row.at("version"),hash=row.at("sha256");
        string label=repo+" "+to_string(++index)+"/"+to_string(steps.size());
        if(!regex_match(version,regex(R"(\d{4}\.\d\d\.\d\d\.\d{4}\.\d{4})"))||
           !regex_match(hash,regex("[0-9a-fA-F]{64}")))throw runtime_error("Invalid patch manifest.");
        string name="D"+version+".patch";
        auto path=staging.work/name;
        downloadPatch(c,repo,name,path,row.at("bytes").get<uint64_t>(),label,cancel.value);
        if(_stricmp(sha256(path).c_str(),hash.c_str()))throw runtime_error("Patch checksum mismatch. Original preserved.");
        active(cancel.value);c.status("Installing "+label,0);
        auto process=spawn(c.root/"XIV_OFFLINE.exe",L"--apply-zipatch "+quote(stage.wstring())+L" "+quote(path.wstring()),
                           c.root,c.save/"patch.out",c.save/"patch.err");
        if(process.wait())throw runtime_error("Patch installation failed. See local/patch.out.");
        verifyFiles(stage,row.at("files"),cancel.value);
        write(stage/(repo=="game"?"ffxivgame.ver":"sqpack/ex1/ex1.ver"),version);
        fs::remove(path);
    }
    c.status("Verifying client data",98);
    if(!clientPlan(stage,manifest).empty()||manifest.at("data").empty())throw runtime_error("Incomplete client update.");
    baseline(stage,manifest,json::array(),cancel.value);
    verifyFiles(stage,manifest.at("data"),cancel.value);
    active(cancel.value);check();
    c.status("Switching game folders",99);
    write(staging.work/"native-swap",id);
    write(journal,id);
    try{
        moveFolder(c.game,backup);
        try{moveFolder(stage,c.game);}
        catch(...){moveFolder(backup,c.game);throw;}
    }catch(...){
        if(fs::exists(c.game)&&!fs::exists(backup))fs::remove(journal);
        else staging.own=false;
        throw;
    }
    if(!clientPlan(c.game,manifest).empty())throw runtime_error("Check the installed game and its backup.");
    fs::remove(c.save/"navigation.tsv");fs::remove(journal);
    c.status("Updated to 3.3. Choose Options > Build navigation.");
    return 0;
}
}
