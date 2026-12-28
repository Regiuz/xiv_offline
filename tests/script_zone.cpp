// Build with cl /std:c++20 /EHsc tests\script_zone.cpp. Run on an NTFS volume.
#include "../launcher/script_zone.h"
#include <fstream>
#include <iostream>

int main(){
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / (L"XIV zone " + std::to_wstring(GetCurrentProcessId()));
    if(!fs::create_directory(dir))return 1;
    const auto script = dir / L"test-\u00e9.ps1";
    const auto stream = fs::path(script.wstring() + L":Zone.Identifier");
    const auto check = [&](const std::string& data, bool expected){
        std::ofstream out(stream, std::ios::binary);
        out << data;
        out.close();
        return out && hasInternetMark(script)==expected && fs::file_size(stream)==data.size();
    };
    bool ok = !hasInternetMark(script);
    std::ofstream(script) << "# fixture";
    ok = ok && !hasInternetMark(script);
    for(int id : {0,1,2,3,4,30}){
        ok = ok && check("[ZoneTransfer]\r\nZoneId="+std::to_string(id)+"\r\n",id==3 || id==4);
    }
    ok = ok && check("\xef\xbb\xbf[zonetransfer]\n ZoneID = 3 ; internet",true)
            && check("[Other]\nZoneId=3",false)
            && check("[ZoneTransfer]\nHostUrl=https://example.org/ZoneId=3",false)
            && check("",false);
    const std::wstring wide = L"\ufeff[ZoneTransfer]\r\nZoneId=4";
    ok = ok && check(std::string(reinterpret_cast<const char*>(wide.data()),wide.size()*sizeof(wchar_t)),true);

    // SHA-256 of "abc". Verifies the embedded hashes are computed correctly.
    const auto abc = dir / L"abc.txt";
    std::ofstream(abc, std::ios::binary) << "abc";
    std::string hash;
    ok = ok && sha256Hex(abc, hash)
            && hash == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";

    // unblockScript checks the bytes only when a mark exists. Production passes
    // paths relative to the executable directory, so run from the fixture root.
    const auto nested = dir / L"nested" / L"deeper";
    fs::create_directories(nested);
    const auto nestedScript = nested / L"run.ps1";
    std::ofstream(nestedScript) << "# fixture";
    const auto tamperedScript = dir / L"tampered.ps1";
    std::ofstream(tamperedScript) << "# fixture";
    const auto unknownScript = dir / L"unknown.ps1";
    std::ofstream(unknownScript) << "# fixture";

    std::string scriptHash, nestedHash, tamperedHash;
    ok = ok && sha256Hex(script, scriptHash)
            && sha256Hex(nestedScript, nestedHash)
            && sha256Hex(tamperedScript, tamperedHash);
    std::string wrongHash = tamperedHash;
    wrongHash[0] = wrongHash[0] == '0' ? '1' : '0';

    const auto writeStream = [](const fs::path& file, const wchar_t* name, const std::string& data){
        std::ofstream out(fs::path(file.wstring() + name), std::ios::binary);
        out << data;
        return !!out;
    };
    const KnownScript known[] = {
        {L"test-\u00e9.ps1", scriptHash.c_str()},
        {L"nested/deeper/run.ps1", nestedHash.c_str()},
        {L"tampered.ps1", wrongHash.c_str()}
    };

    const auto previous = fs::current_path();
    fs::current_path(dir);
    ok = ok && writeStream(L"test-\u00e9.ps1", L":Zone.Identifier", "[ZoneTransfer]\r\nZoneId=3\r\n")
            && writeStream(L"nested/deeper/run.ps1", L":Zone.Identifier", "[ZoneTransfer]\r\nZoneId=4\r\n")
            && writeStream(L"nested/deeper/run.ps1", L":Custom", "keep")
            && writeStream(L"tampered.ps1", L":Zone.Identifier", "[ZoneTransfer]\r\nZoneId=3\r\n")
            && writeStream(L"unknown.ps1", L":Zone.Identifier", "[ZoneTransfer]\r\nZoneId=3\r\n")
            && unblockScript(L"test-\u00e9.ps1", known)
            && !hasInternetMark(L"test-\u00e9.ps1")
            && unblockScript(L"nested/deeper/run.ps1", known)
            && !hasInternetMark(L"nested/deeper/run.ps1")
            && fs::file_size(fs::path(L"nested/deeper/run.ps1:Custom")) == 4
            && !unblockScript(L"tampered.ps1", known)   // hash mismatch keeps the mark
            && hasInternetMark(L"tampered.ps1")
            && !unblockScript(L"unknown.ps1", known)    // script not in the table
            && hasInternetMark(L"unknown.ps1")
            && unblockScript(L"abc.txt", known);        // no mark, no hash check
    fs::current_path(previous);

    fs::remove_all(dir);
    std::cout << (ok ? "Script zone tests passed" : "Script zone tests failed") << '\n';
    return ok ? 0 : 1;
}
