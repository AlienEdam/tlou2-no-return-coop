#pragma once
#include "../src/assault_waves.hpp"

namespace r83_wave_tests {
namespace aw=standalone::assault_waves;
namespace w=standalone::wave_spawns;
namespace en=standalone::enemies;
using namespace r40_wave_tests;
constexpr w::Id Jackson=encounter_start::Sid("t2r-jackson-assault");
inline aw::Journal journal;
inline unsigned gates{},repairCalls{};
inline bool GuestReady(w::Scope s){
    ++gates;return journal.MayBackfill(aw::Mode,{s,Jackson,false});
}
inline w::Id* __fastcall CountRepair(w::Id* out,w::Id,const w::Id*,void*){
    ++repairCalls;*out=0;return out;
}
inline nr_enemy::Link Connect(w::Id now){
    en::Clear();en::Configure(false);en::book.Link(Room.run,true);en::book.EnterStandaloneEncounter();
    en::waveOrders.Link(Room,false);
    nr_enemy::Link link{Room.host,Room.guest,Room.run,Room.encounter,now,true,false,true};
    en::channel.LinkState(link);return link;
}
inline void Units(){
    const auto now=GetTickCount64();
    const aw::Room guest{Room,Jackson,false},host{Room,Jackson,true};
    const auto first=Record(0),second=Record(1);
    NativeFixture fixture(false);
    const auto previousFixture=NativeFixture::current;NativeFixture::current=&fixture;
    const auto previousRoot=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    const auto original=en::originalSpawn.exchange(CountRepair);
    const auto link=Connect(now);
    en::Game game{&fixture};
    journal.Add(guest,{aw::Kind::Start});
    Check(en::waveOrders.Receive(first,now)&&en::waveOrders.Receive(second,now),"host births arrive ahead of the guest wave");
    const auto late=now+w::RepairGraceMs+100;
    Check(en::waveOrders.Receive(first,late),"paired host still alive beyond repair grace");
    journal.Add(host,{aw::Kind::Opening,2,2});
    en::MaintainWave(game,link,late,GuestReady);
    Check(gates==1&&repairCalls==0&&!en::waveOrders.Peek(Room).body,"host opening cannot preallocate the guest director's actor");
    fixture.GuestSpawn(0,link);fixture.GuestSpawn(1,link);
    Check(fixture.calls==2&&!en::waveOrders.Peek(Room)&&en::waveOrders.Status().backfills==0,"both actual VM calls returned the host-ordered local actors");
    journal.Add(guest,{aw::Kind::Ordinal,1,3});
    Check(!GuestReady(Room),"the wave number is earlier than the opening count");
    journal.Add(guest,{aw::Kind::Opening,2,2});
    Check(GuestReady(Room)&&!journal.MayBackfill(aw::Mode,{Room,Jackson+1,false}),"only this guest room completed its native spawn");
    auto next=Room;++next.encounter;
    Check(!GuestReady(next)&&journal.MayBackfill(1,{next,Jackson,false}),"a new Assault waits and an unrelated mode keeps the normal repair");
    journal.Add(guest,{aw::Kind::End});journal.Add(guest,{aw::Kind::Population,0,-1});
    Check(!GuestReady(Room),"recovery cannot preallocate the next wave");
    journal.Add(guest,{aw::Kind::Start});journal.Add(guest,{aw::Kind::Ordinal,2,3});
    journal.Add(guest,{aw::Kind::Opening,0,0});
    Check(GuestReady(Room),"a genuine empty opening also releases fallback");
    Connect(now);
    en::waveOrders.Receive(first,now);en::waveOrders.Receive(first,late);
    en::MaintainWave(game,link,late,GuestReady);
    Check(repairCalls==1,"the same due repair invokes the native after the guest director has finished");

    Connect(now);
    const auto installBody=[&](unsigned index){
        const auto msg=Record(index);Check(en::waveOrders.Receive(msg,now),"signed slot in the current guest room");
        const auto body=en::WaveBody(fixture.actors[index]->Address());const auto key=en::WaveKey(Room,msg.birth);
        Check(en::waveOrders.FinishAndRecord(Room,msg.birth,body,w::Ledger::Use::Backfill,[&]{
            return en::book.RecordSpawn(key,msg.birth.location,body.id,ej::WaveSpawnRecipe,true,now,true,msg.birth.hostId,false);
        }),"record a pre-existing local body and its exact host key");
        return body;
    };
    const auto body=installBody(0);
    const std::array<w::Id,5> stock{Runner,901,0,0,1};
    const auto handBack=[&]{
        w::Id out[2]{};en::GuestWave(game,CountRepair,out,5,stock,link,en::waveOrders.Peek(Room),false);return out[0];
    };
    fixture.actors[0]->slot[1]=0;
    Check(!en::SameWaveBody(body)&&!en::RecycledWaveBody(body),"an empty handle cell cannot certify recycling");
    Check(en::waveOrders.Wait(Room,now,false,body)&&!en::waveOrders.Wait(Room,now+w::BodyWaitMs,false,body),"the original VM call has a bounded delay");
    Check(!handBack()&&!en::waveOrders.Peek(Room).terminal&&en::waveOrders.Status().suppressed==0,"a missing guest handle cannot close a living host slot");
    const auto other=installBody(1);
    Check(handBack()==other.actor,"an unresolved first slot cannot strand the next healthy actor");
    fixture.actors[0]->slot[1]=body.actor;
    auto& object=fixture.actors[0]->object;
    const auto different=static_cast<std::uint32_t>(body.generation+1);
    std::memcpy(object.data()+0x94,&different,sizeof different);
    Check(en::RecycledWaveBody(body)&&!handBack()&&!en::waveOrders.Peek(Room).terminal,"a later local generation cannot impersonate this actor or close the host slot");
    std::memcpy(object.data()+0x94,&body.generation,sizeof different);
    Check(handBack()==body.actor&&!en::waveOrders.Peek(Room)&&en::waveOrders.Status().adopted==2&&repairCalls==1,
          "the exact restored actor returns once without another constructor");
    Check(en::waveOrders.Journal().find("\"stockDelivery\":\"adopted\",\"bodyDeferred\":true")!=std::string::npos,"recorder identifies the delayed actor actually returned");
    Connect(now);installBody(0);
    auto closed=first;closed.terminal=true;
    Check(en::waveOrders.Receive(closed,now)&&en::waveOrders.Receive(first,now)&&!handBack()&&en::waveOrders.Status().suppressed==1,
          "a real host closure still prevents adoption after an old live packet");
    Check(en::waveOrders.Journal().find("\"hostClosureSource\":\"birth\",\"stockDelivery\":\"host-ended\"")!=std::string::npos,
          "recorder identifies the actual source of a signed host closure");
    en::Clear();en::originalSpawn.store(original);NativeFixture::current=previousFixture;standalone::enemy_animation::readNativeRoot=previousRoot;
    std::cout<<"PASS r83 stock Assault wave and guest actor delivery\n";
}
}
