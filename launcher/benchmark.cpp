#include "benchmark.h"
#include <wincrypt.h>
#include <algorithm>
#include <array>
#include <iostream>

namespace native {
namespace {
using namespace std;
constexpr array scenarios{"baseline","field","crowded-city","skirmish","party-battle","mass-combat",
                          "traversal","camera-orbit","transition"};

struct Options {
    vector<string> names, clients;
    fs::path rev;
    explicit Options(const vector<wstring>& args,const Context& source){
        if(args.size()<4||args[2]!=L"--client")
            throw runtime_error("Expected --benchmark NAME or --benchmark-suite renderer, then --client retail|xiv_rev|both [--xiv-rev PATH] [--reverse].");
        if(args[0]==L"--benchmark-suite"&&args[1]==L"renderer")names.assign(scenarios.begin(),scenarios.end());
        else if(args[0]==L"--benchmark"&&find(scenarios.begin(),scenarios.end(),utf8(args[1]))!=scenarios.end())
            names.push_back(utf8(args[1]));
        else throw runtime_error("Unknown benchmark scenario or suite.");
        if(args[3]==L"both")clients={"retail","xiv_rev"};
        else if(args[3]==L"retail"||args[3]==L"xiv_rev")clients={utf8(args[3])};
        else throw runtime_error("Expected retail, xiv_rev or both.");
        bool reverse=false;
        for(size_t i=4;i<args.size();++i){
            if(args[i]==L"--xiv-rev"&&i+1<args.size()&&rev.empty())rev=fs::absolute(args[++i]);
            else if(args[i]==L"--reverse"&&!reverse&&clients.size()==2)reverse=true;
            else throw runtime_error("Invalid benchmark option.");
        }
        if(reverse)swap(clients[0],clients[1]);
        if(find(clients.begin(),clients.end(),"xiv_rev")!=clients.end()){
            if(rev.empty())rev=wide(source.settings.at("clientexe"));
            if(!rev.is_absolute()||_wcsicmp(rev.filename().c_str(),L"xiv_rev.exe")||!fs::is_regular_file(rev))
                throw runtime_error("Specify --xiv-rev PATH to xiv_rev.exe or select it in Options.");
        }
        if(args[3]!=L"xiv_rev"&&!fs::is_regular_file(source.game/"ffxiv_dx11.exe"))
            throw runtime_error("Missing retail DX11 client.");
    }
};

// World and API also open paths relative to bin (notably ../../../local/party).
// Never point the suite at the installed config, script cache or save directory.
void stage(const fs::path& source,const fs::path& bin){
    for(auto folder:{"config","log","tmp","compiledscripts/cache"})fs::create_directories(bin/folder);
    for(auto file:{"server.exe","lobby.exe","api.exe","dbm.exe","libmariadb.dll","config/world.ini.default"})
        fs::copy_file(source/file,bin/file);
    for(auto& entry:fs::directory_iterator(source/"compiledscripts"))
        if(entry.path().extension()==L".dll")fs::copy_file(entry.path(),bin/"compiledscripts"/entry.path().filename());
    for(auto folder:{"sql","data","navi","web"})
        fs::copy(source/folder,bin/folder,fs::copy_options::recursive|fs::copy_options::skip_symlinks);
}

string characterInfo(){
    // Same 26-byte starter appearance as Sapphire's E2E BotFixtures, encoded as
    // lobby decimal strings. PlayerMinimal grants the ordinary Marauder kit.
    json look=json::array();
    for(int value:{1,0,1,50,1,1,1,1,0,0,0,1,1,1,1,1,1,1,0,0,0,0,0,0,0,0})look.push_back(to_string(value));
    string info=json{{"content",json::array({look,"1","1","1","1","3","1"})}}.dump();
    DWORD size=0;
    auto encode=[&](char* dst){return CryptBinaryToStringA(reinterpret_cast<const BYTE*>(info.data()),
        static_cast<DWORD>(info.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,dst,&size);};
    if(!encode(nullptr))throw runtime_error("Unable to size character info.");
    string encoded(size,'\0');
    if(!encode(encoded.data()))throw runtime_error("Unable to encode character info.");
    encoded.resize(size);
    return encoded;
}

json compare(const json& runs){
    json result={{"workload_differences",json::object()}};
    for(auto name:{"actors","moves","actions","impacts","attackers","heals","territory"}){
        auto& a=runs.at("retail").at("workload").at(name);
        auto& b=runs.at("xiv_rev").at("workload").at(name);
        if(a!=b)result["workload_differences"][name]={a,b};
    }
    result["equal_counters"]=result["workload_differences"].empty();
    for(auto metric:{"median_ms","p95_ms","max_ms","fps"})
        result["xiv_rev_minus_retail"][metric]=runs.at("xiv_rev").at(metric).get<double>()-runs.at("retail").at(metric).get<double>();
    return result;
}
}

void Benchmark::provision(Context& ctx,const std::string& session,const std::string& account) const {
    if(getSQL(ctx,"SELECT COUNT(*) FROM sapphire.charainfo")!="0")
        throw std::runtime_error("Expected an empty benchmark world.");
    json payload={{"sId",session},{"secret",ctx.keys.at("secret")},{"name","Benchmark Observer"},{"infoJson",characterInfo()}};
    auto reply=json::parse(request("http://127.0.0.1:"+std::to_string(ctx.apiPort)+"/sapphire-api/lobby/createCharacter",payload.dump()));
    if(reply.at("result")!=account)throw std::runtime_error("Benchmark character creation failed.");
    auto character=getSQL(ctx,"SELECT CharacterId FROM sapphire.charainfo WHERE AccountId="+account+" AND GMRank=0");
    if(character.empty()||character.find_first_not_of("0123456789")!=std::string::npos)
        throw std::runtime_error("Expected one ordinary test character.");
    const char* spawn=scenario=="baseline"?"TerritoryType=132,PosX=73.17382,PosY=-6.02972,PosZ=99.95702":
        scenario=="crowded-city"?"TerritoryType=132,PosX=12,PosY=3,PosZ=27":
        "TerritoryType=148,PosX=129.36,PosY=24.9463,PosZ=-304.994";
    getSQL(ctx,std::string("UPDATE sapphire.charainfo SET IsNewGame=0,OpeningSequence=2,TerritoryId=0,PosR=-0.295477,")+
        spawn+" WHERE CharacterId="+character+"; UPDATE sapphire.characlass SET Lvl=10,Exp=0 WHERE CharacterId="+character);
    env(L"XIV_OFFLINE_BENCHMARK",wide(scenario));
    env(L"XIV_OFFLINE_BENCHMARK_DIR",directory.wstring());
    env(L"XIV_OFFLINE_BENCHMARK_ID",wide(character));
}

void Benchmark::retire(const Context& ctx) const {
    const auto run=directory.parent_path().parent_path();
    const auto work=run/"runtime";
    if(run.parent_path()!=ctx.root/"benchmarks"||ctx.save!=work/"local"||ctx.bin!=work/"server/Sapphire/bin")
        throw std::runtime_error("Refusing to remove a non-benchmark installation.");
    fs::remove_all(work);
}

void runBenchmarks(const Context& source,const std::vector<std::wstring>& args,const PlayBenchmark& play){
    Options options(args,source);
    Context config=source;
    patchClient(config,false);
    if(!navigationReady(config))throw std::runtime_error("Build navigation before benchmarking.");
    auto root=config.root/"benchmarks"/secret().substr(0,12);
    if(!fs::create_directories(root))throw std::runtime_error("Cannot create a new benchmark directory.");
    std::cout<<"Benchmark results: "<<utf8(root.wstring())<<std::endl;
    auto work=root/"runtime";
    config.bin=work/"server/Sapphire/bin";
    config.save=work/"local";
    config.settings["opening"]="true";
    config.settings["towncount"]=config.settings["fieldcount"]="0";
    config.settings["language"]="1";
    json results={{"version",read(config.game/"ffxivgame.ver")},{"order",options.clients},
                  {"timing_scope","Observed Present intervals. Completion validates the workload only; "
                                  "background throttling and concurrent host activity are uncontrolled."}};
    auto report=root/"report.json";
    try{
        stage(source.bin,config.bin);
        for(auto& scenario:options.names){
            auto& runs=results["scenarios"][scenario]["clients"];
            for(auto& client:options.clients){
                Benchmark leg{scenario,client,root/scenario/client};
                if(!fs::create_directories(leg.directory)||fs::exists(config.save))
                    throw std::runtime_error("Unsafe benchmark directory reuse.");
                fs::create_directories(config.save/"party");
                for(auto key:{L"XIV_OFFLINE_BENCHMARK",L"XIV_OFFLINE_BENCHMARK_DIR",L"XIV_OFFLINE_BENCHMARK_ID"})
                    SetEnvironmentVariableW(key,nullptr);
                auto exe=client=="retail"?config.game/"ffxiv_dx11.exe":options.rev;
                results["current"]={scenario,client};
                write(report,results.dump(2));
                std::cout<<scenario<<" / "<<client<<std::endl;
                play(config,exe,leg);
                runs[client]=json::parse(read(leg.directory/"summary.json"));
                write(report,results.dump(2));
                // Only after the verified server database has shut down.
                fs::remove_all(config.save);
            }
            if(runs.size()==2)results["scenarios"][scenario]["comparison"]=compare(runs);
        }
        fs::remove_all(work);
        results.erase("current");
        results["complete"]=true;
        write(report,results.dump(2));
    }catch(const std::exception& e){
        results["complete"]=false;
        results["error"]=e.what();
        write(report,results.dump(2));
        throw;
    }
}
}
