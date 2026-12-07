#pragma once

namespace r35_bullet_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace reference=r31_bullet_tests;
constexpr h::Scope scope{3701,3702,5,2};
const std::array shots{reference::Jackson(true),reference::Jackson(false)};
inline h::Target Target(unsigned i){return {921,static_cast<std::uint16_t>(i),7900u+i,shots[i].hostId};}
inline h::BulletImpact Impact(unsigned i,unsigned kind){
    const auto& s=shots[i];
    return {reference::Weapon,{},s.direction,h::BulletWorld{{s.point[0],s.point[1],s.point[2],1.f},0.f,kind,0}};
}
struct Fixture {
    h::Channel channel;gc::ProtectedCopies copies;h::HostResolver resolver;
    NavigationActor player{0,13};std::array<NavigationActor,2> actors{NavigationActor{2,22},NavigationActor{3,23}};
    alignas(16) std::array<std::array<std::uint8_t,0x80>,2> health{};
    h::BulletApplication bulletApplication{};
    std::array<unsigned,2> writes{},responses{};
    unsigned slot{},inits{},destroys{},guestAttachments{};
    h::Time tick{};bool retired{},expectMeasuredDamage{true};
    static inline thread_local Fixture* active{};
    std::uintptr_t Hp(unsigned i)const{return reinterpret_cast<std::uintptr_t>(health[i].data());}
    explicit Fixture(bool guest){
        native::Write(player.Address()+0xc0,guest?std::uint64_t{123}:std::uint64_t{456});
        ej::Digest key{};key[5]=65;channel.Pair(key);copies.Select(scope);
        for(unsigned i=0;i<shots.size();++i){
            const auto t=Target(i);const auto id=guest?t.guestId:t.hostId;
            native::Write(actors[i].Address()+0xc0,id);native::Write(actors[i].Address()+0x610,Hp(i));
            native::Write(Hp(i),reference::Image+gc::HealthVtable);
            native::Write(Hp(i)+0x40,100);native::Write(Hp(i)+0x4c,100);
            nr_enemy::View row{{scope.run,scope.encounter,19,t.spawner,id,t.occurrence},100,true,true,true,false,true,i,100.f,guest?t.hostId:t.guestId};
            copies.Remember(scope,row,gc::Identify(actors[i].Address()));
        }
    }
    bool Attach(std::uintptr_t event){
        const auto observed=gc::WorldBullet(event,true);
        return observed&&gc::AttachGuestBullet(copies,channel,scope,player.handle,actors[slot].Address(),event,shots[slot].amount,observed,tick);
    }
    static std::uint8_t __fastcall GuestStock(void* input,void* victim){
        auto& f=*active;const auto i=f.slot;const auto e=reinterpret_cast<std::uintptr_t>(input);
        const auto expected=Impact(i,1);
        Check(gc::effectiveContact.Get()&&gc::effectiveContact.Get()->bulletSerial==i+1&&gc::effectiveContact.Get()->bulletEvent==e&&
              reinterpret_cast<std::uintptr_t>(victim)==f.actors[i].Address(),"P2 reserves one shot number before local damage or death");
        if(i==0){
            // The natural response can refine the world contact inside the same firing call.
            native::Write(e+0x110,expected.world->point);
            Check(f.Attach(e)&&!f.Attach(e),"only the matching native response enriches the original request");
            ++f.guestAttachments;
        }
        f.channel.Flush(f.tick,[](h::Bytes){throw std::runtime_error("guest reported before the stock contact returned");});
        Check(!gc::CaptureDebit(scope,f.player.handle,f.Hp(i),shots[i].amount,f.tick)&&
              !gc::CaptureSet(scope,f.player.handle,f.Hp(i),0,f.tick)&&native::Write(f.Hp(i)+0x40,0),"P2 keeps its own lethal gunshot");
        return 73;
    }
    void Fire(unsigned i){
        slot=i;auto impact=Impact(i,1);gc::WeaponAttack event{};
        event.Put(0,reference::Image+gc::HitEvent);event.Put(8,player.handle);
        event.Put(0x18,0u);event.Put(0x20,impact.weapon);event.Put(0x40,shots[i].amount);event.Put(0x44,1u);
        auto initial=impact.world->point;if(!i)initial[0]+=.20f;
        event.Put(0x110,initial);event.Put(0x120,impact.WorldRay());event.Put(0x9a0,1u);event.Put(0x9d0,0u);
        const auto e=reinterpret_cast<std::uintptr_t>(event.data.data()),body=actors[i].Address();
        const auto trigger=gc::GuestWorldBullet(reference::Image,reference::Caller,e);
        Check(trigger&&trigger.world&&!trigger.world->kind&&trigger.world->point==initial,"single-contact dispatch identifies an unconfirmed bullet");
        Check(gc::RunContact(copies,channel,scope,player.handle,reference::Image,e,body,tick,GuestStock,false,trigger)==73,"stock return propagates");
        if(i){
            channel.Flush(tick,[](h::Bytes){throw std::runtime_error("health-only report preempted the NPC response");});
            event.Put(8,actors[0].handle);Check(!Attach(e),"another shooter cannot attach its attack to P2");
            event.Put(8,player.handle);Check(Attach(e)&&!Attach(e),"a unique delayed response retains the firing player's original number");
            ++guestAttachments;
        }
    }
    static void __fastcall Init(void* ptr,int type){
        auto& f=*active;Check(type==0,"host requests a bullet response from the constructor");++f.inits;
        const auto p=reinterpret_cast<std::uintptr_t>(ptr);
        native::Write(p,reference::Image+gc::AttackBaseTable);native::Write(p+0x18,type);
    }
    static void __fastcall Destroy(void*){++active->destroys;}
    static void __fastcall Debit(void* victim,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c){
        auto& f=*active;const auto i=f.slot;int before{};
        Check(reinterpret_cast<std::uintptr_t>(victim)==f.actors[i].Address()&&amount==(f.expectMeasuredDamage?100.f:shots[i].amount)&&a==0&&b==1&&c==0&&
              gc::issuingComponent==f.Hp(i)&&!gc::ReactionDebit::Block(f.Hp(i),gc::FinisherReturn,amount)&&
              native::Read(f.Hp(i)+0x40,before)&&before==100,"host's direct damage is measured and enters once");
        native::Write(f.Hp(i)+0x40,0);++f.writes[i];
    }
    static void __fastcall Response(void* victim,void* input,void* output,std::uintptr_t a,std::uintptr_t b){
        auto& f=*active;const auto i=f.slot;const auto e=reinterpret_cast<std::uintptr_t>(input);
        native::Handle source{};float amount{};int after{};
        Check(f.writes[i]==1&&!f.responses[i]&&native::Read(f.Hp(i)+0x40,after)&&after==0&&a==1&&b==1&&
              reinterpret_cast<std::uintptr_t>(victim)==f.actors[i].Address()&&native::Read(e+8,source)&&source==f.player.handle&&
              native::Resolve(source)==f.player.Address()&&native::Read(e+0x40,amount)&&amount==shots[i].amount&&
              gc::WorldBullet(e,true)==Impact(i,1),"actual NPC arguments retain P2, raw damage and both original world vectors after the debit");
        const auto* scratch=static_cast<const std::uint8_t*>(output);
        Check((reinterpret_cast<std::uintptr_t>(output)&15)==0,"aligned response scratch");
        for(unsigned n=0;n<32;++n)for(unsigned byte=0;byte<4;++byte)Check(scratch[n*0x30+0x10+byte]==0xff,"initialized response scratch");
        Check(!gc::ReactionDebit::Block(f.Hp(1-i),gc::FinisherReturn,amount)&&!gc::ReactionDebit::Block(f.Hp(i),gc::FinisherReturn+1,amount)&&
              gc::ReactionDebit::Block(f.Hp(i),gc::FinisherReturn,amount),"only the matching nested response debit is suppressed");
        ++f.responses[i];
    }
    h::Observation Inspect(const h::Event& e,const h::Progress&){
        if(!e.serial||e.serial>2)return {h::Health::Refused};
        const auto i=static_cast<unsigned>(e.serial-1);
        if(e.target!=Target(i)||e.amount!=shots[i].amount||e.cause!=h::Cause::Bullet||!e.bullet.world||
           e.bullet!=Impact(i,e.bullet.world->kind))return {h::Health::Refused};
        const auto& actor=actors[i];
        return {writes[i]?h::Health::Killed:h::Health::Alive,{19,actor.handle.generation,actor.handle.slot,Hp(i)},i,
                writes[i]?0.f:100.f,0,writes[i],writes[i]?std::optional<std::uint64_t>(e.serial):std::nullopt};
    }
    bool Issue(const h::Event& e,const h::Observation& obs,unsigned){
        slot=static_cast<unsigned>(e.serial-1);bulletApplication={};
        gc::ScopedDebit owned(obs.victim.component);
        return gc::ApplyWeaponAttack(reference::Image,e,e.bullet.world->kind?player.handle:native::Handle{},
            reinterpret_cast<void*>(actors[slot].Address()),{Init,Destroy,Debit,Response},[&]{return !retired||!writes[slot];},
            []{return true;},bulletApplication.nativeAttack,&bulletApplication);
    }
    bool Confirm(const h::Event& e,const h::Observation& o){return o.state==h::Health::Killed&&o.mirroredGuestShot==e.serial;}
};
inline void Units(){
    const auto t=Target(0);const auto raw=Impact(0,0),full=Impact(0,1);
    h::Event hit{scope,1,t,shots[0].amount,h::Cause::Bullet,0,full};
    ej::Digest key{};key[7]=21;auto packet=h::Encode<h::WorldBulletDatagram>(key,h::Kind::Request,hit,17);
    h::Kind kind{};h::Event decoded{};unsigned age{};
    Check(h::Decode(key,packet,kind,decoded,age)&&decoded==hit&&age==17,"both four-lane vectors and response fields survive the wire");
    packet[124]^=1;Check(!h::Decode(key,packet,kind,decoded,age),"modified response kind is rejected");
    auto invalid=hit;invalid.bullet.world->point[0]=NAN;Check(!h::Valid(invalid),"nonfinite point is rejected");
    invalid=hit;invalid.bullet.direction={};Check(!h::Valid(invalid),"missing ray is rejected");
    invalid=hit;invalid.bullet.world->zone=9;Check(!h::Valid(invalid),"an unverified response zone cannot request a reaction");
    const h::BulletOrigin origin{{130,2,123},{19,7,44,55}};
    auto ch=std::make_unique<h::Channel>();ch->Pair(key);ch->Link(scope,false,100);
    const auto begin=[&]{return ch->QueueBullet(scope,t,hit.amount,100,raw,origin);};
    const auto first=begin(),second=begin();auto other=origin;++other.victim.generation;
    Check(first==1&&second==2&&!ch->AttachBullet(scope,t,origin,hit.amount,full,100,0)&&
          !ch->AttachBullet(scope,t,other,hit.amount,full,100,first),"ambiguous contacts and recycled generations cannot borrow a shot");
    ch->FinishBullet(scope,first,origin,true);ch->FinishBullet(scope,second,origin,false);
    unsigned sends{};std::vector<std::uint8_t> saved;
    const auto send=[&](h::Bytes w){++sends;saved.assign(w.begin(),w.end());};
    constexpr std::string_view label="Standalone-r23-guest-enemy-hit";
    const auto transportKey=ej::Hmac(key,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    hit.bullet=raw;auto premature=h::Encode<h::WorldBulletDatagram>(transportKey,h::Kind::Applied,hit,0);
    ch->Receive(premature,100);Check(!ch->acknowledged,"an unsent pending shot cannot be acknowledged");
    ch->Flush(100+h::RetryMs-1,send);Check(!sends,"a natural hit response gets one resend interval to arrive");
    ch->Flush(100+h::RetryMs,send);
    Check(sends==1&&h::Decode(transportKey,saved,kind,decoded,age)&&decoded==hit&&
          !ch->AttachBullet(scope,t,origin,hit.amount,full,200,first),"verified health sends alone and cannot later gain a second reaction");
    ch->Receive(premature,200);ch->Link(scope,false,100+h::LifeMs);ch->Flush(100+h::LifeMs,send);
    Check(sends==1&&ch->expired==1&&ch->acknowledged==1,"a bare trigger with neither response nor health expires");
    auto f=std::make_unique<Fixture>(false);Fixture::active=f.get();h::Progress p;
    f->expectMeasuredDamage=false; // These two legacy events contain only nominal damage.
    Check(f->resolver.Step(hit,p,*f)==h::Result::Applied&&f->writes[0]==1&&!f->inits&&!f->responses[0],"health-only evidence debits without constructing an NPC reaction");
    hit.serial=2;hit.target=Target(1);hit.amount=shots[1].amount;hit.bullet=Impact(1,1);f->retired=true;p={};
    Check(f->resolver.Step(hit,p,*f)==h::Result::Refused&&p.issued&&f->writes[1]==1&&!f->responses[1]&&f->inits==f->destroys,
          "a target retired in the debit cannot transfer its reaction or earn a full-hit receipt");
    Check(f->resolver.Step(hit,p,*f)==h::Result::Refused&&f->writes[1]==1,"retrying a partial call cannot reissue damage");
    Fixture::active=nullptr;
}
inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"bullet fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Fixture>(guest);Fixture::active=f.get();unsigned fired{};bool dropped{};
    const auto start=GetTickCount64();h::Time done{};
    while(GetTickCount64()-start<6500){
        const auto now=GetTickCount64();f->tick=now;f->channel.Link(scope,!guest,now);
        if(guest&&fired<shots.size()&&f->channel.acknowledged==fired)f->Fire(fired++);
        std::array<std::uint8_t,512> buffer{};sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer))
            Check(peer.Same(from)&&f->channel.Receive(h::Bytes(buffer).first(static_cast<unsigned>(n)),now),"paired UDP bullet delivery");
        if(!guest)f->channel.Drain(now,[&](const auto& hit,auto& p){return f->resolver.Step(hit,p,*f);});
        f->channel.Flush(now,[&](h::Bytes wire){
            Check(wire.size()==h::MeasuredImpactDatagram{}.size()&&wire[3]=='9',"the signed world-space shot includes the guest HP loss");
            if(!guest&&!dropped){dropped=true;return;}
            Check(udp.Send(peer,wire),"send world shot or receipt");
            if(guest)Check(udp.Send(peer,wire),"duplicate signed gunshot request");
        });
        if(guest?f->channel.acknowledged==2:f->channel.applied==2){
            if(!done)done=now;
            if(guest||now-done>350){
                Check(!f->channel.refused&&!f->channel.expired&&
                      (guest?f->guestAttachments==2:(f->channel.duplicates>=2&&f->writes==std::array<unsigned,2>{1,1}&&
                       f->responses==f->writes&&f->inits==2&&f->destroys==2)),"both distinct lethal shots resolve exactly once");
                Check(!gc::ReactionDebit::active,"reaction damage filter is scoped to the original call");
                std::cout<<f->channel.HealthReceiptsJson(true)<<"\n";Fixture::active=nullptr;return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("two Jackson gunshots did not converge");
}
}
