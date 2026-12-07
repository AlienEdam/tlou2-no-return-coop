#pragma once

namespace r39_combat_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace roots=standalone::enemy_roots;
using enemy_root_fixture::At;
using enemy_root_fixture::Motion;
constexpr auto image=r31_bullet_tests::Image;
constexpr auto scope=r35_bullet_tests::scope;

inline void Placement(){
    roots::Follow follow;bool warp{};
    auto shown=At(0);auto now=roots::Clock{2000};
    for(unsigned frame=0;frame<110;++frame){
        now+=16;
        const auto next=follow.Next(At(-4),At(29.717f),Motion(29.717f,frame+1,now),now,warp,true,static_cast<std::uint32_t>(1000*now),true);
        Check(!warp&&(!frame||(next.position[0]>=shown.position[0]&&roots::Distance(shown,next)<=.651f)),
              "a visible guest copy converges without oscillating over the recorded gap");
        shown=next;
    }
    Check(shown.position==At(29.717f).position,"the visible copy reaches the host");
    roots::Pose held{};
    Check(follow.Missing(At(-12),now+290,held,true)&&held.position==shown.position&&
          !follow.AcceptsSource(static_cast<std::uint32_t>(1000*now-20000),now+420,true),
          "a held lease keeps the displayed root and rejects a delayed frame across an update gap");
    auto next=follow.Next(At(1),At(30),Motion(30,111,now+450),now+450,warp,true,static_cast<std::uint32_t>(1000*(now+450)),true);
    Check(!warp&&next.position[0]>=shown.position[0]&&next.position[0]<=30.f,"resuming does not adopt a distant local AI position");
    follow.Local(At(11),now+460);
    next=follow.Next(At(-12),At(30),Motion(30,112,now+476),now+476,warp,true,static_cast<std::uint32_t>(1000*(now+476)),true);
    Check(!warp&&next.position[0]>=11.f&&next.position[0]<12.f,"an actual guest grapple explicitly transfers root ownership");
    struct Game:enemy_fixture::Native {
        unsigned prepares{},walks{},teleports{};
        bool HostRootFamily(const nr_enemy::Binding& b)const{return b==binding;}
        bool PrepareRoot(const nr_enemy::Reading&,const nr_enemy::View&,const nr_enemy::Sample&,std::uint64_t){++prepares;return true;}
        bool Walk(const nr_enemy::Binding&,const std::array<float,3>&,unsigned){++walks;return true;}
        bool Teleport(const nr_enemy::Binding&,const std::array<float,3>&){++teleports;return true;}
        bool OnScreen(const std::array<float,3>&){return false;}
    } game;
    nr_enemy::Lease lease;
    nr_enemy::Link link{10,20,3,1,4000,true,false,true};
    nr_enemy::View v{{3,1,1,71,game.binding.id,0},4000,true,true,true,false,true,0,80,901};
    nr_enemy::Sample s{};s.hostBoot=10;s.joinBoot=20;s.run=3;s.encounter=1;s.spawner=71;s.sequence=1;
    s.received=4000;s.capturedUs=80000;s.look=game.binding.look;s.poseReady=true;s.pose.position={53.3f,0,0};
    lease.Tick(link,v,s,4000,true,true,false,true,game,true);
    lease.Tick(link,v,s,4010,false,true,false,true,game,true);
    Check(lease.Owns()&&!lease.PreparedRoot()&&!game.prepares,"a duplicate sample cannot place a distant paired NPC");
    ++s.sequence;s.capturedUs+=50000;s.received=4050;v.sampled=link.at=4050;
    lease.Tick(link,v,s,4050,false,true,false,true,game,true);
    lease.Tick(link,v,s,4070,false,true,false,true,game,true);
    Check(lease.PreparedRoot()&&game.prepares==1&&!game.walks&&!game.teleports,"one host placement owns movement from acquisition onward");
}

