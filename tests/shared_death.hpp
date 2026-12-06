#pragma once
#include "peer_deaths.hpp"

namespace shared_death_tests {
using Action=ej::NativeMeleeAction;
using Observation=ej::NativeDeathObservation;
using Delays=ej::NativeDeathDelays;
using Id=std::uint64_t;
constexpr Id chest=0x06D9D406D8847314ULL;
constexpr Action move{0x71380,chest,19}, other{0x74380,chest,20};
constexpr Delays::Subject subject{28667,735,6};

inline void Units(){
    const std::array<Action,3> original{move,{},move};
    auto sample=[&](std::array<Action,3> actions,int unavailable=-1,int changes=-1){
        unsigned reads[3]{},bindings{};
        return ej::ReadNativeDeathObservation([&](unsigned i,Action& out){
            out=actions[i];
            if(static_cast<int>(i)==changes&&++reads[i]>1)++out.generation;
            return static_cast<int>(i)!=unavailable;
        },[&]{return ++bindings<=2;});
    };
    for(unsigned mask=0;mask<4;++mask){
        const auto o=sample({move,mask&1?move:other,mask&2?move:other});
        Check(o&&o->sharedSeats==mask,"only the same native allocation on a player seat shares the victim's move");
    }
    Check(!sample(original,2)&&!sample(original,-1,0)&&!sample(original,-1,2),"incomplete or changing controllers retry");
    auto recycled=move;++recycled.generation;
    Check(!sample({move,recycled,{}}),"recycled allocation between participating bodies retries");
    Check(sample({Action{},other,move},2).has_value(),"idle victim does not need seat action reads");
    auto observe=[](Delays& d,Id at,Action a,unsigned seats){return d.Observe(subject,{a,seats},at);};
    for(unsigned seat:{1u,2u,3u}){
        for(Id duration:{937ull,969ull,2672ull}){
            Delays d;
            auto start=observe(d,100,move,seat);
            Check(start.wait&&start.startedOn==seat&&d.Holding(subject.id),"first native hold is reported once");
            Check(observe(d,100+duration-1,move,0).wait,"an attached victim keeps the move when the seat has advanced");
            auto end=observe(d,100+duration,{},0);
            Check(!end.wait&&!end.limit&&end.endedMove==chest&&!d.Holding(subject.id),"actual current action ended before the native death");
            Check(!observe(d,101+duration,{},0).endedMove,"duplicate peer offer does not repeat release");
        }
    }
    Delays time;
    observe(time,100,move,1);
    Check(observe(time,2599,other,2).startedOn==2,"new partner action can start just inside the renewal budget");
    Check(observe(time,6598,other,0).wait,"the renewed action receives its own four seconds");
    const auto capped=observe(time,6599,other,2);
    Check(!capped.wait&&capped.limit&&capped.endedMove==chest,"unchanged action reaches the four-second cap");
    Check(!observe(time,6600,other,2).wait,"the same timed-out action cannot reopen on immediate recheck");
    Delays turnover;observe(turnover,100,move,2);
    Check(!observe(turnover,2600,other,1).wait,"a new action cannot reopen at the 2.5-second boundary");
    Check(observe(turnover,10100,move,1).wait,"the old serial's budget expires after ten seconds");
    Check(observe(turnover,10099,move,1).wait,"backwards clock cannot release a pending action");
    turnover.Forget(subject.id);
    Check(!turnover.Holding(subject.id),"completed local death frees its slot");
    Delays busy;
    for(unsigned i=0;i<8;++i)Check(busy.Observe({i+1,99,3,i},{move,2},100+i).wait,"eight independent pending enemies");
    Delays::Subjects subjects{};
    Check(busy.PendingSubjects(subjects)==8&&subjects[7].slot==7&&subjects[7].id==8,"eight retained roster slots keep their distinct generation-bound targets");
    Check(!busy.Observe({39,69,3},{move,2},160).wait&&busy.Holding(1),"a ninth offer cannot displace an active enemy");
    Check(!busy.Observe({1,99,4},{},162).wait&&busy.Holding(1),"recycled target generation cannot discharge the original hold");
    auto first=ej::NativeDeathReading(80,6,move),changed=ej::NativeDeathReading(80,6,recycled);
    int reads{},cancels{},kills{};
    auto race=ej::SettlePeerDeath({},[&]{return ++reads==1?first:changed;},[&](auto){++cancels;return true;},
                                  [&]{++kills;return true;},[](bool){return true;});
    Check(!race.issued&&!cancels&&!kills,"a changed native action generation is rechecked before mutation");
    std::cout<<"PASS r135 infected death on either shared native action, renewal, retirement and exact cancellation\n";
}

// These three local actors expose the game's current-action getter. The mapped
// retail definition resolver reads a resident action asset on the victim. The
// unrelated player action intentionally has no definition or presentation rig.
inline void NativeControllers(std::uintptr_t image){
    namespace mem=native_join::native;
    using Buffer=r60_death_tests::Enemy;
    struct ActorBody{
        alignas(16) std::array<std::uint8_t,0x200> bytes{};
        std::array<std::uintptr_t,2> entry{};
        void Init(Id id,std::uintptr_t table){
            entry[1]=Buffer::Address(bytes);
            Buffer::Put(bytes,0,table);Buffer::Put(bytes,0x80,Buffer::Address(entry));
            Buffer::Put(bytes,0x94,std::uint32_t{5});Buffer::Put(bytes,0xc0,id);
        }
        void Play(std::uintptr_t action){Buffer::Put(bytes,0x1e0,action);}
        static std::uintptr_t __fastcall Playing(std::uintptr_t body){
            std::uintptr_t result{};std::memcpy(&result,reinterpret_cast<void*>(body+0x1e0),sizeof(result));return result;
        }
    };
    std::array<std::uintptr_t,0xe98/8> methods{};
    methods[0xe90/8]=reinterpret_cast<std::uintptr_t>(&ActorBody::Playing);
    standalone::melee_getter::testGetter=reinterpret_cast<std::uintptr_t>(&ActorBody::Playing);
    std::array<ActorBody,3> bodies{};
    for(unsigned i=0;i<3;++i)bodies[i].Init(410+i,Buffer::Address(methods));
    const auto victim=standalone::guest_combat::Identify(Buffer::Address(bodies[0].bytes));
    std::array<mem::Handle,2> handles{standalone::guest_combat::Identify(Buffer::Address(bodies[1].bytes)).handle,
                                      standalone::guest_combat::Identify(Buffer::Address(bodies[2].bytes)).handle};
    alignas(16) std::array<std::uint8_t,0xed0> action{};
    alignas(16) std::array<std::uint8_t,0x100> unrelated{},asset{};
    std::array<Id,2> definition{chest,0};
    Buffer::Put(action,0x94,std::uint32_t{19});
    Buffer::Put(action,0xe90,Buffer::Address(definition));Buffer::Put(action,0xe98,Buffer::Address(asset));
    Buffer::Put(action,0xea0,Id{1});Buffer::Put(unrelated,0x94,std::uint32_t{88});
    const auto prior=mem::game;mem::game=image;
    const auto inspect=[&]{
        return standalone::enemies::InfectedDeathObservation(victim,Buffer::Address(bodies[0].bytes),[]{return true;},
            [&](unsigned i,mem::Handle& h){h=handles[i];return true;});
    };
    bodies[0].Play(Buffer::Address(action));
    for(unsigned seats=0;seats<4;++seats){
        for(unsigned i=0;i<2;++i)bodies[i+1].Play(seats&(1u<<i)?Buffer::Address(action):Buffer::Address(unrelated));
        const auto result=inspect();
        Check(result&&result->victim.instance==Buffer::Address(action)&&result->victim.generation==19&&
              result->victim.move==chest&&result->sharedSeats==seats&&!result->rescueStruggle,"mapped retail victim definition and two real getter dispatches");
        definition[0]=standalone::r97_melee::StandingStruggle;
        const auto struggle=inspect();
        Check(struggle&&struggle->rescueStruggle&&struggle->sharedSeats==seats,"standing rescue grip classified on the actual controller reads");
        Delays delays;
        const auto start=delays.Observe(subject,*result,100);
        const auto rescue=delays.Observe(subject,*struggle,117);
        Check(start.wait==bool(seats)&&!rescue.wait&&!delays.Holding(subject.id),"a preceding finisher hold cannot renew into a rescue grip");
        definition[0]=chest;
    }
    ++handles[1].generation;
    Check(!inspect(),"recycled player seat declines the observation");
    handles[1]={};bodies[1].Play(0);
    Check(inspect()&&inspect()->sharedSeats==0,"empty second seat permits an unshared action");
    bodies[0].Play(0);
    Check(inspect()&&!inspect()->victim.instance,"idle infected with a transient player seat");
    mem::game=prior;standalone::melee_getter::testGetter=0;
    Buffer original,replacement;
    original.Init(image,28667,105,850);replacement.Init(image,28667,0,850);
    auto body=Buffer::Address(original.body);unsigned reads{};
    auto resolve=[&](Id){return body;};
    auto life=[&](Id){++reads;return ej::EnemyReading{false,true};};
    namespace debit=standalone::peer_death_damage;
    Check(!debit::ReadHeldLife(original.id,7,resolve,life)&&reads==0,"recycled enemy generation is declined before the death query");
    Check(!debit::ReadHeldLife(original.id,6,resolve,[&](Id id){
        body=Buffer::Address(replacement.body);return life(id);
    }),"replaced registry entry cannot confirm the old enemy's death");
    Check(!debit::ReadHeldLife(original.id,6,resolve,[&](Id id){
        Buffer::Put(replacement.body,0x94,std::uint32_t{7});return life(id);
    }),"generation changed inside the stock query cannot confirm a death");
    const auto nativeLife=debit::ReadHeldLife(original.id,7,resolve,[&](Id){return ej::EnemyReading{false,replacement.Dead()};});
    Check(nativeLife&&nativeLife->killed&&!nativeLife->alive,"same actor and generation on both sides of the killed predicate");
}

// Each process owns two stock-class infected HP components. It originates one
// death locally and receives the other through the ordinary signed roster.
struct Scene:host_hit_fixture::Roster {
    ej::EnemyBook& book;
    bool guest{},native{};
    std::string scenario;
    Id began{},issuedAt{};
    unsigned debits{},cancelled{},interruptedReads{};
    std::array<unsigned,2> lifeReads{};
    Id firstEligibleEnd{};
    std::array<Id,2> ids;
    std::array<bool,2> dead{};
    std::array<r60_death_tests::Enemy,2> hp{};
    Scene(ej::EnemyBook& b,bool g,std::string_view test,std::uintptr_t image):book(b),guest(g),native(image!=0),scenario(test),
        ids{g?27002ull:31338ull,g?27976ull:31386ull}{
        for(unsigned i=0;i<2;++i)if(native)hp[i].Init(image,ids[i],105,850,0);
    }
    unsigned Index(Id id)const{Check(id==ids[0]||id==ids[1],"known local enemy");return id==ids[1];}
    void OwnDeath(){const auto i=unsigned(guest);dead[i]=true;if(native)hp[i].HP(0);}
    ej::EnemyReading ReadEnemy(Id id){
        unsigned i=Index(id);
        return (native?hp[i].Dead():dead[i])?ej::EnemyReading{false,true}:reading;
    }
    bool Continuation()const{return scenario=="continuation"||scenario=="paused-continuation";}
    bool Rescue()const{return scenario=="rescue-physical"||scenario=="rescue-partner";}
    bool NeedsCancellation()const{return Rescue()||scenario=="unshared";}
    bool Paused()const{return scenario=="paused-continuation"&&began&&now-began>=480&&now-began<532;}
    Id Duration()const{return Continuation()?500:scenario=="partner"?2672:scenario=="physical"?(guest?937:969):0;}
    ej::EnemyReading ReadEnemyLife(Id id){++lifeReads[Index(id)];return ReadEnemy(id);}
    std::optional<ej::EnemyReading> ReadHeldEnemyLife(Id id,std::uint32_t generation){
        auto& enemy=hp[Index(id)];
        if(!native)return generation==6?std::optional{ReadEnemyLife(id)}:std::nullopt;
        return standalone::peer_death_damage::ReadHeldLife(id,generation,
            [&](Id){return r60_death_tests::Enemy::Address(enemy.body);},
            [&](Id local){return ReadEnemyLife(local);});
    }
    void NextFrame(Id real){
        if(!Continuation()||now==500)now=real;
        else{
            Id step=16;
            if(began)for(Id edge:{437ull,480ull,500ull,532ull}){
                if(now-began<edge){step=(std::min)(step,edge-(now-began));break;}
            }
            now+=step;
        }
        if(began&&!Paused()&&now-began>=Duration()&&!firstEligibleEnd)firstEligibleEnd=now;
    }
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction& previous,Gate gate){
        const auto i=Index(id);
        Check(i!=unsigned(guest)&&!dead[i],"only the positively dead peer's matching living enemy receives an order");
        const auto v=book.Local(id);
        Check(v.peerId==peer&&gate(false,6)&&!gate(false,7),"same bound enemy generation");
        if(!began)began=now;
        bool reservedHere{};
        const auto read=[&]()->ej::DeathReading{
            if(reservedHere&&guest&&scenario=="partner"&&!interruptedReads&&now-began>=Duration()){
                ++interruptedReads;return {};
            }
            const bool playing=NeedsCancellation()?!cancelled:now-began<Duration();
            const unsigned seats=scenario=="partner"||scenario=="rescue-partner"||Continuation()?2:
                                 scenario=="physical"||scenario=="rescue-physical"?1:0;
            Action active=Continuation()&&now-began>=437?other:move;
            if(Rescue())active.move=standalone::r97_melee::StandingStruggle;
            constexpr Action independent{0x89790,chest,45};
            const std::array<Action,3> actors{playing?active:Action{},seats==1?active:independent,seats==2?active:independent};
            auto seen=ej::ReadNativeDeathObservation([&](unsigned n,Action& a){a=actors[n];return true;},
                                                    [&]{return gate(false,6);},standalone::r97_melee::StandingStruggle);
            return ej::ClassifyNativeDeath(id,6,seen,[&](auto sample){
                auto stale=v;++stale.key.book;
                Check(!book.ObserveNativeDeath(stale,6,sample,now),"stale roster does not share a death hold");
                return book.ObserveNativeDeath(v,6,sample,now);},[]{return false;});
        };
        ej::PeerDeathDamage damage;
        auto attempt=ej::SettlePeerDeath(previous,read,[&](const auto& action){
            Check(NeedsCancellation()&&read().action==action&&action.actionGeneration==move.generation,"only the current confirmed action is cancelled");
            ++cancelled;return true;
        },[&]{
            Check(!Paused()&&gate(false,6)&&read().state==ej::MeleeAtDeath::Free&&now-began>=Duration()&&!debits,"death after release, exactly once");
            if(native){
                auto& e=hp[i];
                Check(e.Apply(e.Target(),[&]{return gate(false,6);},damage)&&e.Dead(),"stock infected HP component accepted death");
            }
            dead[i]=true;issuedAt=now;++debits;return true;
        },[&](bool reserve){
            const bool allowed=gate(reserve);
            if(reserve&&allowed)reservedHere=true;
            return allowed;
        });
        if(attempt.recheckBeforeDamage)Check(!attempt.issued&&!debits,"interrupted observation leaves the last offer available before damage");
        attempt.damage=damage;
        return attempt;
    }
};
inline void Endpoint(bool guest,unsigned port,std::string_view scenario){
    Check(scenario=="physical"||scenario=="partner"||scenario=="unshared"||scenario=="continuation"||
          scenario=="paused-continuation"||scenario=="rescue-physical"||scenario=="rescue-partner","known native action scenario");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"Windows sockets ready");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto address=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const Id self=guest?13502:13501,otherPC=guest?13501:13502;
    ej::Digest key{};key[0]=135;ej::Signer signer(key);
    auto book=std::make_unique<ej::EnemyBook>();
    const bool mapped=r52_native::Initialize();
    if(mapped)NativeControllers(r52_native::RetailBase());
    Scene scene(*book,guest,scenario,mapped?r52_native::RetailBase():0);
    book->Configure(guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
    book->HostAuthority(true);book->Link(3,true);book->EnterStandaloneEncounter();
    for(auto id:scene.ids)book->Spawned(801,77,id,GetTickCount64());
    Id paired{},done{};unsigned duplicateDeaths{};
    const auto start=GetTickCount64();
    while(GetTickCount64()-start<8500){
        scene.NextFrame(GetTickCount64());
        std::array<std::uint8_t,ej::EnemyWireBytes> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes)){
            ej::EnemyPage page;
            Check(unsigned(n)==bytes.size()&&address.Same(from)&&signer.Authentic(bytes)&&
                  ej::DecodeEnemies(std::span(bytes).first(ej::EnemyPayloadBytes),page)&&page.sender==otherPC&&page.receiver==self,"authenticated roster and proof");
            book->Receive(page,scene.now);
        }
        book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
        if(!paired&&book->Local(scene.ids[0]).peerAlive&&book->Local(scene.ids[1]).peerAlive)paired=scene.now;
        if(paired&&scene.now-paired>=700)scene.OwnDeath();
        ej::EnemyPage page,proof;
        if(book->Build(scene.now,true,self,otherPC,page,&proof)){
            const auto send=[&](const auto& p){
                const auto wire=signer.SignEnemies(p);
                Check(udp.Send(address,wire)&&udp.Send(address,wire),"duplicated authenticated delivery");
                for(unsigned i=0;i<p.count;++i)if(p.entries[i].flags==ej::EnemyDead)++duplicateDeaths;
            };
            send(page);if(proof.count)send(proof);
        }
        bool finished=true;
        for(Id id:scene.ids){const auto v=book->Local(id);finished=finished&&v.killed&&v.peerKilled;}
        if(finished){
            if(!done)done=scene.now;
            if(scene.now-done>=450){
                Check(duplicateDeaths&&scene.debits==1&&scene.cancelled==unsigned(scene.NeedsCancellation()),"both kills confirmed and single debit on this receiver");
                Check(scene.interruptedReads==unsigned(guest&&scenario=="partner"),"one interrupted final offer only on the guest");
                if(!guest){
                    Check(!scene.lifeReads[0]&&bool(scene.lifeReads[1])==!scene.NeedsCancellation(),"only a host's specifically held infected receives extra life checks");
                    if(scene.Duration())Check(scene.firstEligibleEnd&&scene.firstEligibleEnd==scene.issuedAt,"host debits on the first eligible native release frame");
                }
                std::cout<<"{\"hostTargetChecks\":"<<scene.lifeReads[1]<<",\"eligibleEnd\":"<<(scene.firstEligibleEnd?scene.firstEligibleEnd-scene.began:0)
                         <<",\"mapped\":"<<(mapped?"true":"false")<<",\"interruptedReads\":"<<scene.interruptedReads<<",\"elapsed\":"<<(scene.issuedAt-scene.began)
                         <<",\"roster\":"<<book->Json()<<"}\n";
                if(mapped)r52_native::Close();
                return;
            }
        }
        Sleep(5);
    }
    throw std::runtime_error("shared melee death did not converge: "+book->Json());
}
}
