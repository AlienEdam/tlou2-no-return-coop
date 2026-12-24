#pragma once
#include "../src/enemy_awareness_native.hpp"

namespace r50_awareness_tests {
namespace ea=standalone::enemy_awareness;
namespace animation=standalone::enemy_animation;
namespace net=encounter_join;
using Pair=r15_awareness_fixture::EngagementPair;
using Id=std::uint64_t;
using Pose=nr_enemy::pose::NativePose;
using Handle=native_join::native::Handle;
constexpr auto Unknown=ea::Unknown;

template<class T> void Write(std::uintptr_t address,const T& value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));}
struct Record {std::uint32_t guard[3]{1,2,3};std::int32_t level{};std::uint32_t tail{0xf19ab72u};};
static_assert(offsetof(Record,level)==12);
struct Perception {
    std::array<Handle,2> players{};
    std::array<Record,2> entries{};
    std::array<Record*,2> selected{};
    static std::uintptr_t __fastcall Find(std::uintptr_t component,const Handle* handle){
        auto& self=*reinterpret_cast<Perception*>(component);
        for(unsigned seat=0;seat<2;++seat)if(self.players[seat]==*handle)return reinterpret_cast<std::uintptr_t>(self.selected[seat]);
        return 0;
    }
};
struct Scene {
    alignas(16) std::array<std::uint8_t,0x3050> body{};
    alignas(16) std::array<std::array<std::uint8_t,0x140>,2> players{};
    std::array<std::array<std::uintptr_t,2>,3> handles{};
    Perception table;
    nr_enemy::Binding binding{};
    ea::Actor npc{};
    std::array<ea::Actor,2> seats{};
    unsigned located{},unlocated{},seatMask{};
    bool fault{};
    ea::Actor Make(std::uintptr_t address,unsigned slot,Id id){
        handles[slot][1]=address;
        Write(address+0x80,reinterpret_cast<std::uintptr_t>(handles[slot].data()));
        Write(address+0x94,static_cast<std::uint32_t>(23+slot));Write(address+0xc0,id);
        auto actor=standalone::guest_combat::Identify(address);Check(actor.id==id,"fixture game handle resolves its object");
        return actor;
    }
    explicit Scene(Id enemy,const ea::Sight& copy){
        binding.actor=reinterpret_cast<std::uintptr_t>(body.data());
        npc=Make(binding.actor,0,enemy);binding.id=npc.id;binding.generation=npc.handle.generation;
        binding.perception=reinterpret_cast<std::uintptr_t>(&table);Write(binding.actor+0x3038,binding.perception);
        for(unsigned seat=0;seat<2;++seat){
            const auto address=reinterpret_cast<std::uintptr_t>(players[seat].data());
            seats[seat]=Make(address,1+seat,62001+seat);table.players[seat]=seats[seat].handle;
            const auto level=copy.player[ea::LocalSeat(false,seat)];
            table.entries[seat].level=level==Unknown?-1:level;table.selected[seat]=&table.entries[seat];
            Pose p{};p.position={static_cast<float>(11+100*seat),static_cast<float>(3+4*seat),static_cast<float>(-24+int(seat)),1};
            Write(address+0x100,p);
        }
    }
    static Pose* __fastcall Root(void* address,Pose* out){std::memcpy(out,address,sizeof(*out));return out;}
    auto Native(){return ea::NativeSight<Scene>{*this,binding,npc,seats,&Perception::Find};}
    bool Faulted()const{return fault;}
    unsigned Call(const ea::Pin& method,Id count,const Id* args){
        const bool spatial=method.rva==ea::MakeAwareAt.rva;
        Check((spatial&&count==4)||(!spatial&&method.rva==standalone::r15_awareness::Pins[2].rva&&count==3),"expected gameplay alert signature");
        Check(args[0]==npc.id&&(args[1]==seats[0].id||args[1]==seats[1].id),"alert selects this enemy and a particular player");
        const unsigned seat=args[1]==seats[0].id?0:1;
        if(spatial){
            Pose root{};Root(players[seat].data()+0x100,&root);
            Check(std::equal(root.position.begin(),root.position.end(),reinterpret_cast<const float*>(args[2])),"native alert originates at this player's actual position");
            ++located;
        }else ++unlocated;
        seatMask|=1u<<seat;
        table.selected[seat]=&table.entries[seat];
        table.entries[seat].level=static_cast<std::int32_t>(args[count-1]);return 0; // the script setter has no result
    }
};
struct RootScope {
    animation::RootReader previous{animation::readNativeRoot};
    RootScope(){animation::readNativeRoot=&Scene::Root;}
    ~RootScope(){animation::readNativeRoot=previous;}
};
inline void Units(){
    RootScope gameRoots;
    ea::Reconcile timing;
    const ea::Sight both{{2,2},0},none{{0,0},Unknown},p1{{2,0},0},extra{{2,2},1};
    Check(timing.Plan(1,1800,1000,both,none).raises==2&&timing.Plan(1,1900,1300,both,{{0,2},1}).raises==0&&
          timing.Plan(1,2051,1301,both,{{0,2},1}).raises==1,"physical P2 gets first alert and the shared NPC gate opens only after 300 ms");
    timing={};
    for(Id now:{1000,1300,1600,1900,2000})Check(!timing.Plan(1,now+750,now,p1,extra).calms,"stronger copy level must persist past one second");
    Check(timing.Plan(1,2751,2001,p1,extra).calms==2,"only P2's continuously stronger entry calms at 1001 ms");
    Check(!timing.Plan(2,3200,2450,p1,extra).calms&&!timing.Plan(2,3950,3200,p1,extra).calms,"changed owner or stale interval restarts continuous proof");
    Check(!timing.Plan(2,4050,3300,p1,{{2,Unknown},0}).calms&&!timing.Plan(2,4600,3900,p1,extra).calms,"unreadable player resets only that player's timer");
    Check(!timing.Plan(2,3900,3900,p1,extra).calms&&!timing.Plan(0,6000,5100,p1,extra).raises,"expired or retired host cannot write");
    Check(ea::Strength(0)<ea::Strength(1)&&ea::Strength(1)<ea::Strength(4)&&ea::Strength(4)<ea::Strength(3)&&ea::Strength(3)<ea::Strength(2),"native suspicion and alert priority");
    Check(!ea::Reconcile{}.Plan(1,1200,1000,{{1,0},Unknown},none).raises,"mild suspicion is left to the native game");
    Scene scene(73001,{{2,2},1});auto native=scene.Native();auto seen=native.Read(0);
    Check(seen.level==2&&scene.table.entries[0].level==2,"the physical guest has a distinct perception entry");
    Record replacement;replacement.level=2;scene.table.selected[0]=&replacement;
    Check(!native.Apply(0,seen,0,false)&&replacement.level==2,"a relocated entry cannot take a previous observation");
    scene.table.selected[0]=&scene.table.entries[0];scene.table.entries[0].level=3;
    Check(!native.Apply(0,seen,0,false)&&native.Apply(0,native.Read(0),0,false),"a changed native level wins until a new observation");
    Check(scene.table.entries[0].level==0&&scene.table.entries[1].level==2&&scene.table.entries[0].guard[2]==3&&scene.table.entries[0].tail==0xf19ab72u,"one player level changes and adjacent native state survives");
    scene.table.selected[0]=nullptr;Check(native.Read(0).level==0,"missing target record means unseen");
    const auto missing=native.Read(0);animation::readNativeRoot=nullptr;
    Check(native.Apply(0,missing,3,true)&&scene.unlocated==1&&native.Read(0).level==3,"without a target position use the same player's stock alert");
    Write(reinterpret_cast<std::uintptr_t>(scene.players[0].data())+0x94,std::uint32_t{990});
    Check(native.Read(0).level==Unknown&&!native.Apply(0,missing,2,true)&&native.Read(1).level==2,"unreadable generation never fabricates a clear for the other player");
    Check(ea::TargetPlayer(false,scene.seats[1].id,scene.seats)==0&&ea::TargetPlayer(false,scene.seats[0].id,scene.seats)==1&&
          ea::TargetPlayer(true,scene.seats[1].id,scene.seats)==1&&ea::TargetPlayer(false,77,scene.seats)==Unknown,"a third-party target and the two player seats stay distinct");
    using State=standalone::r20_awareness::State;
    State s{true,3000,1,1,1,p1};Check(!s.GuestExposed(true)&&s.GuestExposed(false),"seeing only the host preserves ordinary P2 stock stealth eligibility");
    s.sight=both;Check(s.GuestExposed(true),"confirmed guest detection drives the existing veto");
    for(auto level:std::array<std::uint8_t,5>{0,1,3,4,255}){s.sight.player[1]=level;Check(!s.GuestExposed(true),"unseen, uncertain or partially alerted guest preserves stock eligibility");}
    s.sight=both;s.engaged=false;Check(!s.GuestExposed(true),"unengaged host cannot suppress guest melee");
    auto f=std::make_unique<Pair>();
    auto publish=[&](Id now,const ea::Sight& sight){return f->p1.authority.ObserveHost(Pair::Link(true,now),Pair::HostScope,Pair::HostSlot,f->host,now,true,sight);};
    const auto rev=publish(Pair::H,p1);f->Read(Pair::G);f->Round(Pair::H,Pair::G);
    auto signedProof=f->Round(Pair::H+1,Pair::G+1);auto first=f->Read(Pair::G+1);
    Check(first&&first->sight==p1&&first->sightRevision==rev,"full typed proof after both bindings");
    Check(publish(Pair::H+180,p1)==rev&&publish(Pair::H+181,both)>rev,"unchanged host readbacks preserve their source revision");
    auto fresh=f->Round(Pair::H+182,Pair::G+182);f->Deliver(signedProof,false,Pair::G+183);
    Check(f->Read(Pair::G+183)->sight==both,"old signed source cannot replace new detection");
    publish(Pair::H+183,p1);
    const auto next=f->Send(true,Pair::H+183);Check(next.size()==136,"changed sample has a fresh source serial");
    auto bad=next;bad[93]=17;
    auto mac=f->signer.Mac(std::span<const std::uint8_t>(bad).first(bad.size()-32));std::copy(mac.begin(),mac.end(),bad.end()-32);
    f->Deliver(bad,false,Pair::G+184);
    Check(f->Read(Pair::G+184)->sight==both,"invalid signed level fails validation");
    f->Deliver(next,false,Pair::G+184);Check(f->Read(Pair::G+184)->sight==p1,"a valid sample with the same serial remains eligible after malformed data");
    ++f->guest.npc.generation;Check(!f->Read(Pair::G+185),"replaced recipient cannot retain prior actor's awareness");
    f->Deliver(fresh,false,Pair::G+186);Check(!f->Read(Pair::G+186),"previous two-sided proof cannot attach to the new body");
    std::cout<<"PASS r50 per-player native awareness, fresh bindings, site isolation and stock guest stealth\n";
}
struct Sample {unsigned line,id;ea::Sight owner,copy;};
constexpr ea::Sight Both{{2,2},0},Clear{{0,0},Unknown},OnlyHost{{2,0},0};
constexpr std::array<Sample,11> Jackson{{
    {52338,31316,Clear,Clear},{52725,31316,{{0,0},0},Both},{53167,31316,OnlyHost,Both},
    {53490,31316,{{2,2},1},Both},{53914,31338,Both,Both},{54372,31386,Both,Both},
    {56011,58853,Clear,Clear},{56335,58853,OnlyHost,OnlyHost},{56670,58853,Both,{{2,Unknown},Unknown}},
    {57181,58853,Both,Both},{57691,58853,Both,Both}
}};
constexpr std::array<Sample,8> Alerts{{
    {52665,31408,OnlyHost,Clear},{52680,31316,OnlyHost,Clear},{52681,31338,OnlyHost,Clear},{52682,31364,OnlyHost,Clear},
    {52683,31386,OnlyHost,Clear},{52684,31442,OnlyHost,Clear},{53307,31338,OnlyHost,Clear},{53308,31386,OnlyHost,Clear}
}};
inline Pair::Packet Receive(net::Udp& udp,const net::Address& peer){
    const auto start=GetTickCount64();std::array<std::uint8_t,1024> data{};sockaddr_in from{};
    do{
        const auto count=udp.Receive(from,data);
        if(count>0&&peer.Same(from))return {data.begin(),data.begin()+count};
        Sleep(1);
    }while(GetTickCount64()-start<4500);
    throw std::runtime_error("Timed out waiting for paired awareness fixture");
}
inline void Print(const ea::Sight& s){std::cout<<'['<<unsigned(s.player[0])<<','<<unsigned(s.player[1])<<','<<unsigned(s.target)<<']';}
inline void Endpoint(bool guest,unsigned port,std::string_view mode){
    Check(mode=="jackson"||mode=="alerts","known awareness profile");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"open the two-process player awareness fixture");
    net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));RootScope roots;
    const std::span<const Sample> cases=mode=="jackson"?std::span<const Sample>(Jackson):std::span<const Sample>(Alerts);
    std::cout<<'[';
    for(unsigned i=0;i<cases.size();++i){
        auto f=std::make_unique<Pair>();const auto& item=cases[i];
        auto& b=guest?f->guest:f->host;
        b.target.spawner=90100+i;b.target.hostId=item.id;b.target.guestId=900000+item.id;b.npc.id=guest?b.target.guestId:b.target.hostId;
        const auto wall=guest?Pair::G:Pair::H;
        const bool engaged=item.owner.target<2&&(item.owner.player[0]==2||item.owner.player[1]==2);
        ea::Sight copy=item.copy;copy.target=Unknown; // The trace identifies the host's selected target only.
        Scene scene(b.npc.id,copy);ea::Reconcile mirror;ea::MirrorResult first{},last{};
        unsigned raised{},calmed{};Id source{};
        // Every sample proves its own binding. Extend only the modeled continuous over-alerts.
        const bool delayed=mode=="jackson"&&(item.line==52725||item.line==53167);
        const unsigned rounds=delayed?9:2;
        for(unsigned n=0;n<rounds;++n){
            const Id now=wall+190*n;
            if(!guest){
                source=f->p1.authority.ObserveHost(Pair::Link(true,now),Pair::HostScope,Pair::HostSlot,b,now,engaged,item.owner);
                const auto query=Receive(udp,peer);Check(query.size()==106,"native binding request");
                f->Deliver(query,true,now);const auto answer=f->Send(true,now);
                Check(answer.size()==136&&udp.Send(peer,answer),"fresh scoped awareness reply");
            }else{
                f->Read(now);const auto query=f->Send(false,now);
                Check(query.size()==106&&udp.Send(peer,query),"request current owner perception");
                const auto answer=Receive(udp,peer);f->Deliver(answer,false,now);auto proof=f->Read(now);
                if(!n){Check(!proof||!proof->sightRevision,"unbound answer cannot modify guest perception");continue;}
                Check(proof&&proof->sight==item.owner&&proof->sightRevision&&proof->origin,"same named actor and both native bindings");
                source=proof->sightRevision;
                last=ea::Mirror(scene.Native(),mirror,proof->origin,proof->expiresAt,now,proof->sight,Unknown,[&]{return f->p2.authority.Revision(Pair::GuestSlot)==proof->revision;});
                if(n==1)first=last;
                if(delayed&&n<=6)Check(!last.sent.calms,"first five 190 ms intervals cannot clear a native alert early");
                raised|=last.sent.raises;calmed|=last.sent.calms;
            }
        }
        if(i)std::cout<<',';
        std::cout<<"{\"line\":"<<item.line<<",\"hostId\":"<<item.id<<",\"guestId\":"<<b.target.guestId<<",\"revision\":"<<source<<",\"owner\":";Print(item.owner);
        if(guest){
            std::cout<<",\"before\":";Print(first.before);std::cout<<",\"after\":";Print(last.after);
            std::cout<<",\"raisedMask\":"<<raised<<",\"calmedMask\":"<<calmed<<",\"spatialCalls\":"<<scene.located<<",\"localSeatMask\":"<<scene.seatMask;
        }
        std::cout<<'}';
    }
    std::cout<<"]\n";
}
}
