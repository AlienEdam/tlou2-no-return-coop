#pragma once

namespace r56_claim_tests {
namespace w=standalone::wave_spawns;
namespace en=standalone::enemies;
namespace look=standalone::r97_look;
using r40_wave_tests::Runner;
using r40_wave_tests::Stalker;
constexpr w::Scope Room{57001,57002,8,1};
constexpr w::Point A{-81.f,.4f,124.8f}, B{-81.6f,.4f,128.7f};
constexpr std::array<w::Point,9> Points{{
    {-49.2f,.4f,106.3f},{-49.2f,.4f,102.3f},{-51.1f,.4f,101.3f},A,B,B,A,B,A
}};
inline w::Id Template(unsigned sample){return sample==2?Stalker:Runner;}
inline void Units(){
    w::Ledger host,guest;host.Link(Room,true);guest.Link(Room,false);
    const w::LocalBody body{71,144,1,512};
    Check(guest.RememberEarly(Room,Runner,body,100,&A),"real provisional body owns the guest claim");
    w::Message msg{};
    Check(guest.NextMessage(Room,101,msg)&&msg.claim&&w::Valid(msg),"guest advertises a constructor point");
    const auto bytes=w::Encode(msg);w::Message decoded{};
    Check(w::Decode(bytes,decoded)&&decoded.birth==msg.birth,"slot and coordinates survive the signed payload format");
    Check(!guest.Receive(msg,102)&&host.Receive(msg,102)&&host.Receive(msg,103),"only the host accepts claims, identical retries are idempotent");
    auto changed=msg;changed.birth.point=B;
    Check(!host.Receive(changed,104),"a second claim cannot replace the first point");
    w::Point point{};
    Check(!host.GuestPoint(Room,Stalker,106,point)&&host.GuestPoint(Room,Runner,106,point)&&point==A,"only the matching next template gets the point");
    Check(host.Receive(msg,8000)&&!host.GuestPoint(Room,Runner,8102,point),"retransmission cannot extend a retired early enemy's lifetime");
    Check(!guest.NextMessage(Room,8100,changed),"an expired guest claim cannot be advertised again");
    w::Birth first{Runner,42,1234,0,0,B,true};
    Check(host.Publish(Room,first,&B)&&host.Receive(msg,8200)&&!host.Receive(changed,8201),"late claim cannot move an already published enemy");
    Check(host.Status().claimsApplied==0&&host.Status().claimsReceived==1,"a native birth cannot be reported as a successful guest placement");
    auto forged=msg;forged.birth.hostId=17;Check(!w::Valid(forged),"claims cannot supply the host's enemy ID");
    forged=msg;forged.birth.slot=65;forged.total=65;Check(!host.Receive(forged,8103),"legacy pair has 64 claim slots");
    forged.birth.slot=w::Capacity+1;forged.total=forged.birth.slot;Check(!w::Valid(forged),"claim outside the full signed roster");
    forged=msg;forged.birth.point[2]=std::numeric_limits<float>::quiet_NaN();Check(!w::Valid(forged),"nonfinite point refused");
    auto other=Room;++other.encounter;host.Link(other,true);Check(!host.Receive(msg,9000),"old encounter cannot supply a point");
    guest.Link(other,false);
    Check(guest.RememberEarly(other,Runner,body,9100)&&!guest.NextMessage(other,9101,changed),"a body without a verified native constructor point stays local");
    std::cout<<"PASS r56 early spawn claims: expiry, immutable slot, native ownership and room checks\n";
}

struct Fixture {
    inline static Fixture* current{};
    bool guest{};
    unsigned sample{},calls{};
    w::Transform chosen{{90,9,90,1},{0,.6f,0,.8f}};
    std::array<std::unique_ptr<NavigationActor>,9> actors{};
    explicit Fixture(bool isGuest):guest(isGuest){
        for(unsigned i=0;i<actors.size();++i){
            actors[i]=std::make_unique<NavigationActor>(i+2,50+i);
            const w::Id id=(guest?8000u:3000u)+i;
            std::memcpy(actors[i]->object.data()+0xc0,&id,sizeof id);
        }
    }
    static std::uintptr_t __fastcall Construct(void*,const void*,const void* frame,bool,w::Id,w::Id,w::Id,void*){
        auto& f=*current;Check(frame!=nullptr,"scoped game constructor receives a frame");
        const auto pose=*static_cast<const w::Transform*>(frame);
        const auto& expected=Points[f.sample];
        Check(std::equal(expected.begin(),expected.end(),pose.position.begin())&&pose.position[3]==1&&pose.rotation==f.chosen.rotation,
              "the constructor itself received the guest point and local rotation");
        auto& actor=*f.actors[f.sample];std::memcpy(actor.object.data()+0x130,&pose,sizeof pose);++f.calls;
        return actor.Address();
    }
    static w::Id* __fastcall Script(w::Id* out,w::Id count,const w::Id* data,void*){
        auto& f=*current;Check(count==5&&data[0]==Template(f.sample)&&data[4]==1,"original script wave arguments");
        alignas(16) std::array<unsigned char,0xb0> def{};
        std::memcpy(def.data()+0x38,data,sizeof(*data));
        *out=r40_wave_tests::InvokeConstructor(Construct,def.data(),&f.chosen);return out;
    }
    void Spawn(unsigned i,const nr_enemy::Link& link){
        sample=i;
        const auto type=Template(i);
        const std::array<w::Id,5> args{type,601+i,0,0,1};
        w::Id out[2]{};
        if(guest){
            std::copy(Points[i].begin(),Points[i].end(),chosen.position.begin());
            en::Game game{this};
            Check(!en::waveOrders.Peek(Room),"guest physically creates the enemy first");
            en::GuestWave(game,Script,out,5,args,link,{},false);
        }else{
            auto placement=en::HostWavePlacement(link,type,true);
            Check(placement.impose&&placement.point==Points[i],"host accepted the exact guest slot before construction");
            const auto key=en::book.NaturalSpawn(type).key;
            look::Spawn op;look::Begin(op,en::LookKey(key,link,en::scopeVersion.load()),&placement);
            look::Call(&op,Script,out,5,args.data(),this);
            const auto body=en::WaveBody(out[0]);
            Check(placement.applied&&placement.result==body.actor&&
                  en::book.RecordSpawn(key,args[1],body.id,ej::WaveSpawnRecipe,false,GetTickCount64()),"host owns the returned native actor and occurrence");
            en::PublishWaveBirth(key,Room,args[1],body.id,body.actor,placement);
            look::Commit(op,true,body.id,true);
        }
        Check(out[0]==actors[i]->Address(),"each VM returned its own process");
    }
};

inline void Endpoint(bool guest,unsigned port,bool second){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"claim fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    en::Clear();en::Configure(!guest);ej::Digest secret{};secret[0]=76;en::Pair(secret);
    en::book.Link(Room.run,true);en::book.EnterStandaloneEncounter();en::waveOrders.Link(Room,!guest);
    const auto start=GetTickCount64();
    nr_enemy::Link link{Room.host,Room.guest,Room.run,Room.encounter,start,true,!guest,true};
    en::channel.LinkState(link);
    const unsigned prior=second?6:0,first=second?3:0,count=second?6:3;
    for(unsigned n=0;n<prior;++n){
        const auto slot=static_cast<std::uint16_t>(n+1);
        const w::Birth b{Stalker,90+n,2300+n,slot,static_cast<std::uint16_t>(n),{},false};
        if(guest){
            Check(en::waveOrders.Receive({Room,b,slot,false,true},start)&&
                  en::waveOrders.Finish(Room,b,{710+n,810+n,1,10+n},w::Ledger::Use::Natural,Stalker),"previous wave returned locally");
        }else Check(en::waveOrders.Publish(Room,b),"previous wave published");
    }
    Fixture fixture(guest);Fixture::current=&fixture;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    if(guest)for(unsigned i=first;i<first+count;++i)fixture.Spawn(i,link);
    std::vector<std::uint8_t> held;
    std::uint64_t completedAt{};
    while(GetTickCount64()-start<6500){
        const auto now=GetTickCount64();link.at=now;en::channel.LinkState(link);
        if(!guest)en::waveOrders.Gameplay(Room,now);
        en::Send(now,[&](std::span<const std::uint8_t> bytes){
            if(!w::Marker(bytes))return udp.Send(peer,bytes);
            w::Message m{};Check(w::Decode(bytes.first(w::PayloadSize),m),"wave datagram decodes");
            if(m.claim&&m.birth.slot==prior+1&&!held.empty())return udp.Send(peer,bytes);
            if(m.claim&&m.birth.slot==prior+1){held.assign(bytes.begin(),bytes.end());return true;}
            const bool sent=udp.Send(peer,bytes)&&udp.Send(peer,bytes);
            if(m.claim&&m.birth.slot==prior+count&&!held.empty())Check(udp.Send(peer,held)&&udp.Send(peer,held),"deliver delayed first claim");
            return sent;
        });
        std::array<std::uint8_t,1280> buffer{};sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer)){
            Check(peer.Same(from)&&en::Receive(std::span<const std::uint8_t>(buffer).first(static_cast<unsigned>(n)),from,peer,now),"normal authenticated endpoint receives claim/birth");
        }
        if(!guest&&!fixture.calls&&en::waveOrders.Status().claimsReceived==count)
            for(unsigned i=first;i<first+count;++i)fixture.Spawn(i,link);
        const auto c=en::waveOrders.Status();
        if(guest&&c.received==prior+count&&c.pairedEarly<count){
            auto work=en::waveOrders.Maintain(Room,now);
            if(work.job==w::Job::Pair){
                const auto b=work.choice.birth;const auto key=en::WaveKey(Room,b);const auto body=work.pending.body;
                Check(en::SameWaveBody(body)&&en::book.RecordSpawn(key,b.location,body.id,ej::WaveSpawnRecipe,false,now,true)&&
                      en::waveOrders.Finish(Room,b,body,w::Ledger::Use::Early),"returned host record binds the original guest body");
            }
        }
        if((guest?c.pairedEarly:c.claimsApplied)==count){
            if(!completedAt)completedAt=now;
            if(now-completedAt>650){
                Check(fixture.calls==count&&!c.backfills,"one native allocation per player for each early claim");
                std::cout<<en::waveOrders.ReportJson()<<'\n';return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("Guest-first wave did not converge: "+en::waveOrders.ReportJson());
}
}
