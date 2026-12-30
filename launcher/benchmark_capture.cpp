#include "benchmark.h"
#include "benchmark_window.h"
#include <evntrace.h>
#include <evntcons.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iomanip>
#include <thread>

namespace native {
namespace {
using namespace std;
// Microsoft-Windows-DXGI {CA11C036-0102-4A2D-A6AD-F03CFED5D3C9}.
constexpr GUID dxgi{0xca11c036,0x0102,0x4a2d,{0xa6,0xad,0xf0,0x3c,0xfe,0xd5,0xd3,0xc9}};
long long now(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart;}

// Real-time session: never save events from unrelated desktop applications.
// Consumer-owned timestamps are read only after the final ETW buffers drain.
struct Presents {
    struct Settings { EVENT_TRACE_PROPERTIES p{}; wchar_t name[128]{}; } settings;
    struct Frame { long long time; uint64_t chain; DWORD tid; };
    vector<Frame> frames;
    DWORD pid;
    wstring name=L"XIVOffline-"+wide(secret());
    TRACEHANDLE session{},trace=INVALID_PROCESSTRACE_HANDLE;
    ULONG result=ERROR_SUCCESS;
    thread reader;
    bool active=false,overflow=false;
    std::atomic<long long> finishAt{0};
    HANDLE covered=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    static void WINAPI receive(EVENT_RECORD* event){
        auto& self=*static_cast<Presents*>(event->UserContext);
        auto& h=event->EventHeader;
        // Microsoft-Windows-DXGI task 9, Present_Start v0 on Windows x64.
        if(h.ProcessId!=self.pid||h.EventDescriptor.Id!=42||h.ProviderId!=dxgi||
           h.EventDescriptor.Version!=0||event->UserDataLength<12)return;
        uint64_t chain;DWORD flags;
        memcpy(&chain,event->UserData,sizeof(chain));
        memcpy(&flags,static_cast<const char*>(event->UserData)+8,sizeof(flags));
        if(flags&1)return; // DXGI_PRESENT_TEST is not a displayed frame.
        if(self.frames.size()==self.frames.capacity()){self.overflow=true;return;}
        self.frames.push_back({h.TimeStamp.QuadPart,chain,h.ThreadId});
        const auto boundary=self.finishAt.load(std::memory_order_relaxed);
        if(boundary&&h.TimeStamp.QuadPart>=boundary)SetEvent(self.covered);
    }
    explicit Presents(DWORD id):pid(id){}
    void start(){
        if(!covered)throw runtime_error("Cannot initialize the Present coverage event.");
        frames.reserve(100000);
        auto& p=settings.p;
        p.Wnode.BufferSize=sizeof(settings);p.Wnode.ClientContext=1;p.Wnode.Flags=WNODE_FLAG_TRACED_GUID;
        p.LogFileMode=EVENT_TRACE_REAL_TIME_MODE;p.FlushTimer=1;p.LoggerNameOffset=offsetof(Settings,name);
        auto code=StartTraceW(&session,name.c_str(),&p);
        if(code!=ERROR_SUCCESS)throw runtime_error("Cannot start DXGI ETW session ("+to_string(code)+"). Check Performance Log Users permission.");
        active=true;
        code=EnableTraceEx2(session,&dxgi,EVENT_CONTROL_CODE_ENABLE_PROVIDER,TRACE_LEVEL_VERBOSE,2,0,0,nullptr);
        if(code!=ERROR_SUCCESS)throw runtime_error("Cannot enable DXGI tracing: "+to_string(code));
        EVENT_TRACE_LOGFILEW input{};
        input.LoggerName=name.data();input.Context=this;input.EventRecordCallback=receive;
        input.ProcessTraceMode=PROCESS_TRACE_MODE_REAL_TIME|PROCESS_TRACE_MODE_EVENT_RECORD|PROCESS_TRACE_MODE_RAW_TIMESTAMP;
        trace=OpenTraceW(&input);
        if(trace==INVALID_PROCESSTRACE_HANDLE)throw runtime_error("Cannot read live DXGI events.");
        reader=thread([this]{result=ProcessTrace(&trace,1,nullptr,nullptr);});
    }
    ULONG stop(){
        if(!active)return ERROR_SUCCESS;
        auto status=ControlTraceW(session,nullptr,&settings.p,EVENT_TRACE_CONTROL_STOP);
        if(status!=ERROR_SUCCESS&&trace!=INVALID_PROCESSTRACE_HANDLE)CloseTrace(trace);
        if(reader.joinable())reader.join();
        if(status==ERROR_SUCCESS&&trace!=INVALID_PROCESSTRACE_HANDLE)CloseTrace(trace);
        active=false;
        return status;
    }
    ~Presents(){stop();if(covered)CloseHandle(covered);}
    void saveRaw(const fs::path& path,long long begin,long long end) const {
        LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
        ostringstream out;
        out<<"frequency,begin,end,present,thread,chain_index\n";
        map<uint64_t,size_t> chains;
        for(auto f:frames){
            auto chain=chains.try_emplace(f.chain,chains.size()).first->second;
            out<<hz.QuadPart<<','<<begin<<','<<end<<','<<f.time<<','<<f.tid<<','<<chain<<'\n';
        }
        write(path/"presents.csv",out.str());
    }
    json finish(long long begin,long long end,const fs::path& path,bool transition){
        // A world can keep ticking after a client returns to its title screen.
        // Only a verified territory change may replace the scene's swap chain.
        finishAt.store(end,std::memory_order_relaxed);
        WaitForSingleObject(covered,5000);
        const auto status=stop();
        saveRaw(path,begin,end);
        if(status!=ERROR_SUCCESS||result!=ERROR_SUCCESS||settings.p.EventsLost||settings.p.RealTimeBuffersLost||overflow)
            throw runtime_error("Incomplete DXGI trace, benchmark invalid.");
        LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
        const double ms=1000.0/hz.QuadPart;
        vector<double> intervals;
        ostringstream csv;csv<<"ordinal,elapsed_ms,interval_ms,present_thread\n"<<fixed<<setprecision(6);
        long long previous=0;
        uint64_t chain=0;
        unsigned replacements=0;
        bool after=false;
        for(auto f:frames){
            if(f.time<begin){chain=f.chain;previous=f.time;continue;}
            if(!chain)throw runtime_error("The gameplay swap chain was not ready.");
            if(f.chain!=chain){
                if(!transition||f.time>end)throw runtime_error("Unexpected gameplay swap chain replacement.");
                // Keep the entire loading gap in the frame distribution.
                chain=f.chain;
                ++replacements;
            }
            // Include both intervals that straddle the timing boundaries. In
            // particular, don't discard a long stall just before completion.
            if(f.time<=previous)throw runtime_error("Ambiguous Present stream.");
            const double dt=(f.time-previous)*ms;
            csv<<intervals.size()<<','<<(f.time-begin)*ms<<','<<dt<<','<<f.tid<<'\n';
            intervals.push_back(dt);
            previous=f.time;
            if(f.time>end){after=true;break;}
        }
        if(intervals.size()<2)throw runtime_error("No in-window DXGI Presents for game PID.");
        write(path/"frames.csv",csv.str());
        if(!after)throw runtime_error("The client stopped presenting before the server workload finished.");
        const auto n=intervals.size();
        double total=0;
        for(auto d:intervals)total+=d;
        sort(intervals.begin(),intervals.end());
        json summary={{"frames",n},{"window_ms",(end-begin)*ms},{"present_span_ms",total},{"swap_chain_changes",replacements},
            {"fps",1000.0*n/total},{"median_ms",(intervals[(n-1)/2]+intervals[n/2])*.5},
            {"p95_ms",intervals[(n*95-1)/100]},{"max_ms",intervals.back()}};
        for(int rate:{30,45,60})summary["missed_"+to_string(rate)]=intervals.end()-upper_bound(intervals.begin(),intervals.end(),1000.0/rate);
        return summary;
    }
};

// Independent OS engine counter. A missing driver counter is not 0% load.
struct Utilization {
    PDH_HQUERY query{};
    PDH_HCOUNTER counter{};
    vector<BYTE> storage;
    wstring prefix;
    json samples=json::array();
    explicit Utilization(DWORD pid):prefix(L"pid_"+to_wstring(pid)+L"_"){
        if(PdhOpenQueryW(nullptr,0,&query)==ERROR_SUCCESS&&
           PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&counter)==ERROR_SUCCESS)
            PdhCollectQueryData(query);
    }
    ~Utilization(){if(query)PdhCloseQuery(query);}
    void sample(unsigned elapsed){
        if(!counter||PdhCollectQueryData(query)!=ERROR_SUCCESS)return;
        DWORD bytes=0,count=0;
        if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&bytes,&count,nullptr)!=PDH_MORE_DATA)return;
        storage.resize(bytes);
        auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(storage.data());
        if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&bytes,&count,items)!=ERROR_SUCCESS)return;
        json engines;
        for(DWORD i=0;i<count;++i){
            wstring_view name=items[i].szName;
            auto value=items[i].FmtValue;
            if(name.starts_with(prefix)&&name.ends_with(L"_engtype_3D")&&
               (value.CStatus==PDH_CSTATUS_VALID_DATA||value.CStatus==PDH_CSTATUS_NEW_DATA))
                engines[utf8(items[i].szName)]=value.doubleValue;
        }
        if(!engines.empty())samples.push_back({{"elapsed_ms",elapsed},{"utilization_percent",engines}});
    }
};

