#include "native.h"
#include <winhttp.h>
#pragma comment(lib,"winhttp.lib")
namespace native { namespace {
constexpr uint64_t kMaxRequest=2ull<<20;
struct Internet{HINTERNET h{};~Internet(){if(h)WinHttpCloseHandle(h);}};
struct FileHandle{HANDLE h=INVALID_HANDLE_VALUE;~FileHandle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
struct Temp{fs::path p;bool keep=false;~Temp(){if(!keep)DeleteFileW(p.c_str());}};
[[noreturn]] void fail(const char* s){throw std::runtime_error(std::string(s)+" failed ("+std::to_string(GetLastError())+")");}
struct Url{std::wstring host,path;INTERNET_PORT port{};bool loopback=false,https=false,http=false;};
Url parse(const std::string& u){
    std::wstring w=wide(u);URL_COMPONENTS c{};c.dwStructSize=sizeof(c);
    c.dwSchemeLength=c.dwHostNameLength=c.dwUrlPathLength=c.dwExtraInfoLength=(DWORD)-1;
    if(!WinHttpCrackUrl(w.c_str(),(DWORD)w.size(),0,&c))fail("parse url");
    Url r;r.https=c.nScheme==INTERNET_SCHEME_HTTPS;r.http=c.nScheme==INTERNET_SCHEME_HTTP;
    r.host.assign(c.lpszHostName?c.lpszHostName:L"",c.dwHostNameLength);
    r.path.assign(c.lpszUrlPath?c.lpszUrlPath:L"",c.dwUrlPathLength);
    if(r.path.empty())r.path=L"/";
    if(c.lpszExtraInfo&&c.dwExtraInfoLength)r.path.append(c.lpszExtraInfo,c.dwExtraInfoLength);
    r.port=c.nPort?c.nPort:(INTERNET_PORT)(r.https?INTERNET_DEFAULT_HTTPS_PORT:INTERNET_DEFAULT_HTTP_PORT);
    r.loopback=r.host==L"127.0.0.1";return r;
}
template<class Sink> void stream(const std::string& u,const std::string& body,uint64_t limit,HANDLE cancel,DWORD* status,Sink&& sink,const std::wstring& range={},const std::wstring& expected={}){
    Url r=parse(u);
    if(!r.https&&!r.http)throw std::runtime_error("Unsupported URL scheme");
    if(!r.loopback&&!r.https&&(range.empty()||r.host!=L"patch-dl.ffxiv.com"))throw std::runtime_error("HTTPS required");
    if(!body.empty()&&!(r.loopback&&r.http))throw std::runtime_error("POST body requires http://127.0.0.1");
    if(body.size()>kMaxRequest)throw std::runtime_error("Request body too large");
    Internet session{WinHttpOpen(L"XIVHW Offline",r.loopback?WINHTTP_ACCESS_TYPE_NO_PROXY:WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,nullptr,nullptr,0)};
    if(!session.h)fail("open");
    if(!WinHttpSetTimeouts(session.h,10000,10000,30000,30000))fail("timeouts");
    Internet conn{WinHttpConnect(session.h,r.host.c_str(),r.port,0)};if(!conn.h)fail("connect");
    Internet req{WinHttpOpenRequest(conn.h,body.empty()?L"GET":L"POST",r.path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,r.https?WINHTTP_FLAG_SECURE:0)};
    if(!req.h)fail("open request");
    DWORD policy=(r.loopback||!range.empty())?WINHTTP_OPTION_REDIRECT_POLICY_NEVER:WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if(!WinHttpSetOption(req.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy))){
        DWORD flags=WINHTTP_DISABLE_REDIRECTS;
        if(policy!=WINHTTP_OPTION_REDIRECT_POLICY_NEVER||
           !WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags)))fail("redirect policy");
    }
    const wchar_t* hdr=body.empty()?L"User-Agent: XIVHW-Offline-Launcher\r\n":L"User-Agent: XIVHW-Offline-Launcher\r\nContent-Type: application/json\r\n";
    if(!WinHttpAddRequestHeaders(req.h,hdr,(DWORD)-1,WINHTTP_ADDREQ_FLAG_ADD|WINHTTP_ADDREQ_FLAG_REPLACE))fail("headers");
    if(cancel&&WaitForSingleObject(cancel,0)==WAIT_OBJECT_0)throw std::runtime_error("Cancelled");
    if(!range.empty()&&!WinHttpAddRequestHeaders(req.h,range.c_str(),(DWORD)-1,WINHTTP_ADDREQ_FLAG_ADD))fail("range");
    DWORD blen=(DWORD)body.size();
    if(!WinHttpSendRequest(req.h,nullptr,0,body.empty()?WINHTTP_NO_REQUEST_DATA:(LPVOID)body.data(),blen,blen,0))fail("send");
    if(!WinHttpReceiveResponse(req.h,nullptr))fail("receive");
    if(status){DWORD sz=sizeof(*status);if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,status,&sz,nullptr))fail("status");}
    if(!range.empty()){
        wchar_t value[128]{};
        DWORD bytes=sizeof(value),length=0,n=sizeof(length);
        if(!status||*status!=206||
           !WinHttpQueryHeaders(req.h,WINHTTP_QUERY_CONTENT_RANGE,nullptr,value,&bytes,nullptr)||value!=expected||
           !WinHttpQueryHeaders(req.h,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&length,&n,nullptr)||length!=limit)
            throw std::runtime_error("Unexpected client patch range.");
    }else if(!status){
        DWORD code=0,n=sizeof(code);
        if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr)||code!=200)
            throw std::runtime_error("Local API request failed.");
    }
    uint64_t total=0;char buf[32768];
    for(;;){
        if(cancel&&WaitForSingleObject(cancel,0)==WAIT_OBJECT_0)throw std::runtime_error("Cancelled");
        DWORD avail=0;if(!WinHttpQueryDataAvailable(req.h,&avail))fail("available");
        if(!avail)break;
        while(avail){
            DWORD want=avail<sizeof(buf)?avail:(DWORD)sizeof(buf),got=0;
            if(!WinHttpReadData(req.h,buf,want,&got))fail("read");
            if(!got)throw std::runtime_error("Truncated HTTP response.");
            if(got>limit||total>limit-got)throw std::runtime_error("Response too large");
            sink(buf,got);total+=got;avail-=got;
        }
    }
}
} // namespace
void download(const std::string& url,const fs::path& file,uint64_t limit,HANDLE cancel){
    fs::path tmp=file;tmp+=L".tmp";Temp guard{tmp};
    {
        FileHandle f{CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr)};
        if(f.h==INVALID_HANDLE_VALUE)fail("create temp");
        DWORD status=0;
        stream(url,{},limit,cancel,&status,[&](const char* p,size_t n){
            DWORD wrote=0;
            if(!WriteFile(f.h,p,(DWORD)n,&wrote,nullptr)||wrote!=n)fail("write");
        });
        if(status<200||status>299)throw std::runtime_error("Download HTTP "+std::to_string(status));
        if(!FlushFileBuffers(f.h))fail("flush");
    }
    if(!MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))fail("replace");
    guard.keep=true;
}
std::string request(const std::string& url,const std::string& body,DWORD* status){
    if(status)*status=0;
    std::string out;
    stream(url,body,kMaxRequest,nullptr,status,[&](const char* p,size_t n){out.append(p,n);});
    return out;
}