struct Combat {
    r35_bullet_tests::Fixture actors;
    h::HostResolver resolver;
    float hp=100.75f;unsigned issued{};h::Time now{};bool dry{},inNested{};
    static inline thread_local Combat* active{};
    explicit Combat(bool guest):actors(guest){
        native::Write(actors.Hp(0)+0x44,.75f);native::Write(actors.Hp(0)+0x4c,101);
    }
    static std::uint8_t __fastcall Stock(void* event,void* victim){
        auto& self=*active;auto* p=gc::effectiveContact.Get();
        Check(p&&p->Measuring(),"a local attack on the paired enemy owns the native readback");
        if(self.dry)return 7;
        if(p->measuredCause==h::Cause::MeasuredMelee&&!self.inNested){
            self.inNested=true;
            const auto result=gc::RunContact(self.actors.copies,self.actors.channel,scope,self.actors.player.handle,image,
                reinterpret_cast<std::uintptr_t>(event),reinterpret_cast<std::uintptr_t>(victim),self.now,Stock,false,{},nullptr,true);
            self.inNested=false;return result;
        }
        const auto storage=p->component;
        Check(!gc::CapturePrediction(scope,self.actors.player.handle,storage,17500.f,self.now)&&
              !gc::CaptureDebit(scope,self.actors.player.handle,storage,17500.f,self.now),"the engine can resolve the real debit");
        self.hp=p->measuredCause==h::Cause::MeasuredMelee?0.f:72.25f;
        const int integer=static_cast<int>(self.hp);
        Check(!gc::CaptureSet(scope,self.actors.player.handle,storage,integer,self.now),"the stock hit may write its local HP");
        native::Write(storage+0x40,integer);native::Write(storage+0x44,self.hp-static_cast<float>(integer));return 17;
    }
    void Attack(unsigned attack,bool miss=false){
        gc::WeaponAttack data{};
        data.Put(0,image+(attack?gc::HitEvent2:gc::HitEvent));data.Put(8,actors.player.handle);
        data.Put(0x18,attack);data.Put(0x20,attack?r34_weapon_tests::Bat:r31_bullet_tests::Weapon);
        data.Put(0x40,17500.f);data.Put(0x9a0,1u);data.Put(0x9d0,9u); // synthetic unsupported reaction zone
        dry=miss;const auto e=reinterpret_cast<std::uintptr_t>(data.data.data());
        const auto ret=gc::RunContact(actors.copies,actors.channel,scope,actors.player.handle,image,e,actors.actors[0].Address(),
                                      now,Stock,false,{},nullptr,true);
        Check(ret==(miss?7:17),"natural contact returns its original value");
    }
    h::Observation Inspect(const h::Event& e,const h::Progress&){
        if(e.target!=r35_bullet_tests::Target(0))return {h::Health::Refused};
        return {h::Health::Alive,{19,11,0x10000,0x20000},0,hp,0,issued};
    }
    bool Issue(const h::Event& e,const h::Observation&,unsigned){
        Check(h::Measured(e.cause)&&e.health.before==hp&&e.amount==hp-e.health.after,"only the actual signed health loss reaches the host");
        hp=(std::max)(0.f,hp-e.amount);++issued;return true;
    }
    bool Confirm(const h::Event&,const h::Observation&){return false;}
};

