// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/player_traversal_file.hpp"
#include "tw_root_owner.hpp"
#include "tw_root_hardware.hpp"
#include <fstream>
#include <memory>

namespace player_traversal_encounter_tests {
namespace tr=standalone::player_traversal;
namespace root=standalone::tw_player_root_owner;
namespace commit=standalone::tw_player_root_commit;
namespace state=standalone::tw_state;
namespace paired=standalone::tw_player_paired;
namespace r97_players=standalone::r97_players;
namespace math=standalone::player_math;
namespace mem=native_join::native;
using tw_root_commit_tests::Address;
using tw_root_commit_tests::Put;
using tw_root_commit_tests::Require;
using Body=native_join::Body;

inline Body Pose(float y){return {{2.f,y,7.f,1.f,0,0,0,1.f}};}
inline math::Matrix Skin(const Body& body){
    return math::MatrixFromAffine({tw_root_hardware_tests::ToPose(body),{1.f,0.f,0.f,1.f,0.f,1.f}});
}
inline float PhysicalDraw(float y){
    math::Pose read{};Require(math::RigidRoot(Skin(Pose(y)),read),"physical traversal rig");return read.position[1];
}
inline void* __fastcall StockCache(void* to,const void* from){return std::memcpy(to,from,sizeof(commit::Frame));}

class CopyFixture {
    alignas(16) std::array<std::byte,0x500> caches_{};
    const std::uintptr_t savedBase_=mem::game;
    const bool allowed_=native_join::shared.actorAllowed.exchange(true);
    tw_root_owner_tests::Player local_,partner_;
    tw_player_paired_tests::Fixture rows_;
    state::Channel channel_;
    const native_join::Place place_{123,456,1};
    static constexpr tr::Id Ticket=89,Look=811;
    tr::Id session_{};
    std::uintptr_t actor_{};
public:
    CopyFixture(){
        mem::game=Address(caches_)-commit::Cache;local_.Bind(0,82,912);partner_.Bind(1,91,Look);
        actor_=Address(partner_.object);Put(actor_+0xc0,tr::Id{51});
        const auto ctrl=Address(rows_.controller),act=Address(rows_.action),self=Address(rows_.self);
        Put(ctrl,mem::game+paired::ControllerTable);Put(ctrl+0x118,actor_);
        Put(ctrl+0x130,Address(rows_.actionHandle));Put(ctrl+0x138,43u);
        Put(act+0x10e8,self);Put(self,mem::game+paired::NetCharacterRow);
        Put(self+0xd0,partner_.handle.slot);Put(self+0xd8,partner_.handle.generation);
        Put(Address(rows_.other),mem::game+paired::CharacterRow);
        commit::Frame initial{};initial.parent.pose.v[7]=1.f;initial.local=Pose(4.f);Put(actor_+0x100,initial);
        session_=root::Session(Ticket);channel_.Bind(Ticket,place_,Look);channel_.traversalPeer=true;
    }
    ~CopyFixture(){
        root::Release();root::Session(0);channel_.Disconnect();native_join::shared.actorAllowed=allowed_;mem::game=savedBase_;
    }
    void Controller(bool enabled){Put(actor_+0x3108,enabled?Address(rows_.controller):std::uintptr_t{});}
    void Gates(){
        Controller(true);tr::Gate why{};
        Require(root::Access(actor_,GetTickCount64(),false,&why).mode==root::RootMode::Blocked&&why==tr::Gate::Unverified,
                "solo NetCharacter physical row uses legacy Unverified");
        std::atomic<tr::Id> epoch{3};const auto now=GetTickCount64();
        tr::Witness w{{tr::Action::Vault,true},actor_,now,3,&epoch};
        auto gate=[&](tr::Gate expected){
            const auto v=root::Access(actor_,now,false,&why,w);
            Require(v.mode==root::RootMode::Blocked&&why==expected,"traversal must retain a named protected gate");
        };
        for(auto a:{tr::Action::Vault,tr::Action::Clamber,tr::Action::Climb,tr::Action::Drop,tr::Action::Fall,tr::Action::FallingGrab}){
            w.signal.action=a;Require(root::Access(actor_,now,false,&why,w).mode==root::RootMode::Traversal,"solo signed stock traversal");
        }
        w.signal.solo=false;gate(tr::Gate::SignedHold);w.signal.solo=true;
        namespace by=standalone::bystander;
        const auto prior=by::scopeLive;by::scopeLive=[](tr::Id scope){return scope==5;};
        const auto tail=by::tailBinding.exchange(std::make_shared<const by::TailBinding>(
            by::TailBinding{5,77,51,actor_,partner_.handle}));const auto until=by::tailThrough.exchange(now+1000);
        gate(tr::Gate::SignedHold);by::tailBinding=tail;by::tailThrough=until;by::scopeLive=prior;
        const auto dodge=r97_players::dodgeBody.exchange(actor_),end=r97_players::dodgeUntil.exchange(now+100);
        gate(tr::Gate::Held);r97_players::dodgeBody=dodge;r97_players::dodgeUntil=end;
        const auto row=Address(rows_.action)+0x10f0;
        Put(row,Address(rows_.other));gate(tr::Gate::Paired);
        Put(Address(rows_.self),mem::game+paired::PlayerRow);gate(tr::Gate::Paired);
        Put(Address(rows_.self),mem::game+paired::NetCharacterRow);Put(row,std::uintptr_t{});
        Put(actor_+0x108,tr::Id{1});gate(tr::Gate::Parent);Put(actor_+0x108,tr::Id{});
        Put(Address(rows_.self),std::uintptr_t{1});gate(tr::Gate::Unverified);
        Put(Address(rows_.self),mem::game+paired::NetCharacterRow);
        ++epoch;gate(tr::Gate::Stale);--epoch;w.received=now-251;gate(tr::Gate::Stale);
        Controller(false);Require(root::Access(actor_,now).mode==root::RootMode::Ordinary,"a bare vault has no implicit hold");
    }
    struct Draw {tr::Values evidence;float after{},rig{};};
    Draw Step(unsigned frame,float signedY,bool floor,tr::Action action){
        const auto now=GetTickCount64();Controller(floor);
        const join_flow::Bytes32 key{30};state::Frame owner{};
        owner.owner={place_,Look,3};owner.seq=frame;owner.ownerAlive=true;owner.lifeStartSeq=1;
        owner.locator={{2.f,signedY,7.f},{0,0,0,1}};
        state::Header header{state::Kind::State,owner.owner,frame,1000000+frame*20000ULL};
        if(tr::Traversing(action))header.traversal={action,true};
        const auto packet=state::Wrap(header,false,key,state::Encode(owner));state::Header decoded{};join_flow::Span payload;
        Require(state::Open(packet,true,key,decoded,payload)&&channel_.Receive(decoded,payload,Ticket,now,double(frame)*20),"accept signed traversal state");
        state::Remote remote;
        Require(channel_.PumpWith(Ticket,place_,Look,[](auto,auto,auto){},[](double t){return t;},&remote),"pump signed owner pose");
        tr::Witness w{remote.traversal,actor_,remote.received,remote.traversalEpoch,&channel_.traversalEpoch};
        tr::Gate reason=tr::Gate::Unverified;
        const auto legacy=root::Access(actor_,now,true,&reason);
        const auto legacyGate=legacy.mode==root::RootMode::Ordinary?tr::Gate::Ordinary:reason;
        tr::Gate effective=legacyGate;
        const auto access=root::WithTraversal(actor_,now,legacy,legacyGate,w,&effective);
        root::Release();
        commit::Frame body{};Require(mem::Read(actor_+0x100,body),"copy before setter");
        const auto desired=Pose(remote.ownerLocator.position[1]);
        const bool placed=access.mode!=root::RootMode::Blocked;
        root::Health life{};
        if(placed){body.local=desired;Put(actor_+0x100,body);}
        const bool admitted=placed&&root::HasLife(actor_,life)&&root::Publish(Ticket,session_,frame,now,now,Look,actor_,
            local_.handle,partner_.handle,life,desired,access,frame,frame);
        // Run the actual protected stock-cache path against the same floor write in both modes.
        const float proposed=floor?4.f:desired.v[1];
        body.local=Pose(proposed);Put(actor_+0x100,body);
        auto* cache=caches_.data()+sizeof(commit::Frame);
        commit::Dispatch(mem::game,&root::Select,&StockCache,cache,reinterpret_cast<void*>(actor_+0x100));
        Require(mem::Read(actor_+0x100,body),"copy after stock ground write");
        const auto origin=Pose(0.f);tw_root_hardware_tests::RigConsumer mesh(origin,Skin(origin));mesh(actor_,cache);
        tr::Values v{legacyGate,true,placed,desired.v[1],placed?desired.v[1]:tr::Missing};
        v.admitted=admitted;v.traversal=action;v.policyGate=effective;v.ownerPolicy=bool(access.traversal.signal);
        if(placed)Require(admitted,"native cache admitted signed XYZ");
        return {v,body.local.v[1],mesh.readback.v[1]};
    }
};

struct SeatFile {
    std::filesystem::path folder;
    bool host;
    DWORD pid;
    tr::Id birth;
    tr::File file;
    tr::Journal journal;
    tr::Subject self{},copy{};
    SeatFile(const std::filesystem::path& run,bool isHost):folder(run/(isHost?"LAN":"PC1")),host(isHost),
        pid(GetCurrentProcessId()+unsigned(!isHost)){
        FILETIME b{},e{},k{},u{};Require(GetProcessTimes(GetCurrentProcess(),&b,&e,&k,&u)!=0,"fixture process identity");
        birth=(tr::Id(b.dwHighDateTime)<<32)|b.dwLowDateTime;
        std::filesystem::create_directories(folder);journal.Session(17,29);
        const tr::Subject joel{{17,29,123,456,811,1,3},4,91,host},ellie{{17,29,123,456,912,1,5},7,82,!host};
        self=host?joel:ellie;copy=host?ellie:joel;
    }
    void Flush(){
        journal.Drain([&](tr::Id n,const auto& s){return file.Append(folder,pid,birth,n,s);});
        Require(journal.WriteErrors()==0,"process traversal journal append");
    }
    void End(unsigned frames){
        journal.FinishPending();Flush();const auto s=journal.Read(false);
        Require(s.frames[0]==frames&&s.frames[1]==frames&&!s.lost&&!s.missed&&!s.missedEntries,"retained every independent draw");
        const auto role=host?"host":"guest";std::ofstream out(folder/"NoReturnStandalone.movement.json");
        out<<"{\"processId\":"<<pid<<",\"processCreationFiletime\":"<<birth<<",\"role\":\""<<role
           <<"\",\"playerMovementTrace\":{\"role\":\""<<role<<"\",\"hostBoot\":\"17\",\"guestBoot\":\"29\"},\"playerTraversal\":";
        tr::Write(out,s,false);out<<'}';Require(out.good(),"traversal fixture movement summary");
    }
    void Physical(unsigned n,tr::Id us,float y,tr::Action state,tr::Action event){
        journal.Open(self,{n,us,n},{tr::Gate::Owner,true,false,y},state);
        if(event!=tr::Action::Other){journal.NativeEntry(self.lease,self.generation,us);journal.StockEvent(self.lease,self.generation,us,event);}
        journal.Post(journal.Attachment(0,self.lease),us+1000,y,PhysicalDraw(y));
    }
};
inline void ModeSeat(const std::filesystem::path& dir,bool host,tr::Mode mode){
    tr::mode=mode;SeatFile seat(dir,host);CopyFixture physicalCopy;
    if(mode==tr::Mode::Owner)physicalCopy.Gates();
    tr::Journal sender;sender.Session(17,29);auto remotePhysical=seat.copy;remotePhysical.physical=true;
    for(unsigned n=1;n<=230;++n){
        const auto us=(host?1000000ULL:2500000ULL)+n*20000ULL;
        seat.journal.Frame(n);
        const auto ramp=n<30?0.f:n<50?(n-30)*.045f:.9f;
        const auto sampled=n>=30&&n<=50?tr::Action::Jump:tr::Action::Other;
        const auto ownerKind=host?tr::Action::Vault:tr::Action::Clamber,copyKind=host?tr::Action::Clamber:tr::Action::Vault;
        seat.Physical(n,us,(host?4.f:9.f)+ramp,sampled,n==31?ownerKind:tr::Action::Other);
        const float stream=(host?9.f:4.f)+ramp;const bool floor=!host&&n>=42&&n<=80;
        sender.Frame(n);sender.Open(remotePhysical,{n,us,n},{tr::Gate::Owner,true,false,stream},sampled);
        if(n==31){
            sender.NativeEntry(remotePhysical.lease,remotePhysical.generation,us);
            sender.StockEvent(remotePhysical.lease,remotePhysical.generation,us,copyKind);
        }
        sender.Post(sender.Attachment(0,remotePhysical.lease),us+1000,stream,PhysicalDraw(stream));
        const auto signedAction=sender.OwnerAction(remotePhysical.lease,remotePhysical.generation,us,sampled);
        auto draw=physicalCopy.Step(n,stream,floor,signedAction);
        seat.journal.Open(seat.copy,{n,us,n},draw.evidence);
        const auto token=seat.journal.Attachment(1,seat.copy.lease);
        if(floor)seat.journal.GroundWrite(token,us+500,{stream,4.f,draw.after});
        seat.journal.Post(token,us+1000,draw.after,draw.rig);
        if(n%40==0)seat.Flush();
    }
    seat.End(230);
}
inline constexpr unsigned LongFrames=75600;
struct Travel {float y;tr::Action state,event;};
inline Travel Route(bool joel,unsigned frame){
    const unsigned start=joel?180:430;
    const auto elapsed=frame>=start?frame-start:6000;
    const auto phase=elapsed%6000;
    const bool crossing=frame>=start&&phase<130;
    const float elevation=crossing?(phase<65?phase:130-phase)*.012f:0.f;
    const auto event=(elapsed/6000)%2==unsigned(joel)?tr::Action::Clamber:tr::Action::Vault;
    return {(joel?4.f:9.f)+float(frame%173)*.0001f+elevation,
        crossing?tr::Action::Jump:tr::Action::Other,crossing&&phase==0?event:tr::Action::Other};
}
inline void LongSeat(const std::filesystem::path& dir,bool host){
    SeatFile seat(dir,host);
    for(unsigned n=1;n<=LongFrames;++n){
        const auto us=(host?1000000ULL:2500000ULL)+n*8333ULL;
        const auto self=Route(host,n),copy=Route(!host,n);seat.journal.Frame(n);
        seat.Physical(n,us,self.y,self.state,self.event);
        seat.journal.Open(seat.copy,{n,us,n},{tr::Gate::Ordinary,true,true,copy.y,copy.y});
        seat.journal.SetResult(n,true,true,copy.y);
        seat.journal.Post(seat.journal.Attachment(1,seat.copy.lease),us+1000,copy.y,PhysicalDraw(copy.y));
        if(n%120==0)seat.Flush();
    }
    seat.End(LongFrames);Require(seat.journal.Batches()>600,"whole encounter persisted incrementally");
}
inline void TransferControls(){
    tr::Journal tape;tr::Subject sub{{17,29,123,456,811,1,3},4,91,true};
    auto emit=[&](unsigned n){
        tape.Frame(n);tape.Open(sub,{n,n*20000ULL,n},{tr::Gate::Owner,true,false,float(n)});
        tape.Post(tape.Attachment(0,sub.lease),n*20000ULL+1000,float(n),float(n));
    };
    tape.Session(17,29);emit(1);tape.FinishPending();
    tape.Drain([](tr::Id n,const auto& s){Require(n==1&&s.frames[0]==1,"first uncommitted write");return false;});
    emit(2);sub.scope.hostBoot=19;tape.Session(19,29);emit(3);tape.FinishPending();
    std::vector<tr::Id> rooms;
    auto write=[&](tr::Id n,const auto& s){
        Require(n==rooms.size()+1&&s.spans[0].size()==1&&s.spans[0][0].first.frame==n,"retry and reconnect preserve ordering");
        rooms.push_back(s.host);return true;
    };
    tape.Drain(write);tape.Drain(write);
    Require(rooms==std::vector<tr::Id>{17,17,19}&&tape.WriteErrors()==1,"failed append retried once across boot rollover");
    for(unsigned n=4;n<=65542;++n)emit(n);
    tape.FinishPending();Require(tape.Read(false).lost==3,"undrained queue counts every displaced draw");
}
inline void WireControls(){
    const join_flow::Bytes32 key{42};const native_join::Place place{123,456,1};state::PingClock peer;
    peer.Reset();state::Header hello{state::Kind::TraversalHello};hello.seq=1;
    auto wire=state::Wrap(hello,false,key,{});state::Header msg{};join_flow::Span data;
    Require(state::Open(wire,true,key,msg,data),"signed traversal capability");peer.ObserveHeader(msg);
    Require(state::frames.traversalPeer.load(),"paired capability enabled");
    wire.back()^=1;Require(!state::Open(wire,true,key,msg,data),"edited capability refused");
    peer.Reset();Require(!state::frames.traversalPeer.load(),"disconnect clears traversal capability");
    state::Channel channel;channel.Bind(7,place,811);
    state::Frame sender{};sender.owner={place,811,3};sender.ownerAlive=true;sender.lifeStartSeq=1;sender.locator={{2,7,3},{0,0,0,1}};
    auto send=[&](unsigned seq,tr::Signal signal,bool cached){
        state::Header h{state::Kind::State,sender.owner,seq,seq*20000ULL};h.cachedLocator=cached;h.traversal=signal;
        auto packet=state::Wrap(h,false,key,state::Encode(sender));state::Header checked{};join_flow::Span bytes;
        Require(state::Open(packet,true,key,checked,bytes)&&channel.Receive(checked,bytes,7,GetTickCount64(),double(seq)*20),"receive signed traversal");
    };
    auto pump=[&]{
        state::Remote remote;Require(channel.PumpWith(7,place,811,[](auto,auto,auto){},[](double t){return t;},&remote),"pump traversal control");return remote;
    };
    send(1,{tr::Action::Vault,true},false);Require(!pump().traversal,"unnegotiated marker cannot grant a root");
    channel.traversalPeer=true;send(2,{tr::Action::Vault,true},false);auto a=pump();
    Require(a.traversal&&a.traversalEpoch==channel.traversalEpoch.load(),"negotiated traversal is current");
    send(3,{},false);Require(a.traversalEpoch!=channel.traversalEpoch.load(),"queued signed withdrawal fences the cache before pump");
    send(4,{tr::Action::Clamber,true},true);Require(!pump().traversal,"cached locator cannot start a traversal");
    sender.ownerAlive=false;sender.lifeStartSeq=5;send(5,{tr::Action::Climb,true},false);
    Require(!pump().traversal,"dead owner cannot grant traversal");
    tr::Signal invalid;Require(!tr::Signal::Parse(32,invalid)&&!tr::Signal::Parse(62,invalid)&&
        !tr::Signal::Parse(128,invalid),"unknown wire flags refused");
    channel.Disconnect();
}
inline void Generate(const std::filesystem::path& path){
    TransferControls();WireControls();
    Require(tr::ParseMode(L"")==tr::Mode::Legacy&&tr::ParseMode(L"invalid")==tr::Mode::Legacy&&
        tr::ParseMode(L"legacy")==tr::Mode::Legacy&&tr::ParseMode(L"owner")==tr::Mode::Owner,"opt-in traversal option");
    for(bool host:{true,false}){
        ModeSeat(path/"legacy",host,tr::Mode::Legacy);
        ModeSeat(path/"owner",host,tr::Mode::Owner);
        tr::mode=tr::Mode::Legacy;LongSeat(path/"whole-encounter",host);
    }
    std::cout<<"PASS r333 traversal owner uses signed solo XYZ through the native cache and preserves protected root gates\n";
}
}
