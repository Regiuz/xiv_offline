#include "zipatch.h"
#include "zipatch_blocks.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>

namespace zipatch {
namespace {
namespace fs = std::filesystem;
using Bytes = std::span<const unsigned char>;
using namespace std::string_view_literals;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

uint32_t be32(Bytes b, size_t i) {
    require(i <= b.size() && b.size()-i >= 4, "short field");
    return (uint32_t(b[i])<<24) | (uint32_t(b[i+1])<<16) | (uint32_t(b[i+2])<<8) | b[i+3];
}

void report(std::string line) {
    line += '\n';
    DWORD sent;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line.data(), DWORD(line.size()), &sent, nullptr);
}

void checkDirectory(const fs::path& path) {
    auto attr = GetFileAttributesW(path.c_str());
    require(attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) &&
            !(attr & FILE_ATTRIBUTE_REPARSE_POINT), "missing or redirected stage directory");
}

// The 3.3 patches address only these files. Never interpret arbitrary patch paths.
bool knownFile(std::string_view name) {
    for (auto file : {"ffxiv.exe", "ffxiv_dx11.exe", "fileinfo.fiin", "bink2w32.dll",
                      "bink2w64.dll", "movie/ffxiv/00003.dat", "movie/ffxiv/fileinfo.fiin",
                      "movie/ex1/00004.bk2", "movie/ex1/fileinfo.fiin"})
        if (name == file) return true;
    if (name.starts_with("sqpack/ffxiv/")) name.remove_prefix(13);
    else if (name.starts_with("sqpack/ex1/")) name.remove_prefix(11);
    else return false;
    if (name.size() < 6 || name.substr(0,6).find_first_not_of("0123456789abcdef") != name.npos)
        return false;
    auto suffix = name.substr(6);
    return suffix == ".win32.index" || suffix == ".win32.index2" ||
           (suffix.size()==11 && suffix.starts_with(".win32.dat") && suffix.back()>='0' && suffix.back()<='2');
}

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;
    uint64_t next = 0;
    File(const File&) = delete;
    explicit File(const fs::path& path) {
        handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                             FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        require(handle != INVALID_HANDLE_VALUE, "cannot open staged file");
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle,&info) || info.nNumberOfLinks != 1 ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            CloseHandle(handle);
            throw std::runtime_error("linked output file");
        }
    }
    ~File() { CloseHandle(handle); }

    void write(uint64_t offset, Bytes bytes, uint64_t clear=0, bool truncate=false) {
        constexpr uint64_t maxFile = 0x80000000ULL;
        require(offset <= maxFile && bytes.size()+clear <= maxFile-offset, "invalid write extent");
        LARGE_INTEGER pos{};
        pos.QuadPart = offset;
        require(SetFilePointerEx(handle,pos,nullptr,FILE_BEGIN), "seek failed");
        if (truncate) require(SetEndOfFile(handle), "truncate failed");
        auto put = [&](Bytes data) {
            DWORD written = 0;
            require(WriteFile(handle,data.data(),DWORD(data.size()),&written,nullptr) &&
                    written == data.size(), "write failed");
        };
        put(bytes);
        static constexpr std::array<unsigned char,65536> zeros{};
        while (clear) {
            auto n = std::min<uint64_t>(clear, zeros.size());
            put(Bytes(zeros).first(n));
            clear -= n;
        }
    }
};

class Stage {
    fs::path root;
    std::map<std::string, File> files;

    File& open(const std::string& name) {
        if (auto it=files.find(name); it!=files.end()) return it->second;
        require(knownFile(name) && files.size()<128, "unexpected patch destination");
        auto path = root;
        for (auto& dir : fs::path(name).parent_path()) {
            path /= dir;
            fs::create_directory(path);
            checkDirectory(path);
        }
        return files.try_emplace(name,root/name).first->second;
    }

    void fileAdd(Bytes b) {
        require(b.size()>=36 && b[9]=='A', "unsupported file operation");
        auto length = be32(b,28);
        require(length>1 && length<=b.size()-36 && b[35+length]==0, "invalid file name");
        std::string name(reinterpret_cast<const char*>(b.data()+36),length-1);
        require(be32(b,12)==0 && be32(b,20)==0, "invalid file size or offset");
        auto offset = be32(b,16);
        auto data = decodeBlocks(b.subspan(36+length),be32(b,24));
        auto& file = open(name);
        require(file.next==offset, "non-contiguous split file");
        file.write(offset,data,0,offset==0);
        file.next += data.size();
    }