inline void Units(){
    Placement();
    auto f=std::make_unique<Combat>(true);Combat::active=f.get();
    auto& owners=f->actors.copies;auto& stream=f->actors.channel;const auto seat=f->actors.player.handle;
    f->now=3000;stream.Link(scope,false,f->now);
    f->Attack(1,true);
    Check(!stream.queued&&f->hp==100.75f,"an unproven large animation marker sends no debit");
    auto& actor=f->actors.actors[0];const auto t=r35_bullet_tests::Target(0);
    nr_enemy::View row{{scope.run,scope.encounter,19,t.spawner,t.guestId,t.occurrence},3000,true,true,true,false,true,0,100.75f,t.hostId};
    bool nativeDebit{};std::uint64_t victim{};
    Check(gc::CaptureFinisher(owners,stream,scope,seat,image,f->actors.Hp(0),15000,gc::FinisherReturn,gc::FinisherMode,
        3000,0,true,&victim)&&!victim&&!stream.queued,"a detached native finishing debit waits for its attacker");
    const auto move=gc::Sid("fist-kick-face-kill-sync");const auto local=gc::Identify(f->actors.player.Address());
    namespace mq=standalone::melee_query;
    const auto victimId=gc::Identify(actor.Address()).id;
    Check(!owners.DefenderFinish(scope,local,3080,[&](auto id){return mq::Reading{move,id,local.id,true};}).valid,
          "an enemy killing the guest cannot confirm a guest finisher");
    const auto witness=owners.DefenderFinish(scope,local,3080,[&](auto id){
        Check(id==victimId,"only the pending defender is queried");return mq::Reading{move,local.id,id,true};
    });
    Check(witness.valid&&gc::ObserveAction(owners,scope,seat,row,witness.move,witness.attacker,witness.defender,3080),
          "the victim can identify the offensive guest when the player's own move is empty");
    const auto fight=owners.CurrentFight(scope,seat,3080);
    Check(owners.ResolveFinish(scope,fight,image,3080,stream,&nativeDebit)&&nativeDebit&&stream.queued==1,
          "the later verified local fight releases both the native debit and its host request");
    Check(!owners.ResolveFinish(scope,fight,image,3081,stream,&nativeDebit)&&!nativeDebit,"a repeated action sample cannot replay that killing stroke");
    h::Event e{scope,1,t,28.5f,h::Cause::MeasuredBullet};e.health={100.75f,72.25f};
    ej::Digest key{};const auto bytes=h::Encode<h::HealthDatagram>(key,h::Kind::Request,e,0);
    h::Kind kind{};h::Event decoded{};unsigned age{};
    Check(h::Decode(key,bytes,kind,decoded,age)&&e==decoded,"fractional health survives both wire endpoints");
    auto tampered=bytes;tampered[88]^=1;Check(!h::Decode(key,tampered,kind,decoded,age),"modified health fails authentication");
    e.amount=17500;Check(!h::Valid(e),"a raw damage marker cannot replace the measured loss");
    {
        gc::ReplicaMarker marker{gc::Identify(actor.Address()),f->actors.Hp(0)};
        gc::ReplicaMarker::active=&marker;
        Check(gc::ReplicaMarker::Owns(marker.component)&&!gc::ReplicaMarker::Owns(f->actors.Hp(1)),
              "the host finishing animation keeps its return value while its duplicate health write is isolated");
        {gc::ScopedDebit signedReplay(marker.component);Check(!gc::ReplicaMarker::Owns(marker.component),"the signed host debit takes precedence");}
        gc::ReplicaMarker::active=nullptr;
    }
    {
        auto isolated=std::make_unique<Combat>(true);auto& a=isolated->actors;const auto hp=a.Hp(0),body=a.actors[0].Address();
        gc::WeaponAttack event{};event.Put(0x18,0u);event.Put(0x20,r31_bullet_tests::Weapon);event.Put(0x40,7000.f);
        event.Put(0x9a0,1u);event.Put(0x9d0,9u);const auto addr=reinterpret_cast<std::uintptr_t>(event.data.data());
        a.channel.Link(scope,false,3200);const auto cause=gc::NativeCause(image,addr,true);
        const auto response=+[](void*,void*,void* storage,std::uintptr_t,std::uintptr_t){
            native::Write(reinterpret_cast<std::uintptr_t>(storage)+0x40,86);
        };
        event.Put(8,a.actors[1].handle);
        const auto measure=[&]{return gc::MeasuredResponse(a.copies,a.channel,scope,a.player.handle,image,body,addr,cause,3200,response,
                                                        reinterpret_cast<void*>(hp),1,1,0);};
        Check(!measure()&&!a.channel.queued,"another shooter cannot use a bare NPC response");
        event.Put(8,a.player.handle);
        Check(measure()&&a.channel.queued==1&&measure()&&a.channel.queued==1,
              "a genuine NPC-only response reports its health change once, including with an unsupported reaction zone");
    }
    Combat::active=nullptr;
}

inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"guest combat fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Combat>(guest);Combat::active=f.get();auto& c=f->actors.channel;
    unsigned sent{};bool lost{};h::Time done{};const auto start=GetTickCount64();
    while(GetTickCount64()-start<6500){
        const auto now=GetTickCount64();f->now=now;c.Link(scope,!guest,now);
        if(guest&&sent<2&&c.acknowledged==sent)f->Attack(sent++);
        std::array<std::uint8_t,512> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf))
            Check(peer.Same(from)&&c.Receive(h::Bytes(buf).first(static_cast<unsigned>(n)),now),"paired measured health transport");
        if(!guest)c.Drain(now,[&](const auto& e,auto& p){return f->resolver.Step(e,p,*f);});
        c.Flush(now,[&](h::Bytes bytes){
            if(!guest&&!lost){lost=true;return;}
            Check(bytes.size()==h::HealthDatagram{}.size()&&bytes[3]=='8'&&udp.Send(peer,bytes),"send measured hit or receipt");
            if(guest)Check(udp.Send(peer,bytes),"duplicate guest request");
        });
        if(guest?c.acknowledged==2:c.applied==2){
            if(!done)done=now;
            if(guest||now-done>350){
                Check(!c.refused&&!c.expired&&f->hp==0&&(guest?c.queued==2:(f->issued==2&&c.duplicates>=2)),
                      "one wound and one kill apply exactly once under duplicated delivery");
                std::cout<<c.ReceiptsJson(h::Cause::MeasuredBullet)<<"\n";Combat::active=nullptr;return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("measured guest damage did not converge");
}
}
