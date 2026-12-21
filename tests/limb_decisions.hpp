// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "limb_read_probe.hpp"

namespace limb_decision_tests {
using limb_read_tests::Pair;
using limb_read_tests::Site;
namespace lr=standalone::limb_record;
namespace gc=standalone::guest_combat;
namespace audio=standalone::r15_host_audio;
namespace trace=standalone::gunshot_trace;
namespace en=standalone::enemies;
namespace wound=standalone::enemy_wound_native;
namespace visual=standalone::hit_visuals;
namespace h=standalone::hits;
namespace w=r41_wound_tests;
namespace damage=standalone::rescue_damage;
inline unsigned actionReads{};
inline void ObserveAction(damage::Event& e){
    Check(e.serial==1&&e.before==70&&e.after==40&&e.signedDebit,"recorded the verified first debit");
    ++actionReads;
}
namespace c=r267_wound_contact_tests;
using Id=lr::Id;
using Totals=limb_submission_tests::Totals;

inline void Append(std::string& bytes,h::Bytes wire){
    bytes.append(reinterpret_cast<const char*>(wire.data()),wire.size());
}

// The first bullet always confirms at 499. Only the next selection moves
// across the cutoff. Preserve both signed receipts, including the resumed one.
inline void Second(unsigned age){
    constexpr Id start=15000;
    std::string baseline;
    Pair reads;
    for(bool record:{false,true}){
        limb_read_tests::CombatMode combatMode(record);
        lr::enabled=record;
        auto world=std::make_unique<w::Fixture>(false);
        const auto old=std::exchange(native::game,w::image);
        const auto image=std::exchange(lr::image,w::image);
        auto tx=std::make_unique<h::Channel>(h::Origin::Host);
        auto& rx=world->channel;
        tx->Pair(w::PairKey());tx->Link(w::room,true,start);rx.Link(w::room,false,start);
        for(unsigned i:{0u,1u}){
            world->Set(i,70);
            Check(tx->QueueHostWound(w::room,w::Target(i),h::Cause::MeasuredBullet,{70,40},{w::pistol,30},start)==i+1,
                  "two host bullets on distinct lives");
        }
        unsigned sent{};
        tx->Flush(start,[&](h::Bytes wire){++sent;Check(rx.Receive(wire,start+1),"both guest wounds authenticated");return true;});
        Check(sent==2,"two distinct requests");
        gc::GuestWoundTarget target{*world,w::image,static_cast<gc::HealthDamage>(w::Fixture::Debit)};
        const auto savedAction=damage::readAction;
        const auto changes=damage::changes.next.load();
        actionReads=0;
        if(limb_read_tests::together){
            damage::readAction=&ObserveAction;
            damage::slots.Visit([](auto& rows){rows={};});
            damage::Arm({en::scopeVersion.load(),77,11,GetTickCount64(),1,2,w::Target(0),
                         gc::Identify(world->bodies[0]->Address()),gc::Identify(world->player.Address()),false,true,true});
        }
        std::string bytes;
        unsigned calls{},checks{};
        const Totals initial{};
        const auto drain=[&](bool resumed){
            const Totals before{};
            lr::ServiceBatch batch;batch.Begin();
            damage::DebitBatch debits;
            target.observations=&debits;
            if(!resumed)reads.Begin(record);
            rx.DrainCurrent([&]{
                before.Unchanged();
                if(resumed)return start+502;
                // Admission, completion, second admission.
                return start+(++checks<3?499:age);
            },[&](const h::Event& e,h::Progress& p){
                Check(e.serial==calls+1&&e.target==w::Target(calls),"ordered distinct targets");
                const auto result=target.Settle(e,p);
                Check(result==h::Result::Applied&&p.issued&&p.wound.state==h::WoundState::Changed&&
                      p.wound.before==70&&p.wound.after==40,"confirmed exactly one guest debit");
                ++calls;
                bytes.push_back(char(result));bytes.push_back(char(e.serial));bytes.push_back(char(p.wound.state));
                before.Unchanged();return result;
            });
            if(!resumed){
                reads.End(Site::GuestDebit);
                Check(!actionReads,"no rescue action lookup between wound decisions");
            }
            target.observations=nullptr;
            debits.Publish();
            before.Unchanged();
        };
        drain(false);
        const bool fresh=age<=500;
        const auto first=world->writes;
        Check(first==1+unsigned(fresh)&&calls==first&&rx.applied==first&&!rx.retried&&checks==(fresh?5u:3u)&&
              world->Value(0)==40&&world->Value(1)==(fresh?40.f:70.f),"second selection at link cutoff");
        Check(lr::snapshots.total==initial.bodies+first*record,"samples follow the entire first pass");
        bytes.push_back(char(first));bytes.push_back(char(world->Value(1)));
        rx.Link(w::room,false,start+502);
        drain(true);
        if(limb_read_tests::together){
            Check(actionReads==unsigned(record)&&damage::changes.next==changes+record,"one rescue observation after the drain");
            damage::readAction=savedAction;
            damage::slots.Visit([](auto& rows){rows={};});damage::until=0;
        }
        unsigned replies{};
        rx.Flush(start+502,[&](h::Bytes wire){++replies;Append(bytes,wire);return true;});
        Check(replies==2&&calls==2&&rx.applied==2&&world->writes==2&&world->Value(0)==40&&world->Value(1)==40,
              "refresh cannot repeat the confirmed wound");
        Check(lr::snapshots.total==initial.bodies+2*record,"one confirmed sample per life");
        if(record){
            for(unsigned i:{0u,1u}){
                lr::Snapshot s{};lr::Shot shot{};const auto n=initial.bodies+i+1;
                Check(lr::snapshots.cells[n%lr::snapshots.cells.size()].Load(s,n)&&s.state.hp==40&&
                      lr::shots.cells[s.ref%lr::Keep].Load(shot,s.ref)&&shot.serial==i+1&&
                      shot.life.who==lr::ident::BodyOf(world->bodies[i]->Address()),"receipt matched confirmed life");
            }
            Check(bytes==baseline,"both guest decisions and signed receipts byte equal");
        }else baseline=bytes;
        std::cout<<"second age "<<age<<" recorder "<<record<<" first "<<first<<" writes "<<world->writes
                 <<" replies "<<replies<<" bytes "<<bytes.size()<<'\n';
        native::game=old;lr::image=image;
    }
}

inline Id tick{};
inline Id Clock(){return tick;}
inline unsigned responses{},measured{};
inline void __fastcall Respond(void* victim,void* event,void*,Id,Id){
    auto* shot=c::From(event);
    Check(shot&&shot->game.victims[0].Address()==Id(victim),"original NPC response arguments");
    ++responses;measured+=unsigned(gc::effectiveContact.Get()!=nullptr);shot->StockDebit();
}
inline Id __fastcall Apply(Id out,Id,Id,std::uint8_t,Id,std::uint8_t,Id){
    native::Write(out+0x18,std::uint8_t{2});return out;
}
inline Id asset{};
inline Id __fastcall Lookup(Id,Id){return asset;}
inline Id __fastcall Select(Id out,Id event,Id actor){
    // The unsupported path must leave the descriptor and output alone.
    return wound::ApplyHook(out,0,actor,2,event,0,0);
}
inline void Nested(Id event,Id actor,bool record){
    using limb_loss_tests::Put;
    alignas(16) std::array<unsigned char,0x50> result{};
    alignas(16) std::array<unsigned char,0x100> descriptor{};
    std::array<Id,4> definition{0,1,98};
    const auto out=Id(result.data()),row=Id(descriptor.data());
    const auto select=std::exchange(wound::selectOriginal,&Select);
    const auto apply=std::exchange(wound::applyOriginal,&Apply);
    const auto lookup=std::exchange(wound::lookupOriginal,&Lookup);
    asset=Id(definition.data());
    Put(row,asset);Put(row+0x18,Id{33});Put(row+0xe0,2.f);
    Check(wound::SelectHook(out,event,actor)==out&&result[0x18]==2,"nested selector and unsupported applier returned");
    wound::Owner owner{};owner.actor=actor;owner.hit=event;owner.input.weapon=c::revolver;
    owner.Remember(asset,22,33);
    {
        wound::Scope scope(wound::observing,&owner);
        Check(wound::ApplyFrom(out,row,actor,2,event,0,0,wound::image+wound::FromSelection)==out&&owner.appliers==1,
              "prepared native applier returned");
        Check(wound::ApplyFrom(out,row,actor,2,event,0,0,wound::image+wound::FromNamed)==out,"unowned named return");
    }
    if(record){
        const auto* p=lr::Current(actor,event);
        Check(p&&p->count==5&&p->rows[0]->kind==lr::Kind::Selector&&p->rows[1]->result==-1&&
              p->rows[2]->kind==lr::Kind::Returned&&p->rows[2]->result==-1&&
              p->rows[3]->result==2&&p->rows[3]->joint==98&&p->rows[3]->table==33&&
              p->rows[4]->kind==lr::Kind::NamedReturn&&!p->rows[4]->joint&&p->rows[4]->result==-1,
              "only prepared gameplay fields are available");
    }
    wound::selectOriginal=select;wound::applyOriginal=apply;wound::lookupOriginal=lookup;
}

inline void BindRoom(const h::Scope& room,bool host,Id now,Id victim){
    const auto target=c::Room::Target(0);
    auto& book=en::book;
    book.Link(0,false);
    book.Configure(host?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);
    book.HostAuthority(true);book.Link(room.run,true);book.EnterStandaloneEncounter();
    paired_melee_hit_tests::StartGuestClock(book);
    book.Spawned(target.spawner,88,victim,now);
    host_hit_fixture::Roster roster;
    roster.now=now;roster.reading.health=150;
    ej::EnemyPage page{host?ej::Role::Join:ej::Role::Host,host?room.guestBoot:room.hostBoot,
        host?room.hostBoot:room.guestBoot,room.run,room.encounter,1,1,1};
    page.entries[0]={target.spawner,88,host?target.guestId:target.hostId,0,ej::EnemyAlive,1,2,3,150};
    book.Receive(page,now);book.AfterStandaloneFrame(roster,ej::VmCallSite,1);
    const auto row=en::FindLocal(victim);
    Check(row.paired&&row.alive&&row.peerAlive&&!row.friendly,"physical shot has a paired live victim");
    en::channel.Reset();
    en::channel.LinkState({room.hostBoot,room.guestBoot,room.run,room.encounter,now,true,host,true});
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,!host,room.hostBoot,room.guestBoot,1,room.run,room.encounter};
    offer.capabilities=nr_enemy::CapAuthority;
    Check(en::channel.Receive(offer,now)&&en::CurrentLink().Fresh(now),"paired enemy link");
}
inline std::uint8_t __fastcall Original(void*,void*){return 73;}
inline void Physical(bool host,unsigned age,bool visuals){
    std::string baseline;
    Pair intake,inner,journal,dispatch;
    const h::Scope room{1001,1002,600+age+unsigned(host)*10+unsigned(visuals)*20,1};
    for(bool record:{false,true}){
        limb_read_tests::CombatMode combatMode(record);
        lr::enabled=record;gc::activeHost=host;gc::activeGuest=!host;
        auto game=std::make_unique<c::Room>(host,nullptr);
        c::Trial trial(*game,0,30);
        const auto actor=game->victims[0].Address(),event=Id(trial.event->data.data());
        std::array<native::Handle,2> seats{game->owner.handle,{}};
        const auto base=Id(seats.data())-0x41227b0;
        const auto old=std::exchange(native::game,base),image=std::exchange(lr::image,base),prior=std::exchange(wound::image,base);
        std::array<Id,0x18b0/8> table{};table[0x18a8/8]=base+gc::NpcBaseRva;
        native::Write(actor,Id(table.data()));native::Write(actor+0x108,Id{UINT32_MAX});
        native::Write(game->Hp(0),base+gc::HealthVtable);
        trial.event->Put(0,base+gc::HitEvent);trial.event->Put(0x48,1u);trial.event->Put(0x50,Id{93});
        const auto now=GetTickCount64();tick=now+age;
        BindRoom(room,host,now,gc::Identify(actor).id);
        auto v=r262_enemy_wound_delivery_tests::Room(host,now);v.link=en::CurrentLink();
        visual::channel.Set(v,visuals,now);
        Check(visual::channel.Enabled(room,now)==visuals,"physical visual negotiation");
        auto& stream=host?game->channel:gc::channel;
        stream.Pair(w::PairKey());stream.Link(room,host,now);
        gc::copies.Select({});gc::copies.Select(room);
        const auto queued=stream.queued.load();
        Totals before{};
        lr::Capture capture{};
        intake.Begin(record);
        auto frame=gc::TraceGunshot(capture,event,actor,!host);
        capture.Cover();
        Check(frame.token&&frame.victim==actor&&(!record||capture.pending.shot.joint==(visuals?93u:0u)),
              "physical trace uses only the negotiated impact joint");
        auto* parent=trace::active.Set(&frame);
        responses=measured=0;
        unsigned validated{};
        if(host){
            intake.End(Site::Gunshot);
            inner.Begin(record);
            const auto valid=[&](const auto& action,Id at,bool first){
                Check(at==(first?now:tick),"host link check used the final clock");
                ++validated;return audio::Current(action,at,first);
            };
            const auto stock=[&](void*,void*){
                Nested(event,actor,record);trial.StockDebit();++responses;return std::uint8_t{73};
            };
            const auto finalClock=[&](){
                before.Unchanged();inner.End(Site::Selector);journal.Begin(record);return tick;
            };
            const auto result=audio::Track(reinterpret_cast<void*>(event),reinterpret_cast<void*>(actor),now,true,base,
                                           seats[0],audio::Lookup,valid,stream,stock,finalClock);
            journal.End(Site::Journal);
            Check(validated==2&&result==73,"host intake and final check both ran");
        }else{
            gc::WeaponResponseBody<Clock>(Respond,reinterpret_cast<void*>(actor),reinterpret_cast<void*>(event),nullptr,0,0);
            intake.End(Site::Gunshot);
            Check(measured==unsigned(age<=500),"only a fresh guest response enters measurement");
        }
        visual::owner.End(frame.token,tick);
        before.Unchanged();
        capture.End();trace::active.Set(parent);
        const bool fresh=age<=500;
        int hp{};
        Check(responses==1&&trial.writes==1&&native::Read(game->Hp(0)+0x40,hp)&&hp==120&&
              stream.queued==queued+fresh&&lr::snapshots.total==before.bodies+record,"one physical debit and only a fresh report");
        std::string bytes{char(responses),char(measured),char(validated),char(trial.writes),char(hp),char(stream.queued-queued)};
        unsigned sent{};
        stream.Link(room,host,tick);
        stream.Flush(tick,[&](h::Bytes wire){++sent;Append(bytes,wire);return true;});
        Check(sent==unsigned(fresh),"wire contains exactly the admitted report after refresh");
        if(host){
            const auto original=std::exchange(gc::original,&Original);
            lr::ServiceBatch batch;batch.Begin();
            dispatch.Begin(record);
            const auto result=gc::DispatchFrom(reinterpret_cast<void*>(event),reinterpret_cast<void*>(actor),0);
            dispatch.End(Site::Dispatch);
            Check(result==73&&batch.hits==unsigned(record),"outer physical dispatch staged until script return");
            bytes.push_back(char(result));gc::original=original;
        }
        if(!record)baseline=bytes;
        else Check(bytes==baseline,"physical decisions and signed reports byte equal");
        std::cout<<(host?"report":"gunshot")<<" age "<<age<<" visuals "<<visuals<<" recorder "<<record
                 <<" sent "<<sent<<" hp "<<hp<<" bytes "<<bytes.size()<<'\n';
        visual::channel.Set({},false,tick);stream.Clear();gc::copies.Select({});
        en::book.Link(0,false);en::channel.Reset();
        native::game=old;lr::image=image;wound::image=prior;
    }
}

