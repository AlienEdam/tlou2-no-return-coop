#pragma once
#include "freeze_telemetry.hpp"
#include "exit_receipt.hpp"
#include "partner_velocity.hpp"
#include "ground_probe_origin.hpp"
#include "fit_capture.hpp"
#include "search_capture.hpp"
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
    auto& receipt=exit_receipt::Open(folder/(Stem(pid,birth)+L".exit.bin"),pid,birth,true);
    const auto fail=[&](DWORD error){receipt.spawn=2;receipt.spawnError=error;return error;};
    const auto ring=folder/(Stem(pid,birth)+L".bin");
    HANDLE file=CreateFileW(ring.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
        nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return fail(GetLastError());
    const auto prefixBytes=partner_velocity::enabled.load()?sizeof(partner_velocity::Extended):sizeof(action_group::File);
    const auto originOffset=prefixBytes+(search_capture::fitVm?sizeof(fit_capture::Journal):0);
    const auto bytes=originOffset+(partner_velocity::enabled.load()?sizeof(ground_probe::Journal):0);
    HANDLE mapping=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,static_cast<DWORD>(bytes),nullptr);
    DWORD error=mapping?0:GetLastError();
    CloseHandle(file);
    if(!mapping)return fail(error);
    auto view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,bytes);
    error=view?0:GetLastError();CloseHandle(mapping);
    if(!view)return fail(error);
    // Keep the view for the lifetime of the game, including during an SEH filter.
    action_group::File* journalFile{};
    if(partner_velocity::enabled.load()){
        auto* extended=::new(view) partner_velocity::Extended{};
        journalFile=&extended->original;
        ground_probe::journal.store(::new(static_cast<char*>(view)+originOffset) ground_probe::Journal{},
                                    std::memory_order_release);
        partner_velocity::plugin=reinterpret_cast<Word>(plugin);
        if(plugin)partner_velocity::pluginSize=reinterpret_cast<const IMAGE_NT_HEADERS*>(
            reinterpret_cast<Word>(plugin)+reinterpret_cast<const IMAGE_DOS_HEADER*>(plugin)->e_lfanew)->OptionalHeader.SizeOfImage;
        partner_velocity::journal.store(&extended->velocity,std::memory_order_release);
    }else journalFile=::new(view) action_group::File{};
    if(search_capture::fitVm)fit_capture::journal.store(::new(static_cast<char*>(view)+prefixBytes) fit_capture::Journal{});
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
                       folder.c_str(),&startup,&child))return fail(GetLastError());
    receipt.helperPid=child.dwProcessId;receipt.spawn=1;
    CloseHandle(child.hThread);CloseHandle(child.hProcess);
    return ERROR_SUCCESS;
}
}
