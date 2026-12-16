// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/crash_menu.hpp"
#include "../src/crash_freeze.hpp"
#include "../src/lib/join-run/lobby_request.hpp"
static_assert(std::is_same_v<native_join::lobby::RequestContext,standalone_http::RequestContext>);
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
inline std::atomic<unsigned> closedRequests{};
inline BOOL WINAPI CountClose(HINTERNET h){
    ++closedRequests;
    return WinHttpCloseHandle(h);
}
struct LiveFrames {
    std::jthread heartbeat;
    explicit LiveFrames(cr::Startup& gate):heartbeat([&gate](std::stop_token stop){
        while(!stop.stop_requested()&&gate.Observe(true,true,false,3))Sleep(10);
    }){}
};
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
    state.birth=100;state.gameHash.fill('a');state.pluginHash.fill('b');state.role=2;state.runLive=true;state.sequence=5;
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
    const auto initial=cr::SnapshotOf(incident,state,*ring,false,1000);
    Require(cr::Consent(ini,true),"opt-in before delayed save");
    const auto first=cr::Save(root,ini,initial);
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
    auto recordOf=[](const fs::path& zip){
        cr::Claim c;Require(c.Open(zip),"report ownership");return c.row;
    };
    Require(!recordOf(first).pending,"later opt-in cannot backfill incident");
    Require(!cr::CrashExit(0xffffffff)&&!cr::CrashExit(0xfffffffe)&&
        cr::Site(cr::Fatal(state,record.ExceptionCode,modules,state.observedAt+6000))=="unknown",
        "negative return and stale handled fault");
    Require(data.find("last matching observation (unconfirmed)")!=data.npos&&
            data.find("\"confirmedFatal\":false")!=data.npos,"abnormal exit is not confirmed fatal");
    cr::Notice prior,again;
    Require(!prior.Load(root,100)&&prior.Load(root,101),"source launch cutoff despite late publication");
    const auto issue=cr::Issue(prior.row.incident);
    Require(issue.starts_with(L"https://github.com/AlienEdam/tlou2-no-return-coop/issues/new?")&&
        issue.find(L"unconfirmed")!=issue.npos&&issue.find(L"tlou-ii.exe%2B0x1608bbb")!=issue.npos&&
        issue.find(L"&body=")!=issue.npos&&issue.find(L"MySecret")==issue.npos,"prefill contains only public fields");
    std::puts("PASS scrubbed crash ZIP, negative exit rejection, expired observation and unconfirmed issue hint");
    const auto activate=[](cr::Startup& g){
        Require(g.Begin()&&g.Observe(true,true,false,3),"verified startup");
    };
    for(unsigned which=0;which<4;++which){
        cr::Startup g;
        Require(!g.Observe(which!=0,which!=1,which==2,which==3?UINT_MAX:3)&&
                !g.Observe(true,true,false,3)&&!g.Alive(),"unsupported, other, active non-NR or failed task is final");
    }
    cr::Startup stalled;
    Require(stalled.Observe(true,true,false,3,1000)&&!stalled.Alive(1251)&&
            !stalled.Observe(true,true,false,3,1252),"stopped frame expires");
    cr::Startup gate;activate(gate);
    cr::Prompts panels;
    using P=cr::Panel;
    panels.Show(P::Folder,"report");
    Require(!panels.CanShow(false,false,false,true)&&!panels.CanShow(true,true,false,true)&&
            !panels.CanShow(true,false,true,true)&&panels.CanShow(true,false,false,true),"modal and focus priority");
    Require(!panels.Pick(gate,P::Folder,true,false,true,true)&&!panels.Pick(gate,P::Folder,true,true,false,true)&&
            !panels.Pick(gate,P::Folder,true,true,true,false),"minimized, covered and unarmed input");
    gate.Stop();
    Require(!panels.Pick(gate,P::Folder,false,true,true,true)&&again.Load(root,101),"departure retains unseen notice");
    cr::Startup fresh;activate(fresh);
    Require(panels.Pick(fresh,P::Folder,false,true,true,true)&&panels.choice==cr::Choice::Back&&
            !panels.Pick(fresh,P::Folder,true,true,true,true),"controller Back consumes exactly one selection");
    panels.Show(P::Question,"ask");fresh.Stop();
    Require(!panels.Pick(fresh,P::Question,true,true,true,true),"dismissal during transition cannot enable uploads");
    const auto iniBefore=Read(ini);
    Require(!cr::Consent(ini,false,+[]{return false;})&&Read(ini)==iniBefore,"revoke before consent commit");
    Require(SetFileAttributesW(ini.c_str(),FILE_ATTRIBUTE_READONLY)&&!cr::Consent(ini,false)&&Read(ini)==iniBefore&&
            SetFileAttributesW(ini.c_str(),FILE_ATTRIBUTE_NORMAL),"failed consent save is visible and leaves both keys intact");
    {
        const auto config=folder/L"consent.ini";
        fs::copy_file(ini,config);
        const auto displayed=cr::VersionOf(config);
        bool changed=false;
        const auto staleYes=cr::SaveConsent(config,true,displayed,[&]{
            if(!changed){changed=true;Require(cr::Consent(config,false),"newer No");}
            return true;
        });
        Require(changed&&staleYes==cr::SaveChoice::Stale&&!cr::Enabled(config),"staged Yes cannot undo newer No");
        const auto stale=cr::VersionOf(config);
        std::ofstream(config,std::ios::app)<<"OtherSetting=1\n";
        Require(cr::SaveConsent(config,true,stale)==cr::SaveChoice::Stale&&
                Read(config).find("OtherSetting=1")!=std::string::npos,"retain external edit");
        const auto version=cr::VersionOf(config);
        Require(cr::SaveConsent(config,true,version,nullptr,+[](const fs::path&,bool){return false;})==
                cr::SaveChoice::Unverified&&cr::Enabled(config),"failed readback after a successful replacement");
        auto lock=config;lock+=L".consent.lock";
        cr::ProfileHandle held;
        held.h=CreateFileW(lock.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        Require(held.h!=INVALID_HANDLE_VALUE&&cr::SaveConsent(config,false,cr::VersionOf(config))==
                cr::SaveChoice::Stale&&cr::Enabled(config),"competing consent commit refused");
    }
    std::puts("PASS concurrent consent, stale Yes, external edit, commit lock and unverified replacement");
    std::puts("PASS verified menu, freshness, focus, competing modal, controller selection, refusal and failed consent save");
    struct Thread {DWORD tid;CONTEXT ctx;};
    struct Sample {std::array<DWORD,1> roles;std::array<Thread,2> threads;};
    Sample sample{};sample.roles[0]=7;sample.threads[0].tid=5;sample.threads[1].tid=7;
    sample.threads[0].ctx.Rip=modules[1].base+44;sample.threads[1].ctx.Rip=modules[0].base+88;
    std::memcpy(&sample.threads[0].ctx.Rax,"MySecret",8);
    const auto frozen=cr::Frozen(sample,modules);
    Require(cr::Site(frozen)=="tlou-ii.exe+0x58"&&frozen.locations[1].image==0,"game frame first and unknown plugin hidden");
    auto snap=cr::SnapshotOf(frozen,state,*ring,true,1000);
    state.sequence=500;
    const auto zip=cr::Save(root,ini,snap);
    Require(zip!=first&&Read(first)==data&&recordOf(zip).pending&&Read(zip).find("MySecret")==data.npos&&
            Read(zip).find("\"encounterSequence\":5")!=data.npos,"bounded immutable freeze snapshot and collision safety");
    Require(prior.Acknowledge()&&!recordOf(first).notice&&again.Load(root,101)&&again.zip==zip&&
        again.Acknowledge()&&!again.Load(root,101)&&Read(first)==data,"acknowledge the named incident only");
    {
        cr::Claim torn;
        Require(torn.Open(zip),"claim for interrupted update");
        auto damaged=torn.row;damaged.notice=1;
        Require(torn.state.Write(&damaged,sizeof(damaged)-2,torn.next*cr::Claim::Stride),"short acknowledgment");
    }
    Require(!recordOf(zip).notice&&recordOf(zip).pending,"recover previous acknowledgment");
    const auto partial=cr::Marker(zip,L".partial");
    fs::rename(zip,partial);
    Require(cr::Reports(root).size()==2&&fs::exists(zip),"finish interrupted publication");
    {
        cr::File locked;
        Require(locked.Open(zip,GENERIC_READ)&&cr::Reports(root).size()==1,"skip locked ZIP");
    }
    const auto unrelated=root/L"NoReturn-00000000000000000001.zip";
    std::ofstream(unrelated)<<"player";
    fs::copy_file(cr::Marker(zip,L".state"),cr::Marker(unrelated,L".state"));
    Require(cr::Reports(root).size()==2,"orphan cannot own another ZIP");
    std::atomic<bool> entered{},releaseWriter{};
    std::atomic<unsigned> completed{};
    {
        cr::PublicFreezes writer([&](const auto&){
            entered=true;
            const auto limit=GetTickCount64()+5000;
            while(!releaseWriter&&GetTickCount64()<limit)Sleep(1);
            ++completed;
        });
        writer.Submit(snap);
        const auto limit=GetTickCount64()+3000;
        while(!entered&&GetTickCount64()<limit)Sleep(1);
        for(unsigned n=0;n<9;++n)writer.Submit(snap);
        Require(entered&&completed==0,"private polling continues while public writer stalls");
        releaseWriter=true;
    }
    Require(completed==6,"drain one running and five queued projections");
    std::puts("PASS delayed publication, recoverable ZIP transaction, locked files, notice ownership and isolated freeze snapshot");
    cr::Startup menu;activate(menu);
    unsigned calls{};
    DWORD response=200;
    bool transportValid=true;
    auto simulate=[&](const cr::Endpoint& endpoint,const cr::Bytes& body,cr::Attempt& attempt,auto ready){
        transportValid=transportValid&&attempt.Active()&&ready()&&endpoint.host==L"o123.ingest.us.sentry.io"&&
            endpoint.path==L"/api/456/minidump/?sentry_key=deadbeef";
        ++calls;
        const std::string payload(body.begin(),body.end());
        transportValid=transportValid&&body.size()<cr::UploadLimit&&payload.find("upload_file_minidump")!=payload.npos&&
            payload.find("MDMP")!=payload.npos&&payload.find("deadbeef")==payload.npos&&
            payload.find("settings.ini")==payload.npos&&payload.find("MySecret")==payload.npos;
        return cr::Result{response,response==429?1800u:0u};
    };
    auto run=[&](std::uint64_t birth){
        cr::Startup current;activate(current);LiveFrames frames(current);cr::Pass{}.Run(root,ini,birth,current,simulate);
    };
    run(100);
    Require(cr::Consent(ini,false),"opt out after incident");
    run(101);
    Require(cr::Consent(ini,true),"opt in persists");
    for(const auto* bad:{L"",L"http://deadbeef@o1.ingest.sentry.io/1",L"https://deadbeef@sentry.io.test/1",
                         L"https://deadbeef@o1.ingest.sentry.io/1?private=1"}){
        WritePrivateProfileStringW(cr::Section,L"CrashUploadDsn",bad,ini.c_str());run(102);
    }
    Require(!calls&&!recordOf(zip).attempts,"off, same launch, missing and malformed DSNs");
    WritePrivateProfileStringW(cr::Section,L"CrashUploadDsn",L"https://deadbeef@o123.ingest.us.sentry.io/456",ini.c_str());
    auto expire=[&](const fs::path& file){
        cr::Claim c;Require(c.Open(file),"retry claim");c.row.retryAfter=0;Require(c.Commit(),"advance retry clock");
    };
    response=429;run(110);run(111);
    Require(calls==1&&recordOf(zip).retryAfter>=cr::FileTimeNow()/10000000+1790,"respect service backoff");
    {
        cr::Claim damaged;
        Require(damaged.Open(zip),"exclusive generation update");
        auto corrupt=damaged.row;
        corrupt.attempts=0;corrupt.pending=0;
        Require(damaged.state.Write(&corrupt,sizeof(corrupt),damaged.next*cr::Claim::Stride),"torn retry outcome");
    }
    Require(recordOf(zip).attempts==1&&recordOf(zip).pending&&recordOf(zip).lastLaunch==110,
            "recover reservation without refunding an attempt");
    std::puts("PASS short and torn state generations recover without restoring spent upload attempts");
    expire(zip);run(110);Require(calls==1,"same launch cannot retry");
    response=503;run(112);expire(zip);
    response=0;run(113);expire(zip);run(114);
    Require(calls==3&&recordOf(zip).attempts==3&&!recordOf(zip).pending&&fs::exists(zip),"three retries maximum");
    const auto next=[&](std::uint64_t stamp){
        snap.stamp=stamp;auto name=cr::Save(root,ini,snap);Require(!name.empty(),"report write");return name;
    };
    const auto older=next(2000),newer=next(2001);
    response=400;
    cr::Startup consumer;activate(consumer);LiveFrames activeConsumer(consumer);
    cr::Pass{}.Run(root,ini,120,consumer,[&](const auto& endpoint,const auto& body,auto& attempt,auto ready){
        cr::Claim competing;
        transportValid=transportValid&&!competing.Open(response==400?newer:older);
        const auto result=simulate(endpoint,body,attempt,ready);
        response=202;return result;
    });
    Require(transportValid&&calls==5&&!recordOf(newer).pending&&!recordOf(older).pending,"permanent rejection does not block success");
    {
        cr::File locked;Require(locked.Open(older,GENERIC_READ),"lock after success");run(121);
    }
    run(122);Require(calls==5,"success never relies on ticket deletion");
    std::puts("PASS bounded attempts across launches, no DSN, backoff, permanent refusal, concurrent claim and locked success");
    const auto interrupted=next(3000);
    cr::Startup leaving;activate(leaving);LiveFrames transitioning(leaving);
    bool invoked=false,blocked=false;
    cr::Pass{}.Run(root,ini,130,leaving,[&](const auto&,const auto&,cr::Attempt& request,auto ready){
        invoked=true;
        leaving.Observe(true,false,false,3);
        blocked=!ready()&&!request.Active();
        return cr::Result{};
    });
    Require(invoked&&blocked,"departure immediately before admission");
    expire(interrupted);
    cr::Startup outstanding;activate(outstanding);LiveFrames pendingFrames(outstanding);
    bool waiting=false,woke=false;ULONGLONG elapsed=UINT64_MAX;
    cr::Pass{}.Run(root,ini,131,outstanding,[&](const auto&,const auto&,cr::Attempt& request,auto ready){
        waiting=ready();
        standalone_http::RequestContext callback;
        callback.cancelled=outstanding.cancelled;
        std::jthread leave([&]{Sleep(3);outstanding.Stop();});
        const auto begin=GetTickCount64();
        woke=!callback.Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,request.deadline,[&]{return request.Active();});
        elapsed=GetTickCount64()-begin;
        return cr::Result{};
    });
    Require(waiting&&woke&&elapsed<500,"signal waiting request on shutdown");
    Require(!outstanding.Observe(true,true,false,3)&&!outstanding.Alive(),"return to menu cannot restart sender");
    standalone_http::RequestContext timeout;
    Require(!timeout.Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,GetTickCount64()+8,[]{return true;}),"per-attempt timeout");
    Require(cr::RetryDelay(L"120")==120&&!cr::RetryDelay(L"abc"),"parse retry after");
    // Pause after all worker checks. The verified frame is the only caller
    // allowed to consume the offer. No external endpoint is contacted.
    for(unsigned sequence=0;sequence<3;++sequence){
        cr::Startup live;activate(live);
        live.close=&CountClose;closedRequests=0;
        std::atomic<unsigned> sends{},admissions{};
        std::atomic<bool> finished{};
        DWORD result=999;
        const auto fake=[&](HINTERNET,const wchar_t*,DWORD,void*,DWORD,DWORD,DWORD_PTR)->BOOL{
            ++sends;return TRUE;
        };
        std::jthread sender([&]{
            cr::HttpTransport<decltype(fake)> transport{fake};
            cr::Attempt request{live,GetTickCount64()+2000};
            result=transport({L"localhost",L"/offline"},cr::Bytes{1},request,[&]{
                ++admissions;return request.Active();
            }).code;
            finished=true;
        });
        const auto deadline=GetTickCount64()+2500;
        while(!live.offered.load()&&!finished&&GetTickCount64()<deadline){
            live.Observe(true,true,false,3);Sleep(1);
        }
        const bool offered=live.offered.load()!=nullptr;
        if(sequence==1)live.Dispatch(); // In flight, no completion.
        if(sequence==2&&offered)live.Dispatch(UINT64_MAX);
        live.Stop();
        const auto immediate=closedRequests.load();
        live.Dispatch(); // A resumed stale offer must not send.
        sender.join();
        Require(offered&&admissions==1&&sends==(sequence==1?1u:0u)&&!result&&
                immediate==1&&closedRequests==1&&!live.idle.load(),"revoked, outstanding and expired submissions");
    }
    std::puts("PASS worker paused after final check, in-flight handle closed once and queued deadline refused");
    std::puts("PASS shared lobby and crash request lifetime, production send boundary and cancelled wait");
    std::puts("PASS departure at send, cancellation wake, deadline, shutdown and irreversible gameplay cutoff");
    for(unsigned i=0;i<7;++i)next(6000+i);
    const auto reports=cr::Reports(root);
    Require(reports.size()==5&&cr::Created(reports.back())==6002&&cr::Created(reports.front())==6006&&
        !fs::exists(first)&&Read(unrelated)=="player","retain five and protect matching unrelated names");
    const auto held=reports.back();
    {
        cr::File locked;Require(locked.Open(held,GENERIC_READ),"lock oldest during prune");
        next(7000);
    }
    Require(cr::Reports(root).size()==6,"simulate retention overflow");
    const auto before=calls;
    cr::Pass bounded;cr::Startup admitted;activate(admitted);LiveFrames activePass(admitted);
    bounded.Run(root,ini,140,admitted,simulate);bounded.Run(root,ini,140,admitted,simulate);
    Require(transportValid&&calls==before+5&&bounded.tried==5,"five maximum despite overflow");
    cr::Prune(root);
    Require(cr::Reports(root).size()==5&&fs::exists(unrelated),"retry locked retirement");
    const auto oversized=cr::Reports(root).front();
    std::ofstream(oversized,std::ios::binary|std::ios::app)<<std::string(cr::UploadLimit,'x');
    cr::Claim invalid;
    Require(!invalid.Open(oversized),"oversize replacement rejected");
    const auto birth=fx::Birth(GetCurrentProcess());
    const auto refuse=+[](ULONG,PVECTORED_EXCEPTION_HANDLER)->PVOID{return nullptr;};
    Require(!cr::StartCapture(birth,std::string(64,'a'),std::string(64,'b'),false,refuse)&&
            !cr::capture.load()&&!cr::observer&&!cr::mappingLifetime,"observer refusal leaves no channel");
    Require(cr::StartCapture(birth,std::string(64,'a'),std::string(64,'b'),false),"observer installation");
    auto reportMapping=OpenFileMappingW(FILE_MAP_READ,FALSE,cr::MappingName(GetCurrentProcessId(),birth).c_str());
    Require(reportMapping!=nullptr,"helper can open the named channel after StartCapture returns");
    CloseHandle(reportMapping);
    {cr::MenuLifetime declined;declined.Start(folder,ini,birth,false);}
    Require(!cr::observing&&!cr::observer&&!cr::capture.load(),"unsupported lookup and startup refusal retire callbacks");
    std::puts("PASS rotation overflow, stale ownership, size cap, observer refusal and startup retirement");
}
// Isolated fixture process. The existing helper sees the same passive exception
// notification followed by either a normal exit or the matching exit code.
inline void FirstChance(){
    __try {RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);}
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
inline int Child(std::string_view kind){
    const auto dir=fs::current_path();
    cr::StartCapture(fx::Birth(GetCurrentProcess()),std::string(64,'a'),std::string(64,'b'),true);
    if(fx::Start(dir,dir/fx::HelperName))return 81;
    cr::Status(true,true,4);
    const auto now=GetTickCount64();
    fx::Encounter(1,now);fx::Frame(now);
    fx::Span callback(fx::Op::Callback);
    if(kind=="freeze"){Sleep(4800);return 0;}
    Sleep(800);
    FirstChance();
    if(kind=="negative")return -1;
    if(kind=="crash")ExitProcess(EXCEPTION_ACCESS_VIOLATION);
    return 0;
}
}