// The legacy patch service only supports HTTP. Accept exact byte ranges from
// its fixed host and require the pinned file digest before invoking ZiPatch.
void downloadPatch(Context& c,const std::string& repo,const std::string& name,const fs::path& path,
                   uint64_t size,const std::string& label,HANDLE cancel){
    using namespace std;
    string prefix=repo=="game"?"4e9a232b":"ex1/6b936f08";
    string url="http://patch-dl.ffxiv.com/game/"+prefix+"/"+name;
    ofstream output(path,ios::binary);
    if(!output||!size)throw runtime_error("Cannot create client patch.");
    for(uint64_t start=0;start<size;){
        auto count=min<uint64_t>(size-start,4*1024*1024);
        wstring span=to_wstring(start)+L"-"+to_wstring(start+count-1);
        string block;
        for(int attempt=0;;++attempt){
            try{
                DWORD status=0;
                block.clear();
                stream(url,{},count,cancel,&status,[&](const char* p,size_t n){block.append(p,n);},
                    L"Range: bytes="+span+L"\r\n",L"bytes "+span+L"/"+to_wstring(size));
                if(block.size()!=count)throw runtime_error("Short client patch range.");
                break;
            }catch(...){
                if(attempt==5||WaitForSingleObject(cancel,500*(attempt+1))==WAIT_OBJECT_0)throw;
            }
        }
        if(!output.write(block.data(),block.size()))throw runtime_error("Cannot write client patch.");
        start+=count;
        c.status("Downloading "+label,int(100*start/size));
    }
    output.close();
    if(!output)throw runtime_error("Could not save client patch.");
}
}
