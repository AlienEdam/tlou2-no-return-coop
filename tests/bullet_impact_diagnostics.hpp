#pragma once

namespace r43_bullet_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace ref=r31_bullet_tests;
constexpr h::Scope scope{10019675438841325050ULL,11492243525557028964ULL,1,1};
struct Shot {std::uint64_t id,spawner;std::uint16_t occurrence;unsigned priorSerial;int hp;float raw;};
// R42 retained every HP pair and identity. The first nominal value and all geometry below are fixture inputs.
constexpr std::array<Shot,4> shots{{
    {8419394187464436002ULL,8410816843716098218ULL,3,9,70,900.f},
    {8419395286976064213ULL,8410816843716098218ULL,2,10,70,900.f},
    {8419387590394666736ULL,8410816843716098218ULL,5,17,70,900.f},
    {14514633795161380031ULL,5454861603677196160ULL,2,18,100,1020.f}}};
inline h::Target Target(unsigned i){return {shots[i].spawner,shots[i].occurrence,shots[i].id,shots[i].id};}
inline h::BulletImpact Impact(unsigned i){return r35_bullet_tests::Impact(i==3?0:1,1);}
struct Fixture {
    h::Channel stream;gc::ProtectedCopies copies;h::HostResolver resolver;
    NavigationActor player{0,73};
    std::array<NavigationActor,4> actors{NavigationActor{2,80},NavigationActor{3,81},NavigationActor{4,82},NavigationActor{5,83}};
    alignas(16) std::array<std::array<std::uint8_t,0x80>,4> storage{};
    std::array<unsigned,4> writes{},reactions{};
    h::BulletApplication bulletApplication{};
    unsigned index{};h::Time now{};
    static inline thread_local Fixture* active{};
    std::uintptr_t Hp(unsigned i)const{return reinterpret_cast<std::uintptr_t>(storage[i].data());}
    Fixture(){
        ej::Digest key{};key[3]=43;stream.Pair(key);copies.Select(scope);
        native::Write(player.Address()+0xc0,std::uint64_t{100});
        for(unsigned i=0;i<shots.size();++i){
            const auto& s=shots[i];
            native::Write(actors[i].Address()+0xc0,s.id);native::Write(actors[i].Address()+0x610,Hp(i));
            native::Write(Hp(i),ref::Image+gc::HealthVtable);native::Write(Hp(i)+0x40,s.hp);native::Write(Hp(i)+0x4c,s.hp+50);
            nr_enemy::View row{{scope.run,scope.encounter,19,s.spawner,s.id,s.occurrence},100,true,true,true,false,true,i,static_cast<float>(s.hp),s.id};
            copies.Remember(scope,row,gc::Identify(actors[i].Address()));
        }
    }
    static void __fastcall GuestResponse(void*,void*,void* hp,std::uintptr_t,std::uintptr_t){
        native::Write(reinterpret_cast<std::uintptr_t>(hp)+0x40,0);
    }
    static std::uint8_t __fastcall Nested(void* event,void* victim){
        auto& f=*active;
        Check(gc::MeasuredResponse(f.copies,f.stream,scope,f.player.handle,ref::Image,reinterpret_cast<std::uintptr_t>(victim),
              reinterpret_cast<std::uintptr_t>(event),h::Cause::MeasuredBullet,f.now,GuestResponse,reinterpret_cast<void*>(f.Hp(f.index)),0,0,0),
              "the NPC response shares the enclosing physical shot");
        return 73;
    }
    void Fire(unsigned i){
        index=i;const auto impact=Impact(i);gc::WeaponAttack data{};
        data.Put(0,ref::Image+gc::HitEvent);data.Put(8,player.handle);data.Put(0x18,0u);data.Put(0x20,impact.weapon);
        data.Put(0x40,shots[i].raw);data.Put(0x110,impact.world->point);data.Put(0x120,impact.WorldRay());
        data.Put(0x9a0,1u);data.Put(0x9d0,0u);
        if(i==0)data.Put(0x120,std::array<float,4>{}); // Simulated absent incoming direction.
        const auto event=reinterpret_cast<std::uintptr_t>(data.data.data()),victim=actors[i].Address();
        if(i==2){
            Check(gc::RunContact(copies,stream,scope,player.handle,ref::Image,event,victim,now,Nested,false,{},nullptr,true)==73,
                  "nested NPC response returns to the original dispatcher");
        }else{
            Check(gc::MeasuredResponse(copies,stream,scope,player.handle,ref::Image,victim,event,h::Cause::MeasuredBullet,now,
                  GuestResponse,reinterpret_cast<void*>(Hp(i)),0,0,0),"standalone NPC response observed its local damage");
        }
        Check(stream.queued==i+1,"only one signed event owns this physical shot");
        std::lock_guard lock(gc::nativeHitLock);
        const auto& observed=gc::nativeHitRing[(gc::nativeHitCount-1)%gc::nativeHitRing.size()];
        Check(observed.target==Target(i)&&observed.serial==i+1&&observed.after==0.f&&
              (i?observed.response.Valid():std::string_view(observed.response.reason)=="invalid incoming ray"),
              "the guest stores the impact decision with the exact shot number and target");
    }
    static void __fastcall Init(void* data,int type){
        Check(type==0,"bullet response constructor");
        const auto p=reinterpret_cast<std::uintptr_t>(data);native::Write(p,ref::Image+gc::AttackBaseTable);native::Write(p+0x18,type);
    }
    static void __fastcall Destroy(void*){}
    static void __fastcall Debit(void* victim,float amount,std::uint8_t,std::uint8_t,std::uint8_t){
        auto& f=*active;const auto i=f.index;int before{};
        Check(victim==reinterpret_cast<void*>(f.actors[i].Address())&&native::Read(f.Hp(i)+0x40,before)&&
              amount==static_cast<float>(shots[i].hp)&&!f.writes[i],"host debits the observed HP loss once");
        native::Write(f.Hp(i)+0x40,before-static_cast<int>(amount));++f.writes[i];
    }
    static void __fastcall React(void* victim,void* input,void*,std::uintptr_t,std::uintptr_t){
        auto& f=*active;const auto i=f.index;const auto e=reinterpret_cast<std::uintptr_t>(input);
        const auto info=gc::ReadNpcBullet(e);native::Handle who{};
        Check(f.writes[i]==1&&!f.reactions[i]&&victim==reinterpret_cast<void*>(f.actors[i].Address())&&
              info.Valid()&&info.raw==shots[i].raw&&info.impact==Impact(i)&&native::Read(e+8,who)&&who==f.player.handle&&
              gc::ReactionDebit::Block(f.Hp(i),gc::FinisherReturn,info.raw),"host reaction receives the original impact and blocks its nested debit");
        ++f.reactions[i];
    }
    h::Observation Inspect(const h::Event& e,const h::Progress&){
        if(e.serial<1||e.serial>shots.size())return {h::Health::Refused};
        index=static_cast<unsigned>(e.serial-1);const auto i=index;
        if(e.target!=Target(i))return {h::Health::Refused};
        int hp{};native::Read(Hp(i)+0x40,hp);
        const auto stamp=h::Stamp{19,actors[i].handle.generation,actors[i].handle.slot,Hp(i)};
        return {hp?h::Health::Alive:h::Health::Killed,stamp,i,static_cast<float>(hp),0,writes[i],hp?std::nullopt:std::optional{e.serial}};
    }
    bool Issue(const h::Event& e,const h::Observation& obs,unsigned){
        const auto i=index;
        Check(e.health.before==shots[i].hp&&e.health.after==0.f&&h::DebitAmount(e)==shots[i].hp,"host received the original measured loss");
        if(!i){
            Check(e.cause==h::Cause::MeasuredBullet&&!e.bullet,"missing ray falls back to measured HP with no reaction");
            ++writes[i];native::Write(Hp(i)+0x40,0);return true;
        }
        Check(h::HasMeasuredImpact(e)&&e.amount==shots[i].raw&&e.bullet==Impact(i),"host received nominal amount and original geometry");
        bulletApplication={};gc::ScopedDebit owned(obs.victim.component);
        return gc::ApplyWeaponAttack(ref::Image,e,player.handle,reinterpret_cast<void*>(actors[i].Address()),{Init,Destroy,Debit,React},
            []{return true;},[]{return true;},bulletApplication.nativeAttack,&bulletApplication);
    }
    bool Confirm(const h::Event& e,const h::Observation& obs){return obs.state==h::Health::Killed&&obs.mirroredGuestShot==e.serial;}
};
inline void Units(){
    gc::WeaponAttack data{};const auto event=reinterpret_cast<std::uintptr_t>(data.data.data());
    auto impact=Impact(1);
    data.Put(0x18,0u);data.Put(0x20,impact.weapon);data.Put(0x40,900.f);data.Put(0x9a0,1u);data.Put(0x9d0,7u);
    data.Put(0x110,impact.world->point);data.Put(0x120,impact.WorldRay());
    Check(std::string_view(gc::ReadNpcBullet(event).reason)=="unsupported reaction zone","diagnose unsupported hit zone without guessing");
    data.Put(0x9d0,0u);data.Put(0x9a0,6u);
    Check(std::string_view(gc::ReadNpcBullet(event).reason)=="unsupported reaction kind","diagnose unsupported NPC reaction type");
    data.Put(0x9a0,1u);data.Put(0x120,std::array<float,4>{});
    Check(std::string_view(gc::ReadNpcBullet(event).reason)=="invalid incoming ray","diagnose empty original direction");
    data.Put(0x120,impact.WorldRay());data.Put(0x110,std::array<float,4>{NAN,0,0,1});
    const auto invalid=gc::ReadNpcBullet(event);
    Check(std::string_view(invalid.reason)=="invalid impact point"&&invalid.Json().find("null")!=std::string::npos,"malformed point stays printable");
    data.Put(0x110,impact.world->point);Check(gc::ReadNpcBullet(event).impact==impact,"retain original unmodified contact");
    auto f=std::make_unique<Fixture>();Fixture::active=f.get();f->now=1000;f->stream.Link(scope,false,f->now);
    data.Put(8,f->actors[0].handle);
    Check(!gc::MeasuredResponse(f->copies,f->stream,scope,f->player.handle,ref::Image,f->actors[1].Address(),event,h::Cause::MeasuredBullet,
          f->now,Fixture::GuestResponse,reinterpret_cast<void*>(f->Hp(1)),0,0,0)&&!f->stream.queued,"another shooter cannot report the hit");
    h::Event e{scope,2,Target(1),900.f,h::Cause::Bullet,0,impact};e.health={70,0};ej::Digest key{};
    auto wire=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,0);h::Kind kind{};h::Event decoded{};unsigned age{};
    Check(h::Decode(key,wire,kind,decoded,age)&&decoded==e&&!h::IsHostWound(wire),"distinct measured-impact messages round-trip");
    wire[132]^=1;Check(!h::Decode(key,wire,kind,decoded,age),"the original health is authenticated with the impact");
    native::Write(f->Hp(1)+0x40,90);h::Progress progress{};
    Check(f->resolver.Step(e,progress,*f)==h::Result::Applied&&f->writes[1]==1&&f->reactions[1]==1,"a 70 HP loss on a 90 HP host target leaves 20");
    int after{};Check(native::Read(f->Hp(1)+0x40,after)&&after==20,"nominal damage cannot kill a healthy host target a second time");
    struct Settled:Fixture{
        h::Observation observation{};
        h::Observation Inspect(const h::Event&,const h::Progress&){return observation;}
        bool Issue(const h::Event&,const h::Observation&,unsigned){throw std::runtime_error("a prior death must never enter the reaction or debit");}
    };
    auto settled=std::make_unique<Settled>();settled->observation={h::Health::GuestReportedZero,{19,2,3,4},0,0,0,0,e.serial};
    h::Progress already{};
    Check(settled->resolver.Step(e,already,*settled)==h::Result::Applied&&already.bullet.healthAlreadySettled&&!already.issued,
          "a matched zero received first is acknowledged without a second debit or reaction");
    settled->observation.state=h::Health::MirroredGuestKill;settled->observation.mirroredGuestShot=e.serial+1;already={};
    Check(settled->resolver.Step(e,already,*settled)==h::Result::Refused&&!already.bullet.healthAlreadySettled,
          "an unrelated mirrored gunshot cannot take this shot's credit");
    Fixture::active=nullptr;
    std::cout<<"PASS r43 measured bullet impact diagnostics and separate nominal damage\n";
}
inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"r43 WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Fixture>();Fixture::active=f.get();auto& c=f->stream;unsigned fired{};bool dropped{};
    const auto start=GetTickCount64();h::Time done{};
    while(GetTickCount64()-start<6500){
        const auto now=GetTickCount64();f->now=now;c.Link(scope,!guest,now);
        if(guest&&fired<shots.size()&&c.acknowledged==fired)f->Fire(fired++);
        std::array<std::uint8_t,512> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf))
            Check(peer.Same(from)&&c.Receive(h::Bytes(buf).first(static_cast<unsigned>(n)),now),"receive measured guest bullet or reply");
        if(!guest)c.Drain(now,[&](const auto& e,auto& p){return f->resolver.Step(e,p,*f);});
        c.Flush(now,[&](h::Bytes wire){
            if(!guest&&!dropped&&wire[3]=='9'){dropped=true;return;}
            Check(udp.Send(peer,wire),"send measured impact or fallback");
            if(guest)Check(udp.Send(peer,wire),"duplicate request");
        });
        if(guest?c.acknowledged==4:c.applied==4){
            if(!done)done=now;
            if(guest||now-done>350){
                Check(!c.refused&&!c.expired&&(guest?fired==4:(dropped&&c.duplicates>=4&&
                    f->writes==std::array<unsigned,4>{1,1,1,1}&&f->reactions==std::array<unsigned,4>{0,1,1,1})),"four shots settled once across retries");
                auto measured=c.ReceiptsJson(h::Cause::MeasuredBullet),rich=c.HealthReceiptsJson(true);
                Check(measured.size()>2&&rich.size()>2,"both evidence paths have receipts");
                std::cout<<measured.substr(0,measured.size()-1)<<","<<rich.substr(1)<<"\n";Fixture::active=nullptr;return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("r43 four recorded HP transitions failed to converge");
}
}
