// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/crash_menu.hpp"
#include "../src/freeze_client.hpp"
#include <cstdio>
#include <stdexcept>

namespace crash_report_tests {
namespace cr=standalone::reports;
namespace fx=standalone::freeze;
namespace fs=std::filesystem;
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline std::string Read(const fs::path& p){
    std::ifstream input(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}
inline void Run(const fs::path& folder){
    const auto root=folder/L"NoReturnCrashReports",ini=folder/L"NoReturnStandalone.ini";
    fs::create_directories(folder);
    Require(!fs::exists(root)&&!fs::exists(ini),"test requires its own new folder");
    Require(cr::Ask(ini)&&!cr::Enabled(ini),"fresh install defaults to no");
    {
        std::ofstream file(ini);
        file<<"[NoReturnStandalone]\nCrashUpload=0\nEnemyCopyMotion=hybrid\nHostMotionTiming=MySecret\n"
              "PartnerLoadPackages=1\nHitSkinRibbon=1.2.3.4\nUser=MySecret\nGame=D:\\Users\\MySecret\\game\n"
              "Lobby=JOIN-K79BG\nPeer=fe80::abc7\nSteamId=76561198012345678\nEpic=private-account\n"
              "Computer=DESKTOP-PRIVATE\nCrashUploadDsn=https://deadbeef@o123.ingest.us.sentry.io/456\n";
    }
    Require(cr::Ask(ini)&&cr::Consent(ini,false)&&!cr::Ask(ini)&&!cr::Enabled(ini),"decline persists once");
    auto ring=std::make_unique<fx::Shared>();
    ring->events.Put({101,77,3,4,5,6,7,8,76561198012345678ULL,10,11,12,13,2,1,2});
    cr::Capture state{};
    state.gameHash.fill('a');state.pluginHash.fill('b');state.role=2;state.runLive=true;state.sequence=5;
    struct Image {std::wstring path;std::uint64_t base;DWORD size,timestamp;};
    const std::array<Image,2> modules{{
        {L"D:\\Users\\MySecret\\tlou-ii.exe",0x140000000,0x4000000,17},
        {L"D:\\Users\\MySecret\\DESKTOP-PRIVATE.dll",0x180000000,0x3000,18}
    }};
    EXCEPTION_RECORD record{};
    record.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;
    record.ExceptionAddress=reinterpret_cast<void*>(modules[0].base+0x1608bbb);
    EXCEPTION_POINTERS info{&record,nullptr};
    auto* previous=cr::capture.exchange(&state);
    const auto disposition=cr::Observe(&info);
    cr::capture.store(previous);
    Require(disposition==EXCEPTION_CONTINUE_SEARCH&&!cr::CrashExit(0)&&!cr::CrashExit(1)&&
            cr::CrashExit(record.ExceptionCode),"first chance stays passive and normal exit produces no crash");
    auto incident=cr::Fatal(state,record.ExceptionCode,modules);
    Require(cr::Site(incident)=="tlou-ii.exe+0x1608bbb"&&cr::Site(cr::Fatal(state,EXCEPTION_BREAKPOINT,modules))=="unknown",
            "use an exception hint only for the matching failure");
    const auto first=cr::Save(root,ini,incident,state,*ring,1000);
    Require(!first.empty()&&!fs::exists(cr::Marker(first,L".pending")),"opt-out only writes a local report");
    auto data=Read(first);
    Require(data.starts_with("PK")&&data.find("MDMP")!=data.npos&&data.find("EnemyCopyMotion=hybrid")!=data.npos&&
        data.find("signed-collect")!=data.npos&&data.find("tlou-ii.exe+0x1608bbb")!=data.npos,"ZIP contains public evidence");
    for(const std::string secret:{"MySecret","DESKTOP-PRIVATE","JOIN-K79BG","1.2.3.4","fe80::abc7","76561198012345678",
                                  "private-account","deadbeef","D:\\Users","CrashUploadDsn"}){
        std::string wide;
        for(char ch:secret){wide+=ch;wide+='\0';}
        Require(data.find(secret)==data.npos&&data.find(wide)==data.npos,"private value survived archive projection");
    }
    cr::Notices current,prior,again;
    current.Load(root,1000);prior.Load(root,1001);
    Require(current.files.empty()&&prior.files.size()==1,"notice is for the next launch");
    const auto issue=cr::Issue(prior.latest);
    Require(issue.starts_with(L"https://github.com/AlienEdam/tlou2-no-return-coop/issues/new?")&&
        issue.find(L"standalone-r")!=issue.npos&&issue.find(L"tlou-ii.exe%2B0x1608bbb")!=issue.npos&&
        issue.find(L"&body=")!=issue.npos&&issue.find(L"MySecret")==issue.npos,"prefill contains only public fields");
    prior.Shown();again.Load(root,1002);
    Require(again.files.empty()&&Read(first)==data,"notice once and next launch retains ZIP");
    std::puts("PASS local crash ZIP, generation of a scrubbed minidump, public issue and one-time notice");
    Require(cr::Consent(ini,true)&&cr::Enabled(ini)&&!cr::Ask(ini),"opt in persists");
    struct Thread {DWORD tid;CONTEXT ctx;};
    struct Sample {std::array<DWORD,1> roles;std::array<Thread,2> threads;};
    Sample sample{};sample.roles[0]=7;sample.threads[0].tid=5;sample.threads[1].tid=7;
    sample.threads[0].ctx.Rip=modules[1].base+44;sample.threads[1].ctx.Rip=modules[0].base+88;
    std::memcpy(&sample.threads[0].ctx.Rax,"MySecret",8);
    const auto frozen=cr::Frozen(sample,modules);
    Require(cr::Site(frozen)=="tlou-ii.exe+0x58"&&frozen.locations[1].image==0,"game frame first and unknown plugin hidden");
    const auto zip=cr::Save(root,ini,frozen,state,*ring,1000);
    const auto pending=cr::Marker(zip,L".pending");
    Require(zip!=first&&Read(first)==data&&fs::exists(pending)&&Read(zip).find("MySecret")==data.npos,"collision-safe freeze evidence");
    cr::Startup gate;
    DWORD response=200;
    unsigned calls{};
    const auto attempt=[&](std::uint64_t birth){
        cr::UploadPrevious(root,ini,birth,[&]{return gate.Active();},[&](const auto& endpoint,cr::Bytes body,auto active){
            ++calls;
            Require(active()&&endpoint.host==L"o123.ingest.us.sentry.io"&&endpoint.path==L"/api/456/minidump/?sentry_key=deadbeef",
                    "HTTPS Sentry endpoint");
            const std::string payload(body.begin(),body.end());
            Require(body.size()<cr::UploadLimit&&payload.find("upload_file_minidump")!=payload.npos&&
                payload.find("sentry[release]")!=payload.npos&&payload.find("MDMP")!=payload.npos&&
                payload.find("deadbeef")==payload.npos&&payload.find("settings.ini")==payload.npos&&
                payload.find("MySecret")==payload.npos,"bounded dump and metadata only");
            return response;
        });
    };
    attempt(2000);gate.Scene(true,false);attempt(1001);
    Require(calls==0,"no send outside startup menu or during the capture launch");
    cr::Consent(ini,false);attempt(2000);
    cr::Consent(ini,true);
    for(const auto* bad:{L"",L"http://deadbeef@o1.ingest.sentry.io/1",L"https://deadbeef@sentry.io.test/1",
                         L"https://deadbeef@o1.ingest.sentry.io/1?private=1"}){
        WritePrivateProfileStringW(cr::Section,L"CrashUploadDsn",bad,ini.c_str());attempt(2000);
    }
    Require(!calls&&fs::exists(pending),"off, missing DSN and malformed DSN leave pending data local");
    WritePrivateProfileStringW(cr::Section,L"CrashUploadDsn",L"https://deadbeef@o123.ingest.us.sentry.io/456",ini.c_str());
    response=503;attempt(2000);response=0;attempt(3000);
    Require(calls==2&&fs::exists(pending),"server failure and timeout retry on a later launch");
    cr::Transfer wait;
    Require(!wait.Wait(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,GetTickCount64()+10,[]{return true;}),"deadline ends stalled I/O");
    response=202;attempt(4000);attempt(5000);
    Require(calls==3&&!fs::exists(pending)&&fs::exists(zip),"success deletes only queue data and cannot resend");
    std::puts("PASS default off, consent, HTTPS multipart, no DSN, failure, timeout, retry and success");
    std::ofstream(root/"player.zip")<<"untouched";
    for(unsigned i=0;i<7;++i)Require(!cr::Save(root,ini,incident,state,*ring,6000+i).empty(),"archive rotation write");
    auto reports=cr::Reports(root);
    Require(reports.size()==5&&cr::Created(reports.back())==6002&&cr::Created(reports.front())==6006&&
            !fs::exists(first)&&Read(root/"player.zip")=="untouched","retain newest five and protect unrelated files");
    gate.Scene(false,true);gate.Scene(true,false);attempt(7000);
    Require(calls==3,"gameplay and returning to menu cannot start a send");
    const auto oversize=cr::Marker(reports.front(),L".pending");
    Require(SetFileAttributesW(oversize.c_str(),FILE_ATTRIBUTE_NORMAL)!=FALSE,"prepare oversized ticket");
    std::ofstream(oversize,std::ios::binary|std::ios::app)<<std::string(cr::UploadLimit,'x');
    cr::Incident bad{};
    Require(fs::file_size(oversize)>cr::UploadLimit&&!cr::ReadTicket(oversize,bad),"oversize record rejected");
    const auto birth=fx::Birth(GetCurrentProcess());
    cr::StartCapture(birth,std::string(64,'a'),std::string(64,'b'));
    auto reportMapping=OpenFileMappingW(FILE_MAP_READ,FALSE,cr::MappingName(GetCurrentProcessId(),birth).c_str());
    Require(reportMapping!=nullptr,"helper can open the named channel after StartCapture returns");
    CloseHandle(reportMapping);
    std::puts("PASS freeze projection, exclusive publication, five-report retention, size cap and gameplay cutoff");
}
// Isolated fixture process. The existing helper sees the same passive exception
// notification followed by either a normal exit or the matching exit code.
inline void FirstChance(){
    __try {RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);}
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
inline int Child(std::string_view kind){
    const auto dir=fs::current_path();
    cr::StartCapture(fx::Birth(GetCurrentProcess()),std::string(64,'a'),std::string(64,'b'));
    if(fx::Start(dir,dir/fx::HelperName))return 81;
    cr::Status(true,true,4);
    const auto now=GetTickCount64();
    fx::Encounter(1,now);fx::Frame(now);
    fx::Span callback(fx::Op::Callback);
    if(kind=="freeze"){Sleep(4800);return 0;}
    Sleep(800);
    FirstChance();
    if(kind=="crash")ExitProcess(EXCEPTION_ACCESS_VIOLATION);
    return 0;
}
}
