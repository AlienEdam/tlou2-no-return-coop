#pragma once
namespace r41_wound_tests {
namespace h=standalone::hits;
namespace wounds=standalone::host_wounds;
namespace gc=standalone::guest_combat;
namespace capture=standalone::r15_host_audio;
constexpr h::Scope room{3701,3702,5,1};
constexpr std::uintptr_t image=0x140000000;
constexpr std::uint64_t pistol=0x70BA08B56A9B22DD,hammer=0x06503CCFB2E00D21,bat=0x12058893DB29E333;
struct Strike{unsigned slot,type;std::uint64_t weapon;float damage;};
constexpr std::array<Strike,5> strikes{{{0,0,pistol,30},{0,1,hammer,25},{1,1,hammer,25},{2,1,bat,50},{3,0,pistol,30}}};
constexpr std::array<std::uint64_t,4> hostIds{31338,31386,58884,58917};
inline h::Target Target(unsigned slot){return {1001,static_cast<std::uint16_t>(slot),8001u+slot,hostIds[slot]};}
inline ej::Digest PairKey(){ej::Digest key{};key[1]=71;return key;}

struct Fixture {
    bool host,live{true},applyImmediately{true};
    unsigned writes{};
    NavigationActor player{0,12},replica{1,13};
    std::array<std::unique_ptr<NavigationActor>,4> bodies;
    alignas(16) std::array<std::array<std::uint8_t,0x80>,4> health{};
    std::array<nr_enemy::View,4> rows{};
    h::Channel channel{h::Origin::Host};
    static inline thread_local Fixture* active{};
    explicit Fixture(bool hostPc):host(hostPc){
        channel.Pair(PairKey());channel.Link(room,host,GetTickCount64());
        native::Write(player.Address()+0xc0,std::uint64_t{91});native::Write(replica.Address()+0xc0,std::uint64_t{92});
        for(unsigned i=0;i<bodies.size();++i){
            const auto t=Target(i);const auto id=host?t.hostId:t.guestId;
            bodies[i]=std::make_unique<NavigationActor>(i+2,40+i);
            native::Write(bodies[i]->Address()+0xc0,id);native::Write(bodies[i]->Address()+0x610,Hp(i));
            native::Write(Hp(i),image+gc::HealthVtable);native::Write(Hp(i)+0x4c,200);Set(i,100.5f);
            rows[i]={{room.run,room.encounter,18,t.spawner,id,t.occurrence},1,true,true,true,false,true,i,100.5f,host?t.guestId:t.hostId};
        }
        active=this;
    }
    ~Fixture(){if(active==this)active=nullptr;}
    std::uintptr_t Hp(unsigned i)const{return reinterpret_cast<std::uintptr_t>(health[i].data());}
    void Set(unsigned i,float value)const{
        const int whole=static_cast<int>(value);native::Write(Hp(i)+0x40,whole);native::Write(Hp(i)+0x44,value-whole);
    }
    float Value(unsigned i)const{
        std::uintptr_t hp{};float value{};const auto body=bodies[i]->Address();
        Check(gc::ReadHealth(image,gc::Identify(body),body,Hp(i),hp,value),"read integer and fractional HP on the original fixture actor");
        return value;
    }
    bool Current(const h::Event& e)const{return live&&!host&&e.scope==room;}
    nr_enemy::View Row(const h::Target& t)const{return t.occurrence<rows.size()?rows[t.occurrence]:nr_enemy::View{};}
    nr_enemy::Binding Find(std::uint64_t id)const{
        for(unsigned i=0;i<bodies.size();++i)if(rows[i].key.id==id)return {bodies[i]->Address(),1,2,3,4,id,5,bodies[i]->handle.generation};
        return {};
    }
    static void __fastcall Debit(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
        auto& f=*active;
        for(unsigned i=0;i<f.bodies.size();++i)if(f.Hp(i)==reinterpret_cast<std::uintptr_t>(component)){
            Check(!f.host&&!a&&!b&&c==1&&!d&&amount>0&&amount<f.Value(i)&&gc::issuingComponent==f.Hp(i)&&
                  standalone::enemies::applyingHostHealth==f.rows[i].key.id,"one nonlethal debit belongs to the selected guest body");
            ++f.writes;if(f.applyImmediately)f.Set(i,f.Value(i)-amount);return;
        }
        throw std::runtime_error("wrong guest health component");
    }
    h::Result Accept(const h::Event& hit,h::Progress& p){
        gc::GuestWoundTarget target{*this,image,static_cast<gc::HealthDamage>(Debit)};
        return wounds::Settle(hit,p,target);
    }
    // Feed the same retail event reader, nested-response guard and health readback
    // used by the plugin. Only the game calls, roster lookup and local seat are supplied here.
    void Attack(unsigned index,float actual,bool responseOnly=false,bool foreign=false,bool signedReplay=false){
        const auto hit=strikes[index];const auto i=hit.slot;
        const auto now=GetTickCount64();channel.Link(room,host,now);
        gc::WeaponAttack record{};
        record.Put(0,image+(hit.type?gc::HitEvent2:gc::HitEvent));record.Put(8,foreign?replica.handle:player.handle);
        record.Put(0x18,hit.type);record.Put(0x20,hit.weapon);record.Put(0x40,hit.damage);
        const auto target=bodies[i]->Address();
        const auto lookup=[&](gc::Actor owner,gc::Actor victim,h::Time tick){
            capture::Action action{};action.link={room.hostBoot,room.guestBoot,room.run,room.encounter,tick,true,host,true};
            action.key=rows[i].key;action.peer=rows[i].peerId;action.player=owner;action.victim=victim;return action;
        };
        const auto valid=[&](const capture::Action& action,h::Time,bool){
            return live&&host&&rows[i].paired&&!rows[i].friendly&&action.key==rows[i].key&&action.peer==rows[i].peerId&&
                   action.player.Matches(player.Address())&&action.victim.Matches(target);
        };
        auto stock=[&](void*,void*){
            if(actual>0)Set(i,Value(i)-actual); // NPC response can write directly without visiting a hooked health function.
            return std::uint8_t{73};
        };
        auto throughResponse=[&](void* event,void* victim){
            return capture::Track(event,victim,now,true,image,player.handle,lookup,valid,channel,stock);
        };
        void* event=record.data.data();void* victim=reinterpret_cast<void*>(target);
        const gc::ScopedDebit origin(signedReplay?Hp(i):0);
        const auto result=responseOnly?throughResponse(event,victim):
            capture::Track(event,victim,now,false,image,player.handle,lookup,valid,channel,throughResponse);
        Check(result==73,"native event and return value preserved");
    }
};
inline h::Event Event(unsigned i,float before,float after,std::uint64_t serial){
    const auto s=strikes[i];
    h::Event e{room,serial,Target(s.slot),before-after,s.type?h::Cause::MeasuredMelee:h::Cause::MeasuredBullet};
    e.health={before,after};e.hostContact={s.weapon,s.damage};return e;
}
inline void Units(){
    using R=h::Result;using W=h::WoundState;
    auto host=std::make_unique<Fixture>(true);
    host->Attack(0,9,true,true);host->Attack(0,3,true,false,true);host->Attack(0,0);
    host->rows[0].paired=false;host->Attack(0,1);host->rows[0].paired=true;
    Check(!host->channel.queued,"a partner replica, signed replay, unharmed enemy or missing pair cannot report a host hit");
    const float initial=host->Value(0);host->Attack(0,17.25f);
    unsigned emitted{};
    host->channel.Flush(GetTickCount64(),[&](h::Bytes wire){
        const std::string_view label="Standalone-r41-host-enemy-hit";
        const auto key=ej::Hmac(PairKey(),{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
        h::Kind kind{};h::Event e{};unsigned age{};
        Check(h::Decode(key,wire,kind,e,age)&&e==Event(0,initial,initial-17.25f,1)&&kind==h::Kind::Request,
              "one nested firearm response encodes measured HP independently of its nominal thirty points");
        auto bytes=h::Encode<h::HostWoundDatagram>(key,kind,e,0);bytes[100]^=1;
        Check(!h::Decode(key,bytes,kind,e,age)&&!h::Decode(PairKey(),wire,kind,e,age),"changed nominal damage and unrelated signing keys are refused");
        auto legacy=std::make_unique<h::Channel>();legacy->Pair(PairKey());legacy->Link(room,true,GetTickCount64());
        Check(!legacy->Receive(wire,GetTickCount64()),"guest-originated hit transport cannot consume host-originated reports");++emitted;
    });
    Check(emitted==1&&host->channel.queued==1,"nested callback produced one host event");
    auto g=std::make_unique<Fixture>(false);
    const auto later=Event(1,70.5f,45.5f,2),early=Event(0,100.5f,70.5f,1);
    h::Progress second{},first{};
    Check(g->Accept(later,second)==R::Applied&&g->Value(0)==45.5f&&g->Accept(early,first)==R::Applied&&first.wound.state==W::AlreadyIncluded&&
          g->writes==1,"late first hit cannot reduce or restore HP after a newer event");
    const auto fractional=Event(2,100.5f,83.25f,3);g->applyImmediately=false;h::Progress pending{};
    Check(g->Accept(fractional,pending)==R::Retry&&pending.issued&&g->writes==2&&g->Accept(fractional,pending)==R::Retry&&g->writes==2,
          "delayed readback cannot issue a second debit");
    g->Set(1,83.25f);Check(g->Accept(fractional,pending)==R::Applied&&pending.wound.state==W::Changed,"fractional target HP settles on native readback");
    g->rows[1].key.book++;Check(g->Accept(fractional,pending)==R::Refused,"a replacement roster cannot inherit the pending hit");
    g->rows[1].key.book--;auto wrong=fractional;wrong.target.hostId++;h::Progress unrelated{};
    Check(g->Accept(wrong,unrelated)==R::Refused,"wrong bound host enemy ID is refused");
    auto oldRoom=fractional;++oldRoom.scope.encounter;Check(g->Accept(oldRoom,unrelated)==R::Retry,"stale encounter cannot change health");
    auto changed=pending;changed.victim.component+=8;
    Check(g->Accept(fractional,changed)==R::Refused,"a replaced health component cannot inherit a pending operation");
    const auto generation=g->bodies[1]->handle.generation;
    native::Write(g->bodies[1]->Address()+0x94,generation+1);
    Check(g->Accept(fractional,pending)==R::Refused,"recycled native actor cannot inherit its predecessor's hit");
    native::Write(g->bodies[1]->Address()+0x94,generation);
    g->rows[1].friendly=true;Check(g->Accept(fractional,unrelated)==R::Refused,"allied target refused");g->rows[1].friendly=false;
    auto zero=Event(3,50,0,4);h::Progress terminal{};
    Check(g->Accept(zero,terminal)==R::Retry&&g->writes==2,"a host zero alone cannot kill the guest's grappling partner");
    g->rows[2].peerKilled=true;g->rows[2].peerAlive=false;
    Check(g->Accept(zero,terminal)==R::Applied&&terminal.wound.state==W::DeathReported&&g->writes==2,
          "confirmed host death leaves the existing paired-move death guard in charge");
    g->rows[2].killed=true;h::Progress dead{};
    Check(g->Accept(zero,dead)==R::Applied&&dead.wound.state==W::DeathObserved,"independently settled native death acknowledged");
    gc::GuestWoundTarget attribution{*g,image,static_cast<gc::HealthDamage>(Fixture::Debit)};
    Check(terminal.victim&&!dead.victim&&attribution.Read(zero,{},false,true).victim==terminal.victim,
          "death first and wound first identify the same partner kill");
    std::cout<<"PASS r41 host-attributed health capture, same-target ordering, measured readback and guarded death\n";
}
inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"host hit fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Fixture>(!guest);auto& c=f->channel;
    if(guest){f->Set(1,75.5f);f->Set(3,60.25f);} // Earlier roster and independent local hit.
    else for(unsigned i=0;i<strikes.size();++i)f->Attack(i,strikes[i].damage,i==1||i==3);
    const auto start=GetTickCount64();bool lost=false;h::Time done{};
    while(GetTickCount64()-start<6000){
        const auto now=GetTickCount64();c.Link(room,!guest,now);
        std::array<std::uint8_t,512> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf))
            Check(peer.Same(from)&&c.Receive(h::Bytes(buf).first(static_cast<unsigned>(n)),now),"paired host-to-guest hit or guest receipt");
        if(guest)c.Drain(now,[&](const h::Event& hit,h::Progress& p){return f->Accept(hit,p);});
        c.Flush(now,[&](h::Bytes bytes){
            if(guest&&!lost){lost=true;return;}
            Check(h::IsHostWound(bytes)&&udp.Send(peer,bytes),"signed host wound on the actual loopback socket");
            if(!guest)Check(udp.Send(peer,bytes),"duplicate every host event");
        });
        if(guest?c.applied==5:c.acknowledged==5){
            if(!done)done=now;
            if(!guest||now-done>450){
                Check(!c.refused&&!c.expired&&f->Value(0)==45.5f&&f->Value(1)==75.5f&&f->Value(2)==50.5f&&
                      f->Value(3)==(guest?60.25f:70.5f)&&(guest?(lost&&c.duplicates>=5&&f->writes==3):c.queued==5),
                      "five acknowledgments, three necessary guest writes, earlier guest health preserved");
                std::cout<<c.ReceiptsJson(h::Cause::MeasuredBullet)<<"\n";return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("host enemy wound endpoints did not converge: "+c.ReceiptsJson(h::Cause::MeasuredBullet));
}
} // namespace r41_wound_tests
