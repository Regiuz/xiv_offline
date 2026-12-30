#include "native.h"
#include <iphlpapi.h>
#include <bcrypt.h>
#include <memory>
#include <algorithm>
#include <array>
#include <utility>
#include <ctime>

namespace native {
using namespace std;

bool wine(){ return GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version")!=nullptr; }
wstring wide(const string& s){
    if(s.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    if(!n)throw runtime_error("Invalid UTF-8 path.");
    wstring out(n,0);MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),out.data(),n);return out;
}
string utf8(const wstring& s){
    if(s.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    if(!n)throw runtime_error("Invalid Unicode path.");
    string out(n,0);WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);return out;
}
wstring quote(const wstring& value){
    wstring result=L"\"";size_t slashes=0;
    for(auto ch:value){
        if(ch==L'\\'){++slashes;continue;}
        result.append(ch==L'"'?slashes*2+1:slashes,L'\\');
        slashes=0;result+=ch;
    }
    return result.append(slashes*2,L'\\')+L'"';
}
string read(const fs::path& file){
    ifstream input(file,ios::binary);
    if(!input)throw runtime_error("Cannot read "+utf8(file.filename().wstring()));
    string data{istreambuf_iterator<char>(input),{}};
    if(input.bad())throw runtime_error("Read failed.");
    return data;
}
static string hexBytes(const unsigned char* bytes,size_t size){
    constexpr char digits[]="0123456789abcdef";
    string out;
    for(size_t i=0;i<size;++i){out+=digits[bytes[i]>>4];out+=digits[bytes[i]&15];}
    return out;
}
string secret(){
    unsigned char bytes[16];
    if(BCryptGenRandom(nullptr,bytes,sizeof bytes,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
        throw runtime_error("Cannot generate a session identifier.");
    return hexBytes(bytes,sizeof bytes);
}
void write(const fs::path& file,const string& data){
    auto temp=file;temp+=L"."+wide(secret())+L".tmp";
    ofstream output(temp,ios::binary);output.write(data.data(),data.size());output.close();
    if(output)for(int retry=0;retry<8;++retry){
        if(MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return;
        if(GetLastError()!=ERROR_SHARING_VIOLATION)break;
        Sleep(25);
    }
    error_code ec;fs::remove(temp,ec);
    throw runtime_error("Cannot write "+utf8(file.filename().wstring())+". Check permissions and disk space.");
}
string sha256(const fs::path& path){
    struct Hash {
        BCRYPT_ALG_HANDLE alg=nullptr;
        BCRYPT_HASH_HANDLE hash=nullptr;
        ~Hash(){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
    } h;
    ifstream file(path,ios::binary);
    if(!file || BCryptOpenAlgorithmProvider(&h.alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0 ||
       BCryptCreateHash(h.alg,&h.hash,nullptr,0,nullptr,0,0)<0)throw runtime_error("Could not start file verification.");
    vector<unsigned char> buffer(1024*1024);
    while(file){
        file.read(reinterpret_cast<char*>(buffer.data()),buffer.size());
        if(file.gcount()&&BCryptHashData(h.hash,buffer.data(),ULONG(file.gcount()),0)<0)throw runtime_error("File hash failed.");
    }
    unsigned char digest[32];
    if(!file.eof()||file.bad()||BCryptFinishHash(h.hash,digest,sizeof digest,0)<0)throw runtime_error("File verification failed.");
    return hexBytes(digest,sizeof digest);
}
void env(const wstring& key,const wstring& value){
    if(!SetEnvironmentVariableW(key.c_str(),value.empty()?nullptr:value.c_str()))throw runtime_error("Cannot configure worker environment.");
}
void Context::log(const string& message){
    SYSTEMTIME now{};GetLocalTime(&now);
    char stamp[32];snprintf(stamp,sizeof stamp,"%04u-%02u-%02uT%02u:%02u:%02u ",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond);
    ofstream(save/"session.log",ios::app)<<stamp<<message<<'\n';
}
void Context::status(const string& message,int percent){
    string line=message;
    for(char& c:line)if(c=='\r'||c=='\n')c=' ';
    log(line);
    try{write(save/"status.txt",line+"\n"+to_string(GetCurrentProcessId())+" "+to_string(percent));}
    catch(...){log("Unable to publish worker status.");}
}
void Process::endWindowStartup(){
    if(activationGuard&&!UnhookWindowsHookEx(activationGuard))
        throw runtime_error("Unable to release the startup activation guard.");
    activationGuard=nullptr;
    if(windowModule)FreeLibrary(exchange(windowModule,nullptr));
}
Process::~Process(){
    if(activationGuard)UnhookWindowsHookEx(activationGuard);
    if(windowModule)FreeLibrary(windowModule);
    if(handle)CloseHandle(handle);
}
Process::Process(Process&& p) noexcept{*this=std::move(p);}
Process& Process::operator=(Process&& p) noexcept{
    swap(handle,p.handle);swap(pid,p.pid);
    swap(windowModule,p.windowModule);swap(activationGuard,p.activationGuard);
    return *this;
}
bool Process::running() const{return handle&&WaitForSingleObject(handle,0)==WAIT_TIMEOUT;}
DWORD Process::wait(DWORD ms) const{
    DWORD result;
    if(!handle||WaitForSingleObject(handle,ms)!=WAIT_OBJECT_0||!GetExitCodeProcess(handle,&result))
        throw runtime_error("Timed out waiting for a local process.");
    return result;
}
void Process::stop(){if(running()){TerminateProcess(handle,1);wait(10000);}}
Process spawn(const fs::path& exe,const wstring& args,const fs::path& cwd,const fs::path& out,const fs::path& err,
              bool hidden,bool activate){
    STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
    struct Handles {
        HANDLE in{},out{},err{};
        ~Handles(){for(auto h:{in,out,err})if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    } log;
    const bool redirect=!out.empty()||!err.empty();
    if(redirect){
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        auto open=[&](const fs::path& p,bool input=false){
            HANDLE file=CreateFileW(p.empty()?L"NUL":p.c_str(),input?GENERIC_READ:GENERIC_WRITE,
                FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,&sa,p.empty()?OPEN_EXISTING:CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE)throw runtime_error("Unable to open local process log.");
            return file;
        };
        si.dwFlags|=STARTF_USESTDHANDLES;
        si.hStdInput=log.in=open({},true);si.hStdOutput=log.out=open(out);si.hStdError=log.err=open(err);
    }
    if(hidden||!activate){si.dwFlags|=STARTF_USESHOWWINDOW;si.wShowWindow=hidden?SW_HIDE:SW_SHOWNOACTIVATE;}
    wstring cmd=quote(exe.wstring())+L" "+args;
    // xiv_rev is a console-subsystem program. Its game window is visible,
    // but creating a second console for it would activate a terminal.
    Process p;
    DWORD flags=hidden||!activate?CREATE_NO_WINDOW:0;
    HOOKPROC veto=nullptr;
    if(!activate&&!hidden&&!_wcsicmp(exe.filename().c_str(),L"ffxiv_dx11.exe")){
        // DX11 DCC80 -> 1A7F0 explicitly activates the window during startup,
        // ignoring STARTUPINFO. Limit the CBT veto to our new UI thread.
        wchar_t self[32768]{};
        if(!GetModuleFileNameW(nullptr,self,32768))throw runtime_error("Cannot locate benchmark worker.");
        const auto library=fs::path(self).parent_path()/L"XIV_benchmark_window.dll";
        p.windowModule=LoadLibraryW(library.c_str());
        if(!p.windowModule)throw runtime_error("Missing benchmark window helper.");
        veto=reinterpret_cast<HOOKPROC>(GetProcAddress(p.windowModule,"BenchmarkActivation"));
        if(!veto)throw runtime_error("Invalid benchmark window helper.");
        // Suppress the initial show request while User32 creates its queue.
        // DX11 subsequently shows the window after applying its layout.
        si.wShowWindow=SW_HIDE;
    }
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,redirect,flags,nullptr,cwd.c_str(),&si,&pi))
        throw runtime_error("Cannot launch "+utf8(exe.filename().wstring())+" ("+to_string(GetLastError())+").");
    p.handle=pi.hProcess;p.pid=pi.dwProcessId;
    if(veto){
        // A suspended process has no GUI thread yet. Bind only once User32
        // has initialized the new thread, before title processing begins.
        GUITHREADINFO info{sizeof(info)};
        auto deadline=GetTickCount64()+10000;
        while(pi.dwThreadId&&GetTickCount64()<deadline){
            if(GetGUIThreadInfo(pi.dwThreadId,&info)){
                p.activationGuard=SetWindowsHookExW(WH_CBT,veto,p.windowModule,pi.dwThreadId);
                break;
            }
            if(WaitForSingleObject(pi.hProcess,1)!=WAIT_TIMEOUT)break;
        }
        if(!p.activationGuard){
            const auto code=GetLastError();
            CloseHandle(pi.hThread);
            p.stop();
            throw runtime_error("Cannot prevent retail activation ("+to_string(code)+"). Benchmark stopped.");
        }
    }
    CloseHandle(pi.hThread);
    return p;
}
// Keep PID verification when the platform exposes TCP ownership. Some Wine
// versions return an empty table or zero PIDs. Never accept a conflicting PID.
DWORD listener(int port){
    ULONG size=0;
    GetExtendedTcpTable(nullptr,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0);
    if(!size)return 0;
    vector<BYTE> storage(size);
    if(GetExtendedTcpTable(storage.data(),&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0))return 0;
    auto table=reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(storage.data());
    for(DWORD i=0;i<table->dwNumEntries;++i){
        auto& row=table->table[i];
        if(row.dwLocalAddr==htonl(INADDR_LOOPBACK)&&ntohs(u_short(row.dwLocalPort))==port)return row.dwOwningPid;
    }
    return 0;
}
void awaitPort(Context& c,const Process& process,int port,const string& name){
    c.log("Waiting for "+name+" on 127.0.0.1:"+to_string(port));
    const auto start=GetTickCount64();
    while(GetTickCount64()-start<60000){
        if(!process.running())throw runtime_error(name+" stopped. Check local/"+name+".err.");
        auto pid=listener(port);
        if(pid&&pid!=process.pid)throw runtime_error("Another process owns the "+name+" port.");
        if(pid==process.pid)return;
        if(wine()){
            SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
            sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);addr.sin_port=htons(u_short(port));
            bool connected=connect(s,reinterpret_cast<sockaddr*>(&addr),sizeof addr)==0;
            closesocket(s);
            if(connected&&process.running())return;
        }
        Sleep(150);
    }
    throw runtime_error(name+" did not start listening within 60 seconds.");
}
}
