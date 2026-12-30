#include "native.h"
#include "benchmark.h"
#include <shlobj.h>
#include <chrono>
#include <iostream>
#include <algorithm>
#include <array>
#include <set>

namespace native {
using namespace std;
struct Handle {
    HANDLE value{};
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    void event(const wstring& name,bool manual=true){
        value=CreateEventW(nullptr,manual,FALSE,name.c_str());
        if(!value)throw runtime_error("Unable to create local session signal.");
    }
    bool signaled(DWORD ms=0) const {return WaitForSingleObject(value,ms)==WAIT_OBJECT_0;}
    void signal(){if(value)SetEvent(value);}
};

static int freePort(int preferred,set<int>& used){
    for(int n=0;n<16;++n){
        SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(s==INVALID_SOCKET)break;
        int one=1;
        setsockopt(s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<char*>(&one),sizeof one);
        sockaddr_in local{};
        local.sin_family=AF_INET;
        local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        local.sin_port=htons(u_short(n?0:preferred));
        int size=sizeof local;
        bool ok=::bind(s,reinterpret_cast<sockaddr*>(&local),size)==0&&
            getsockname(s,reinterpret_cast<sockaddr*>(&local),&size)==0;
        closesocket(s);
        int port=ntohs(local.sin_port);
        if(ok&&port&&used.insert(port).second)return port;
    }
    throw runtime_error("Cannot reserve loopback ports.");
}

static uint64_t lastProfile(const fs::path& party){
    uint64_t highest=0;
    wchar_t documents[MAX_PATH]{};
    if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,documents))){
        auto profiles=fs::path(documents)/L"My Games/FINAL FANTASY XIV - A Realm Reborn";
        if(fs::is_directory(profiles))for(auto& file:fs::directory_iterator(profiles)){
            auto name=file.path().filename().wstring();
            if(file.is_directory()&&name.size()==25&&!_wcsnicmp(name.c_str(),L"FFXIV_CHR0040FF14",17)&&
               name.find_first_not_of(L"0123456789abcdefABCDEF",17)==wstring::npos)
                highest=max(highest,stoull(name.substr(9),nullptr,16));
        }
    }
    for(auto& file:fs::directory_iterator(party)){
        auto name=file.path().filename().wstring();
        if(name.size()>=18&&name.find_first_not_of(L"0123456789")==17&&(name[17]=='.'||name[17]=='-')){
            auto id=stoull(name.substr(0,17));
            if((id>>32)==0x0040ff14)highest=max(highest,id);
        }
    }
    return highest;
}

// Exercise both accept and dispatch with Sapphire's session-free keepalive.
static void probe(int port,bool world){
    struct Socket { SOCKET value=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP); ~Socket(){closesocket(value);} } sock;
    auto s=sock.value;
    DWORD timeout=3000;
    for(int opt:{SO_RCVTIMEO,SO_SNDTIMEO})
        setsockopt(s,SOL_SOCKET,opt,reinterpret_cast<char*>(&timeout),sizeof timeout);
    sockaddr_in local{};
    local.sin_family=AF_INET;local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);local.sin_port=htons(u_short(port));
    if(connect(s,reinterpret_cast<sockaddr*>(&local),sizeof local))throw runtime_error("Cannot contact local service.");
    array<char,64> frame{},reply{};
    auto put=[&](size_t offset,auto value){memcpy(frame.data()+offset,&value,sizeof value);};
    put(0,0xE2465DFF41A05252ULL);put(8,0x75C4997B4D642A7FULL);
    auto now=chrono::duration_cast<chrono::milliseconds>(chrono::system_clock::now().time_since_epoch()).count();
    put(16,now);frame[24]=64;frame[28]=world;frame[30]=1;frame[32]=1;frame[40]=24;frame[52]=7;
    put(56,uint32_t(GetTickCount64()));put(60,uint32_t(now/1000));
    if(send(s,frame.data(),64,0)!=64||recv(s,reply.data(),64,MSG_WAITALL)!=64||
       memcmp(reply.data()+24,frame.data()+24,4)||memcmp(reply.data()+30,frame.data()+30,2)||
       memcmp(reply.data()+40,frame.data()+40,4)||reply[52]!=8||reply[53]||
       memcmp(reply.data()+56,frame.data()+56,4))throw runtime_error("Unexpected game service reply.");
}

