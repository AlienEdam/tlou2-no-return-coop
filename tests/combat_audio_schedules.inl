// SPDX-License-Identifier: GPL-3.0-only
// Two identical efforts, actual wire admission and presentation. The oracle
// keeps only arrivals, unconsumed native starts and expected queue outcomes.
// The callback records the actual serial but never supplies the expectation.
int PairSchedules(const Event& e,Id now){
    auto sender=session.link;sender.host=!sender.host;
    std::array<std::array<std::uint8_t,wire::Bytes>,2> packets{};
    for(unsigned i=0;i<2;++i){
        const auto data=wire::Encode({e,sender,1973+i,0});
        std::copy(data.begin(),data.end(),packets[i].begin());
    }
    auto deliver=[&](unsigned i,Id at){return Receive(packets[i],at,[](Span,Span){return true;});};
    trackPair=true;
    // Place both arrivals in any two slots. Fill the other four slots with
    // every word over the nine inputs, then allow a final successful frame.
    for(unsigned first=0;first<6;++first)for(unsigned second=first+1;second<6;++second)
    for(unsigned reverse:{0u,1u})for(unsigned code=0;code<6561;++code){
        ClearBodyEvents();window={};requests={};plays={};
        std::array<Id,2> arrival{};
        std::array<unsigned,3> callsExpected{},inserted{};
        bool complete[2]{};
        Id starts[4]{};
        unsigned total{},next{},unstarted{},word=code;
        for(unsigned step=0;step<=6;++step){
            const Id at=now+47*step;
            presentationNow=at;
            if(step==first||step==second){
                const auto i=reverse^unsigned(step==second);
                arrival[i]=at;
                if(!deliver(i,at))return 40;
                continue;
            }
            action=step==6?Input::Accept:static_cast<Input>(word%9);word/=9;
            if(action==Input::Duplicate){
                for(unsigned i=0;i<2;++i)if(arrival[i]&&!deliver(i,at))return 41;
                continue;
            }
            if(action==Input::Start){
                if(unstarted)--unstarted;
                else starts[total++]=at;
                VoiceStarted(component.at,e.cue,at);
                continue;
            }
            depth=action==Input::Full?96:12;
            remote.Put(0xc,std::uint8_t(action==Input::Gone));
            for(unsigned i:{reverse,1u-reverse}){
                if(!arrival[i]||complete[i]||action==Input::Gone)continue;
                while(next<total&&starts[next]+160<arrival[i])++next;
                if(next<total){++next;complete[i]=true;continue;}
                if(action==Input::Full)continue;
                ++callsExpected[i];
                if(action==Input::Reject||(action==Input::RejectFirst&&!i))continue;
                if(action!=Input::StartedFalse)++unstarted;
                ++inserted[i];complete[i]=true;
            }
            Present(&target,at,&EnemyTest);
            remote.Put(0xc,std::uint8_t(0));
            if(requests!=callsExpected||plays!=inserted){
                std::cerr<<"pair "<<first<<" "<<second<<" "<<reverse<<" "<<code<<" step "<<step<<"\n";
                return 42;
            }
        }
        if(incoming[0].version||incoming[1].version||incoming[2].version)return 43;
    }
    trackPair=false;presentationNow=0;
    // Include a third send, a missing getter, the inclusive boundary and a
    // later swing. Both serials request exactly the same line on one speaker.
    for(unsigned gap:{1u,114u,159u,160u,161u,200u}){
        ClearBodyEvents();window={};voiceCalls=insertions=0;depth=12;
        VoiceStarted(component.at,e.cue,now);
        const auto received=now+gap;
        if(!In(e,received,received,1973)||!In(e,received+1,received+1,1974))return 44;
        actorTable.Put(0x648,Ptr(0));
        Present(&target,received+47,&EnemyTest);
        actorTable.Put(0x648,Ptr(&GetterTest));
        Present(&target,received+188,&EnemyTest);
        if(voiceCalls!=1u+unsigned(gap>160)||voiceCalls!=insertions)return 45;
    }
    return 0;
}

