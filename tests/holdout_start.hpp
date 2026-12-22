#pragma once
#include "encounter_spawn.hpp"
#include "wave_gate.hpp"

namespace holdout_start_tests {
namespace m=standalone::r97_melee;
using namespace r40_wave_tests;
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
using Packet=std::vector<std::uint8_t>;
constexpr Id limit=encounter_join::MaxHoldMs;
struct Wire {
    nr_enemy::Signer auth{encounter_join::Digest{}};
    nr_enemy::Link guest;
    explicit Wire(nr_enemy::Link link):guest(link){}
    Packet Send(m::Messages& source,Id scope,bool host,Id now){
        auto link=guest;link.host=host;link.at=now;
        Packet p;
        auto sign=[&](Bytes b){return auth.Mac(b);};
        auto tx=[&](Bytes b){if(b[6]==0xfe)p.assign(b.begin(),b.end());return true;};
        source.Send<m::PlayerCatalogue::IncludeEscapeRoots>(link,scope,now,sign,tx,true);
        return p;
    }
    void Receive(m::Messages& peer,Id scope,bool host,Id now,const Packet& p){
        auto link=guest;link.host=host;link.at=now;
        auto verify=[&](Bytes b,Bytes tag){
            const auto mac=auth.Mac(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        };
        Check(p.size()==72&&peer.Receive(p,link,scope,now,verify),"routed Defense capability");
    }
};
inline void Pair(bool guestFirst,m::Messages& g,Id gs,nr_enemy::Link link,Id t){
    Wire wire(link);
    m::Messages h{m::Stream::PlayerDodges};constexpr Id hs=12;
    Check(wire.Send(h,hs,true,t).empty(),"no offer outside Defense");
    h.PrepareHoldout(hs,50);g.PrepareHoldout(gs,50);
    const auto prep=wire.Send(h,hs,true,t);wire.Receive(g,gs,false,t,prep);
    wire.Receive(h,hs,true,t,wire.Send(g,gs,false,t));
    if(guestFirst){
        Check(g.WaitHoldout(gs,false,t+1,limit),"early guest waits");
        wire.Receive(h,hs,true,t+2,wire.Send(g,gs,false,t+2));
    }else Check(h.WaitHoldout(hs,true,t+1,limit),"early host waits");
    const auto end=t+11538;
    Check(h.WaitHoldout(hs,true,end,limit),"host cannot release on guest readiness alone");
    auto lost=wire.Send(h,hs,true,end);
    Check(!lost.empty(),"host announces readiness");
    auto bad=lost;bad.back()^=1;wire.Receive(g,gs,false,end,bad);
    ++wire.guest.encounter;wire.Receive(g,gs,false,end,lost);--wire.guest.encounter;
    Check(g.WaitHoldout(gs,false,end,limit),"bad tag and other encounter cannot start the guest");
    wire.Receive(g,gs,false,end+125,wire.Send(h,hs,true,end+125));
    wire.Receive(g,gs,false,end+125,prep);
    Check(!g.WaitHoldout(gs,false,end+126,limit)&&g.PairedHoldout(gs),"guest starts on reissued ready despite reorder");
    Check(!wire.Send(g,gs,false,end+127).empty()&&h.WaitHoldout(hs,true,end+128,limit),"lost guest release keeps host closed");
    wire.Receive(h,hs,true,end+252,wire.Send(g,gs,false,end+252));
    Check(!h.WaitHoldout(hs,true,end+253,limit)&&h.PairedHoldout(hs),"host starts after guest commitment");
    wire.Receive(g,gs,false,end+254,wire.Send(h,hs,true,end+254));
    Check(wire.Send(g,gs,false,end+4000).empty(),"finished exchange goes quiet");
    h.PrepareHoldout(hs+1,50);
    Check(!h.PairedHoldout(hs)&&!h.WaitHoldout(hs+1,true,end+255,limit)&&!h.PairedHoldout(hs+1),
          "old peer and scope change keep local stock behavior");
    m::Messages late{m::Stream::PlayerDodges};
    late.PrepareHoldout(gs,50);wire.Receive(late,gs,false,t,prep);
    Check(late.WaitHoldout(gs,false,t,limit)&&!late.WaitHoldout(gs,false,t+limit,limit)&&late.PairedHoldout(gs),
          "an advertised peer retains birth authority after the start deadline");
}
inline void Recovery(nr_enemy::Link link){
    using Result=m::Messages::DefenseResult;
    for(bool hostFirst:{true,false})for(bool firstPoll:{true,false}){
        Wire wire(link);
        m::Messages h{m::Stream::PlayerDodges},g{m::Stream::PlayerDodges};
        h.PrepareHoldout(12,12);g.PrepareHoldout(18,24);
        wire.Receive(h,12,true,250,wire.Send(g,18,false,100));
        wire.Receive(g,18,false,400,wire.Send(h,12,true,250));
        auto& early=hostFirst?h:g;
        const Id scope=hostFirst?12:18;
        if(!firstPoll)Check(early.WaitHoldout(scope,hostFirst,3600,limit),"first wait");
        Check(early.HoldoutScope(scope)==scope&&early.WaitHoldout(scope,hostFirst,4000,limit,false),
              "stale sample cannot abandon a prepared track");
        Check(early.WaitHoldout(scope,hostFirst,4016,limit),"resume after stale poll");
        Check(h.WaitHoldout(12,true,4800,limit),"wait for guest commitment");
        wire.Receive(g,18,false,4950,wire.Send(h,12,true,4800));
        Check(!g.WaitHoldout(18,false,4960,limit)&&g.HoldoutGuestGoal(18)==12,"use host setup despite lease split");
        wire.Receive(h,12,true,5110,wire.Send(g,18,false,4960));
        Check(!h.WaitHoldout(12,true,5120,limit)&&h.PairedHoldout(12),"both starts recovered");
        auto step=[&](Id t,Id slots,bool live=false){return g.HoldoutProgress(18,t,slots,live,limit);};
        Check(step(5200,11)==Result::Stock&&step(5200+limit-1,11)==Result::Stock,"no early stall");
        Check(step(5200+limit,12)==Result::Stock&&step(5200+2*limit,12,true)==Result::Stock,"progress and a live fight renew");
        const Id t=5201+2*limit;
        Check(step(t,12)==Result::Stock&&step(t+limit,12)==Result::Stalled&&
              step(t+240000,12)==Result::Stalled&&g.PairedHoldout(18),"real stall cannot create guests or award success");
        h.FinishHoldout(12,t+240001);
        auto lost=wire.Send(h,12,true,t+240001);
        auto bad=lost;bad.back()^=1;
        wire.Receive(g,18,false,t+240151,bad);
        Check(step(t+240152,12)==Result::Stalled,"invalid completion ignored");
        wire.Receive(g,18,false,t+240300,wire.Send(h,12,true,t+240150));
        Check(step(t+240300,12,true)==Result::Wait&&step(t+240301,12,true)==Result::Wait,
              "signed finish stays pending throughout a local move");
        Check(step(t+240301,12)==Result::Complete&&g.HoldoutProgress(19,t+240301,12,false,limit)==Result::Stock,
              "only the matching signed finish can recover missing credit");
        g.FinishHoldout(18,t+240302);
        Check(step(t+240303,12)==Result::Stock,"no second completion");
    }
    namespace nj=native_join;
    nj::Shared guest;guest.entryReturnSupported=true;
    guest.flow.Join(true,true,10);auto ticket=guest.flow.Attempt();
    guest.flow.Available(ticket,true,true);guest.flow.CharacterConfirmed(20);guest.flow.Connected(ticket,30);
    guest.flow.Rules(ticket,true,true,40);guest.flow.StartRun();guest.flow.Observe(nj::Scene::Hub,true,true);
    guest.Fail(nj::Failure::HoldoutWait);
    Check(guest.leavePending&&guest.EntryReturnCurrent()&&guest.flow.Error()==nj::Failure::HoldoutWait,
          "stall queues signed leave and return through the existing frame callback");
    guest.NewRun();Check(!guest.EntryReturnCurrent(),"return never follows a new attempt");
    std::puts("PASS r742 stale opening polls, split goals, host finish and stalled Holdout return");
}
inline void Presence(nr_enemy::Link link){
    using Result=m::Messages::DefenseResult;
    for(bool host:{false,true})for(bool polling:{false,true}){
        link.host=host;
        Wire wire(link);
        m::Messages local{m::Stream::PlayerDodges},other{m::Stream::PlayerDodges};
        local.PrepareHoldout(18,24);other.PrepareHoldout(12,12);
        wire.Receive(local,18,host,1000,wire.Send(other,12,!host,850));
        if(polling)Check(local.WaitHoldout(18,host,5600,limit),"wait before Hello expiry");
        auto gap=link;gap.connected=false;
        local.HoldoutLink(18,link,gap,true);
        Check(local.HoldoutPaused(19)&&local.HoldoutScope(19)==18&&local.WaitHoldout(19,host,6000,limit,false),
              "the original script can poll inside a Hello gap");
        local.HoldoutLink(19,gap,link,true);
        Check(!wire.Send(local,20,host,6016).empty()&&local.HoldoutScope(20)==18&&
              local.WaitHoldout(20,host,6016,limit),"first new send keeps the original decision");
        Check(!other.WaitHoldout(12,!host,7200,limit),"opposite seat starts");
        wire.Receive(local,20,host,7950,wire.Send(other,12,!host,7200));
        Check(!local.WaitHoldout(20,host,7952,limit)&&local.PairedHoldout(20)&&local.HoldoutGuestGoal(20)==12,
              "retained goal and birth guard after a delayed start");
        other.FinishHoldout(12,8000);
        wire.Receive(local,20,host,8150,wire.Send(other,12,!host,8000));
        local.HoldoutLink(20,link,gap,true);
        Check(local.HoldoutProgress(21,8151,12,false,limit)==Result::Wait,"pause before success");
        local.HoldoutLink(21,gap,link,true);
        wire.Send(local,22,host,8160);
        Check(local.HoldoutProgress(22,8160,12,true,limit)==Result::Wait&&
              local.HoldoutProgress(22,9400,12,false,limit)==Result::Complete,"finish survives second gap");
        for(unsigned change=0;change<7;++change){
            m::Messages separate{m::Stream::PlayerDodges};
            separate.PrepareHoldout(18,24);
            separate.HoldoutLink(18,link,gap,true);
            auto next=link;
            switch(change){
            case 0:++next.hostBoot;break;
            case 1:++next.joinBoot;break;
            case 2:++next.run;break;
            case 3:++next.encounter;break;
            case 4:next.host=!host;break;
            case 5:next.enabled=false;break;
            }
            separate.HoldoutLink(19,gap,next,change!=6);
            Check(!separate.HoldoutScope(20)&&wire.Send(separate,20,host,6016).empty(),
                  "new pairing, seat, board, encounter or revoked start discards preparation");
        }
    }
    std::puts("PASS r742 pending finish, Hello expiry and genuine Holdout room changes");
}
inline void Requests(){
    wave_gate_fixture::Driver d;
    Recovery(d.link);
    Presence(d.link);
    auto scope=en::scopeVersion.load();const auto start=d.now;
    m::Messages first{m::Stream::PlayerDodges};
    Pair(true,first,18,d.link,start);
    Pair(false,m::playerDodges,scope,d.link,start);
    auto gap=d.link;gap.connected=false;
    m::playerDodges.HoldoutLink(scope,d.link,gap,true);
    ++en::scopeVersion;en::channel.LinkState(gap);
    const auto original=en::originalSpawn.exchange(NativeFixture::Script);
    const Id args[]{Runner,900,0,0,1};
    Id result[2]{1,0};
    Check(en::SpawnImpl(result,5,args,&d.fixture,encounter_join::VmCallSite)==result&&!result[0]&&!d.fixture.calls,
          "disconnected fallback cannot construct a guest-only wave");
    en::originalSpawn.store(original);
    m::playerDodges.HoldoutLink(scope+1,gap,d.link,true);
    scope=++en::scopeVersion;en::channel.LinkState(d.link);
    Wire(d.link).Send(m::playerDodges,scope,false,start+11999);
    Check(m::playerDodges.PairedHoldout(scope),"constructor guard survives recovery");
    standalone::encounter_scaling::ObserveMode(scope,2);
    standalone::infected_archetype::registry.Begin(scope);
    standalone::infected_archetype::registry.Observe(scope,Runner,encounter_start::Sid("infected-runner"));
    auto t=start+12000;
    for(unsigned i=0;i<2;++i){
        Check(d.Try(t,Runner)&&d.Try(t+14999,Runner)&&!d.Try(t+15000,Runner)&&!d.out&&!d.fixture.calls,
              "two expired guest calls create no local enemies");
        t+=15016;
    }
    Check(d.Receive(Record(0),t)&&!d.Try(t,Runner)&&d.out&&d.fixture.calls==1,"late signed birth constructs once");
    auto closed=Record(1);closed.terminal=true;
    Check(d.Receive(closed,t+10)&&!d.Try(t+10,Runner)&&!d.out&&d.fixture.calls==1,"closed birth stays closed");
}
inline void Run(const std::filesystem::path& dir,const std::filesystem::path& output){
    namespace vm=standalone::assault_director::script;
    namespace action=vm::spawn_action;
    namespace buddy=standalone::encounter_buddy;
    Requests();
    buddy_tests::Module manager(dir/"ss-prep-defense-manager.bin");
    const auto schema=manager.Export(buddy::Defense);
    const auto& site=action::defenseStart;
    vm::Slot slot{};
    Check(vm::scaling_vm::LocateRule(schema,site.route,slot),"stock Defense transition");
    auto* fn=reinterpret_cast<const vm::Lambda*>(slot.original);
    const auto first=*reinterpret_cast<const Id*>(fn->code);
    const auto offset=static_cast<unsigned>(fn->code-manager.Base());
    manager.Write(offset,first^1);
    Check(!action::Ensure(schema,site)&&*reinterpret_cast<const Id*>(slot.address)==slot.original,"foreign transition refused");
    manager.Write(offset,first);
    action::Resolve(schema,site.route.moduleId);
    Check(action::defenseStartInstalled&&action::Ensure(schema,site)&&buddy::HoldoutLayout(manager.Base(),schema),
          "both verified actions preserve the Defense graph");
    fn=reinterpret_cast<const vm::Lambda*>(*reinterpret_cast<const Id*>(slot.address));
    auto emit=[&](unsigned offset,const char* name){
        auto* actionFn=reinterpret_cast<const vm::Lambda*>(*reinterpret_cast<const Id*>(manager.Base()+offset));
        std::ofstream stream(output.parent_path()/name,std::ios::binary);
        stream.write(reinterpret_cast<const char*>(&actionFn->count),4);
        stream.write(reinterpret_cast<const char*>(actionFn->code),static_cast<std::streamsize>(8*((actionFn->size-12)/4)));
        Check(stream.good(),"export installed Defense action");
    };
    emit(0xa7a8,"success.bin");emit(0xa4f0,"track-stock.bin");
    auto lookup=[&](Id id){return manager.Export(id);};
    auto exchange=[](const vm::Slot& s,bool restore){return vm::Exchange(s,restore);};
    const auto stockTrack=*reinterpret_cast<const Id*>(manager.Base()+0xa4f0);
    Check(buddy::ConfigureHoldout(lookup,exchange,true,nullptr)&&buddy::HoldoutLayout(manager.Base(),schema),
          "director before buddy selection");
    const auto sharedTrack=*reinterpret_cast<const Id*>(manager.Base()+0xa4f0);
    Check(sharedTrack!=stockTrack,"buddy transaction selects its own director");
    emit(0xa4f0,"track.bin");
    Check(buddy::ConfigureHoldout(lookup,exchange,false,nullptr)&&
          *reinterpret_cast<const Id*>(manager.Base()+0xa4f0)==stockTrack,"restore solo track");
    buddy_tests::Module other(dir/"ss-prep-defense-manager.bin");
    auto otherLookup=[&](Id id){return other.Export(id);};
    Check(buddy::ConfigureHoldout(otherLookup,exchange,true,nullptr),"buddy before director");
    action::Resolve(other.Export(buddy::Defense),site.route.moduleId);
    Check(action::defenseStartInstalled&&buddy::HoldoutLayout(other.Base(),other.Export(buddy::Defense))&&
          *reinterpret_cast<const Id*>(other.Base()+0xa4f0)==sharedTrack&&
          buddy::ConfigureHoldout(otherLookup,exchange,false,nullptr),"both load orders select and restore the same track");
    const auto marker=*reinterpret_cast<const Id*>(manager.Base()+0xa320);
    manager.Write(0xab18,marker);
    Check(!buddy::HoldoutLayout(manager.Base(),schema),"wrong registered action cannot substitute for Defense start");
    std::ofstream file(output,std::ios::binary);
    file.write(reinterpret_cast<const char*>(&fn->count),4);
    file.write(reinterpret_cast<const char*>(fn->code),static_cast<std::streamsize>(8*((fn->size-12)/4)));
    Check(file.good(),"export Defense transition for VM replay");
    std::puts("PASS r742 paired Holdout opening, timeout, late slot, scope and Defense layout");
}
}