struct Session {
    Context& c;
    Process maria,api,lobby,world;
    Handle wake,ready,stop,active,refresh,done,error;
    bool verified=false;
    void check(){
        for(auto p:{&maria,&api,&lobby,&world})if(p->handle&&!p->running())
            throw runtime_error("A local service stopped. Check local service logs.");
    }
    void close(){
        c.status("Closing local services");
        stop.signal();
        bool late=world.running()&&WaitForSingleObject(world.handle,15000)!=WAIT_OBJECT_0;
        for(auto p:{&world,&lobby,&api}){
            try{p->stop();}catch(const exception& e){c.log(e.what());late=true;}
        }
        if(maria.running()){
            if(verified){
                try{saveCharacters(c);}catch(const exception& e){c.log(e.what());}
                try{getSQL(c,"SHUTDOWN");}catch(const exception& e){c.log(e.what());}
            }
            if(WaitForSingleObject(maria.handle,20000)!=WAIT_OBJECT_0)
                throw runtime_error("Database still running. Check local/database.log.");
        }
        if(late)throw runtime_error("Service shutdown timed out. Check local logs.");
    }
    void run(const fs::path& exe,const wstring& signals,bool smoke,const Benchmark* benchmark){
        const auto session=L"Local\\XIVOffline-"+wide(secret());
        env(L"XIV_OFFLINE_SESSION",session);
        env(L"XIV_OFFLINE_LAST_PROFILE",to_wstring(lastProfile(c.save/"party")));
        configureEnvironment(c);
        wake.event(session+L".wake");ready.event(session+L".ready");
        stop.event(session+L".stop");active.event(session+L".active");
        auto service=[&](string name){
            return spawn(c.bin/(name+".exe"),L"",c.bin,c.save/(name+".out"),c.save/(name+".err"));
        };
        c.status("Starting the Sapphire API",25);
        api=service("api");awaitPort(c,api,c.apiPort,"api");
        c.status("Signing in locally",30);
        auto post=[&](string method,const json& payload){
            auto response=request("http://127.0.0.1:"+to_string(c.apiPort)+"/sapphire-api/lobby/"+method,payload.dump());
            json result=json::parse(response,nullptr,false);
            if(!result.is_object())throw runtime_error("Invalid response from local API.");
            return result;
        };
        const string account=" FROM sapphire.accounts WHERE account_name='offline'";
        auto login=post(getSQL(c,"SELECT COUNT(*)"+account)=="0"?"createAccount":"login",
                        {{"username","offline"},{"pass",c.keys.at("account")}});
        string sid=login.value("sId","");
        if(sid.empty()||sid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=string::npos)
            throw runtime_error("Local sign-in failed.");
        string id=getSQL(c,"SELECT account_id"+account);
        if(id.empty()||id=="0")throw runtime_error("Missing offline account.");
        if(benchmark)benchmark->provision(c,sid,id);
        c.status("Starting the lobby",35);
        lobby=service("lobby");awaitPort(c,lobby,c.lobbyPort,"lobby");
        c.status("Loading XIVOffline",40);
        world=service("server");
        auto start=GetTickCount64();
        while(!ready.signaled(200)){
            check();
            if(GetTickCount64()-start>=120000)throw runtime_error("World startup timed out. Check local/server.out.");
        }
        c.status("Verifying local services",95);
        awaitPort(c,world,c.zonePort,"server");
        start=GetTickCount64();
        for(;;){
            check();
            try{
                json payload={{"sId",sid},{"secret",c.keys.at("secret")}};
                auto result=post("checkSession",payload).at("result");
                if(result!=id&&result.dump()!=id)throw runtime_error("Invalid local session.");
                if(post("getCharacterList",payload).at("result")!="success")throw runtime_error("Cannot list characters.");
                probe(c.zonePort,true);probe(c.lobbyPort,false);check();break;
            }catch(const exception&){
                if(GetTickCount64()-start>15000)throw;
                Sleep(300);
            }
        }
        refresh.event(signals+L"refresh",false);done.event(signals+L"done",false);error.event(signals+L"error",false);
        auto update=[&]{
            if(refresh.signaled()){
                try{saveCharacters(c);done.signal();}
                catch(const exception& e){c.log(e.what());error.signal();}
            }
        };
        if(smoke){
            refresh.signal();update();
            if(!done.signaled())throw runtime_error("Live refresh failed.");
            c.status("Verified local login, world, lobby and character refresh",100);return;
        }
        wstring args=L"DEV.TestSID="+wide(sid)+L" DEV.UseSqPack=1 DEV.DataPathType=1";
        for(int i=1;i<=8;++i)args+=L" DEV.LobbyHost0"+to_wstring(i)+L"=127.0.0.1 DEV.LobbyPort0"+to_wstring(i)+L"="+to_wstring(c.lobbyPort);
        args+=L" SYS.Region=3 language="+wide(c.settings.at("language"))+
            L" version=1.0.0.0 DEV.MaxEntitledExpansionID=1 DEV.GMServerHost=127.0.0.1";
        c.status("Opening the game",100);
        auto client=spawn(exe,args,c.game,{},{},false,!benchmark);
        if(benchmark){
            try{
                benchmark->observe(client,[&]{check();});
            }catch(...){
                // Only this disposable child belongs to the failed leg.
                if(client.running()&&WaitForSingleObject(client.handle,10000)==WAIT_TIMEOUT)client.stop();
                throw;
            }
        }
        string previous;
        while(WaitForSingleObject(client.handle,300)==WAIT_TIMEOUT){
            check();update();
            string state=active.signaled()?"active":"asleep";
            if(previous!=state){previous=state;c.status("Lobby ready. World "+state+".");}
        }
        c.status("Waiting for character save and logout");
        for(int i=0;i<50&&active.signaled();++i)Sleep(500);
        DWORD result=client.wait();
        if(result)throw runtime_error("Client exited with code "+to_string(result));
    }
};

