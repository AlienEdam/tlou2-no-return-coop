// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/lib/join-run/direct_service.hpp"
#include "../src/lib/join-run/flow.hpp"
#include "../src/crash_menu.hpp"
#include "../src/crash_upload.hpp"
#include "../tools/application_error.hpp"
#include "../src/crash_freeze.hpp"
#include "../src/freeze_worker.hpp"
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
inline std::atomic<bool> holdClose{};
inline BOOL WINAPI CountClose(HINTERNET h){
    ++closedRequests;
    const auto end=GetTickCount64()+2500;
    while(holdClose&&GetTickCount64()<end)Sleep(1);
    return WinHttpCloseHandle(h);
}
struct LiveFrames {
    // Real channels live in shared memory. Keep the large private record
    // books off the fixture's default Windows thread stack as well.
    std::unique_ptr<cr::Capture> channelStorage=std::make_unique<cr::Capture>();
    cr::Capture& state=*channelStorage;
    native_join::NetworkActivity activity;
    cr::UploadWindow gate{state,GetCurrentProcess(),{}};
    std::jthread heartbeat;
    void Frame(){
        const auto now=GetTickCount64();
        state.PublishWindow(now,activity,now);
    }
    LiveFrames(){
        activity.Initialize(+[]{});state.allowed=true;Frame();
        heartbeat=std::jthread([this](std::stop_token stop){
            while(!stop.stop_requested()){Frame();Sleep(10);}
        });
    }
};
inline void WindowCases(){
    auto channelStorage=std::make_unique<cr::Capture>();
    auto& channel=*channelStorage;
    channel.allowed=true;
    cr::UploadWindow gate{channel,GetCurrentProcess(),{}};
    Require(!gate.Alive(),"no upload before menu and session evidence");
    native_join::NetworkActivity idle,unknown;
    auto unverifiedStorage=std::make_unique<cr::Capture>();
    auto& unverified=*unverifiedStorage;
    unverified.PublishWindow(1000,unknown,1000);
    Require(!unverified.WindowOpen(1000)&&idle.Initialize(+[]{}),"unknown service refuses, initialized service idle");
    channel.PublishWindow(1000,idle,1000);
    Require(channel.WindowOpen(1250)&&!channel.WindowOpen(1251),"expired frame or session signal");
    channel.PublishWindow(1252,idle,1252);
    Require(!channel.WindowOpen(1252),"late operator cannot renew an expired window");
    idle.Begin();
    Require(!idle.Idle()&&!idle.Initialize(+[]{}),"service activation cannot return to startup");
    LiveFrames live;
    Require(live.gate.Alive(),"fresh solo permission");
    live.state.allowed=false;
    Require(!live.gate.Alive(),"consent withdrawn");
    live.state.allowed=true;
    cr::ProfileHandle exited;
    exited.h=CreateEventW(nullptr,TRUE,TRUE,nullptr);
    Require(exited.h&&!cr::UploadWindow{live.state,exited.h,{}}.Alive(),"parent exit cancels the helper");
    std::puts("PASS helper window requires fresh solo status, consent and a live parent");
}
inline void LobbyCases(){
    struct Poller {
        native_join::direct::Path path;
        struct Lobby {enum class Phase{Off,Publishing,Ready,Lookup,Joining,Unknown};Phase phase{};} lobby;
    } service;
    using Phase=Poller::Lobby::Phase;
    for(auto phase:{Phase::Publishing,Phase::Ready,Phase::Lookup,Phase::Joining,Phase::Unknown}){
        native_join::NetworkActivity activity;
        Require(activity.Initialize(+[]{})&&activity.IdleLocked(service),"idle lobby control");
        service.lobby.phase=phase;
        Require(!activity.IdleLocked(service),"lobby work without a direct peer is active");
        service.lobby.phase=Phase::Off;
        Require(!activity.IdleLocked(service),"stopping lobby polling cannot reopen the window");
    }
    std::puts("PASS short invite publication, host polling and guest lookup end idle before a peer exists");
}
inline void InviteCases(const fs::path& folder,const fs::path& ini,cr::Snapshot snap){
    namespace nj=native_join;
    const auto root=folder/L"invite";
    auto channelStorage=std::make_unique<cr::Capture>();
    auto& channel=*channelStorage;
    auto* saved=cr::capture.exchange(&channel);
    struct Restore {
        cr::Capture* original;
        ~Restore(){cr::capture.store(original);}
    } restore{saved};
    channel.allowed=true;
    auto& activity=nj::networkActivity;
    nj::direct::Service host;
    nj::Flow flow;
    Require(activity.Initialize(&cr::CloseWindow)&&activity.IdleLocked(host),"fresh idle host");
    const auto beat=[&]{
        const auto now=GetTickCount64();
        channel.PublishWindow(now,activity,now);
    };
    const cr::UploadWindow gate{channel,GetCurrentProcess(),{}};
    snap.stamp=9000;
    const auto first=cr::Save(root,ini,snap);
    beat();
    const auto heartbeatAt=GetTickCount64();
    Require(!first.empty()&&gate.Alive(),"idle host may send");
    unsigned calls{};
    bool allowed{},cancelled{};
    cr::Pass pass;
    pass.Run(root,ini,101,gate,[&](const auto&,const auto&,cr::Attempt& attempt,auto ready){
        ++calls;
        allowed=ready();
        host.Begin(false,{},0,100);
        cancelled=!attempt.Active()&&!ready();
        return cr::Result{};
    });
    const auto verifyHost=[&](bool ok,const char* condition){
        if(!ok)std::fprintf(stderr,"Direct host after %llu ms: calls=%u tried=%llu ready=%d cancelled=%d\n",
            GetTickCount64()-heartbeatAt,calls,static_cast<unsigned long long>(pass.tried),int(allowed),int(cancelled));
        Require(ok,condition);
    };
    verifyHost(calls==1,"direct host sender invoked once");
    verifyHost(pass.tried==1,"direct host reserves one attempt");
    verifyHost(allowed,"direct host send ready before cancellation");
    verifyHost(cancelled,"direct host cancels outstanding work before pairing");
    verifyHost(!gate.Alive(),"direct host closes upload window");
    verifyHost(host.Hosting(),"direct host starts hosting");
    verifyHost(flow.State()==nj::Stage::Solo&&!flow.Paired(),"direct host remains unpaired");
    const join_flow::Endpoint remote{0x08080808,41000},local{0x09090909,42000};
    nj::direct::Path guest;
    guest.Begin(true,host.path.secret,100);
    host.path.Receive(remote,guest.Packet(1,{}),200,[&](auto,auto challenge){
        guest.Receive(local,challenge,201,[&](auto,auto reply){
            if(reply[5]==3)host.path.Receive(remote,reply,202,[](auto,auto){});
        });
    });
    unsigned probes{};
    host.path.Tick(401,[&](auto to,auto){if(to==remote)++probes;});
    Require(host.path.peer==remote&&probes==1&&!host.path.paired&&flow.State()==nj::Stage::Solo,
            "reachable guest and periodic probe before formal pairing");
    snap.stamp=9001;
    const auto late=cr::Save(root,ini,snap);
    const auto again=[&]{
        beat();
        pass.Run(root,ini,101,gate,[&](const auto&,const auto&,auto&,auto){++calls;return cr::Result{200};});
    };
    again();host.Clear();again();
    cr::Claim lateClaim,firstClaim;
    Require(!activity.IdleLocked(host)&&!gate.Alive()&&calls==1&&pass.tried==1&&lateClaim.Open(late)&&
            !lateClaim.row.attempts&&lateClaim.row.pending&&firstClaim.Open(first)&&firstClaim.row.attempts==1&&
            firstClaim.row.pending,"late report untouched, outstanding reservation retained, no reopening after cancel");
    std::puts("PASS idle host, direct invite, reachable unpaired guest, late report and cancellation back to Solo");
}
inline void SlowTransport(){
    // Model a native start which already owns the request, a pending
    // operation and a synchronous close. The publisher never waits for them.
    for(unsigned sequence=0;sequence<4;++sequence){
        LiveFrames live;
        closedRequests=0;holdClose=sequence==2;
        std::atomic<unsigned> sends{},admissions{};
        std::atomic<bool> release{},finished{};
        const auto fake=[&](HINTERNET,const wchar_t*,DWORD,void*,DWORD,DWORD,DWORD_PTR)->BOOL{
            ++sends;
            const auto end=GetTickCount64()+2500;
            while(sequence==1&&!release&&GetTickCount64()<end)Sleep(1);
            return TRUE;
        };
        std::jthread worker([&]{
            cr::HttpTransport<decltype(fake)> transport{fake,&CountClose};
            cr::Attempt attempt{live.gate,GetTickCount64()+cr::RequestMs};
            transport({L"localhost",L"/offline"},cr::Bytes{1},attempt,[&]{
                ++admissions;
                if(sequence==0)live.state.CloseWindow();
                return true;
            });
            finished=true;
        });
        const auto deadline=GetTickCount64()+2800;
        while(!sends&&!finished&&GetTickCount64()<deadline)Sleep(1);
        cr::Startup frame;
        const auto begin=GetTickCount64();
        for(unsigned i=0;i<1000;++i)frame.Observe(true,true,false,3);
        frame.Stop();live.state.CloseWindow();
        const auto elapsed=GetTickCount64()-begin;
        if(sequence==2)while(!closedRequests&&GetTickCount64()<deadline)Sleep(1);
        const bool blocked=(sequence!=1&&sequence!=2)||!finished;
        for(unsigned i=0;i<1000;++i)live.Frame();
        const bool stillClosed=!live.gate.Alive();
        release=true;holdClose=false;
        worker.join();
        Require(blocked&&stillClosed&&elapsed<250&&finished&&admissions==1&&closedRequests==1&&
                sends==(sequence?1u:0u)&&GetTickCount64()-begin<500,"frame progress, single close and cancellation");
    }
    LiveFrames live;
    cr::Attempt attempt{live.gate,GetTickCount64()+cr::RequestMs};
    unsigned calls{};
    const auto refuse=[&]{++calls;return true;};
    cr::Transport{}({L"localhost",L"/offline"},cr::Bytes(cr::PostLimit+1),attempt,refuse);
    Require(!calls&&cr::PostLimit==32768&&cr::RequestMs==1800,"oversized POST refused before transport");
    std::puts("PASS stalled helper send and close leave frames free, pending cancellation closes once, 32 KiB cap");
}
inline void Run(const fs::path& folder){
    const auto root=folder/L"NoReturnCrashReports",ini=folder/L"NoReturnCoop.ini";
    fs::create_directories(folder);
    Require(!fs::exists(root)&&!fs::exists(ini),"test requires its own new folder");
    Require(cr::Ask(ini)&&!cr::Enabled(ini),"fresh install defaults to no");
    {
        std::ofstream file(ini);
        file<<"[NoReturnCoop]\nCrashUpload=0\nEnemyCopyMotion=hybrid\nHostMotionTiming=MySecret\n"
              "PartnerLoadPackages=1\nHitSkinRibbon=1.2.3.4\nUser=MySecret\nGame=D:\\Users\\MySecret\\game\n"
              "Lobby=JOIN-K79BG\nPeer=fe80::abc7\nSteamId=76561198012345678\nEpic=private-account\n"
              "Computer=DESKTOP-PRIVATE\nCrashUploadDsn=https://deadbeef@o123.ingest.us.sentry.io/456\n";
    }
    Require(cr::Ask(ini)&&cr::Consent(ini,false)&&!cr::Ask(ini)&&!cr::Enabled(ini),"decline persists once");
    auto ring=std::make_unique<fx::Shared>();
    ring->events.Put({101,77,3,4,5,6,7,8,76561198012345678ULL,10,11,12,13,2,1,2});
    auto stateStorage=std::make_unique<cr::Capture>();
    auto& state=*stateStorage;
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
    {
        namespace fault=cr::fault;
        // A prior handled observation must not qualify the exit or supply a
        // different location when Windows identifies the actual fault.
        constexpr DWORD pid=17;
        const fault::Event event{pid,state.birth,EXCEPTION_ILLEGAL_INSTRUCTION,0x1246244,modules[0].path.c_str()};
        Require(!fault::Eligible(0,{})&&!fault::Eligible(std::nullopt,{})&&
            !fault::Match(event,pid+1,state.birth,modules).code&&
            !fault::Match(event,pid,state.birth+1,modules).code,"handled fault or another launch");
        const auto marker=fault::Match(event,pid,state.birth,modules);
        const auto confirmed=fault::Report(marker,state,0,modules,false);
        Require(fault::Eligible(0,marker)&&fault::Eligible(std::nullopt,marker)&&
            confirmed.code==event.code&&cr::Site(confirmed)=="tlou-ii.exe+0x1246244","wrong fault selected");
        auto missing=event;missing.offset=modules[0].size;
        Require(cr::Site(fault::Report(fault::Match(missing,pid,state.birth,modules),state,0,modules,true))=="unknown",
            "invalid event offset used a handled PC");
        const auto crash=record.ExceptionCode;
        state.ready=1;
        auto emptyStorage=std::make_unique<cr::Capture>();
        auto& empty=*emptyStorage;
        empty.ready=1;empty.birth=state.birth;
        Require(fault::NeedsLookup(0,&state,state.birth)&&fault::NeedsLookup(std::nullopt,&state,state.birth)&&
            !fault::NeedsLookup(crash,&state,state.birth)&&!fault::NeedsLookup(0,nullptr,state.birth)&&
            !fault::NeedsLookup(0,&empty,state.birth)&&!fault::NeedsLookup(0,&state,state.birth+1),"lookup gates");
        auto calls=std::make_shared<std::atomic<unsigned>>(0);
        DWORD error{};
        const auto start=fault::Clock::now();
        const auto late=fault::Find(pid,state.birth,modules,error,
            [calls,marker](DWORD,std::uint64_t,const auto&,DWORD&,auto){
                if(++*calls==1)return fault::Marker{};
                Sleep(1800);return marker;
            });
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(fault::Clock::now()-start);
        Require(*calls==2&&!late.code&&error==ERROR_TIMEOUT&&elapsed>=fault::LookupBudget&&
                elapsed<fault::LookupBudget+std::chrono::milliseconds(220),"stalled retry exceeded total deadline");
        std::cout<<"PASS r578 crash or missing hint skips lookup, stalled retry timed out after "<<elapsed.count()<<" ms\n";

        const auto original=fault::Report(marker,state,crash,modules,true);
        Require(fault::Eligible(crash,{})&&original.format==1&&original.code==crash&&
            cr::Site(original)=="tlou-ii.exe+0x1608bbb"&&
            cr::Site(fault::Report({crash},state,crash,modules,true))==cr::Site(original)&&
            cr::Site(fault::Report(marker,state,crash,modules,false))=="unknown","event replaced crash exit");
        std::puts("PASS r578 crash exit retains code and unconfirmed recent site despite conflicting or incomplete event");

        const auto config=folder/L"offline.ini";
        fs::copy_file(ini,config);
        auto readRow=[](const fs::path& path){
            cr::Claim claim;Require(claim.Open(path),"read saved report");return claim.row;
        };
        for(bool enabled:{false,true}){
            Require(cr::Consent(config,enabled),"fixture consent");
            state.allowed=enabled;state.observedAllowed=enabled;
            const auto dir=folder/(enabled?L"enabled":L"disabled");
            auto save=[&](const cr::Incident& report,DWORD code,bool recent,unsigned when){
                const bool allowed=fault::AllowUpload(report,state,recent);
                const auto path=cr::Save(dir,config,cr::SnapshotOf(report,state,*ring,allowed,when,code));
                Require(!path.empty()&&readRow(path).pending==DWORD(allowed),"queue disagrees with helper");
                return path;
            };
            // Reproduce the original matching hint and event, even with full consent.
            auto matching=confirmed;matching.code=crash;
            const auto file=save(matching,0,false,101);
            const auto known=save(original,crash,true,102);
            const auto bytes=Read(file);
            Require(!readRow(file).pending&&cr::Multipart(readRow(file).incident).empty()&&
                bytes.find("\"exitCode\":0,")!=bytes.npos&&bytes.find("\"confirmedFatal\":true")!=bytes.npos&&
                bytes.find("\"exception\":3221225477")!=bytes.npos&&bytes.find("tlou-ii.exe+0x1246244")!=bytes.npos&&
                bytes.find("MySecret")==bytes.npos,"local confirmed ZIP metadata");
            Require(readRow(known).pending==DWORD(enabled)&&Read(known).find("\"confirmedFatal\":false")!=std::string::npos,
                    "known crash consent or evidence changed");
            state.observedAllowed=false;
            Require(!fault::AllowUpload(original,state,true)&&fault::AllowUpload(original,state,false)==enabled,
                    "known crash observation consent changed");
            // Model an old pending record, including its checksum, and a caller that wrongly requests queueing.
            const auto legacy=cr::Save(dir,config,cr::SnapshotOf(confirmed,state,*ring,true,103,0));
            Require(!readRow(legacy).pending,"archive accepted Windows-only upload");
            {
                cr::Claim claim;Require(claim.Open(legacy),"open old report");
                claim.row.pending=1;claim.next=0;
                Require(claim.Commit(),"write old pending record");
            }
            Require(cr::Consent(config,true),"opt in on later launch");
            LiveFrames live;
            unsigned sends{};
            const auto expected=cr::Multipart(readRow(known).incident);
            auto baseline=readRow(known).incident;
            baseline.locations=cr::FatalObserved(state,crash,modules,true).locations;
            Require(!expected.empty()&&expected==cr::Multipart(baseline),"known crash body");
            for(unsigned launch:{100u,101u,102u}){
                cr::Pass pass;
                pass.Run(dir,config,launch,live.gate,[&](const auto&,const auto& body,auto&,auto ready){
                    Require(ready()&&body==expected,"unexpected upload body");
                    ++sends;
                    return cr::Result{200};
                });
                Require(sends==unsigned(enabled&&launch>100)&&!readRow(file).pending&&!readRow(file).attempts&&
                    !readRow(legacy).pending&&!readRow(legacy).attempts,"Windows report queued or sent");
            }
        }
        state.allowed=false;state.observedAllowed=false;
        std::puts("PASS r578 handled exit, exact Windows launch, local-only zero exit with consent on and off, legacy queue and mock later sends");
    }
    namespace receipt=standalone::exit_receipt;
    receipt::Receipt observed{};
    unsigned queries{};
    const auto query=[&](FILETIME& end){++queries;end.dwLowDateTime=77;return true;};
    observed.wait=WAIT_FAILED;
    receipt::ExitTime(observed,80,query);
    Require(!queries&&!observed.exitTime&&!observed.timeRead&&observed.observedTime==80,"failed wait invented exit");
    observed.wait=WAIT_OBJECT_0;observed.secondWait=WAIT_TIMEOUT;
    receipt::ExitTime(observed,81,query);
    Require(!queries&&!observed.exitTime&&!observed.timeRead,"timeout invented exit");
    observed.secondWait=WAIT_OBJECT_0;
    receipt::ExitTime(observed,82,[](FILETIME&){SetLastError(ERROR_ACCESS_DENIED);return false;});
    Require(!observed.exitTime&&observed.timeRead==2&&observed.timeError==ERROR_ACCESS_DENIED,"query failure invented exit");
    receipt::ExitTime(observed,83,query);
    Require(queries==1&&observed.exitTime==77&&observed.observedTime==83&&observed.timeRead==1&&!observed.timeError,"exit time query");
    const auto recent=cr::Recent(state,record.ExceptionCode,state.observedAt+5000);
    Require(recent&&!cr::Recent(state,record.ExceptionCode,state.observedAt+5001)&&
        cr::Site(cr::FatalObserved(state,record.ExceptionCode,modules,recent))=="tlou-ii.exe+0x1608bbb","hint resampled");
    std::cout<<"PASS r575 wait failure, timeout, process time query and shared hint verdict\n";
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
        Require(g.Observe(true,true,false,3),"verified startup");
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
    {
        constexpr std::uint64_t low=0x810000,image=0x140000000,pc=image+0xa58be5;
        cr::waits::Sample jobs{};jobs.header=jobs.stable=true;jobs.count=1;
        auto& job=jobs.waits[0];job.stable=true;
        auto& counter=job.depends[0];counter.read=true;counter.address=0x920000;
        counter.fields[1]=1499;counter.fields[6]=1;
        std::array<BYTE,2048> stack{};
        CONTEXT ctx{};ctx.ContextFlags=CONTEXT_FULL;ctx.Rip=pc;ctx.Rsp=low+1536;
        const std::uint64_t av[]{EXCEPTION_ACCESS_VIOLATION,0,pc,2,0,0};
        const std::uint64_t work[]{image+standalone::retail::stability::ProcessJob,0,counter.address};
        std::memcpy(stack.data()+0x4f0,av,sizeof av);
        std::memcpy(stack.data()+1600,work,sizeof work);
        const auto hint=[&]{return cr::WorkerEvidence(stack,low,image,jobs);};
        Require(!hint(),"worker needs saved context");
        std::memcpy(stack.data(),&ctx,sizeof ctx);
        Require(hint(),"saved context agrees with outstanding job");
        struct Worker {DWORD error{};std::wstring name{L"NdJobWorkerThread 0"};CONTEXT ctx{};std::array<BYTE,2048> stack{};};
        struct Freeze {std::uint64_t beat{88},encounter{9};std::array<Worker,1> threads{};};
        Freeze early{},late{};jobs.frame=88;
        early.threads[0].error=ERROR_PARTIAL_COPY;
        late.threads[0].ctx.Rsp=low;late.threads[0].stack=stack;
        const auto sampleHint=[&]{return cr::IncidentWorkerHint(early,late,image,jobs,88,9);};
        Require(sampleHint(),"second-only saved exception with a failed first worker read");
        ++late.beat;Require(!sampleHint(),"changed freeze frame");--late.beat;
        ++early.encounter;Require(!sampleHint(),"changed encounter");--early.encounter;
        std::swap(early,late);Require(sampleHint(),"first-only witness");
        late=early;
        early.threads[0].stack[1600]^=1;late.threads[0].stack[0x4f0]^=1;
        Require(!sampleHint(),"never combine context and job from different samples");
        ++counter.address;Require(!hint(),"other job");--counter.address;
        counter.fields[6]=0;Require(!hint(),"completed job");counter.fields[6]=1;
        job.stable=false;Require(!hint(),"changing job");job.stable=true;
        stack[0x4f0+16]^=1;Require(!hint(),"unrelated saved exception");
        cr::WithWorkerHint(snap.metadata);
    }
    state.sequence=500;
    const auto zip=cr::Save(root,ini,snap);
    Require(Read(zip).find("\"event\":\"freeze\"")!=data.npos&&
            Read(zip).find("\"workerExceptionHint\":{\"status\":\"unconfirmed\"")!=data.npos&&
            Read(zip).find("CrashUpload")==data.npos&&Read(zip).find("queuedAtCapture")==data.npos&&
            Read(zip).find("uploadEffective")==data.npos&&Read(zip).find("iniUploadEnabledAndDsnPresentAtSave")==data.npos&&
            Read(zip).find("deadbeef")==data.npos,
            "worker hint preserves freeze and omits private transport fields");
    cr::LocalDiagnostic local;
    const auto localIni=folder/L"save-time.ini";
    Require(WritePrivateProfileStringW(cr::Section,L"CrashUpload",L"1",localIni.c_str())&&
            WritePrivateProfileStringW(cr::Section,L"CrashUploadDsn",L"malformed",localIni.c_str())&&
            !cr::ParseDsn(cr::Option(localIni,L"CrashUploadDsn")),"malformed destination is unusable");
    local.SaveFor(zip,localIni,true);
    WritePrivateProfileStringW(cr::Section,L"CrashUpload",L"0",localIni.c_str());
    const auto beforeExit=Read(zip);
    local.Exit(EXCEPTION_ACCESS_VIOLATION);
    Require(Read(local.path)=="{\"iniUploadEnabledAndDsnPresentAtSave\":true,\"queuedAtCapture\":true,\"exitCode\":3221225477}"&&
            Read(zip)==beforeExit,"later process exit only updates local evidence");
    Require(zip!=first&&Read(first)==data&&recordOf(zip).pending&&Read(zip).find("MySecret")==data.npos&&
            Read(zip).find("\"encounterSequence\":5")!=data.npos,"bounded immutable freeze snapshot and collision safety");
    {
        cr::Notice waiting,fallback;
        {
            cr::Claim uploading;
            Require(uploading.Open(zip)&&!waiting.Load(root,101,1000)&&waiting.retrying&&
                    !fallback.Load(root,101,1000)&&fallback.Load(root,101,3200)&&fallback.zip==first,
                    "briefly retry the locked latest record before falling back");
        }
        {
            cr::Claim next;
            Require(next.Open(first)&&!fallback.Load(root,1,3500)&&fallback.retrying&&fallback.blocked==first&&
                    fallback.retryUntil==5700,"later lock inherits expired deadline");
        }
        Require(!fallback.Load(root,1,3600)&&fallback.blocked.empty(),"notice claim did not clear");
        std::puts("PASS r549 successive locked notices have independent grace periods");
        Require(waiting.Load(root,101,1100)&&waiting.zip==zip&&recordOf(first).notice&&recordOf(zip).notice,
                "the newest unseen ZIP wins after upload releases it");
        std::puts("PASS newest busy notice wins on retry and a persistent lock permits bounded fallback");
    }
    {
        unsigned opens{};
        const auto fail=[&](const std::wstring&){++opens;return 32;};
        const auto success=[&](const std::wstring&){++opens;return 33;};
        const auto live=[](){return true;};
        Require(!cr::NoticeAction(prior,P::Folder,true,fail,live)&&
                !cr::NoticeAction(prior,P::GitHub,true,fail,live)&&recordOf(first).notice&&opens==2,
                "failed folder and browser retain notice");
        Require(!cr::NoticeAction(prior,P::Folder,true,success,[]{return false;})&&opens==2&&
                cr::NoticeAction(prior,P::Folder,true,success,live)&&recordOf(first).notice,
                "skipped action or opening folder alone retains notice");
        unsigned checks{};
        Require(!cr::NoticeAction(prior,P::GitHub,true,success,[&]{return ++checks==1;})&&
                checks==2&&recordOf(first).notice,"departure before acknowledgment");
        Require(cr::NoticeAction(prior,P::GitHub,false,fail,live)&&opens==4&&!recordOf(first).notice&&
                again.Load(root,101)&&again.zip==zip&&cr::NoticeAction(again,P::GitHub,true,success,live)&&
                !again.Load(root,101)&&Read(first)==data,"Close or successful GitHub acknowledges only named incident");
    }
    std::puts("PASS failed shell actions and departure preserve the notice until Close or successful GitHub");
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
    WindowCases();LobbyCases();InviteCases(folder,ini,snap);SlowTransport();
    {
        auto largest=incident;
        largest.release=9999999;largest.count=static_cast<DWORD>(largest.locations.size());
        DWORD longest{};
        for(DWORD i=1;i<cr::Images.size();++i)
            if(std::strlen(cr::Images[i])>std::strlen(cr::Images[longest]))longest=i;
        for(DWORD i=0;i<largest.count;++i)
            largest.locations[i]={longest,UINT32_MAX-1,UINT32_MAX,i+1};
        const auto body=cr::Multipart(largest);
        Require(cr::Valid(largest)&&body.size()>20000&&body.size()<=cr::PostLimit,"largest valid multipart body");
        std::printf("PASS 16 distinct modules and threads fit the 32 KiB POST limit (%zu bytes)\n",body.size());
    }
    unsigned calls{};
    DWORD response=200;
    bool transportValid=true;
    auto simulate=[&](const cr::Endpoint& endpoint,const cr::Bytes& body,cr::Attempt& attempt,auto ready){
        transportValid=transportValid&&attempt.Active()&&ready()&&endpoint.host==L"o123.ingest.us.sentry.io"&&
            endpoint.path==L"/api/456/minidump/?sentry_key=deadbeef";
        ++calls;
        const std::string payload(body.begin(),body.end());
        transportValid=transportValid&&body.size()<=cr::PostLimit&&payload.find("upload_file_minidump")!=payload.npos&&
            payload.find("MDMP")!=payload.npos&&payload.find("deadbeef")==payload.npos&&
            payload.find("settings.ini")==payload.npos&&payload.find("MySecret")==payload.npos;
        return cr::Result{response,response==429?1800u:0u};
    };
    auto run=[&](std::uint64_t birth){
        LiveFrames frames;cr::Pass{}.Run(root,ini,birth,frames.gate,simulate);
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
    LiveFrames activeConsumer;const auto& consumer=activeConsumer.gate;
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
    LiveFrames transitioning;const auto& leaving=transitioning.gate;
    bool invoked=false,blocked=false;
    cr::Pass{}.Run(root,ini,130,leaving,[&](const auto&,const auto&,cr::Attempt& request,auto ready){
        invoked=true;
        transitioning.state.CloseWindow();
        blocked=!ready()&&!request.Active();
        return cr::Result{};
    });
    Require(invoked&&blocked,"departure immediately before admission");
    expire(interrupted);
    LiveFrames pendingFrames;const auto& outstanding=pendingFrames.gate;
    bool waiting=false,woke=false;ULONGLONG elapsed=UINT64_MAX;
    cr::Pass{}.Run(root,ini,131,outstanding,[&](const auto&,const auto&,cr::Attempt& request,auto ready){
        waiting=ready();
        standalone_http::RequestContext callback;
        std::jthread leave([&]{Sleep(3);pendingFrames.state.CloseWindow();});
        const auto begin=GetTickCount64();
        woke=!callback.Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,request.deadline,[&]{return request.Active();});
        elapsed=GetTickCount64()-begin;
        return cr::Result{};
    });
    Require(waiting&&woke&&elapsed<500,"signal waiting request on shutdown");
    Require(!outstanding.Alive(),"return to menu cannot restart sender");
    standalone_http::RequestContext timeout;
    Require(!timeout.Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,GetTickCount64()+8,[]{return true;}),"per-attempt timeout");
    Require(cr::RetryDelay(L"120")==120&&!cr::RetryDelay(L"abc"),"parse retry after");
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
    cr::Pass bounded;LiveFrames activePass;const auto& admitted=activePass.gate;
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
    auto* sharedView=static_cast<const cr::Capture*>(MapViewOfFile(reportMapping,FILE_MAP_READ,0,0,sizeof(cr::Capture)));
    Require(sharedView&&sharedView->birth==birth,"read-only helper channel");
    auto* writer=cr::capture.load();
    writer->allowed=cr::Configured(ini);
    const auto pending=next(8000);
    native_join::NetworkActivity localIdle;
    localIdle.Initialize(&cr::CloseWindow);
    const auto when=GetTickCount64();
    writer->PublishWindow(when,localIdle,when);
    unsigned admittedCalls{};
    bool prepared{},cancelled{};
    std::atomic<bool> enteredTransport{},resume{},done{};
    std::jthread helper([&](std::stop_token stop){
        cr::UploadReports(root,ini,{*sharedView,GetCurrentProcess(),stop},
            [&](const auto&,const auto&,cr::Attempt& attempt,auto ready){
                ++admittedCalls;
                prepared=ready();
                enteredTransport=true;
                const auto until=GetTickCount64()+2500;
                while(!resume&&GetTickCount64()<until)Sleep(1);
                cancelled=!attempt.Active();
                return cr::Result{};
            });
        done=true;
    });
    const auto limit=GetTickCount64()+3000;
    while(!enteredTransport&&!done&&GetTickCount64()<limit){
        const auto tick=GetTickCount64();
        writer->PublishWindow(tick,localIdle,tick);Sleep(1);
    }
    cr::StopMenu(); // actual worker exit and game departure path
    const bool closed=sharedView->uploadWindow==cr::Capture::Closed;
    resume=true;
    if(!enteredTransport)helper.request_stop();
    helper.join();
    UnmapViewOfFile(sharedView);CloseHandle(reportMapping);
    const auto spent=recordOf(pending);
    Require(prepared&&closed&&cancelled&&admittedCalls==1&&spent.attempts==1&&spent.pending&&
            spent.lastLaunch==birth,"helper observes game closure and preserves a spent reservation");
    std::puts("PASS read-only report channel closes on real menu exit and defers reserved work to a later launch");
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
    cr::StartCapture(fx::Birth(GetCurrentProcess()),std::string(64,'a'),std::string(64,'b'),cr::Configured(dir/L"NoReturnCoop.ini"));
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