    static std::string archive(Bytes b, bool index=false) {
        auto id = be32(b,12);
        auto part = be32(b,16);
        require(id<=0xffffff && b[14]<=1 && part<=2, "unsupported archive");
        char result[64];
        std::snprintf(result,sizeof(result),"sqpack/%s/%06x.win32.",b[14]?"ex1":"ffxiv",id);
        return std::string(result)+(index?"index":"dat"+std::to_string(part));
    }

public:
    explicit Stage(fs::path path) : root(std::move(path)) {
        auto work = root.parent_path().filename().wstring();
        constexpr auto prefix = L".xivoffline-"sv;
        require(root.is_absolute() && root.filename()==L"game" && work.starts_with(prefix) &&
                work.size()==prefix.size()+32 && work.find_first_not_of(L"0123456789abcdef",prefix.size())==work.npos,
                "expected private update stage");
        for (auto p=root; p!=p.root_path(); p=p.parent_path()) checkDirectory(p);
    }

    void command(Bytes b) {
        require(b.size()>=12 && be32(b,4)==b.size()-4, "bad SQPK size");
        switch (b[8]) {
        case 'T': require(b.size()==132 && b[10]==0 && b[11]==0, "unsupported platform"); return;
        case 'X': require(b.size()==20, "bad patch metadata"); return;
        case 'F': fileAdd(b); return;
        case 'I':
            // Index deltas accompany complete .index and .index2 replacements on this route.
            require(b.size()==36 && (b[9]=='A'||b[9]=='D'), "bad index metadata");
            return;
        case 'H':
            require(b.size()==1044 && ((b[9]=='D' && b[10]=='D') ||
                    (b[9]=='I' && b[10]=='I') || ((b[9]=='D'||b[9]=='I') && b[10]=='V')),
                    "bad archive header");
            open(archive(b,b[9]=='I')).write(b[10]=='V'?0:1024,b.subspan(20));
            return;
        case 'A': case 'D': case 'E': break;
        default: throw std::runtime_error("unsupported SQPK command");
        }
        require(b.size()>=32, "short archive command");
        uint64_t offset = uint64_t(be32(b,20))*128;
        uint32_t units = be32(b,24);
        uint64_t size = uint64_t(units)*128;
        if (b[8]=='A') {
            require(size==b.size()-32, "bad archive payload size");
            open(archive(b)).write(offset,b.subspan(32),uint64_t(be32(b,28))*128);
        } else {
            // A free extent starts with a little-endian 128-byte empty block header.
            require(b.size()==32 && units && !be32(b,28), "bad free extent");
            std::array<unsigned char,128> header{};
            header[0]=128;
            for (int i=0;i<4;i++) header[12+i]=static_cast<unsigned char>((units-1)>>(8*i));
            open(archive(b)).write(offset,header,size-128);
        }
    }
};

void apply(const fs::path& directory, const fs::path& patch) {
    Stage stage(directory);
    std::ifstream in(patch,std::ios::binary);
    require(bool(in),"cannot open patch");
    uint64_t remaining = fs::file_size(patch);
    const auto total = remaining;
    auto read = [&](unsigned char* dest,size_t size){
        require(size<=remaining && in.read(reinterpret_cast<char*>(dest),size), "truncated patch");
        remaining -= size;
    };
    constexpr auto magic = "\x91ZIPATCH\r\n\x1a\n"sv;
    std::array<unsigned char,12> signature;
    read(signature.data(),signature.size());
    require(std::string_view(reinterpret_cast<char*>(signature.data()),12)==magic, "invalid ZiPatch signature");
    std::array<unsigned char,4> number;
    std::vector<unsigned char> chunk;
    int percent=-1;
    bool header=false, payload=false;
    for (;;) {
        read(number.data(),4);
        auto n = be32(number,0);
        require(n<=32*1024*1024 && remaining>=n+8, "invalid chunk length");
        chunk.resize(n+4);
        read(chunk.data(),chunk.size());
        read(number.data(),4);
        require(crc32(0,chunk.data(),static_cast<uInt>(chunk.size()))==be32(number,0), "chunk checksum mismatch");
        std::string_view type(reinterpret_cast<char*>(chunk.data()),4);
        if (!header) {
            require(type=="FHDR" && n==244 && chunk[6]==3, "expected ZiPatch v3 header");
            header=true;
        } else if (type=="SQPK") {
            stage.command(chunk);
            payload |= chunk[8]=='F';
        } else if (type=="APLY") {
            require(n==12, "invalid patch options");
        } else if (type=="EOF_") {
            require(n==32 && !remaining && payload, "invalid patch ending");
            return;
        } else throw std::runtime_error("unknown patch chunk");
        int progress = int((total-remaining)*100/total);
        if (progress!=percent) report(std::to_string(percent=progress));
    }
}
} // namespace

int run(const wchar_t* stage,const wchar_t* patch) {
    try {
        apply(stage,patch);
        report("100");
        return 0;
    } catch (const std::exception& e) {
        report(std::string("ZiPatch error: ")+e.what());
        return 1;
    }
}
} // namespace zipatch
