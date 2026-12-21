// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/hit_visual_native.hpp"
#include "limb_read_probe.hpp"

// Production room, submission, issue and receipt paths. Only stock lookups,
// the clock and the engine calls are supplied by this offline fixture.
namespace limb_submission_tests {
namespace lr=standalone::limb_record;
namespace v=standalone::hit_visuals;
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace w=r41_wound_tests;
namespace d=r262_enemy_wound_delivery_tests;
using Id=lr::Id;
constexpr Id start=9000;
struct Totals {
    Id shots=lr::shots.total,bodies=lr::snapshots.total,events=lr::events.total,delivery=lr::transit.total;
    void Unchanged()const{
        Check(shots==lr::shots.total&&bodies==lr::snapshots.total&&events==lr::events.total&&delivery==lr::transit.total,
            "no recorder publication during gameplay, drain or receipt clock");
    }
    void Sample(unsigned offset,lr::Point point,Id serial,Id actor,float hp)const{
        const auto n=bodies+offset;
        lr::Snapshot b{};lr::Shot shot{};
        Check(lr::snapshots.cells[n%lr::snapshots.cells.size()].Load(b,n)&&b.point==point&&b.state.hp==hp&&
              lr::shots.cells[b.ref%lr::Keep].Load(shot,b.ref)&&shot.life.who==lr::ident::BodyOf(actor)&&
              shot.serial==serial&&shot.life.spawner==w::Target(0).spawner,"saved the submitted hit on its original body");
    }
};
inline void Receiver(unsigned age){
    std::string baseline;
    limb_read_tests::Pair reads;
    for(bool record:{false,true}){
        limb_read_tests::CombatMode combatMode(record);
        lr::enabled=record;
        auto fixture=std::make_unique<w::Fixture>(false);
        fixture->Set(0,40);
        const auto& target=*fixture->bodies[0];const auto actor=target.Address();
        native::Write(actor,standalone::enemy_animation::game+0x2b9e658);
        auto tx=std::make_unique<v::Channel>(),rx=std::make_unique<v::Channel>();
        auto room=d::Room(true,start),peer=d::Room(false,start);
        room.link={w::room.hostBoot,w::room.guestBoot,w::room.run,w::room.encounter,start,true,true,true};
        peer.link=room.link;peer.link.host=false;
        tx->Set(room,true,start);rx->Set(peer,true,start);
        const v::Key key{w::room,w::Target(0),age,15,true};
        const auto injury=d::Injury();
        v::Impact impact{injury.weapon,injury.joint,{0,1,0},{0,0,1},{70,40},v::Family::Infected,true};
        Check(tx->Queue(key,impact,{v::Captured(injury),v::Captured(d::Spray())},start,start),"queue owner injury");
        const auto packets=r356_tests::Send(*tx,start);
        Check(packets.size()==2,"injury and spray");
        r356_tests::Receive(*rx,packets,start+1);
        const auto ack=r356_tests::Send(*rx,start+2);
        r356_tests::Receive(*tx,ack,start+3);
        Check(ack.size()==1&&r356_tests::Send(*tx,start+104).empty(),"acknowledged before presentation");
        const Totals before{};
        unsigned checks{},submits{},injuries{};
        Id tick=start+age;
        const auto clock=[&]{
            before.Unchanged();
            return ++checks==1?start+499:tick;
        };
        const auto resolve=[&](const auto& header,Id epoch,auto& b,auto& address,auto current){
            Check(header.target==key.target&&epoch==peer.generation,"initial observer binding");
            if(!current())return v::Verdict(v::Decision::Pending,"observer room changed");
            b={fixture->rows[0].key,actor,target.handle.generation,false,target.handle.slot};address=actor;
            return v::Verdict(v::Decision::Presented);
        };
        const auto show=[&](Id address,lr::Body body,const v::Packet& p,Id,Id){
            before.Unchanged();
            Check(p.key==key&&address==actor&&body==lr::ident::BodyOf(actor),"submitted identity");
            auto* pending=lr::Current(actor);
            Check(bool(pending)==record&&(!pending||pending->shot.serial==age),"nested visual retained the shot");
            if(p.part.kind==v::Kind::Injury){
                ++injuries;
                if(pending)pending->Add({0,0,0,lr::Kind::NamedSuppressed});
            }
            ++submits;
            return v::Verdict(v::Decision::Presented);
        };
        const bool fresh=age<=500;
        {
            lr::ServiceBatch batch;batch.Begin();
            reads.Begin(record);
            v::native::PresentOn(*rx,start+499,clock,resolve,show);
            before.Unchanged();
            Check(submits==2*unsigned(fresh)&&injuries==unsigned(fresh),"injury cutoff at submission");
            // A stale injury is final. Only the spray still in preparation can resume.
            tick=start+502;peer.link.at=tick;rx->Set(peer,true,tick);
            v::native::PresentOn(*rx,start+502,clock,resolve,show);
            reads.End(limb_read_tests::Site::Visual);
            before.Unchanged();
        }
        Check(checks==(fresh?4u:5u)&&submits==1+unsigned(fresh)&&injuries==unsigned(fresh)&&fixture->Value(0)==40,
              "the refreshed room cannot resubmit a refused injury");
        const auto samples=lr::snapshots.total-before.bodies;
        Check(samples==(record?submits:0)&&lr::transit.total==before.delivery+2*unsigned(record),
              "only submitted components sample the body, refusals keep their delivery records");
        if(record)before.Sample(1,lr::Point::VisualAfter,age,actor,40);
        if(record&&fresh){
            before.Sample(2,lr::Point::VisualAfter,age,actor,40);
            lr::Event row{};const auto n=before.events+2;
            Check(lr::events.cells[n%lr::events.cells.size()].Load(row,n)&&row.kind==lr::Kind::PeerResult&&
                  row.serial==age&&row.effect==injury.effect&&row.before==40&&row.after==40,"isolated injury HP result");
        }
        auto bytes=rx->Json();
        Check((bytes.find("visual room retired before submission")!=std::string::npos)==!fresh,"exact final room refusal");
        bytes.append(reinterpret_cast<const char*>(ack.front().data()),ack.front().size());
        if(!record)baseline=bytes;
        else Check(bytes==baseline,"identical receiver decisions and acknowledgement bytes");
        std::cout<<"receiver age "<<age<<" recorder "<<record<<" injury "<<injuries<<" calls "<<submits
                 <<" samples "<<samples<<" bytes "<<bytes.size()<<'\n';
    }
}
struct DamageWorld {
    static inline Id linked{},tick{};
    static inline unsigned checks{},writes{};
    static inline Totals before{};
    static nr_enemy::Link Link(){return {w::room.hostBoot,w::room.guestBoot,w::room.run,w::room.encounter,linked,true,true,true};}
    static Id Now(){before.Unchanged();++checks;return tick;}
    static auto Row(const h::Target& t){return w::Fixture::active->Row(t);}
    struct Game {
        void* context;
        auto PeerDeathState(Id)const{return encounter_join::PeerDeath::Ready;}
        bool Faulted()const{return false;}
        void SetHealth(Id id,float value)const{
            before.Unchanged();
            auto& f=*w::Fixture::active;
            Check(context==&f&&id==w::Target(0).hostId&&value==40&&f.Value(0)==70&&gc::issuingComponent==f.Hp(0),
                  "measured host write with original health component");
            auto* pending=lr::Current(f.bodies[0]->Address());
            Check(bool(pending)==lr::enabled&&(!pending||pending->shot.serial==1),"host retained the signed serial through issue");
            ++writes;f.Set(0,value);
        }
    };
};
struct Host:gc::NativeHost {
    h::Observation Inspect(const h::Event& e,h::Progress&){
        DamageWorld::before.Unchanged();
        auto& f=*w::Fixture::active;
        row=f.Row(e.target);address=f.bodies[0]->Address();victim=gc::Identify(address);
        return lastObservation={h::Health::Alive,{row.key.book,victim.handle.generation,victim.handle.slot,f.Hp(0)},
                               row.slot,f.Value(0),0,DamageWorld::writes};
    }
    bool Issue(const h::Event& e,const h::Observation& obs,unsigned amount,h::ShotRoute route,h::ShotPrecondition& reason){
        return gc::NativeHost::Issue<DamageWorld>(e,obs,amount,route,reason);
    }
};
inline void Damage(unsigned age){
    std::string baseline;
    std::array<limb_read_tests::Pair,3> windows;
    for(bool record:{false,true}){
        limb_read_tests::CombatMode combatMode(record);
        lr::enabled=record;
        auto f=std::make_unique<w::Fixture>(true);f->Set(0,70);
        auto tx=std::make_unique<h::Channel>(),rx=std::make_unique<h::Channel>();
        tx->Pair(w::PairKey());rx->Pair(w::PairKey());
        tx->Link(w::room,false,start);rx->Link(w::room,true,start);
        const auto kind=h::Cause::MeasuredBullet;
        Check(tx->QueueMeasured(w::room,w::Target(0),kind,{70,40},start)==1,"one guest bullet");
        unsigned sent{};
        tx->Flush(start,[&](h::Bytes wire){++sent;Check(rx->Receive(wire,start+1),"host received the signed shot");return true;});
        Check(sent==1,"one signed request");
        DamageWorld::linked=start;DamageWorld::tick=start+age;DamageWorld::checks=DamageWorld::writes=0;
        h::HostResolver resolver{};
        unsigned passes{},passIndex{};
        std::string bytes;
        const auto drain=[&](Id at){
            lr::ServiceBatch batch;batch.Begin();
            DamageWorld::before=Totals{};
            unsigned reads{};
            auto& window=windows.at(passIndex++);
            window.Begin(record);
            rx->DrainCurrent([&]{
                DamageWorld::before.Unchanged();
                return ++reads==1?at:(std::max)(at,DamageWorld::tick);
            },[&](const h::Event& e,h::Progress& p){
                Host host{};host.context=f.get();++passes;
                const auto result=resolver.Step(e,p,host);
                DamageWorld::before.Unchanged();
                bytes.push_back(char(result));bytes.push_back(char(p.issued));
                return result;
            });
            window.End(limb_read_tests::Site::HostIssue);
            DamageWorld::before.Unchanged();
        };
        const bool fresh=age<=500;
        const Totals initial{};
        drain(start+499);
        const auto first=DamageWorld::writes;
        Check(passes==1&&first==unsigned(fresh)&&rx->applied==first&&rx->retried==unsigned(!fresh)&&
              f->Value(0)==(fresh?40.f:70.f)&&DamageWorld::checks==1+first,"host gate at actual issue and readback");
        Check(lr::snapshots.total==initial.bodies+first*unsigned(record),"stale precondition cannot start a watch");
        if(!fresh){
            DamageWorld::linked=start+age;
            rx->Link(w::room,true,DamageWorld::linked);
            drain(start+age+h::ObserveMs-1);
            Check(passes==1&&!DamageWorld::writes,"no early retry");
            DamageWorld::tick=start+age+h::ObserveMs;
            drain(DamageWorld::tick);
            Check(passes==2&&DamageWorld::checks==3,"retry on the first eligible pass");
        }
        Check(rx->applied==1&&DamageWorld::writes==1&&f->Value(0)==40&&lr::snapshots.total==initial.bodies+record,
              "one measured host debit and one committed snapshot");
        if(record)initial.Sample(1,lr::Point::After,1,f->bodies[0]->Address(),40);
        bytes+=rx->ReceiptsJson(kind);
        unsigned receipts{};
        rx->Link(w::room,true,start+550);
        rx->Flush(start+550,[&](h::Bytes wire){++receipts;bytes.append(reinterpret_cast<const char*>(wire.data()),wire.size());return true;});
        Check(receipts==1,"one signed receipt");
        if(!record)baseline=bytes;
        else Check(bytes==baseline,"identical host decisions, health history and receipt bytes");
        std::cout<<"damage age "<<age<<" recorder "<<record<<" first "<<first<<" passes "<<passes<<" writes "
                 <<DamageWorld::writes<<" hp "<<f->Value(0)<<" bytes "<<bytes.size()<<'\n';
    }
}
inline void Run(){
    const auto enabled=lr::enabled.load();const auto until=lr::until.load();
    const auto saved=std::exchange(native::game,w::image),image=std::exchange(lr::image,w::image);
    const auto world=standalone::enemies::worldActive.exchange(true),allowed=native_join::shared.actorAllowed.exchange(true);
    const auto writes=gc::hostWrites[0].ours.load();
    for(unsigned age:{499,500,501}){Receiver(age);Damage(age);}
    gc::hostWrites[0].ours=writes;
    standalone::enemies::worldActive=world;native_join::shared.actorAllowed=allowed;
    native::game=saved;lr::image=image;lr::enabled=enabled;lr::until=until;
    std::puts("PASS r709 acknowledged injury submits at 500 ms and refuses at 501 ms with identical receiver bytes");
    std::puts("PASS r709 guest bullet writes at 500 ms and waits 45 ms at 501 ms with identical host receipt bytes");
}
}
