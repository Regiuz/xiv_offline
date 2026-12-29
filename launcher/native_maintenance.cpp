#include "native.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <tlhelp32.h>

namespace native {
namespace fs=std::filesystem;
namespace {

[[noreturn]] void fail(const std::string& m){ throw std::runtime_error(m); }

bool reparse(const fs::path& p){
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_REPARSE_POINT);
}
struct Handle{
    HANDLE h;
    explicit Handle(HANDLE x):h(x){}
    ~Handle(){ close(); }
    void close(){ if(h&&h!=INVALID_HANDLE_VALUE) CloseHandle(h); h=nullptr; }
};
std::string readText(const fs::path& p){
    std::ifstream f(p,std::ios::binary);
    if(!f) fail("Could not read "+utf8(p.wstring()));
    std::ostringstream s; s<<f.rdbuf();
    return s.str();
}
bool word(const std::string& s){
    for(char c:s) if(!std::isalnum(static_cast<unsigned char>(c))&&c!='_') return false;
    return true;
}
void checkPackagePath(const std::string& p){
    if(p.empty()||p.find("..")!=std::string::npos||p.find_first_of(":\\")!=std::string::npos||
       p.find("/navi/")!=std::string::npos) fail("Invalid package path "+p);
    for(const char* e:{"XIV_OFFLINE.exe","VERSION","Restore.cmd","package.txt","navigation.version"})
        if(p==e) return;
    if(p=="concrt140.dll") return;
    for(std::string pre:{"msvcp140","vcruntime140"})
        if(p.size()>=pre.size()+4&&p.compare(0,pre.size(),pre)==0&&p.ends_with(".dll")&&
           word(p.substr(pre.size(),p.size()-pre.size()-4))) return;
    for(std::string pre:{"launcher/","licenses/","runtime/mariadb/","server/Sapphire/bin/"})
        if(p.size()>pre.size()&&p.compare(0,pre.size(),pre)==0) return;
    fail("Invalid package path "+p);
}
void copyProgram(const fs::path& from,const fs::path& to){
    const std::string list=readText(from/"package.txt");
    std::istringstream in(list);
    for(std::string line; std::getline(in,line);){
        if(line.size()>2&&static_cast<unsigned char>(line[0])==0xEF&&
           static_cast<unsigned char>(line[1])==0xBB&&static_cast<unsigned char>(line[2])==0xBF) line.erase(0,3);
        if(!line.empty()&&line.back()=='\r') line.pop_back();
        if(line.empty()) continue;
        checkPackagePath(line);
        const fs::path src=from/fs::path(line), dst=to/fs::path(line);
        for(auto path:{src,dst}){
            const auto& base=path==src?from:to;
            while(path!=base){
                if(path.empty()||path==path.parent_path()||reparse(path))fail("Unsafe package path "+line);
                path=path.parent_path();
            }
        }
        fs::create_directories(dst.parent_path());
        fs::copy_file(src,dst,fs::copy_options::overwrite_existing);
    }
}
void copySave(const fs::path& from,const fs::path& to){
    fs::create_directories(to);
    if(!fs::is_directory(from)) return;
    if(reparse(from)) fail("Refusing reparse point in the save.");
    for(fs::recursive_directory_iterator it(from),end; it!=end; ++it){
        const fs::path rel=it->path().lexically_relative(from);
        if(rel.filename()=="lock"&&it->is_regular_file()) continue;
        if(reparse(it->path())) fail("Refusing reparse point in the save.");
        const fs::path dst=to/rel;
        if(it->is_directory()) fs::create_directories(dst);
        else{ fs::create_directories(dst.parent_path());
              fs::copy_file(it->path(),dst,fs::copy_options::overwrite_existing); }
    }
}
bool stamp(const std::wstring& n){
    if(n.size()!=23) return false;
    for(size_t i=0;i<n.size();++i){
        if(i==8||i==15){ if(n[i]!=L'-') return false; }
        else if(n[i]<L'0'||n[i]>L'9') return false;
    }
    return true;
}
std::vector<fs::path> snapshots(const fs::path& store){
    std::vector<fs::path> out;
    if(!fs::is_directory(store)) return out;
    for(const auto& e: fs::directory_iterator(store))
        if(e.is_directory()&&!reparse(e.path())&&stamp(e.path().filename().wstring())&&
           fs::is_regular_file(e.path()/"complete")) out.push_back(e.path());
    std::sort(out.begin(),out.end(),[](const fs::path& a,const fs::path& b){
        return a.filename().wstring()>b.filename().wstring();});
    return out;
}
fs::path stampNow(const fs::path& store){
    SYSTEMTIME t; GetLocalTime(&t);
    for(int i=0;;++i){
        char b[32]; std::snprintf(b,sizeof b,"%04d%02d%02d-%02d%02d%02d-%07u",
            t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds*10000u+i);
        fs::path p=store/b;
        if(!fs::exists(p)) return p;
        if(i>999) fail("Could not allocate a snapshot folder.");
    }
}
}
void ensureIdle(const fs::path& directory,const fs::path& custom,bool game){
    const auto prefix=directory.wstring()+L"\\";
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W entry{sizeof(entry)};
    if(!Process32FirstW(snapshot.h,&entry))fail("Cannot check running applications.");
    do{
        if(entry.th32ProcessID==GetCurrentProcessId())continue;
        bool match=false;
        if(game){
            match=!_wcsicmp(entry.szExeFile,L"ffxiv.exe")||!_wcsicmp(entry.szExeFile,L"ffxiv_dx11.exe")||
                  (!custom.empty()&&!_wcsicmp(entry.szExeFile,custom.filename().c_str()));
        }else for(auto name:{L"XIV_OFFLINE.exe",L"mariadbd.exe",L"api.exe",L"server.exe",L"lobby.exe",L"nav_export.exe"})
            if(!_wcsicmp(entry.szExeFile,name))match=true;
        if(!match)continue;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ProcessID));
        wchar_t path[32768]{};DWORD length=32768;
        if(!QueryFullProcessImageNameW(process.h,0,path,&length)||
           !_wcsnicmp(path,prefix.c_str(),prefix.size())||(!custom.empty()&&!_wcsicmp(path,custom.c_str())))
            fail("Close this game, launcher and local services before updating.");
    }while(Process32NextW(snapshot.h,&entry));
}
void maintenance(const fs::path& rootArg,bool restore,const std::string& incoming){
    Handle mutex(nullptr);
    if(restore){
        mutex.h=CreateMutexW(nullptr,TRUE,L"Local\\XIV_Offline_Maintenance");
        if(!mutex.h||GetLastError()==ERROR_ALREADY_EXISTS)fail("Another install or restore is running.");
    }else versionNumber(incoming);
    std::wstring w=fs::absolute(rootArg).lexically_normal().wstring();
    while(w.size()>3&&(w.back()==L'\\'||w.back()==L'/')) w.pop_back();
    const fs::path root(w), store=root/"backups", local=root/"local";
    ensureIdle(root,{},false);
    if(reparse(root)||reparse(local)||reparse(store))fail("Choose a local installation without redirected folders.");
    fs::path previous;
    if(restore){
        const auto snaps=snapshots(store);
        if(snaps.empty()) fail("No completed upgrade backup available.");
        previous=snaps.front();
    }
    if(!fs::is_regular_file(root/"package.txt")){
        bool nonempty=false;
        if(fs::is_directory(root)) for(const auto& e: fs::directory_iterator(root)){ (void)e; nonempty=true; break; }
        if(restore||nonempty) fail("Choose a clean folder or an existing packaged installation.");
        return;
    }
    std::string installed=readText(root/"VERSION");
    while(!installed.empty()&&std::isspace(static_cast<unsigned char>(installed.back()))) installed.pop_back();
    size_t first=0; while(first<installed.size()&&std::isspace(static_cast<unsigned char>(installed[first]))) ++first;
    installed.erase(0,first);
    if(!restore&&versionNumber(incoming)<versionNumber(installed))fail("Use Restore.cmd to return to a previous version.");
    fs::create_directories(local);
    Handle lock(CreateFileW((local/"lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(lock.h==INVALID_HANDLE_VALUE) fail("Could not lock the installation.");
    const fs::path snapshot=stampNow(store);
    copyProgram(root,snapshot);
    copySave(local,snapshot/"local");
    write(snapshot/"complete",installed);
    if(restore){
        const fs::path staging=snapshot/"restoring", original=snapshot/"original";
        copySave(previous/"local",staging);
        fs::remove(staging/"navigation.tsv");
        try{
            copyProgram(previous,root);
            lock.close();
            fs::rename(local,original);
            try{ fs::rename(staging,local); }
            catch(...){ fs::rename(original,local); throw; }
        }catch(...){
            // Preserve both completed snapshots even when rollback is blocked.
            copyProgram(snapshot,root);
            throw;
        }
    }
    // Match the Windows policy of keeping the newest three completed backups.
    const auto kept=snapshots(store);
    for(size_t i=3;i<kept.size();++i){
        std::error_code ec;
        if(kept[i].parent_path()==store&&!reparse(kept[i]))fs::remove_all(kept[i],ec);
    }
}
}
