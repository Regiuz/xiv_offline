#include "native.h"
#include <cctype>
#include <algorithm>
namespace native {
namespace {
const std::vector<std::string> visitorFlags{"greetings","visitorquests","visitorduties","visitorcombat","visitorpairs","visitorfates","visitorgrowth"};
const std::vector<std::pair<std::string,int>> ruleLimits{
    {"questxp",2000},{"killxp",2000},{"mapxp",2000},{"logxp",2000},{"craftxp",2000},{"gatherxp",2000},
    {"questgil",2000},{"killgil",9999},{"lootrolls",10},{"fatexp",2000},{"fategil",2000},{"fateseals",2000},
    {"levexp",2000},{"levegil",2000},{"towncount",7},{"fieldcount",7}};
std::string replaceAll(std::string s,const std::string& from,const std::string& to){
    for(size_t p=0;(p=s.find(from,p))!=std::string::npos;p+=to.size())s.replace(p,from.size(),to);
    return s;
}
}
void readSettings(Context& c){
    auto& s=c.settings;
    s={{"client","F:\\client3.3"},{"clientexe",""},{"dx","11"},{"xp","100"},{"language","1"},
       {"opening","true"},{"population","5"},{"greetseconds","90"}};
    for(const auto& k:visitorFlags)s[k]="true";
    s["greetings"]="false";
    auto file=c.save/"settings.txt";
    if(fs::exists(file)){
        std::istringstream in(read(file));
        std::string line;
        while(std::getline(in,line)){
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            auto eq=line.find('=');
            auto k=eq==std::string::npos?line:line.substr(0,eq);
            auto v=eq==std::string::npos?std::string():line.substr(eq+1);
            if(s.contains(k)||std::any_of(ruleLimits.begin(),ruleLimits.end(),[&](const auto& entry){return entry.first==k;}))s[k]=v;
        }
    }
    if((s["dx"]!="9"&&s["dx"]!="11")||s["language"].size()!=1||s["language"][0]<'0'||s["language"][0]>'3'||
       (s["opening"]!="true"&&s["opening"]!="false"))throw std::runtime_error("Invalid launcher settings");
    for(const auto& k:visitorFlags)
        if(s[k]!="true"&&s[k]!="false")throw std::runtime_error("Invalid visitor setting "+k);
    const auto& g=s["greetseconds"];
    if(g!="30"&&g!="90"&&g!="180"&&g!="300")throw std::runtime_error("Invalid greeting interval");
    auto absent=[&](const std::string& k){return !s.contains(k);};
    for(const std::string k:{"towncount","fieldcount"})if(absent(k))s[k]=s["population"];
    if(absent("questxp"))s["questxp"]=s["xp"];
    if(absent("questgil"))s["questgil"]="100";
    if(absent("levexp"))s["levexp"]=s["questxp"];
    if(absent("levegil"))s["levegil"]=s["questgil"];
    for(const auto& [k,lim]:ruleLimits){
        if(absent(k)){
            if(k=="questxp"||k=="killxp"||k=="mapxp"||k=="logxp")s[k]=s["xp"];
            else if(k=="killgil")s[k]="0";
            else if(k=="lootrolls")s[k]="1";
            else s[k]="100";
        }
        const auto& v=s[k];
        bool digits=!v.empty()&&v.size()<=4;
        for(const char ch:v)digits=digits&&ch>='0'&&ch<='9';
        if(!digits||std::stoi(v)>lim)throw std::runtime_error("Invalid rule "+k);
    }
    c.game=fs::absolute(fs::path(wide(s["client"])))/"game";
}
void writeConfig(Context& c){
    auto& s=c.settings;
    std::string sqpack=utf8((c.game/"sqpack").generic_wstring());
    if(sqpack.find_first_of(";\r\n")!=std::string::npos)throw std::runtime_error("Unsupported client path");
    std::string app=c.keys.at("app").get<std::string>(), secret=c.keys.at("secret").get<std::string>();
    std::string port=std::to_string(c.port), api=std::to_string(c.apiPort),
                lobby=std::to_string(c.lobbyPort), zone=std::to_string(c.zonePort);
    write(c.bin/"config"/"global.ini",
        "[Database]\nHost = 127.0.0.1\nPort = "+port+"\nDatabase = sapphire\nUsername = xiv\nPassword = "+app+
        "\nSyncThreads = 2\nAsyncThreads = 2\n[General]\nServerSecret = "+secret+"\nDataPath = "+sqpack+
        "\nWorldID = 67\nDefaultGMRank = 0\nLogLevel = 2\nLogFilter = 0\n[Network]\nZoneHost = 127.0.0.1\nZonePort = "+zone+
        "\nLobbyHost = 127.0.0.1\nLobbyPort = "+lobby+"\nRestHost = 127.0.0.1\nRestPort = "+api+"\n");
    write(c.bin/"config"/"api.ini","[Network]\nListenIp = 127.0.0.1\nListenPort = "+api+"\n");
    write(c.bin/"config"/"lobby.ini",
        "[Lobby]\nWorldName = XIVHWOffline\nAllowNoSessionConnect = false\n[Network]\nListenIp = 127.0.0.1\nListenPort = "+lobby+"\n");
    std::string ini=read(c.bin/"config"/"world.ini.default");
    ini=replaceAll(std::move(ini),"0.0.0.0","127.0.0.1");
    ini=replaceAll(std::move(ini),"54992",zone);
    ini=replaceAll(std::move(ini),"SkipOpening = true","SkipOpening = "+s["opening"]);
    ini=replaceAll(std::move(ini),"HotSwap = true","HotSwap = false");
    std::string out;
    for(size_t i=0;i<ini.size();){
        size_t e=ini.find('\n',i), end=e==std::string::npos?ini.size():e+1;
        std::string raw=ini.substr(i,end-i);
        if(raw.rfind("MotD = ",0)==0){
            if(raw.size()>=2&&raw[raw.size()-2]=='\r')out+="WorldName = XIVHWOffline\r\nMotD = Welcome to XIVHW Offline.\r\n";
            else if(!raw.empty()&&raw.back()=='\n')out+="WorldName = XIVHWOffline\nMotD = Welcome to XIVHW Offline.\n";
            else out+="WorldName = XIVHWOffline\nMotD = Welcome to XIVHW Offline.";
        }else out+=raw;
        i=end;
    }
    write(c.bin/"config"/"world.ini",out);
}
void configureEnvironment(Context& c){
    auto& s=c.settings;
    env(wide("XIV_OFFLINE_PALACE_DIR"),(c.save/"palace").wstring());
    auto exportVar=[&](const std::string& k){
        std::string name="XIV_OFFLINE_"+k;
        for(auto& ch:name)ch=static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        env(wide(name),wide(s[k]));
    };
    for(const auto& [k,lim]:ruleLimits)exportVar(k);
    for(const auto& k:visitorFlags)exportVar(k);
    env(L"XIV_OFFLINE_GREETSECONDS",wide(s["greetseconds"]));
}
}
