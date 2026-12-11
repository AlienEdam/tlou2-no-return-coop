#pragma once
#include "../src/player_fire_flame.hpp"
#include <stdexcept>
#include <vector>

namespace player_fire_flame_tests {
namespace flame=standalone::player_fire_flame;
namespace shot=standalone::player_shots;
inline void Check(bool pass,const char* what){if(!pass)throw std::runtime_error(what);}
inline void Run(){
    using flame::Id;
    constexpr Id begin=1000;
    for(bool host:{false,true}){
        flame::Source source;flame::Receiver observer;
        Id next=host?16:96,serial=100;
        std::vector<shot::Event> events;
        auto emit=[&](const shot::Event& e){Check(shot::ReadyForWire(e),"valid owner flame event");events.push_back(e);return true;};
        Check(!source.Firing(13,9,false,begin),"drawing a loaded flamethrower is silent");
        Check(!source.Firing(13,0,true,begin+1),"empty tank overrides a fire input");
        Check(!source.Firing(13,10,false,begin+2),"refill is not a shot");
        Check(source.Firing(13,9,false,begin+3),"a real fuel debit starts fire without a trigger sample");
        Check(source.Firing(13,9,false,begin+253)&&!source.Firing(13,9,false,begin+254),"fuel evidence expires in 250ms");
        Check(!source.Firing(14,9,false,begin+255),"swapping guns cannot inherit a fuel debit");
        Check(source.Firing(14,9,true,begin+256),"selected held flamethrower can be firing");
        source.Tick(true,begin,next,emit);
        source.Tick(true,begin+249,next,emit);
        source.Tick(true,begin+250,next,emit);
        source.Tick(false,begin+251,next,emit);
        source.Tick(false,begin+252,next,emit);
        Check(events.size()==3&&events[0].objectId==events[1].objectId&&events[1].objectId==events[2].objectId&&
              events[0].style&&events[1].style&&!events[2].style,"one start, 250ms refresh, one idempotent stop");
        const auto first=events[0].objectId;
        Check(observer.Accept(first,serial,true,50,begin)&&observer.Active(begin+749)&&!observer.Active(begin+750),"transit age shortens remote lease");
        Check(observer.Accept(first,serial,true,250,begin+200)&&!observer.Active(begin+750),"a pending draw cannot extend the original lease");
        Check(observer.Accept(first,serial+2,false,40,begin+300)&&!observer.Active(begin+300),"newer stop immediately closes the stream");
        Check(!observer.Accept(first,serial+1,true,0,begin+302)&&!observer.Accept(first,serial+3,true,0,begin+303),"stop before refresh cannot resurrect the old stream");
        source.Tick(true,begin+400,next,emit);
        Check(events.back().objectId>first&&observer.Accept(events.back().objectId,serial+4,true,15,begin+400),"a fresh trigger can start another stream");
        Check(!observer.Accept(first,serial+5,false,10,begin+401)&&observer.Active(begin+402),"old stop cannot interrupt new stream");
        Check(!observer.Accept(next+1,serial+6,true,800,begin+410),"expired packet cannot start fire");
        Id before=next;
        source.Tick(false,begin+500,next,emit);
        source.Tick(true,begin+501,next,[](const auto&){return false;});
        Check(!source.on&&next==before,"refused publish retains next stream id");
    }
    flame::Pieces<2> pieces{};
    const Id a=(Id{3}<<32)|7,b=(Id{6}<<32)|8;
    Check(!pieces.Add(1,1000)&&!pieces.Add(UINT64_MAX,1000),"invalid and deferred handles cannot become fire");
    Check(pieces.Add(a,1000)&&pieces.Add(a,1002)&&pieces.Free()==1&&pieces.Add(b,1010)&&!pieces.Free(),"particle capacity and duplicate handle");
    std::vector<Id> killed;
    pieces.Retire(1249,false,[&](Id h){killed.push_back(h);return true;});
    Check(killed.empty(),"no early expiration");
    pieces.Retire(1250,false,[&](Id h){killed.push_back(h);return true;});
    Check(killed==std::vector<Id>{a}&&pieces.Free()==1,"retire each exact native handle at 250 ms");
    pieces.Retire(1251,true,[](Id){return false;});
    Check(pieces.suspended&&pieces.Free()==1,"failure retains the handle and blocks fresh clouds");
    pieces.Retire(1260,true,[&](Id h){killed.push_back(h);return true;});
    Check(killed==std::vector<Id>({a,b})&&pieces.Free()==2,"stop or lost lease retires remaining exact pieces");
    alignas(16) std::array<std::uint8_t,0x680> process{};
    std::array<std::uintptr_t,2> slot{};
    auto proc=reinterpret_cast<std::uintptr_t>(process.data());
    const auto entry=reinterpret_cast<std::uintptr_t>(slot.data());slot[1]=proc;
    native_join::native::Write(proc+0x80,entry);native_join::native::Write(proc+0x94,12u);
    native_join::native::Write(proc+0x668,std::int64_t{0});
    const auto sound=flame::Token::From(proc);
    Check(sound.generation==12&&sound.State()==0,"pending native bank retains its single process");
    native_join::native::Write(proc+0x668,std::int64_t{99});Check(sound.State()==99,"playing bank confirmed");
    const shot::Context streamContext{};
    const shot::BodyPair streamPair{};
    flame::audio.ctx=streamContext;flame::audio.pair=streamPair;flame::audio.sound=sound;
    flame::audio.ready=false;flame::audio.claimed=0;
    const auto beforeReady=flame::counts.soundReady.load();
    Check(flame::AdoptAudio(streamContext,streamPair,41,1000)&&flame::AdoptAudio(streamContext,streamPair,41,1010)&&
          flame::counts.soundReady.load()==beforeReady+1,"a continuous stream has one ready transition");
    const auto streamStatus=shot::channel.Status();
    Check(streamStatus.find(R"("weaponId":"4c371ccac251202f","sourceCueId":"3152a32e15c72f39","cueId":"3152a32e15c72f39","originalCueId":"0","route":"continuous","bankResolved":null)")!=std::string::npos,
          "continuous audio publishes its own item and actual loop cue inside playerGunfire");
    flame::audio.sound={};flame::audio.claimed=0;flame::audio.ready=false;
    native_join::native::Write(proc+0x94,13u);Check(sound.State()<0,"stale sound process cannot stop its replacement");
    flame::SoundPlan plan;plan.Select(41);
    Check(plan.Due(7,1000),"new stream may open its first sound");
    plan.Missing(7,1000);Check(!plan.Due(7,1099)&&plan.Due(7,1100),"definite first bank failure uses 100ms backoff");
    plan.Missing(7,1100);Check(!plan.Due(7,1349)&&plan.Due(8,1350),"definite second failure uses 250ms backoff");
    plan.Missing(8,1350);
    Check(!plan.Due(8,2200)&&!plan.Due(9,2149)&&plan.Due(9,2150),"exhausted banks require 800ms and a later received refresh");
    plan.Adopt();Check(!plan.Due(10,3600),"ready or pending process cannot open duplicate audio");
    plan.ConfirmedStop();plan.Select(41);Check(plan.Due(11,3601),"same-stream weapon reacquisition can restart confirmed stopped audio");
    plan.phase=flame::SoundPlan::Phase::Unknown;plan.Select(41);
    Check(!plan.Due(12,7600),"ambiguous native submission never issues again for the stream");
    Check(flame::PhysicalMatch(0x1190038,flame::Shell,shot::FlamethrowerItem,81,81,107,107)&&
          flame::PhysicalMatch(0x119040d,flame::Muzzle,shot::FlamethrowerItem,81,81,107,107)&&
          flame::PhysicalMatch(0x11920a7,flame::Shell,shot::FlamethrowerItem,81,81,107,107),"three verified owner firearm callers");
    Check(!flame::PhysicalMatch(0x1190038,flame::Shell,shot::FlamethrowerItem,80,81,107,107)&&
          !flame::PhysicalMatch(0x1190038,flame::Shell,shot::FlamethrowerItem,81,81,108,107)&&
          !flame::PhysicalMatch(0x1190038,flame::Shell,shot::MolotovItem,81,81,107,107)&&
          !flame::PhysicalMatch(0x1190039,flame::Shell,shot::FlamethrowerItem,81,81,107,107)&&
          !flame::PhysicalMatch(0x11920a7,shot::ArrowExplosion,shot::FlamethrowerItem,81,81,107,107),
          "local holder, other manager, other weapon, other caller and unrelated group remain stock");
}
}