// When a third event reuses the first slot, its position in the inbox
// must not let it claim a start that belongs to the waiting second event.
int ReusedSlot(const Event& e,Id now){
    for(unsigned later:{70u,100u,170u})for(bool gone:{false,true}){
        ClearBodyEvents();window={};requests={};plays={};trackPair=true;
        depth=12;action=Input::RejectFirst;
        if(!In(e,now,now,1974)||!In(e,now,now,1973))return 52;
        presentationNow=now+47;
        Present(&target,presentationNow,&EnemyTest);
        if(requests[0]!=1||requests[1]!=1||plays[0]||plays[1]!=1)return 53;
        VoiceStarted(component.at,e.cue,now+63);
        VoiceStarted(component.at,e.cue,now+69);
        if(!In(e,now+later,now+later,1975))return 54;
        if(gone){
            actorTable.Put(0x648,Ptr(0));
            Present(&target,now+later+47,&EnemyTest);
            actorTable.Put(0x648,Ptr(&GetterTest));
        }
        action=Input::Accept;
        presentationNow=now+later+(gone?141:47);
        Present(&target,presentationNow,&EnemyTest);
        if(requests[0]!=1||plays[0]||requests[2]!=1||plays[2]!=1||incoming[0].version||incoming[1].version){
            std::cerr<<"slot reuse at "<<later<<" missing "<<gone<<" calls "<<requests[0]<<" "<<requests[1]<<" "<<requests[2]<<"\n";
            return 55;
        }
    }
    trackPair=false;presentationNow=0;
    return 0;
}


// One or two identical voices. Enumerate every ordered subset of the three
// sends per effort, including total loss. Replay each packet again after the
// queue drains. A stock start pays for the first arriving effort only.
int VoiceCopies(const Event& e,Id now){
    auto peer=session.link;peer.host=!peer.host;
    trackPair=true;action=Input::Accept;
    std::array<std::array<std::uint8_t,wire::Bytes>,6> packets{};
    for(unsigned i=0;i<6;++i){
        const auto data=wire::Encode({e,peer,1973+i/3,55*(i%3)});
        std::copy(data.begin(),data.end(),packets[i].begin());
    }
    unsigned cases{};
    for(unsigned size:{3u,6u})for(unsigned mask=0;mask<(1u<<size);++mask){
        std::array<unsigned,6> order{};unsigned n{};
        for(unsigned i=0;i<size;++i)if(mask&(1u<<i))order[n++]=i;
        do{
            for(bool stock:{false,true}){
                ++cases;ClearBodyEvents();window={};requests={};plays={};depth=12;
                std::array<unsigned,3> wanted{};
                bool seen[2]{};
                if(stock)VoiceStarted(component.at,e.cue,now+180);
                for(unsigned i=0;i<2*n;++i){
                    const auto k=order[i<n?i:2*n-1-i],source=k/3;
                    presentationNow=now+190+i*15;
                    if(!Receive(packets[k],presentationNow,[](Span,Span){return true;}))return 56;
                    if(!seen[source])wanted[source]=unsigned(!stock||i!=0);
                    seen[source]=true;
                    Present(&target,presentationNow,&EnemyTest);
                }
                presentationNow=now+410;
                Present(&target,presentationNow,&EnemyTest);
                if(requests!=wanted||plays!=wanted||incoming[0].version||incoming[1].version)return 57;
            }
        }while(std::next_permutation(order.begin(),order.begin()+n));
    }
    trackPair=false;presentationNow=0;
    return cases==3946?0:58;
}

