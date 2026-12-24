#pragma once
#include "../src/coop_profile.hpp"
#include "../src/public_recording.hpp"
#include "../src/status_writer.hpp"
#include "../src/exit_receipt.hpp"
#include "../src/exit_watch.hpp"
#include "../src/boss_test.hpp"
#include "../src/crash_report.hpp"

namespace coop_profile_tests {
inline int PublicLaunch(const std::filesystem::path& root){
    using namespace standalone;
    namespace fs=std::filesystem;
    const auto ini=coop_profile::ReadPath(root);
    recording::Options selected;
    selected.Load(ini.c_str());
    if(selected.any||!native_join::setup::Enabled(ini.c_str())||reports::Configured(ini))return 1;
    const auto folder=recording::Directory(root);
    const snapshots::Owner id{GetCurrentProcessId(),freeze::Birth(GetCurrentProcess())};
    auto& receipt=exit_receipt::Open(folder/(L"NoReturnCoop.freeze."+std::to_wstring(id.pid)+L"."+
        std::to_wstring(id.birth)+L".exit.bin"),id.pid,id.birth,true);
    if(&receipt==&exit_receipt::empty)return 2;
    const auto status=snapshots::Named(folder,"NoReturnCoop.status",id);
    auto text=recording::Compact(false,false,0);
    text.replace(0,1,snapshots::Prefix(id));
    status_writer::Publication publication;
    exit_receipt::Quit(0);
    if(!publication.Save(status,status,text,GetTickCount64()))return 3;
    // A public launch has no capture state. The quit notice must still arrive,
    // while a close request that the game can cancel stays harmless.
    if(exit_observations::live.load())return 4;
    const auto window=CreateWindowW(L"STATIC",L"fixture",WS_POPUP,0,0,8,8,nullptr,nullptr,nullptr,nullptr);
    if(!window)return 5;
    {
        status_quit::Watch watch;
        watch.Refresh(GetTickCount64(),window);
        if(status_quit::watched.load()!=window||!watch.sent||!watch.queued)return 6;
        MSG m{};
        PostMessageW(window,WM_CLOSE,0,0);PeekMessageW(&m,nullptr,0,0,PM_REMOVE);
        PostQuitMessage(0);
        const bool peeked=PeekMessageW(&m,nullptr,WM_QUIT,WM_QUIT,PM_NOREMOVE)&&m.message==WM_QUIT;
        if(!peeked||status_quit::requested.load())return 7;
        if(!PeekMessageW(&m,nullptr,0,0,PM_REMOVE)||m.message!=WM_QUIT||!status_quit::requested.load())return 8;
    }
    if(status_quit::watched.load())return 9;
    DestroyWindow(window);
    std::cout<<"PASS r813 removed quit asks for shutdown without recording, close and peek do not\n";
    std::cout<<"PASS r813 offline launch, compact status and exit receipt "<<fs::file_size(status)+sizeof(receipt)<<" bytes\n";
    return 0;
}
inline void Run(){
    namespace fs=std::filesystem;
    namespace cr=standalone::reports;
    const auto dir=fs::temp_directory_path()/("coop-profile-"+std::to_string(GetCurrentProcessId()));
    auto check=[](bool ok){if(!ok)throw std::runtime_error("Co-op profile selection failed");};
    check(fs::create_directory(dir));
    const auto current=dir/L"NoReturnCoop.ini",old=dir/L"NoReturnStandalone.ini";
    auto read=[&]{return coop_profile::ReadPath(dir);};
    auto boss=[&]{return standalone::boss_test::Option(read().c_str());};
    namespace rec=standalone::recording;
    rec::Options options;
    options.Load(current.c_str());
    check(!options.any&&native_join::setup::Enabled(current.c_str())&&!cr::Configured(current));
    check(read()==current&&boss()==0&&!fs::exists(current));
    for(const auto* key:rec::Keys){
        {std::wofstream out(current);out<<L"[NoReturnCoop]\n"<<key<<L"=1\n";}
        options.Load(current.c_str());
        check(options.any&&options(key)&&std::count(options.values.begin(),options.values.end(),true)==1);
    }
    {std::ofstream out(current);out<<"[NoReturnCoop]\nJoinFlow=0\nTraceRouteAlternate=1\n";}
    options.Load(current.c_str());
    check(!options.any&&!native_join::setup::Enabled(current.c_str()));
    fs::remove(current);
    std::cout<<"PASS r813 "<<rec::Keys.size()<<" independent opt-ins, no INI, alternate excluded, HOST and JOIN by default\n";
    {std::ofstream f(old);f<<"[NoReturnCoop]\nBossTest=6\n[NoReturnStandalone]\nBossTest=4\nJoinFlow=2\nCrashUpload=1\n";}
    const auto original=cr::VersionOf(old);
    const auto defaults=[&]{
        options.Load(read().c_str());
        return read()==current&&!options.any&&boss()==0&&!cr::Enabled(read())&&native_join::setup::Enabled(read().c_str());
    };
    check(original.valid&&original.exists&&defaults()&&!fs::exists(current));
    {std::ofstream f(old);
     for(const auto* section:{"[NoReturnCoop]","[NoReturnStandalone]"})
         f<<section<<"\nTracePlayerMovement=1\nJoinFlow=1\nBossTest=4\nCrashUpload=1\n";}
    const auto kept=cr::VersionOf(old);
    {std::ofstream f(current);f<<"[NoReturnCoop]\nTracePlayerMovement=1\n";}
    options.Load(read().c_str());check(options.any);
    fs::remove(current);
    check(defaults()&&cr::VersionOf(old)==kept);
    {std::ofstream f(current);f<<"[NoReturnStandalone]\nBossTest=5\n";}
    check(read()==current&&boss()==0&&!cr::Enabled(read())&&native_join::setup::Enabled(read().c_str()));
    {std::ofstream f(current);f<<"[NoReturnCoop]\nBossTest=2\n";}
    check(read()==current&&boss()==2&&cr::VersionOf(old)==kept);
    fs::remove(old);
    check(boss()==2);
    fs::remove(current);
    check(fs::remove(dir));
    std::cout<<"PASS r813 only the current INI is read, deleting it restores defaults beside an old profile\n";
}
}
