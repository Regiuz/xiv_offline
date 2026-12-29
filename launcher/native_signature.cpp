#include "native.h"
#include <bcrypt.h>
#include <wincrypt.h>
#include <string.h>
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"crypt32.lib")
namespace native {
namespace {
const char* kModulus=XIV_KEY_Modulus;
const char* kExponent=XIV_KEY_Exponent;
std::vector<BYTE> unbase64(const char* s,size_t limit){
    DWORD n=0;
    if(!CryptStringToBinaryA(s,0,CRYPT_STRING_BASE64,nullptr,&n,nullptr,nullptr)||!n||n>limit)
        throw std::runtime_error("Invalid release public key.");
    std::vector<BYTE> out(n);
    if(!CryptStringToBinaryA(s,0,CRYPT_STRING_BASE64,out.data(),&n,nullptr,nullptr))
        throw std::runtime_error("Invalid release public key.");
    out.resize(n);
    return out;
}
std::vector<BYTE> load(const fs::path& p,size_t limit){
    std::error_code ec;
    auto size=fs::file_size(p,ec);
    if(ec||size==0||size>limit) throw std::runtime_error("Missing signed release file.");
    std::ifstream f(p,std::ios::binary);
    std::vector<BYTE> data((size_t)size);
    if(!f||!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(size)))
        throw std::runtime_error("Missing signed release file.");
    return data;
}
struct Win {
    BCRYPT_ALG_HANDLE signAlg=nullptr,hashAlg=nullptr;
    BCRYPT_KEY_HANDLE key=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    ~Win(){
        if(hash) BCryptDestroyHash(hash);
        if(key) BCryptDestroyKey(key);
        if(hashAlg) BCryptCloseAlgorithmProvider(hashAlg,0);
        if(signAlg) BCryptCloseAlgorithmProvider(signAlg,0);
    }
};
void need(NTSTATUS s,const char* m){ if(!BCRYPT_SUCCESS(s)) throw std::runtime_error(m); }
}
void verifySetup(const fs::path& directory,const std::string& filename,bool checkFile){
    if(filename.empty()||filename.size()>255||filename=="."||filename==".."||
       filename.find_first_of("/\\")!=std::string::npos)
        throw std::runtime_error("Invalid installer filename.");
    auto manifest=load(directory/"checksums.sha256",65536);
    auto signature=load(directory/"checksums.sha256.sig",4096);
    auto mod=unbase64(kModulus,512),exp=unbase64(kExponent,8);
    if(mod.size()!=384||exp.size()!=3||signature.size()!=mod.size())
        throw std::runtime_error("Invalid release key or signature.");
    std::vector<BYTE> blob(sizeof(BCRYPT_RSAKEY_BLOB)+exp.size()+mod.size());
    BCRYPT_RSAKEY_BLOB hdr{BCRYPT_RSAPUBLIC_MAGIC,(ULONG)mod.size()*8,(ULONG)exp.size(),(ULONG)mod.size(),0,0};
    memcpy(blob.data(),&hdr,sizeof(hdr));
    memcpy(blob.data()+sizeof(hdr),exp.data(),exp.size());
    memcpy(blob.data()+sizeof(hdr)+exp.size(),mod.data(),mod.size());
    std::vector<BYTE> obj;
    Win w;
    need(BCryptOpenAlgorithmProvider(&w.signAlg,BCRYPT_RSA_ALGORITHM,nullptr,0),"Release signature check failed.");
    need(BCryptImportKeyPair(w.signAlg,nullptr,BCRYPT_RSAPUBLIC_BLOB,&w.key,blob.data(),(ULONG)blob.size(),0),"Release signature check failed.");
    need(BCryptOpenAlgorithmProvider(&w.hashAlg,BCRYPT_SHA256_ALGORITHM,nullptr,0),"Release signature check failed.");
    DWORD hashLen=0,objLen=0,cb=0;
    need(BCryptGetProperty(w.hashAlg,BCRYPT_HASH_LENGTH,reinterpret_cast<PUCHAR>(&hashLen),sizeof(hashLen),&cb,0),"Release signature check failed.");
    need(BCryptGetProperty(w.hashAlg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objLen),sizeof(objLen),&cb,0),"Release signature check failed.");
    obj.resize(objLen);std::vector<BYTE> digest(hashLen);
    need(BCryptCreateHash(w.hashAlg,&w.hash,obj.data(),objLen,nullptr,0,0),"Release signature check failed.");
    need(BCryptHashData(w.hash,manifest.data(),(ULONG)manifest.size(),0),"Release signature check failed.");
    need(BCryptFinishHash(w.hash,digest.data(),hashLen,0),"Release signature check failed.");
    BCRYPT_PKCS1_PADDING_INFO pad{BCRYPT_SHA256_ALGORITHM};
    if(BCryptVerifySignature(w.key,&pad,digest.data(),hashLen,signature.data(),(ULONG)signature.size(),BCRYPT_PAD_PKCS1)!=0)
        throw std::runtime_error("Invalid release signature.");
    std::string expected;
    size_t matches=0,pos=0;
    while(pos<=manifest.size()){
        size_t end=pos;
        while(end<manifest.size()&&manifest[end]!='\n') ++end;
        size_t len=end-pos;
        if(end<manifest.size()&&len&&manifest[pos+len-1]=='\r') --len;
        if(len==66+filename.size()&&manifest[pos+64]==' '&&manifest[pos+65]==' '&&
           memcmp(manifest.data()+pos+66,filename.data(),filename.size())==0){
            bool hex=true;
            for(size_t i=0;i<64&&hex;i++){char c=(char)manifest[pos+i];hex=(c>='0'&&c<='9')||(c>='a'&&c<='f');}
            if(hex){++matches;expected.assign(reinterpret_cast<const char*>(manifest.data()+pos),64);}
        }
        if(end==manifest.size()) break;
        pos=end+1;
    }
    if(matches!=1) throw std::runtime_error("Missing signed installer checksum.");
    if(checkFile){
        std::string actual=sha256(directory/filename);
        if(actual.size()!=64||_stricmp(actual.c_str(),expected.c_str())!=0)
            throw std::runtime_error("Installer checksum mismatch.");
    }
}
}
