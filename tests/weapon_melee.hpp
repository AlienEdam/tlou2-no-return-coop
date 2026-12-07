#pragma once

namespace r34_weapon_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
constexpr std::uintptr_t Image=0x140000000ULL;
constexpr std::uint64_t Bat=0x12058893db29e333ULL,Blade=0xc7774a1b137f27cdULL;
constexpr h::Scope scope{1701,1702,3,1};
struct Strike {unsigned slot;std::uint64_t host;float amount;h::MeleeImpact impact;};
// XYZ, weapon, target and raw amount are from the five paired Jackson type-1 records.
// The log prints three axes. The W values below are fixture inputs.
constexpr std::array<Strike,5> strikes{{
    {0,31442,50,{Bat,{-75.95f,.95f,114.11f,1},{.91f,.25f,.34f,0}}},
    {1,31386,50,{Bat,{-57.64f,1.41f,104.60f,1},{.51f,-.29f,-.81f,0}}},
    {2,58853,50,{Bat,{-68.82f,.66f,138.84f,1},{.37f,-.93f,-.03f,0}}},
    {3,58866,12,{Blade,{-68.38f,1.16f,136.89f,1},{-.42f,-.03f,.91f,0}}},
    {3,58866,12,{Blade,{-68.57f,.57f,137.30f,1},{-.42f,-.61f,.68f,0}}}
}};
inline h::Target Target(const Strike& s){return {921,static_cast<std::uint16_t>(s.slot),9000u+s.slot,s.host};}
struct Fixture {
    h::Channel channel;gc::ProtectedCopies copies;h::HostResolver resolver;
    NavigationActor player{0,11};
    std::array<NavigationActor,4> enemies{NavigationActor{2,16},NavigationActor{3,17},NavigationActor{4,18},NavigationActor{5,19}};
    alignas(16) std::array<std::array<std::uint8_t,0x80>,4> health{};
    std::array<unsigned,4> debits{};
    unsigned ordinal{},writes{},responses{},constructed{},destroyed{},nativeGuestResponses{};
    bool retireAfterDebit{},retired{},allow{true};
    const bool guest;
    h::Time tick{};
    h::MeleeApplication meleeApplication{};
    static inline thread_local Fixture* active{};
    std::uintptr_t Hp(unsigned i)const{return reinterpret_cast<std::uintptr_t>(health[i].data());}
    explicit Fixture(bool joining):guest(joining){
        native::Write(player.Address()+0xc0,guest?std::uint64_t{123}:std::uint64_t{456});
        ej::Digest secret{};secret[5]=44;channel.Pair(secret);copies.Select(scope);
        for(unsigned i=0;i<4;++i){
            const auto t=Target(strikes[i]);const auto id=guest?t.guestId:t.hostId;
            native::Write(enemies[i].Address()+0xc0,id);native::Write(enemies[i].Address()+0x610,Hp(i));
            native::Write(Hp(i),Image+gc::HealthVtable);native::Write(Hp(i)+0x40,200);native::Write(Hp(i)+0x4c,200);
            nr_enemy::View row{{scope.run,scope.encounter,19,t.spawner,id,t.occurrence},100,true,true,true,false,true,i,200.f,guest?t.hostId:t.guestId};
            copies.Remember(scope,row,gc::Identify(enemies[i].Address()));
        }
    }
    static void __fastcall GuestBase(void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b){
        auto& f=*active;const auto& s=strikes[f.ordinal];
        Check(gc::NativeWeaponFrame::Nested(reinterpret_cast<std::uintptr_t>(victim),reinterpret_cast<std::uintptr_t>(event))&&
              gc::NativeWeaponFrame::Owns(f.Hp(s.slot))&&scratch==&f.ordinal&&a==1&&b==0x3f000000ULL,"nested guest NPC response keeps original output and flags");
        ++f.nativeGuestResponses;
    }
    static void __fastcall GuestOverride(void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b){
        gc::WeaponResponse(GuestBase,victim,event,scratch,a,b);
    }
    static std::uint8_t __fastcall Stock(void* info,void* victim){
        auto& f=*active;const auto& s=strikes[f.ordinal];const auto body=reinterpret_cast<std::uintptr_t>(victim);
        const auto e=reinterpret_cast<std::uintptr_t>(info);const auto hp=f.Hp(s.slot);
        Check(body==f.enemies[s.slot].Address()&&gc::effectiveContact.Get()&&gc::effectiveContact.Get()->nativeWeaponMelee,"the ordinary guest contact uses the stock local path");
        // One outer dispatch has no ray until the NPC response is built. It still owns just one hit.
        if(f.ordinal==1)native::Write(e+0x120,s.impact.direction);
        float amount{};h::MeleeImpact impact;
        Check(gc::ReadWeaponMelee(e,amount,impact)&&amount==s.amount&&impact==s.impact,"guest sampling reads both world vectors and the weapon");
        Check(!gc::CapturePrediction(scope,f.player.handle,hp,amount,f.tick)&&!gc::CaptureDebit(scope,f.player.handle,hp,amount,f.tick),
              "the guest health path receives its own armed contact");
        if(f.ordinal!=1){
            int before{};native::Read(hp+0x40,before);const int after=before-static_cast<int>(amount);
            Check(!gc::CaptureSet(scope,f.player.handle,hp,after,f.tick)&&native::Write(hp+0x40,after),"guest NPC retains its own health change");
        }
        Check(gc::GuestWeaponResponse(f.copies,f.channel,scope,f.player.handle,body,e,amount,impact,f.tick,GuestOverride,&f.ordinal,1,0x3f000000ULL,GetLastError()),
              "the confirmed native response queues a signed impact even without a guest HP change");
        return 73;
    }
    void Fire(unsigned index){
        ordinal=index;const auto& s=strikes[index];gc::WeaponAttack info{};
        info.Put(0,Image+gc::HitEvent2);info.Put(8,player.handle);info.Put(0x18,1u);info.Put(0x20,s.impact.weapon);
        info.Put(0x40,s.amount);info.Put(0x110,s.impact.worldPoint);info.Put(0x120,s.impact.direction);
        if(index==1)info.Put(0x120,std::array<float,4>{});
        const auto addr=reinterpret_cast<std::uintptr_t>(info.data.data());
        const auto before=channel.queued.load();
        Check(gc::RunContact(copies,channel,scope,player.handle,Image,addr,enemies[s.slot].Address(),tick,Stock,false,{},nullptr,true)==73&&
              channel.queued==before+1&&!gc::NativeWeaponFrame::active,"each guest contact produces one packet and returns to the original caller");
    }
    static void __fastcall Init(void* ptr,int kind){
        auto& f=*active;Check(kind==1,"the host constructs ordinary melee");++f.constructed;
        const auto p=reinterpret_cast<std::uintptr_t>(ptr);native::Write(p,Image+gc::AttackBaseTable);native::Write(p+0x18,kind);
    }
    static void __fastcall Destroy(void*){++active->destroyed;}
    static void __fastcall Debit(void* victim,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c){
        auto& f=*active;const auto& s=strikes[f.ordinal];int before{};
        Check(gc::issuingComponent==f.Hp(s.slot)&&reinterpret_cast<std::uintptr_t>(victim)==f.enemies[s.slot].Address()&&
              amount==s.amount&&a==0&&b==1&&c==0&&native::Read(f.Hp(s.slot)+0x40,before),"one host NPC receives the measured raw debit");
        native::Write(f.Hp(s.slot)+0x40,before-static_cast<int>(amount));++f.debits[s.slot];++f.writes;
        if(f.retireAfterDebit)f.retired=true;
    }
    static void __fastcall Respond(void* victim,void* input,void* output,std::uintptr_t a,std::uintptr_t b){
        auto& f=*active;const auto& s=strikes[f.ordinal];
        Check(f.writes==f.responses+1&&reinterpret_cast<std::uintptr_t>(victim)==f.enemies[s.slot].Address()&&a==1&&b==1,
              "the same victim receives its ordinary attack response immediately after debit");
        const auto p=reinterpret_cast<std::uintptr_t>(input);h::MeleeImpact seen;float amount{};native::Handle source{};
        std::uint32_t kind{},zone{};std::uintptr_t table{};
        Check(gc::ReadWeaponMelee(p,amount,seen)&&seen==s.impact&&amount==s.amount&&native::Read(p+8,source)&&source==f.player.handle&&
              native::Resolve(source)==f.player.Address()&&native::Read(p,table)&&table==Image+gc::AttackBaseTable&&
              native::Read(p+0x9a0,kind)&&kind==std::bit_cast<std::uint32_t>(amount)&&native::Read(p+0x9d0,zone)&&!zone,
              "the original response reads P1's local partner, unmodified contact and direction, weapon and raw amount");
        auto* result=static_cast<const std::uint8_t*>(output);
        for(unsigned i=0;i<0x620;++i){
            const bool sentinel=i<0x600&&i%0x30>=0x10&&i%0x30<0x14;
            Check(result[i]==(sentinel?0xff:0),"fresh local response scratch has all 32 engine sentinels");
        }
        ++f.responses;
    }
    h::Observation Inspect(const h::Event& e,const h::Progress&)const{
        if(e.serial<1||e.serial>strikes.size())return {h::Health::Refused};
        const auto& s=strikes[static_cast<std::size_t>(e.serial-1)];
        if(e.target!=Target(s)||e.melee!=s.impact||e.amount!=s.amount||e.cause!=h::Cause::WeaponMelee)return {h::Health::Refused};
        const auto& enemy=enemies[s.slot];int hp{};native::Read(Hp(s.slot)+0x40,hp);
        return {h::Health::Alive,{19,enemy.handle.generation,enemy.handle.slot,Hp(s.slot)},s.slot,static_cast<float>(hp),0,debits[s.slot]};
    }
    bool Issue(const h::Event& e,const h::Observation& o,unsigned){
        ordinal=static_cast<unsigned>(e.serial-1);const auto& s=strikes[ordinal];meleeApplication={};
        gc::ScopedDebit own(o.victim.component);
        return gc::ApplyWeaponAttack(Image,e,player.handle,reinterpret_cast<void*>(enemies[s.slot].Address()),
            {Init,Destroy,Debit,Respond},[&]{return !retired;},[&]{return allow;},meleeApplication);
    }
    bool Confirm(const h::Event&,const h::Observation&){return false;}
};
inline void Units(){
    const auto& first=strikes[0];
    h::Event hit{scope,1,Target(first),first.amount,h::Cause::WeaponMelee,0,{},first.impact};
    ej::Digest key{};key[0]=18;
    auto packet=h::Encode<h::MeleeDatagram>(key,h::Kind::Request,hit,31);
    h::Kind kind{};h::Event out{};unsigned age{};
    Check(h::Decode(key,packet,kind,out,age)&&out==hit&&age==31,"the signed packet carries all four components of both vectors");
    packet[108]^=1;Check(!h::Decode(key,packet,kind,out,age),"an edited ray fails authentication");
    auto invalid=hit;invalid.melee.direction={};Check(!h::Valid(invalid),"a missing direction is rejected");
    invalid=hit;invalid.melee.worldPoint[1]=NAN;Check(!h::Valid(invalid),"nonfinite contact is rejected");
    invalid=hit;invalid.cause=h::Cause::StockMelee;Check(!h::Valid(invalid),"a legacy packet cannot carry new melee fields");
    invalid=hit;invalid.amount=50000;Check(!h::Valid(invalid),"health-only finishers retain their own contract");
    auto f=std::make_unique<Fixture>(false);Fixture::active=f.get();h::Progress progress;
    f->allow=false;
    Check(f->resolver.Step(hit,progress,*f)==h::Result::Retry&&!f->writes&&!f->responses&&f->constructed==f->destroyed,
          "a reserved target can wait without issuing either native step");
    f->allow=true;f->retireAfterDebit=true;
    Check(f->resolver.Step(hit,progress,*f)==h::Result::Refused&&progress.issued&&f->writes==1&&!f->responses&&f->constructed==f->destroyed,
          "retiring a target between the debit and response cannot hand the reaction to its replacement");
    Check(f->resolver.Step(hit,progress,*f)==h::Result::Refused&&f->writes==1,"observing a partial result cannot debit the enemy twice");
    Fixture::active=nullptr;
}
inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"melee fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Fixture>(guest);Fixture::active=f.get();
    unsigned fired{};bool dropped{};const auto start=GetTickCount64();h::Time done{};
    while(GetTickCount64()-start<6500){
        const auto now=GetTickCount64();f->tick=now;f->channel.Link(scope,!guest,now);
        if(guest&&fired<strikes.size())f->Fire(fired++);
        std::array<std::uint8_t,512> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf)){
            Check(peer.Same(from)&&f->channel.Receive(h::Bytes(buf).first(static_cast<unsigned>(n)),now),"melee came from the paired loopback endpoint");
        }
        if(!guest)f->channel.Drain(now,[&](const auto& hit,auto& p){return f->resolver.Step(hit,p,*f);});
        f->channel.Flush(now,[&](h::Bytes wire){
            Check(wire.size()==h::MeleeDatagram{}.size(),"both roles use the authenticated melee extension");
            if(!guest&&!dropped){dropped=true;return;}
            Check(udp.Send(peer,wire),"loopback send");
            if(guest)Check(udp.Send(peer,wire),"repeat the same signed request");
        });
        if(guest?f->channel.acknowledged==5:f->channel.applied==5){
            if(!done)done=now;
            if(guest||now-done>350){
                Check(!f->channel.refused&&!f->channel.expired,"all five impacts resolved");
                Check(guest?f->nativeGuestResponses==5:(f->writes==5&&f->responses==5&&f->constructed==5&&f->destroyed==5&&f->channel.duplicates>=5),
                      "every distinct hit ran once on its owning endpoint");
                std::cout<<f->channel.ReceiptsJson(h::Cause::WeaponMelee)<<"\n";
                Fixture::active=nullptr;return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("the five Jackson melee acknowledgments did not converge");
}
}