// Exercise the exact recorder entries used by the script, socket and draw
// callbacks. Keep a real watch live. An early publication would read the
// frame, actor, clip registry or rig, even if the final JSON stayed equal.
inline void Passes(){
    using F=limb_loss_tests::Fixture;
    lr::enabled=true;
    const auto oldScope=lr::scope.exchange(451);
    std::array<Id,2> manager{};
    const auto image=std::exchange(lr::image,Id(manager.data())-0x4250bb8);
    auto body=std::make_unique<F>();
    auto& f=*body;
    const auto s=f.Shot();
    const auto ref=lr::Start(s,f.a,0);
    Check(ref&&lr::Find(f.a).ref==ref,"armed recorder control");
    const auto now=GetTickCount64();
    const std::array<lr::ServiceBatch::Actor,1> jobs{{{{111,3},f.a,f.who.id,8888,f.who.generation,true}}};
    std::array<Id,2> object{lr::image+0x2bc1860,f.a};
    std::array<Id,16> input{};input[8]=37;input[10]=48;
    struct Draw {Id frame;bool alive,visible;const char* renderOwner;} draw{234,true,true,"stock"};
    const std::optional<std::array<float,2>> heights{std::array{1.f,2.f}};
    Pair script,roster,produce,display,socket,commands,send,delivery;
    for(bool record:{false,true}){
        limb_read_tests::CombatMode combatMode(record);
        lr::enabled=record;
        const auto frames=lr::frames.total.load(),poses=lr::poses.total.load(),motion=lr::motionTicket.load();
        const Totals before{};
        {
            lr::ServiceBatch batch;
            script.Begin(record);
            batch.Begin();
            lr::Capture outer{},child{};
            if(record){
                outer.Bind(s,f.a,1);child.Bind(s,f.a,2);child.End();
                Check(lr::Current(f.a,1)==&outer.pending,"nested hit restored its parent");
            }
            outer.End();
            script.End(Site::Script);
            roster.Begin(record);
            if(auto* pass=lr::service.Get())pass->Roster(451,jobs);
            roster.End(Site::Roster);
            produce.Begin(record);
            lr::Produced(Id(object.data()),Id(input.data()));
            produce.End(Site::Producer);
            display.Begin(record);
            if(lr::Watching()){
                Check(!lr::Find(f.a).ref,"no live rig inspection in an enclosing pass");
                lr::Displayed(f.a,draw,heights);
            }
            display.End(Site::Display);
            before.Unchanged();
            Check(lr::poses.total==poses&&lr::motionTicket==motion,"no nested draw or producer reads");
        }
        Check(lr::shots.total==before.shots+2*record,"both script contacts published on return");
        lr::Produced(Id(object.data()),Id(input.data()));
        lr::Displayed(f.a,draw,heights);
        Check(lr::poses.total==poses+record&&lr::motionTicket==motion+record,"producer and draw positive controls");
        {
            lr::NetworkBatch pass(now);
            auto words=std::array<unsigned,4>{0x20003,1,0x20004,0};
            commands.Begin(record);
            for(const auto stage:{lr::Stage::Encoded,lr::Stage::Decoded,lr::Stage::Rejected,lr::Stage::Received})
                lr::Wire({451,111,f.who.id,3,f.who.generation,stage,7,65,0,2,1,2,0,4},words.data());
            commands.End(Site::Commands);
            words.fill(0);
            send.Begin(record);
            for(const auto stage:{lr::Stage::Sent,lr::Stage::SendFailed})lr::Wire({451,111,0,3,0,stage,7,65,0,1});
            send.End(Site::Transport);
            delivery.Begin(record);
            {
                visual::Packet packet{};
                packet.key={w::room,w::Target(0),65,23,true};
                visual::Channel::Deliveries notices;
                notices.Pass(packet,"acknowledged",70,40);
            }
            delivery.End(Site::Delivery);
            socket.Begin(record);
            {
                lr::NetworkBatch nested(now);
                lr::Wire({451,111,0,3,0,lr::Stage::Received,8,90,0,2});
                nested.Finish();
            }
            socket.End(Site::Socket);
            Check(pass.count==7*unsigned(record)&&pass.deliveries==unsigned(record)&&
                  lr::frames.total==frames&&lr::transit.total==before.delivery,"socket pass retained all work");
            pass.Finish();
        }
        Check(lr::frames.total==frames+7*record&&lr::transit.total==before.delivery+record,"one final socket publication");
    }
    const Totals before{};
    Pair nesting;
    for(bool record:{false,true}){
        limb_read_tests::CombatMode combatMode(record);
        lr::enabled=record;
        lr::Capture outer{},inner{};
        nesting.Begin(record);
        outer.Cover();
        if(record){inner.Bind(s,f.a,44);inner.End();}
        nesting.End(Site::Dispatch);
        before.Unchanged();
        outer.End();
    }
    Check(lr::shots.total==before.shots+1&&!lr::Deciding(),"first nested witness waits for untraced dispatch");
#ifdef NR_LIMB_READ_TEST
    // Both real read primitives must be live, including the original extra
    // part reads, a resolve, and body reads made after the last decision.
    limb_read_tests::Tape control;
    limb_read_tests::current=&control;
    unsigned count{};Id joint{};
    native::Read(f.a+0x48,count);native::Read(f.a+0x50,joint);
    const auto parts=control.count;
    const auto actor=native::Resolve({f.who.entry,f.who.generation});
    const auto resolved=control.count;
    const auto hp=lr::Sample(actor,f.who,now).hp;
    limb_read_tests::current=nullptr;
    Check(parts==2&&resolved>parts&&control.count>resolved&&actor==f.a&&hp==40,"live native read controls");
    std::printf("positive controls parts %u resolve %u sample %u\n",parts,resolved-parts,control.count-resolved);
#endif
    lr::scope=oldScope;lr::image=image;
}
inline void Run(){
    const auto enabled=lr::enabled.load(),world=en::worldActive.exchange(true),allowed=native_join::shared.actorAllowed.exchange(true);
    const auto until=lr::until.load();
    const auto guest=gc::activeGuest.load(),host=gc::activeHost.load();
    for(unsigned age:{499,500,501}){
        Second(age);
        for(bool visuals:{false,true}){Physical(false,age,visuals);Physical(true,age,visuals);}
    }
    Passes();
    gc::activeGuest=guest;gc::activeHost=host;en::worldActive=world;native_join::shared.actorAllowed=allowed;
    lr::enabled=enabled;lr::until=until;
    std::puts("PASS r709 physical guest gunshot measures at 500 ms and falls through at 501 ms with identical bytes");
    std::puts("PASS r709 nested host wound reports at 500 ms and skips at 501 ms after one identical debit");
    std::puts("PASS r709 second guest wound starts at 500 ms and waits at 501 ms with two byte-equal receipts");
    std::puts("PASS r709 nested contacts, script and socket observations wait for the enclosing pass");
}
}
