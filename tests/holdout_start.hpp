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
    h.PrepareHoldout(hs);g.PrepareHoldout(gs);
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
    h.PrepareHoldout(hs+1);
    Check(!h.PairedHoldout(hs)&&!h.WaitHoldout(hs+1,true,end+255,limit)&&!h.PairedHoldout(hs+1),
          "old peer and scope change keep local stock behavior");
    m::Messages late{m::Stream::PlayerDodges};
    late.PrepareHoldout(gs);wire.Receive(late,gs,false,t,prep);
    Check(late.WaitHoldout(gs,false,t,limit)&&!late.WaitHoldout(gs,false,t+limit,limit)&&!late.PairedHoldout(gs),
          "bounded fallback if peer never finishes");
}
inline void Requests(){
    wave_gate_fixture::Driver d;
    const auto scope=en::scopeVersion.load(),start=d.now;
    m::Messages first{m::Stream::PlayerDodges};
    Pair(true,first,18,d.link,start);
    Pair(false,m::playerDodges,scope,d.link,start);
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
