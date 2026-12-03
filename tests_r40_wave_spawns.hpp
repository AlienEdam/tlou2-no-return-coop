#pragma once
// Only the final game constructor is substituted by the offline fixture.

namespace r40_wave_tests {
namespace w=standalone::wave_spawns;
namespace en=standalone::enemies;
namespace look=standalone::r97_look;
using Constructor=std::uintptr_t(__fastcall*)(void*,const void*,const void*,bool,w::Id,w::Id,w::Id,void*);
std::uintptr_t InvokeConstructor(Constructor target,void* spawner,const void* frame);
constexpr w::Id Runner=0x74b9395b6091f8aaULL,Stalker=0x4bb38fba3a18cf80ULL;
constexpr w::Scope Room{3701,3702,5,1};
constexpr std::array<w::Point,2> Points{{{-49.2f,.4f,106.3f},{-49.2f,.4f,102.3f}}};
constexpr std::array<w::Id,2> HostIds{31316,31338},GuestIds{8171,8191};
inline w::Message Record(unsigned i){
    return {Room,{Runner,901+i,HostIds[i],static_cast<std::uint16_t>(i+1),static_cast<std::uint16_t>(i),Points[i],true},2,false,true};
}
inline void Units(){
    w::Ledger guest;guest.Link(Room,false);const auto first=Record(0),second=Record(1);
    Check(guest.Wait(Room,100,false)&&guest.Wait(Room,899,false)&&!guest.Wait(Room,900,false),"bounded opening wait releases an early stock spawn");
    const w::LocalBody early{81,800,5,80},other{82,900,6,88};
    Check(guest.RememberEarly(Room,Runner,early,901),"keep provisional first stock body");
    Check(guest.RememberEarly(Room,Stalker,other,902),"keep distinct unmatched early body");
    Check(guest.Receive(second,1000)&&guest.Receive(second,1010)&&!guest.Peek(Room),"second and duplicate records cannot consume the missing first slot");
    auto bad=second;bad.birth.point[0]+=1;
    Check(!guest.Receive(bad,1011),"same slot cannot change immutable birth point");
    bad=first;bad.scope.guest++;
    Check(!guest.Receive(bad,1013),"previous pairing cannot enter current encounter");
    bad=first;bad.birth.hostId=second.birth.hostId;
    Check(!guest.Receive(bad,1014),"one host actor cannot own two slots");
    auto encoded=w::Encode(first);w::Message decoded{};
    Check(w::Decode(encoded,decoded)&&decoded.birth==first.birth,"ordered birth wire preserves type and exact numeric point");
    encoded[5]=1;Check(!w::Decode(encoded,decoded),"reserved fields rejected");
    bad=first;bad.birth.point[1]=std::numeric_limits<float>::infinity();
    Check(!guest.Receive(bad,1015),"nonfinite point cannot select a native placement");
    bad=first;bad.birth.spawner=ej::PlayerSymbol;
    Check(!guest.Receive(bad,1015),"non-wave templates cannot enter the wave constructor");
    Check(guest.Receive(first,1500),"lost first host record arrives late");
    const auto match=guest.Maintain(Room,1550);
    Check(match.job==w::Job::Pair&&match.pending.body==early&&match.choice.birth==first.birth,"pending same-slot same-class body gets the late host identity");
    Check(guest.Finish(Room,first.birth,early,w::Ledger::Use::Early)&&guest.Peek(Room).birth==second.birth,"pairing an early stock body advances once");
    const auto repair=guest.Maintain(Room,2240);
    Check(repair.job==w::Job::Backfill&&repair.choice.birth==second.birth,"missing peer allocation has a signed birth after the natural grace period");
    const w::LocalBody created{92,972,7,89};
    Check(guest.Finish(Room,second.birth,created,w::Ledger::Use::Backfill)&&guest.Peek(Room).body==created,"late natural call can adopt exactly the backfilled body");
    Check(guest.Finish(Room,second.birth,created,w::Ledger::Use::Natural,Stalker)&&!guest.Peek(Room)&&
        !guest.Finish(Room,second.birth,created,w::Ledger::Use::Natural,Stalker),"repeat adoption never spawns or consumes twice");
    Check(guest.Maintain(Room,9100).job==w::Job::None,"aging an early body on a disconnected host cannot retire it");
    Check(guest.Receive(second,9110)&&guest.Maintain(Room,9120).pending.body==other,"only the unmatched eight-second body is selected with a complete fresh roster");
    guest.Forget(Room,other,true);Check(guest.Status().retired==1&&guest.Status().pairedEarly==1,"surplus and a genuine guest pairing accounted separately");
    const auto saved=guest.Journal();
    guest.Link({},false);
    const auto history=guest.ReportJson();
    Check(guest.Journal()=="[]"&&history.find("\"current\":false")!=std::string::npos&&
        history.find("\"hostBoot\":3701,\"guestBoot\":3702,\"run\":5,\"encounter\":1")!=std::string::npos&&
        history.find(saved)!=std::string::npos,"returning to the hideout preserves the finished encounter report without live handles");
    auto later=Room;++later.encounter;guest.Link(later,false);
    auto newBirth=first;newBirth.scope=later;guest.Receive(newBirth,9200);
    const auto current=guest.ReportJson();
    Check(current.find("\"current\":true")!=std::string::npos&&current.find("\"encounter\":2")!=std::string::npos&&
        current.find(saved)==std::string::npos,"the next encounter reports its own new enemies");
    w::Ledger empty;empty.Link(Room,false);empty.RememberEarly(Room,Runner,early,100);
    Check(empty.Receive({Room,{},0,false,true},8200)&&empty.Maintain(Room,8210).job==w::Job::Retire,"an active host can prove an empty wave after eight seconds");
    w::Ledger paused;paused.Link(Room,false);paused.RememberEarly(Room,Stalker,other,100);
    auto idle=first;idle.active=false;paused.Receive(idle,8200);
    Check(paused.Maintain(Room,8210).job==w::Job::None,"network retransmissions while the host's game is paused cannot retire P2's early body");
    w::Ledger restarted;restarted.Link(Room,false);auto terminal=first;terminal.terminal=true;
    Check(restarted.Receive(terminal,40)&&restarted.Receive(first,45)&&restarted.Peek(Room).terminal,"an old live retry cannot resurrect a terminal wave slot");
    Check(restarted.Finish(Room,first.birth,{},w::Ledger::Use::Terminal),"terminal natural call consumes no process");
    auto next=Room;++next.run;restarted.Link(next,false);
    Check(!restarted.Receive(first,100)&&!restarted.Peek(next),"restarted board cannot accept prior wave identities");
    std::cout<<"PASS r40 host wave ordering, local pending claims, backfill, terminal records and stale scope\n";
}
struct NativeFixture {
    inline static NativeFixture* current{};
    bool host{};unsigned calls{};
    std::array<std::unique_ptr<NavigationActor>,2> actors;
    w::Transform chosen{{-3,4,5,1},{0,.6f,0,.8f}};
    std::array<std::uint64_t,5> received{};
    explicit NativeFixture(bool onHost):host(onHost){
        for(unsigned i=0;i<actors.size();++i){
            actors[i]=std::make_unique<NavigationActor>(i,21+i);const auto id=host?HostIds[i]:GuestIds[i];
            std::memcpy(actors[i]->object.data()+0xc0,&id,sizeof id);
        }
    }
    static std::uintptr_t __fastcall Construct(void*,const void*,const void* frame,bool,w::Id,w::Id,w::Id,void*){
        auto& f=*current;Check(frame&&f.calls<2,"one native constructor per host slot");
        const auto pose=*static_cast<const w::Transform*>(frame);
        Check(pose.rotation==f.chosen.rotation&&pose.position[3]==1,"guest retains native local rotation and homogeneous coordinate");
        auto& body=*f.actors[f.calls++];std::memcpy(body.object.data()+0x130,&pose,sizeof pose);return body.Address();
    }
    static w::Id* __fastcall Script(w::Id* out,w::Id n,const w::Id* args,void*){
        auto& f=*current;Check(n==5,"five game-owned wave arguments");std::copy_n(args,5,f.received.begin());
        Check(f.received[2]==0&&f.received[3]==0&&f.received[4]==1,"remaining stock native arguments preserved");
        alignas(16) std::array<unsigned char,0xb0> templateData{};
        std::memcpy(templateData.data()+0x38,args,8);
        *out=InvokeConstructor(Construct,templateData.data(),&f.chosen);
        return out;
    }
    void HostSpawn(unsigned i,const nr_enemy::Link& link){
        const auto key=en::book.NaturalSpawn(Runner).key;
        const std::array<w::Id,5> stock{Runner,901+i,0,0,1};
        std::copy(Points[i].begin(),Points[i].end(),chosen.position.begin());
        w::Placement frame{};frame.spawner=Runner;look::Spawn op;
        look::Begin(op,en::LookKey(key,link,en::scopeVersion.load()),&frame);
        w::Id out[2]{};
        Check(look::Call(&op,Script,out,5,stock.data(),this)==out,"host's original native returned");
        const auto body=en::WaveBody(out[0]);
        Check(frame.captured&&frame.point==Points[i]&&frame.result==body.actor&&body.id==HostIds[i],"captured actual input and returned host actor");
        Check(en::book.RecordSpawn(key,stock[1],body.id,ej::WaveSpawnRecipe,false,GetTickCount64()),"host roster owns the allocated actor");
        en::PublishWaveBirth(key,Room,stock[1],body.id,out[0],frame);look::Commit(op,true,body.id,true);
    }
    void GuestSpawn(unsigned i,const nr_enemy::Link& link){
        const std::array<w::Id,5> original{Stalker,711+i,0,0,1};const auto before=original;
        en::Game game{this};w::Id out[2]{};
        const auto choice=en::waveOrders.Peek(Room);Check(choice.birth==Record(i).birth,"earliest available signed slot selected");
        Check(en::GuestWave(game,Script,out,5,original,link,choice,false)==out&&original==before,"original wave VM keeps its arguments and receives its real actor");
        Check(received[0]==Runner&&received[1]==901+i&&en::book.Local(GuestIds[i]).key.spawner==Runner,"guest constructor and roster both received host template");
        const auto body=en::WaveBody(out[0]);Check(body.id==GuestIds[i],"guest uses its own native id");
    }
};
inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"wave fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    en::Clear();en::Configure(!guest);ej::Digest secret{};secret[1]=88;en::Pair(secret);
    en::book.Link(Room.run,true);en::book.EnterStandaloneEncounter();en::waveOrders.Link(Room,!guest);
    const auto start=GetTickCount64();nr_enemy::Link link{Room.host,Room.guest,Room.run,Room.encounter,start,true,!guest,true};
    en::channel.LinkState(link);
    NativeFixture fixture(!guest);NativeFixture::current=&fixture;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    if(!guest){fixture.HostSpawn(0,link);fixture.HostSpawn(1,link);}
    bool sawGap=false;
    while(GetTickCount64()-start<4500){
        const auto now=GetTickCount64();link.at=now;en::channel.LinkState(link);
        if(!guest)en::waveOrders.Gameplay(Room,now);
        en::Send(now,[&](std::span<const std::uint8_t> bytes){
            // Both ordinary endpoints must exchange their signed enemy capability heartbeats first.
            if(!w::Marker(bytes))return udp.Send(peer,bytes);
            w::Message m{};Check(!guest&&w::Decode(bytes.first(w::PayloadSize),m),"host emitted bounded spawn wire");
            if(m.birth.slot==1&&now-start<1100)return true;
            return udp.Send(peer,bytes)&&udp.Send(peer,bytes);
        });
        std::array<std::uint8_t,1280> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf)){
            const auto bytes=std::span<const std::uint8_t>(buf).first(static_cast<unsigned>(n));
            Check(peer.Same(from)&&en::Receive(bytes,from,peer,now),"paired production transport handles its own packet");
            if(guest&&en::waveOrders.Status().received==1&&!en::waveOrders.Peek(Room))sawGap=true;
        }
        if(!guest){
            if(now-start>2400){Check(fixture.calls==2,"host made two enemies");std::cout<<en::waveOrders.Journal()<<'\n';return;}
        }else{
            if(en::waveOrders.Status().received==2&&fixture.calls==0){
                fixture.GuestSpawn(0,link);fixture.GuestSpawn(1,link);
            }
            if(fixture.calls==2&&now-start>1800){
                const auto c=en::waveOrders.Status();
                Check(sawGap&&c.received==2&&c.substituted==2&&c.placed==2&&!en::waveOrders.Peek(Room),"reordered and repeated records produce both exact native allocations once");
                std::cout<<en::waveOrders.Journal()<<'\n';return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("Jackson wave spawn endpoints did not converge. Births "+en::waveOrders.Journal()+
        ", capabilities "+std::to_string(en::channel.PeerCapabilities())+", native allocations "+std::to_string(fixture.calls));
}
}
