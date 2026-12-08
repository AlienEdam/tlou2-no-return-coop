#pragma once
#include "freeze_telemetry.hpp"
#include "action_group_journal.hpp"
#include <filesystem>
#include <new>
#include <string>
#include <sstream>

namespace standalone::freeze {
inline std::string SiteTotalsJson(){
    std::ostringstream out;out<<'[';bool comma=false;
    for(size_t i=1;i<siteTotals.size();++i){
        const auto read=siteTotals[i][0].load(),engine=siteTotals[i][1].load(),other=siteTotals[i][2].load();
        if(!(read||engine||other))continue;
        if(comma)out<<',';comma=true;
        out<<"{\"site\":"<<i<<",\"guardedRead\":"<<read<<",\"insideEngineCall\":"<<engine<<",\"otherOrUnknown\":"<<other<<'}';
    }
    out<<']';return out.str();
}
inline constexpr wchar_t HelperName[]=L"NoReturnFreezeCapture-r206.exe";
inline std::wstring Stem(Word pid,Word birth){
    return L"NoReturnStandalone.freeze."+std::to_wstring(pid)+L"."+std::to_wstring(birth);
}
inline DWORD Start(const std::filesystem::path& folder,const std::filesystem::path& helper,HMODULE plugin=nullptr) {
    const auto pid=GetCurrentProcessId();const auto birth=Birth(GetCurrentProcess());
    if(!birth)return GetLastError();
    const auto ring=folder/(Stem(pid,birth)+L".bin");
    HANDLE file=CreateFileW(ring.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
        nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return GetLastError();
    HANDLE mapping=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(action_group::File),nullptr);
    DWORD error=mapping?0:GetLastError();
    CloseHandle(file);
    if(!mapping)return error;
    auto view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(action_group::File));
    error=view?0:GetLastError();CloseHandle(mapping);
    if(!view)return error;
    // Keep the view for the lifetime of the game, including during an SEH filter.
    auto* journalFile=::new(view) action_group::File{};
    auto* state=&journalFile->prefix;
    action_group::journal.store(&journalFile->actionGroups,std::memory_order_release);
    process_activity::mapped.store(&journalFile->processActivity,std::memory_order_release);
    state->pid=pid;state->birth=birth;state->gameBase=reinterpret_cast<Word>(GetModuleHandleW(nullptr));
    state->pluginBase=reinterpret_cast<Word>(plugin);state->version=Format;state->magic=Magic;
    shared.store(state,std::memory_order_release);
    std::wstring args=L"\""+helper.wstring()+L"\" "+std::to_wstring(pid)+L" "+std::to_wstring(birth);
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION child{};
    if(!CreateProcessW(helper.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,
                       folder.c_str(),&startup,&child))return GetLastError();
    CloseHandle(child.hThread);CloseHandle(child.hProcess);
    return ERROR_SUCCESS;
}
}
