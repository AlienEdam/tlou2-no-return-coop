#pragma once

namespace r45_bullet_tests {
namespace gc = standalone::guest_combat;
namespace h = standalone::hits;
constexpr auto image = r31_bullet_tests::Image;
constexpr h::Scope scope{45001, 45002, 1, 1};
constexpr std::uint64_t weapon = 0x226cdcf298320a8cULL; // pistol-beretta
constexpr std::uint64_t spawner = 8410816843716098218ULL;

struct Enemy { std::uint64_t id; std::uint16_t occurrence; int initialHp; };
constexpr std::array<Enemy, 4> enemies{{
    {8419393087952807791ULL, 0, 46}, {8419388689906294947ULL, 4, 70},
    {8419390888929551369ULL, 6, 70}, {8419387590394666736ULL, 5, 70}
}};
struct Shot {
    unsigned recordedSerial, enemy;
    int before, after;
    float nominal;
    std::array<float, 4> point, ray;
    h::BulletImpact Impact() const {
        return {weapon, {}, {ray[0], ray[1], ray[2]}, h::BulletWorld{point, ray[3], 1, 0}};
    }
    h::Target Target() const {
        const auto& e = enemies[enemy];
        return {spawner, e.occurrence, e.id, e.id};
    }
};
// Values printed by PC1 in Hardware Store Assault. The host HP baseline and callback timing are fixtures.
constexpr std::array<Shot, 6> shots{{
    {5, 0, 46, 16, 30.f, {1078.072021f,-8.358976f,212.624908f,-8.349723f}, {.741282f,-.055327f,-.668909f,.020285f}},
    {6, 0, 16, 0, 900.f, {1077.969238f,-8.230890f,212.885620f,-8.251121f}, {.900291f,.012461f,-.435111f,-.005632f}},
    {16, 1, 70, 40, 30.f, {1071.273193f,-7.737953f,204.087860f,-7.697317f}, {-.169736f,.228410f,-.958654f,.019709f}},
    {17, 2, 70, 0, 900.f, {1075.910889f,-8.355231f,210.795517f,-8.333491f}, {-.998489f,-.054271f,.008574f,-.027878f}},
    {18, 1, 40, 0, 900.f, {1080.916382f,-8.390939f,202.981094f,-8.372131f}, {-.115865f,-.043846f,.992297f,-.003501f}},
    {19, 3, 70, 0, 900.f, {1077.861816f,-8.331933f,206.120331f,-8.327956f}, {-.495732f,-.024251f,.868137f,-.006288f}}
}};

struct Fixture {
    h::Channel stream;
    gc::ProtectedCopies copies;
    h::HostResolver resolver;
    NavigationActor player{0,73};
    std::array<NavigationActor,4> actors{NavigationActor{2,80},NavigationActor{3,81},NavigationActor{4,82},NavigationActor{5,83}};
    alignas(16) std::array<std::array<std::uint8_t,0x80>,4> storage{};
    std::array<unsigned,shots.size()> debits{}, reactions{};
    h::BulletApplication bulletApplication{};
    unsigned index{};
    h::Time now{};
    static inline thread_local Fixture* active{};
    std::uintptr_t Hp(unsigned body) const { return reinterpret_cast<std::uintptr_t>(storage[body].data()); }
    std::uintptr_t Victim() const { return actors[shots[index].enemy].Address(); }