static void play(Context& c,const fs::path& exe,const wstring& signals,bool smoke,bool refresh,
                 uint64_t id,int rank,const Benchmark* benchmark){
    auto credentials=c.save/"keys.json";
    if(!fs::exists(credentials)){
        if(fs::exists(c.save/"database"))throw runtime_error("Missing database credentials. Existing world preserved.");
        for(auto name:{"root","app","secret","account"})c.keys[name]=secret();
        write(credentials,c.keys.dump());
    }
    c.keys=json::parse(read(credentials),nullptr,false);
    for(auto name:{"root","app","secret","account"}){
        if(!c.keys.is_object()||!c.keys.contains(name)||!c.keys.at(name).is_string())
            throw runtime_error("Missing database credentials. Existing world preserved.");
        auto value=c.keys.at(name).get<string>();
        if(value.size()!=32||value.find_first_not_of("0123456789abcdefABCDEF")!=string::npos)
            throw runtime_error("Invalid database credentials. Existing world preserved.");
    }
    set<int> used;
    c.lobbyPort=freePort(54994,used);c.port=freePort(44990,used);
    c.apiPort=freePort(44991,used);c.zonePort=freePort(44992,used);
    writeConfig(c);
    Session services{c};
    try{
        startDatabase(c,services.maria,services.verified);
        if(id)setRank(c,id,rank);
        c.status("Reading characters",20);saveCharacters(c);
        if(!refresh)services.run(exe,signals,smoke,benchmark);
    }catch(...){
        services.close();
        // Keep the outcome, not gigabytes of copied navigation and credentials.
        // Leave the instance alone if shutdown itself failed.
        if(benchmark)benchmark->retire(c);
        throw;
    }
    services.close();
}
static int session(Context& c,const vector<wstring>& args){
    const bool benchmarking=!args.empty()&&(args[0]==L"--benchmark"||args[0]==L"--benchmark-suite");
    bool patch=args==vector<wstring>{L"-PatchClient"};
    bool nav=args==vector<wstring>{L"-BuildNavigation"};
    bool smoke=args==vector<wstring>{L"-Smoke"};
    bool refresh=args==vector<wstring>{L"-Refresh"};
    uint64_t id=0;int rank=0;
    if(args.size()==4&&args[0]==L"-GmCharacterId"&&args[2]==L"-GmAccess"&&
       (args[3]==L"Enable"||args[3]==L"Disable")&&args[1].find_first_not_of(L"0123456789")==wstring::npos){
        id=stoull(args[1]);rank=args[3]==L"Enable"?90:0;refresh=id>0;
    }
    if(!args.empty()&&!patch&&!nav&&!smoke&&!refresh&&!benchmarking)throw runtime_error("Invalid session options.");
    Handle guard{CreateMutexW(nullptr,FALSE,L"Local\\XIV_Offline_Session")};
    Handle maintenance{OpenMutexW(SYNCHRONIZE,FALSE,L"Local\\XIV_Offline_Maintenance")};
    if(!guard.value||maintenance.value)throw runtime_error("Wait for setup to complete.");
    Handle lock{CreateFileW((c.save/"lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,0,nullptr)};
    if(lock.value==INVALID_HANDLE_VALUE){c.log("Another session holds the installation lock.");return 1;}
    auto signals=L"Local\\XIVOffline."+to_wstring(GetCurrentProcessId())+L".";
    // Never inherit a test directive in an ordinary worker session.
    for(auto key:{L"XIV_OFFLINE_BENCHMARK",L"XIV_OFFLINE_BENCHMARK_DIR",L"XIV_OFFLINE_BENCHMARK_ID"})
        SetEnvironmentVariableW(key,nullptr);
    if(benchmarking){
        readSettings(c);
        runBenchmarks(c,args,[&](Context& isolated,const fs::path& exe,const Benchmark& leg){
            play(isolated,exe,signals,false,false,0,0,&leg);
        });
        return 0;
    }
    Handle operation;
    if(nav||patch)operation.event(signals+(nav?L"navigation":L"patch"));
    c.status("Checking game files",0);
    readSettings(c);
    int result=patchClient(c,patch);
    if(patch)return result;
    for(auto dir:{"log","navi","tmp","compiledscripts/cache"})fs::create_directories(c.bin/dir);
    fs::create_directories(c.save/"party");
    if(nav){buildNavigation(c);return 0;}
    fs::path exe;
    if(!refresh&&!smoke){
        exe=c.settings["clientexe"].empty()?c.game/(c.settings["dx"]=="11"?"ffxiv_dx11.exe":"ffxiv.exe"):
            fs::path(wide(c.settings["clientexe"]));
        if(!exe.is_absolute()||_wcsicmp(exe.extension().c_str(),L".exe")||!fs::is_regular_file(exe))
            throw runtime_error("Choose a valid client executable in Options.");
        if(!navigationReady(c))throw runtime_error("Choose Options > Build navigation before playing.");
    }
    play(c,exe,signals,smoke,refresh,id,rank,nullptr);
    c.status(refresh||smoke?"Offline.":"Offline. Ready to play.");
    return 0;
}

static void console(Context& c){
    SetConsoleTitleW(L"XIV Offline | Sapphire world console");
    SetConsoleOutputCP(CP_UTF8);
    cout<<"Sapphire world log. Close this window to stop watching."<<endl;
    uintmax_t pos=0;bool first=true;
    for(;;Sleep(500)){
        auto file=c.save/"server.out";
        error_code ec;
        auto length=fs::file_size(file,ec);
        if(ec)continue;
        if(first&&length>8192)pos=length-8192;
        first=false;
        if(length<pos)pos=0;
        ifstream stream(file,ios::binary);
        stream.seekg(pos);
        char bytes[4096];
        while(stream&&pos<length){
            stream.read(bytes,sizeof bytes);
            pos+=stream.gcount();
            cout.write(bytes,stream.gcount()).flush();
        }
    }
}
}
int wmain(int argc,wchar_t** argv){
    using namespace native;
    using namespace std;
    if(argc<2)return 2;
    wstring command=argv[1];
    Context c;
    try{
        WSADATA data{};
        if(WSAStartup(MAKEWORD(2,2),&data))throw runtime_error("Cannot initialize local networking.");
        if(command==L"owner"&&argc==3){cout<<listener(stoi(argv[2]))<<endl;return 0;}
        if(command==L"verify"&&argc==4){
            versionNumber(utf8(argv[3]));
            verifySetup(argv[2],"XIV_Offline_Setup_"+utf8(argv[3])+".exe",true);
            return 0;
        }
        if(command==L"backup"&&argc==4){maintenance(argv[2],false,utf8(argv[3]));return 0;}
        wchar_t module[32768]{};
        if(!GetModuleFileNameW(nullptr,module,32768))return 2;
        c.root=fs::path(module).parent_path().parent_path();
        if(command==L"handoff"&&argc==6)c.root=fs::path(argv[2]);
        c.save=c.root/"local";
        c.bin=c.root/(fs::exists(c.root/"build.cmd")&&fs::exists(c.save/"use-release-server")?
            "build/release-server/bin":"server/Sapphire/bin");
        c.db=c.root/"runtime/mariadb";
        fs::create_directories(c.save);
        if(command==L"console")console(c);
        if(command==L"--benchmark"||command==L"--benchmark-suite")
            return session(c,vector<wstring>(argv+1,argv+argc));
        if(command==L"session")return session(c,vector<wstring>(argv+2,argv+argc));
        if(command==L"handoff"&&argc==6)return finishUpdate(c,utf8(argv[3]),utf8(argv[4]),stoul(argv[5]));
        if(command==L"restore"&&argc==2){maintenance(c.root,true,{});return 0;}
        if(command==L"update"&&argc>=4&&wstring(argv[2])==L"-Action"){
            string version;DWORD launcher=0;
            for(int i=4;i+1<argc;i+=2){
                if(wstring(argv[i])==L"-Version")version=utf8(argv[i+1]);
                else if(wstring(argv[i])==L"-LauncherPid")launcher=stoul(argv[i+1]);
                else return 2;
            }
            return updates(c,utf8(argv[3]),version,launcher);
        }
        return 2;
    }catch(const exception& e){
        cerr<<e.what()<<endl;
        if(command.starts_with(L"--benchmark")){
            error_code ec;
            fs::create_directories(c.root/"benchmarks",ec);
            ofstream(c.root/"benchmarks"/("error-"+to_string(GetCurrentProcessId())+".txt"))<<e.what()<<endl;
        }
        else if(command==L"session")c.status(e.what());
        else if(command!=L"backup"&&!c.save.empty()){
            ofstream(c.save/"update-error.txt")<<e.what();
            if(command==L"handoff")
                MessageBoxW(nullptr,L"Update failed. See local/update-error.txt.",L"XIV Offline",MB_ICONERROR);
        }
        return 1;
    }
}
