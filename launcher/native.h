#pragma once
#include <winsock2.h>
#include <windows.h>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cstdint>

namespace native {
namespace fs=std::filesystem;
using json=nlohmann::json;
struct Context {
    fs::path root, bin, game, save, db;
    std::map<std::string,std::string> settings;
    json keys;
    int port{},apiPort{},lobbyPort{},zonePort{};
    void status(const std::string&,int percent=-1);
    void log(const std::string&);
};
std::string read(const fs::path&);
void write(const fs::path&,const std::string&); // atomic UTF-8
std::string secret(); // 32 hex
std::wstring wide(const std::string&);
std::string utf8(const std::wstring&);
std::wstring quote(const std::wstring&);
std::string sha256(const fs::path&);
struct Process {
    HANDLE handle=nullptr;
    DWORD pid=0;
    HMODULE windowModule=nullptr;
    HHOOK activationGuard=nullptr;
    void endWindowStartup();
    Process()=default;
    ~Process();
    Process(Process&&) noexcept;
    Process& operator=(Process&&) noexcept;
    bool running() const;
    DWORD wait(DWORD timeout=INFINITE) const; // exit code, throws on timeout
    void stop();
};
Process spawn(const fs::path& exe,const std::wstring& args,const fs::path& cwd,
              const fs::path& out={}, const fs::path& err={},bool hidden=true,bool activate=true);
std::string getSQL(Context&,const std::string&);
void awaitPort(Context&,const Process&,int port,const std::string& name);
void env(const std::wstring&,const std::wstring&);
bool wine();
void readSettings(Context&);
void writeConfig(Context&);
void configureEnvironment(Context&);
void startDatabase(Context&,Process& maria, bool& verified);
void saveCharacters(Context&);
void setRank(Context&,uint64_t id,int rank);
bool navigationReady(Context&);
void buildNavigation(Context&);
int patchClient(Context&,bool allowUpdate);
int updates(Context&,const std::string& action,const std::string& version,DWORD launcherPid);
void downloadPatch(Context&,const std::string&,const std::string&,const fs::path&,uint64_t,const std::string&,HANDLE);
void download(const std::string& url,const fs::path& file,uint64_t limit,HANDLE cancel=nullptr);
std::string request(const std::string& url,const std::string& body={},DWORD* status=nullptr);
DWORD listener(int port);
json clientPlan(const fs::path&,const json&);
void ensureIdle(const fs::path&,const fs::path&,bool);
void maintenance(const fs::path&,bool,const std::string&);
void verifySetup(const fs::path&,const std::string&,bool);
uint64_t versionNumber(const std::string&);
int finishUpdate(Context&,const std::string&,const std::string&,DWORD);
}