namespace reports {
namespace fire=player_fire_twelve_weeks;
namespace visual=player_shot_visual;
constexpr Id weapon=0x226cdcf298320a8cULL,player=0xf5363301a2ac71a0ULL,spatial=0x077e5be855a581d0ULL;
Fake rayDesc{13},rayArgs{14},tracer{15};
unsigned particleGen=41;
Ptr particle=Ptr(&particleGen);
using Bytes=std::array<std::uint8_t,shot::WireSize>;
using Copies=std::array<std::array<Bytes,3>,6>;
nr_enemy::pose::NativePose* __fastcall NoPoint(void*,nr_enemy::pose::NativePose*){return nullptr;}
void __fastcall End(void*,void*,unsigned char){}
void* __fastcall Create(void* desc,void*){
    if(Ptr(desc)==rayDesc.at)return reinterpret_cast<void*>(tracer.at);
    ++calls;return reinterpret_cast<void*>(process.at);
}
void __fastcall CaptureBoth(void* data){
    const auto& s=*static_cast<fire::Scope*>(data);
    const auto& g=s.holder;
    auto wrong=g.context;++wrong.binding;
    if(fire::DischargeId(wrong,g.who,g.gun,g.actor)||fire::DischargeId(g.context,g.who,g.gun+1,g.actor)||
       fire::DischargeId(g.context,remote.who,g.gun,g.actor))std::abort();
    for(bool sound:{false,true}){
        void* result{};
        if(!PlayerSpawn(reinterpret_cast<void*>(sound?description.at:rayDesc.at),nullptr,sound?0x118487e:17,result)||
           Ptr(result)!=(sound?process.at:tracer.at))std::abort();
    }
}
void __fastcall Replica(void*){
    void* result{};
    if(!PlayerSpawn(reinterpret_cast<void*>(description.at),nullptr,0x118487e,result))std::abort();
}
void Select(Fake& owner){
    owner.Put(0x2f60,selection.at);selection.Put(0x68,owner.at);
    inventory.Put(0x10,owner.who.entry);inventory.Put(0x18,owner.who.generation);
    item.Put(0x840,weapon);
}
// Exercise descriptor capture before the fire call returns, then finish the
// tracer and publish the queued sound outside the fiber. Inspect all retries.
bool Send(shot::Context& sender,Id now,bool numbered,bool trails,Copies& packets){
    auto& ch=shot::channel;
    ch.SetContext({},now);ch.SetContext(sender,now,numbered,trails);ch.SetBodies({mine.who,remote.who},now);
    sender=ch.Current(now);gunQueue={};muzzlePoints={};calls=0;Select(mine);
    base=Ptr(&NoPoint)-nr_feedback::pins::LocatorPosition.rva;
    description.Put(0x178,player);
    rayDesc.Put(0,base+visual::Descriptor);rayDesc.Put(8,Id(0x5dd0047476931cf4ULL));rayDesc.Put(0x28,rayArgs.at);
    rayArgs.Put(0xa8,Id(0x2ed43226bbbb92caULL));rayArgs.Put(0x80,shot::Vec{3,4,5});
    rayArgs.Put(0x30,shot::Vec{0,0,-2});rayArgs.Put(0x50,2.f);
    tracer.Put(0x1b0,Ptr(&particle));tracer.Put(0x1b8,particleGen);
    Id ids[2]{};unsigned sent[6]{};
    for(unsigned ms=0;ms<=252;++ms){
        presentationNow=now+ms;
        if(!ms||ms==70){
            const unsigned i=ms/70;
            auto& origin=i?item:mine;
            rayArgs.Put(0,origin.who.entry);rayArgs.Put(8,origin.who.generation);
            fire::Scope s;auto& g=s.holder;
            g.context=sender;g.pair=ch.Bodies(presentationNow);g.actor=mine.at;g.who=mine.who;
            g.gun=item.at;g.weapon=weapon;g.style=1;
            auto& f=s.event;f.kind=shot::Kind::Fire;f.cue=weapon;f.style=1;f.origin=1;f.start={3,4,5};
            fire::BeginDischarge(s);ids[i]=f.objectId;
            if(bool(ids[i])!=numbered||(i&&numbered&&ids[i]==ids[0]))return false;
            fire::scopes.Within(&s,CaptureBoth,&s);
            if(!gunQueue[0].at||gunQueue[0].event.objectId!=ids[i]||f.objectId!=ids[i]||
               !ch.Publish(sender,f,presentationNow)||visual::pendingCount!=1)return false;
        }
        if(ms==16||ms==86)visual::EndWith(reinterpret_cast<void*>(tracer.at),&rayArgs,1,&NoPoint,&End);
        if(ms==32||ms==102)PumpPlayerShotSources(presentationNow);
        ch.Send(presentationNow,[](shot::Span){return std::array<std::uint8_t,32>{};},[&](shot::Span bytes){
            shot::Packet p;
            if(bytes.size()!=shot::WireSize||!shot::Decode(bytes.first(shot::Payload),p))std::abort();
            const unsigned born=ms-p.age,source=born/70,kind=(born%70)/16,k=source*3+kind;
            constexpr unsigned ages[]{0,50,150};
            constexpr shot::Kind kinds[]{shot::Kind::Fire,shot::Kind::Trail,shot::Kind::Sound};
            if(k>=6||kind>=3||sent[k]>=3||ages[sent[k]]!=p.age||p.event.kind!=kinds[kind]||
               p.event.objectId!=(kind==1&&!trails?0:ids[source])||(kind==2&&p.event.origin!=2))std::abort();
            std::copy(bytes.begin(),bytes.end(),packets[k][sent[k]++].begin());return true;
        });
    }
    Select(remote);description.Put(0x178,spatial);
    for(auto n:sent)if(n!=3)return false;
    return calls==2&&!visual::pendingCount;
}

#include "shot_capture_timing.inl"

// The numbered model knows the input shot labels only. The unnumbered
// reference pairs opposite presentations FIFO for at most 160 ms. It has
// no packet serials, packet ages, receiver credits or sound handles.
struct Model {
    bool numbered{},heard[2]{};
    Id unpaired[2][2]{};
    unsigned reports{},trails{};
    void Arrive(unsigned k,Id at){
        if(k%3==1){++trails;return;}
        if(numbered){
            if(!heard[k/3])++reports;
            heard[k/3]=true;return;
        }
        const unsigned sound=unsigned(k%3==2);
        for(auto& when:unpaired[1-sound])if(when&&at-when<=160){when=0;return;}
        for(auto& when:unpaired[sound])if(!when){when=at;++reports;return;}
        std::abort();
    }
};
int Run(Id now){
    fire::Scope setup;
    if(!Discharge(setup,0x0eb01351acc125e3ULL))return 46;
    const auto savedBase=base;
    unsigned bit{};fire::mem::game=Ptr(&bit)-0x4194b68;
    expectedCue=spatial;spawn=&Create;process.Put(0x668,std::int64_t(99));
    unsigned cases{},timed{},duplicates{},histories{},replays{},repeats{};
    auto& rx=shot::channel;
    for(bool host:{false,true})for(bool numbered:{false,true}){
        auto sender=setup.holder.context;
        sender.link.host=!host;sender.link.at=now;sender.peerIncarnation=1;
        Copies packets{};
        if(numbered&&!Send(sender,now,true,false,packets))return 59;
        if(!Send(sender,now,numbered,true,packets))return 60;
        auto ctx=sender;ctx.link.host=host;std::swap(ctx.localLook,ctx.remoteLook);
        Model model;
        unsigned drawn{};
        auto reset=[&]{
            rx.SetContext(sender,now);ctx.link.at=now;rx.SetContext(ctx,now,numbered);
            rx.SetBodies({mine.who,remote.who},now);ctx=rx.Current(now);
            model={numbered};heardGuns={};drawn=worldCalls=calls=0;
        };
        auto verify=[](shot::Span,shot::Span){return true;};
        auto deliver=[&](unsigned k,unsigned copy,unsigned ms,unsigned frame){
            const auto at=now+ms;presentationNow=now+frame;ctx.link.at=at;
            rx.SetContext(ctx,at,numbered);rx.SetBodies({mine.who,remote.who},at);
            if(!rx.Receive(packets[k][copy],at,verify))return false;
            model.Arrive(k,presentationNow);
            unsigned visits{};
            rx.Present(presentationNow,[&](const shot::Event& e,shot::BodyPair pair,shot::SoundAttempt& attempt){
                ++visits;
                if(e.kind==shot::Kind::Trail)++drawn;
                else if(e.kind==shot::Kind::Sound)return PresentPlayerShot(e,remote.at,attempt);
                else{
                    fire::Scope sc;sc.wire=true;sc.event=e;
                    sc.holder={ctx,pair,remote.who,remote.at,item.at,weapon,0,1};
                    fire::scopes.Within(&sc,Replica,nullptr);
                    if(!sc.sound)std::abort();
                }
                return shot::Presentation::Played;
            });
            return visits==1&&calls+worldCalls==model.reports&&drawn==model.trails;
        };
        // Within lifetime, later copies cannot change an admitted serial.
        // Enumerate each possible first copy (0, 50, 150 ms) in every ordered
        // subset. At EVERY prefix, try every duplicate transition, including
        // the same datagram and older copies. Every prefix can end in loss.
        for(unsigned size:{3u,6u})for(unsigned mask=0;mask<(1u<<(size*2));++mask){
            std::array<unsigned,6> order{};unsigned n{};
            for(unsigned i=0;i<size;++i)if((mask>>(2*i))&3)order[n++]=i;
            do{
                reset();++cases;
                for(unsigned j=0;j<n;++j){
                    const auto k=order[j],ms=260+16*j;
                    if(!deliver(k,((mask>>(2*k))&3)-1,ms,ms))return 48;
                }
                for(unsigned j=0;j<n;++j)for(const auto& packet:packets[order[j]]){
                    if(rx.Receive(packet,now+260+16*n,verify))return 61;
                    ++duplicates;
                }
            }while(std::next_permutation(order.begin(),order.begin()+n));
        }
        for(unsigned lag:{168u,169u})for(bool retry:{false,true}){
            ++timed;reset();
            if(!retry&&!deliver(0,0,8,16))return 47;
            if(!deliver(1,0,24,32))return 47;
            if(retry&&!deliver(0,2,158,160))return 47;
            if(!deliver(2,0,lag,176)||model.reports!=1)return 47;
        }
        ++timed;reset();
        if(!deliver(0,0,0,0)||!deliver(1,1,66,66)||!deliver(2,2,182,182))return 47;
        ++timed;reset();
        if(!deliver(0,0,0,0)||!deliver(2,0,32,32)||!deliver(1,0,48,48))return 47;
        ++timed;reset();
        if(!deliver(0,0,0,0)||!deliver(5,0,632,632)||model.reports!=2)return 47;
        ++timed;reset();
        if(!deliver(2,0,32,32)||!deliver(3,0,600,600)||model.reports!=2)return 47;
        // For each capture history also pass its original, unrenamed packets
        // through every ordered subset. Rotate the first retry independently
        // of the input labels. The full 3^n choices and duplicate edges above
        // apply to each history by the byte comparison below.
        const auto reference=packets;
        for(unsigned size:{3u,6u})for(unsigned a=0;a<9;++a)
        for(unsigned b=0;b<(size==3?1u:9u);++b)for(unsigned reverse=0;reverse<(size==3?1u:2u);++reverse){
            if(!capture::Generate(sender,now,numbered,size/3,a,b,reverse!=0,packets)||
               !capture::Equivalent(packets,reference,size)){
                std::cerr<<"capture "<<host<<" "<<numbered<<" "<<size<<" "<<a<<" "<<b<<" "<<reverse<<"\n";
                return 62;
            }
            ++histories;
            for(unsigned mask=0;mask<(1u<<size);++mask){
                std::array<unsigned,6> order{};unsigned n{};
                for(unsigned i=0;i<size;++i)if(mask&(1u<<i))order[n++]=i;
                do{
                    reset();++replays;
                    for(unsigned j=0;j<n;++j){
                        const auto k=order[j],ms=260+16*j;
                        if(!deliver(k,(a+2*b+j+k+reverse)%3,ms,ms))return 63;
                    }
                    for(unsigned j=0;j<n;++j)for(const auto& packet:packets[order[j]]){
                        if(rx.Receive(packet,now+260+16*n,verify))return 64;
                        ++repeats;
                    }
                }while(std::next_permutation(order.begin(),order.begin()+n));
            }
        }
        if(numbered&&!capture::Retire(sender,now))return 65;
    }
    if(histories!=684||replays!=1268712)return 66;
    std::cout<<"PASS r749 "<<histories<<" capture histories before, during and after fire, "<<replays
             <<" ordered subsets and "<<repeats<<" duplicate checks, including two queued shots in both commit orders\n";
    std::puts("PASS r749 all retry payloads match the exhaustive delivery model, 20 retirement and replacement cases");
    base=savedBase;fire::mem::game=0;presentationNow=0;
    if(cases!=2931020||timed!=32)return 50;
    const SoundToken token{process.who.entry,process.who.generation};
    const auto& g=setup.holder;
    for(bool network:{false,true})for(Id gap:{160ull,161ull,600ull,800ull,801ull})
    for(Id a:{0ull,17ull,18ull})for(Id b:{0ull,17ull,18ull}){
        heardGuns={};
        NoteShot(g.context,g.who,spatial,now,network,token,SoundState::Ready,spatial,a);
        SoundToken found{};Id cue{};
        auto take=[&](Body body){return MatchShot(g.context,body,player,now+gap,network,found,cue,b);};
        const bool expect=a==b&&gap<=(a?800u:160u);
        if(take(mine.who)!=SoundState::Failed||(take(g.who)==SoundState::Ready)!=expect||
           take(g.who)!=SoundState::Failed)return 51;
    }
    std::cout<<"PASS r749 "<<cases<<" one- and two-shot first-arrival schedules and "<<duplicates<<" duplicate transitions on both seats\n";
    std::puts("PASS r749 32 timed cases and 90 boundaries, delayed sound and trail keep the fire ID on all three sends");
    return 0;
}
}
