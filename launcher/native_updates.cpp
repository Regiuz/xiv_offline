#include "native.h"
#include <algorithm>
#include <regex>

namespace native {
using namespace std;
static string trimmed(const fs::path& file){
    auto s=read(file);
    s.erase(s.find_last_not_of(" \t\r\n")+1);
    return s;
}
uint64_t versionNumber(const string& s){
    static const regex pattern(R"((0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4}))");
    smatch m;
    if(!regex_match(s,m,pattern))throw runtime_error("Invalid release version.");
    uint64_t value=0;
    for(int i=1;i<=3;++i){
        auto part=stoul(m[i].str());
        if(part>65535)throw runtime_error("Invalid release version.");
        value=(value<<16)|part;
    }
    return value;
}
static string setupName(const string& v){return "XIV_Offline_Setup_"+v+".exe";}

static string offer(const json& release,uint64_t installed){
    auto tag=release.value("tag_name","");
    if(release.value("draft",true)||release.value("prerelease",true)||!tag.starts_with("v"))return {};
    auto v=tag.substr(1);
    if(versionNumber(v)<=installed)return {};
    string result;
    for(auto name:{setupName(v),string("checksums.sha256"),string("checksums.sha256.sig")}){
        int count=0;
        for(auto& asset:release.at("assets")){
            if(asset.at("name")!=name||asset.at("state")!="uploaded")continue;
            auto size=asset.at("size").get<int64_t>();
            if(size<=0||size>2147483648LL)throw runtime_error("Invalid release asset size.");
            if(name.ends_with(".exe"))result=v+" "+to_string(size);
            ++count;
        }
        if(count!=1)throw runtime_error("Incomplete release assets.");
    }
    if(release.contains("body")&&release["body"].is_string()){
        wistringstream lines(wide(release.at("body").get<string>()));
        wstring line;
        for(int n=0;n<3&&getline(lines,line);){
            // Omit controls, directional overrides and incomplete UTF-16 pairs.
            wstring clean;
            for(wchar_t ch:line){
                if(ch<32||(ch>=127&&ch<160)||(ch>=0x200b&&ch<=0x200f)||
                   (ch>=0x2028&&ch<=0x202e)||(ch>=0x2060&&ch<=0x206f)||
                   (ch>=0xd800&&ch<=0xdfff)||ch==0xfeff)continue;
                if(clean.empty()&&ch==' ')continue;
                clean+=ch;if(clean.size()==96)break;
            }
            if(!clean.empty()){result+="\n"+utf8(clean);++n;}
        }
    }
    return result;
}

int updates(Context& c,const string& action,const string& v,DWORD pid){
    auto installed=versionNumber(trimmed(c.root/"VERSION"));
    if(action!="Check"&&action!="Restore"&&versionNumber(v)<=installed)
        throw runtime_error("Upgrade version required.");
    if(action=="Restore"||action=="Apply"){
        // Setup and restore replace launcher/. Run from the separate updates
        // directory, reusing a single helper path across upgrades.
        auto temp=c.root/"updates/XIV_worker.exe";
        fs::create_directories(temp.parent_path());
        fs::copy_file(c.root/"launcher/XIV_worker.exe",temp,fs::copy_options::overwrite_existing);
        auto args=L"handoff "+quote(c.root.wstring())+L" "+wide(action)+L" "+quote(wide(v))+L" "+to_wstring(pid);
        spawn(temp,args,temp.parent_path());
        return 0;
    }
    auto repo=trimmed(c.root/"launcher/repository.txt");
    if(!regex_match(repo,regex("[A-Za-z0-9][A-Za-z0-9-]*/[A-Za-z0-9_][A-Za-z0-9_.-]*")))
        throw runtime_error("Invalid release repository.");
    if(action=="Check"){
        DWORD status=0;
        auto raw=request("https://api.github.com/repos/"+repo+"/releases/latest",{},&status);
        if(status==404)return 4;
        if(status!=200)throw runtime_error("GitHub returned "+to_string(status));
        write(c.save/("offer-"+to_string(GetCurrentProcessId())+".txt"),offer(json::parse(raw),installed));
        return 0;
    }
    if(action!="Download")return 2;
    auto dir=c.root/"updates"/v;fs::create_directories(dir);
    string url="https://github.com/"+repo+"/releases/download/v"+v+"/";
    auto file=setupName(v);
    download(url+"checksums.sha256",dir/"checksums.sha256",65536);
    download(url+"checksums.sha256.sig",dir/"checksums.sha256.sig",4096);
    verifySetup(dir,file,false);
    download(url+file,dir/file,2147483648ULL);
    verifySetup(dir,file,true);
    return 0;
}

int finishUpdate(Context& c,const string& action,const string& v,DWORD pid){
    if(pid){
        Process launcher;
        launcher.handle=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(launcher.handle)launcher.wait(30000);
    }
    if(action=="Restore")maintenance(c.root,true,{});
    else if(action=="Apply"&&pid&&versionNumber(v)>versionNumber(trimmed(c.root/"VERSION"))){
        auto dir=c.root/"updates"/v;
        auto file=setupName(v);
        bool portable=true;
        for(auto& f:fs::directory_iterator(c.root))
            if(f.path().filename().wstring().starts_with(L"unins")&&f.path().extension()==L".exe")portable=false;
        auto options=L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="+quote(c.root.wstring());
        if(portable)options+=L" /PORTABLE=1";
        verifySetup(dir,file,true);
        if(spawn(dir/file,options,dir).wait()!=0||trimmed(c.root/"VERSION")!=v)
            throw runtime_error("Installer did not complete.");
        error_code ec;
        fs::remove(dir/file,ec);
        try{write(c.save/"upgraded.txt",v);}catch(const exception& e){c.log(e.what());}
    }else throw runtime_error("Invalid upgrade request.");
    if(pid)spawn(c.root/"XIV_OFFLINE.exe",L"",c.root,{},{},false);
    return 0;
}
}