    Fixture() {
        ej::Digest key{}; key[4]=45; stream.Pair(key); copies.Select(scope);
        native::Write(player.Address()+0xc0, std::uint64_t{111});
        for(unsigned i=0; i<enemies.size(); ++i){
            const auto& e=enemies[i];
            const auto body=actors[i].Address(), hp=Hp(i);
            native::Write(body+0xc0,e.id); native::Write(body+0x610,hp);
            native::Write(hp,image+gc::HealthVtable); native::Write(hp+0x40,e.initialHp); native::Write(hp+0x4c,150);
            nr_enemy::View row{{1,1,45,spawner,e.id,e.occurrence},150,true,true,true,false,true,i,static_cast<float>(e.initialHp),e.id};
            copies.Remember(scope,row,gc::Identify(body));
        }
    }
    bool Attach(std::uintptr_t event) {
        const auto& s=shots[index];
        return gc::AttachGuestBullet(copies,stream,scope,player.handle,Victim(),event,s.nominal,gc::WorldBullet(event,true),now);
    }
    static void __fastcall GuestDamage(void* victim,void*,void*,std::uintptr_t,std::uintptr_t){
        auto& f=*active; const auto& s=shots[f.index]; int hp{};
        Check(reinterpret_cast<std::uintptr_t>(victim)==f.Victim() && native::Read(f.Hp(s.enemy)+0x40,hp) && hp==s.before,
              "the guest's earlier wound belongs to this same enemy");
        native::Write(f.Hp(s.enemy)+0x40,s.after);
    }
    static std::uint8_t __fastcall GuestDispatch(void* event,void* victim){
        auto& f=*active;
        if(f.index%3==1) Check(f.Attach(reinterpret_cast<std::uintptr_t>(event)), "attach response before the guest health read");
        GuestDamage(victim,event,nullptr,0,0);
        return 73;
    }
    void Fire(unsigned i){
        index=i; const auto& s=shots[i]; gc::WeaponAttack data{};
        data.Put(0,image+gc::HitEvent); data.Put(8,player.handle); data.Put(0x18,0u); data.Put(0x20,weapon);
        data.Put(0x40,s.nominal); data.Put(0x44,1u); data.Put(0x110,s.point); data.Put(0x120,s.ray);
        data.Put(0x9a0,1u); data.Put(0x9d0,0u);
        const auto event=reinterpret_cast<std::uintptr_t>(data.data.data());
        Check(gc::ReadNpcBullet(event).impact==s.Impact(),"guest reads all eight original contact values");
        if(i%3==0){
            Check(!Attach(event) && gc::MeasuredResponse(copies,stream,scope,player.handle,image,Victim(),event,
                      h::Cause::MeasuredBullet,now,GuestDamage,nullptr,0,0,0),"an independent NPC response owns one measured hit");
        }else{
            const auto trigger=gc::GuestWorldBullet(image,r31_bullet_tests::Caller,event);
            Check(trigger && gc::RunContact(copies,stream,scope,player.handle,image,event,Victim(),now,GuestDispatch,
                      false,trigger,nullptr,true)==73,"guest single-bullet dispatch completes");
            if(i%3==2) Check(Attach(event),"late NPC response finds the unique measured contact before send");
        }
        Check(stream.queued==i+1,"one event for the NPC response and outer damage call");
    }
    static void __fastcall Debit(void* victim,float amount,std::uint8_t,std::uint8_t,std::uint8_t){
        auto& f=*active; const auto& s=shots[f.index]; int hp{};
        Check(reinterpret_cast<std::uintptr_t>(victim)==f.Victim() && !f.debits[f.index] &&
              amount==s.before-s.after && native::Read(f.Hp(s.enemy)+0x40,hp) && hp==s.before,
              "the host debits exactly the guest's measured loss on the same enemy");
        native::Write(f.Hp(s.enemy)+0x40,hp-static_cast<int>(amount));
        ++f.debits[f.index];
    }
    static void __fastcall Respond(void* victim,void* event,void*,std::uintptr_t,std::uintptr_t){
        auto& f=*active; const auto& s=shots[f.index];
        const auto address=reinterpret_cast<std::uintptr_t>(event);
        const auto original=gc::ReadNpcBullet(address); native::Handle source{};
        Check(reinterpret_cast<std::uintptr_t>(victim)==f.Victim() && f.debits[f.index]==1 && !f.reactions[f.index] &&
              original.Valid() && original.impact==s.Impact() && original.raw==s.nominal &&
              native::Read(address+8,source) && source==f.player.handle &&
              gc::ReactionDebit::Block(f.Hp(s.enemy),gc::FinisherReturn,s.nominal),
              "the host reaction gets P2's original vectors and weapon with its second debit suppressed");
        ++f.reactions[f.index];
    }
    h::Observation Inspect(const h::Event& e,const h::Progress&){
        if(!e.serial || e.serial>shots.size()) return {h::Health::Refused};
        index=static_cast<unsigned>(e.serial-1);
        const auto& s=shots[index]; int hp{};
        if(e.target!=s.Target() || !native::Read(Hp(s.enemy)+0x40,hp)) return {h::Health::Refused};
        const auto actor=actors[s.enemy].handle;
        return {hp?h::Health::Alive:h::Health::Killed,{45,actor.generation,actor.slot,Hp(s.enemy)},s.enemy,
                static_cast<float>(hp),0,debits[index],hp?std::nullopt:std::optional{e.serial}};
    }
    bool Issue(const h::Event& e,const h::Observation& o,unsigned){
        const auto& s=shots[index];
        Check(h::HasMeasuredImpact(e) && e.bullet==s.Impact() && e.amount==s.nominal &&
              e.health.before==s.before && e.health.after==s.after, "receiver validates the measured and nominal damage separately");
        bulletApplication={}; gc::ScopedDebit owned(o.victim.component);
        using NativeFixture=r43_bullet_tests::Fixture;
        return gc::ApplyWeaponAttack(image,e,player.handle,reinterpret_cast<void*>(Victim()),
            {NativeFixture::Init,NativeFixture::Destroy,Debit,Respond},[]{return true;},[]{return true;},
            bulletApplication.nativeAttack,&bulletApplication);
    }
    bool Confirm(const h::Event& e,const h::Observation& o) const { return o.state==h::Health::Killed && o.mirroredGuestShot==e.serial; }
};

inline void Units(){
    const auto& s=shots[0]; auto valid=s.Impact();
    for(const float value:{-8.35f,0.f,1.f,11.75f}){
        valid.world->point[3]=value;
        Check(static_cast<bool>(valid),"world-space contact retains a bounded finite fourth component");
    }
    for(const float value:{NAN,std::numeric_limits<float>::infinity(),-100001.f,100001.f}){
        auto bad=s.Impact(); bad.world->point[3]=value;
        h::Event e{scope,1,s.Target(),s.nominal,h::Cause::Bullet,0,bad}; e.health={46,16};
        const ej::Digest key{}; const auto wire=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,0);
        h::Kind k{}; h::Event result{}; unsigned age{};
        Check(!h::Valid(e) && !h::Decode(key,wire,k,result,age),"malformed fourth component is refused on both sides");
    }
    auto bad=s.Impact(); bad.world->directionW=2.f;
    Check(!bad,"the fourth ray component still uses the direction bound");
    std::cout<<"PASS r45 four-component impact bounds and signed receiver checks\n";
}

inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{}; Check(!WSAStartup(MAKEWORD(2,2),&ws),"r45 WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Fixture>(); Fixture::active=f.get();
    auto& channel=f->stream; unsigned fired{}; bool dropped{}; h::Time done{};
    const auto start=GetTickCount64();
    while(GetTickCount64()-start<6500){
        const auto now=GetTickCount64(); f->now=now; channel.Link(scope,!guest,now);
        if(guest && fired<shots.size() && channel.acknowledged==fired) f->Fire(fired++);
        std::array<std::uint8_t,512> buffer{}; sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer))
            Check(peer.Same(from) && channel.Receive(h::Bytes(buffer).first(static_cast<unsigned>(n)),now),"receive paired impact");
        if(!guest)channel.Drain(now,[&](const auto& e,auto& p){return f->resolver.Step(e,p,*f);});
        channel.Flush(now,[&](h::Bytes wire){
            Check(wire.size()==h::MeasuredImpactDatagram{}.size() && wire[3]=='9',"every recorded contact carries measured HP");
            if(!guest && !dropped){dropped=true; return;}
            Check(udp.Send(peer,wire),"send impact or receipt");
            if(guest)Check(udp.Send(peer,wire),"retransmit the same signed impact");
        });
        if((guest?channel.acknowledged:channel.applied)==shots.size()){
            if(!done)done=now;
            if(guest || now-done>350){
                Check(!channel.refused && !channel.expired,"six accepted impacts");
                if(!guest){
                    Check(dropped && channel.duplicates>=shots.size(),"exercise duplicates and first lost receipt");
                    for(unsigned i=0;i<shots.size();++i)Check(f->debits[i]==1 && f->reactions[i]==1,"one debit and one reaction per shot");
                }
                std::cout<<channel.HealthReceiptsJson(true)<<"\n"; Fixture::active=nullptr; return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("Hardware Store's six recorded guest shots did not settle");
}
}
