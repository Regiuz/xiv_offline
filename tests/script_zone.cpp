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
    fs::remove(script);
    fs::remove(dir);
    std::cout << (ok ? "Script zone tests passed" : "Script zone tests failed") << '\n';
    return ok ? 0 : 1;
}