// The server atomically replaces the status file. ifstream on MSVC would
// deny FILE_SHARE_DELETE, intermittently losing the publication at the rename.
json worldStatus(const fs::path& path){
    struct File {
        HANDLE handle;
        ~File(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
    } file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                       nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if(file.handle==INVALID_HANDLE_VALUE){
        if(GetLastError()==ERROR_FILE_NOT_FOUND)return {};
        throw runtime_error("Cannot open world benchmark status.");
    }
    const auto size=GetFileSize(file.handle,nullptr);
    if(size==INVALID_FILE_SIZE)throw runtime_error("Cannot size world benchmark status.");
    string bytes(size,'\0');
    DWORD n=0;
    if(!ReadFile(file.handle,bytes.data(),size,&n,nullptr)||n!=size)
        throw runtime_error("Cannot read world benchmark status.");
    return json::parse(bytes);
}
double cpuSeconds(const Process& client){
    FILETIME creation,exit,kernel,user;
    if(!GetProcessTimes(client.handle,&creation,&exit,&kernel,&user))throw runtime_error("Cannot read client CPU time.");
    auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
    return (ticks(kernel)+ticks(user))*1e-7;
}
}

static void measure(const Benchmark& leg,BenchmarkWindow& window,const Process& process,
                    const std::function<json()>& current){
    const auto& [scenario,client,directory]=leg;
    Presents presents(process.pid);
    presents.start();
    // Keep login and settling outside the sample. A covered window is fine;
    // a minimized client may stop presenting entirely.
    auto readySince=GetTickCount64();
    const auto deadline=readySince+60000;
    while(GetTickCount64()-readySince<8000){
        if(current().at("phase")!="ready")throw std::runtime_error("World left readiness during warmup.");
        if(GetTickCount64()>=deadline)throw std::runtime_error("Client was not ready during warmup.");
        if(!window.ready())readySince=GetTickCount64();
        Sleep(100);
    }
    Utilization gpu(process.pid);
    const double initial=cpuSeconds(process);
    const auto start=GetTickCount64();
    const auto begin=now();
    write(directory/"start.signal",scenario);
    unsigned nextSample=1000;
    json state;
    json timeline=json::array();
    try{
        for(;;){
            state=current();
            const auto elapsed=static_cast<unsigned>(GetTickCount64()-start);
            if(state.at("phase")=="complete")break;
            if(elapsed>60000)throw std::runtime_error("World workload did not complete.");
            window.drive(scenario,elapsed);
            if(!window.failure().empty())throw std::runtime_error(window.failure());
            if(elapsed>=nextSample){
                gpu.sample(elapsed);
                timeline.push_back({{"elapsed_ms",elapsed},{"world",state}});
                nextSample+=1000;
            }
            Sleep(50);
        }
    }catch(...){
        const auto end=now();
        window.release();
        presents.stop();
        presents.saveRaw(directory,begin,end);
        throw;
    }
    const auto end=now();
    const double cpu=cpuSeconds(process)-initial;
    window.release();
    auto summary=presents.finish(begin,end,directory,scenario=="transition"&&state.at("territory")==132);
    summary["client"]=client;
    summary["workload"]=state;
    summary["timeline"]=std::move(timeline);
    summary["client_cpu_seconds"]=cpu;
    summary["client_cpu_cores"]=cpu*1000.0/summary.at("window_ms").get<double>();
    summary["gpu_3d"]=std::move(gpu.samples);
    write(directory/"summary.json",summary.dump(2));
}

void Benchmark::observe(Process& process,const std::function<void()>& check) const {
    BenchmarkWindow window(process.pid,client=="retail");
    const auto status=directory/"benchmark.json";
    const auto progress=directory/"progress.json";
    auto current=[&](){
        check();
        if(!process.running())throw std::runtime_error("Game exited before benchmark completion.");
        auto state=worldStatus(status);
        if(state.is_null())state=worldStatus(progress);
        if(state.is_null())return state;
        if(state.at("scenario")!=scenario)throw std::runtime_error("Different world scenario.");
        if(state.at("phase")=="failed")throw std::runtime_error(state.at("error").get<std::string>());
        return state;
    };
    try{
        window.enter([&]{process.endWindowStartup();},[&]{
            auto state=current();
            return !state.is_null()&&state.at("phase")=="ready";
        });
        measure(*this,window,process,current);
    }catch(...){
        window.close();
        throw;
    }
    window.close();
    if(!window.failure().empty())throw std::runtime_error(window.failure());
}
}
