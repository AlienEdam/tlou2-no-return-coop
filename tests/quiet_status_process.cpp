#include <windows.h>
#include <string_view>
#include <cstdio>
extern "C" __declspec(dllimport) bool QuietSession(const wchar_t*,void**,void**,bool,bool);
extern "C" decltype(&ExitProcess) __imp_ExitProcess;
extern "C" decltype(&TerminateProcess) __imp_TerminateProcess;
int wmain(int argc,wchar_t** argv){
    if(argc!=4)return 1;
    if(!QuietSession(argv[1],reinterpret_cast<void**>(&__imp_ExitProcess),
                     reinterpret_cast<void**>(&__imp_TerminateProcess),std::wstring_view(argv[2])!=L"still-connected",std::wstring_view(argv[2])==L"stalled"))return 2;
    if(std::wstring_view(argv[2])==L"stalled"){
        std::puts("writer entered");std::fflush(stdout);
        if(std::getchar()!='q')return 3;
    }
    if(std::wstring_view(argv[3])==L"direct")ExitProcess(37);
    if(std::wstring_view(argv[3])==L"self-failure")TerminateProcess(GetCurrentProcess(),1);
    if(std::wstring_view(argv[3])==L"self-success")TerminateProcess(GetCurrentProcess(),0);
    return 37;
}
