#pragma once
#include "../src/enemy_stun.hpp"

namespace enemy_stun_tests {
namespace stun=standalone::enemy_stun;
using Stun=stun::Stun;
using Id=stun::Id;
using Pair=r15_awareness_fixture::EngagementPair;
struct Game {
    Id actor{},nativeStun{};
    bool remote{},exists{},boxed{},boxedValue{},denyWrite{},dictionary{true},fault{};
    unsigned hostReads{},sets{};
    bool Faulted()const{return fault;}
    Id Call(const stun::Pin& pin,Id count,const Id* args){
        if(pin.rva==stun::HostStunned.rva){
            Check(count==1&&args[0]==actor,"host predicate uses the live local enemy");++hostReads;return nativeStun;
        }
        if(pin.rva==stun::Dictionary.rva){Check(count==1&&args[0]==actor,"dictionary belongs to the same actor");return dictionary?444:0;}
        if(pin.rva==stun::Exists.rva){Check(count==2&&args[0]==actor&&args[1]==stun::RemoteFact,"remote fact identity");return exists;}
        if(pin.rva==stun::Lookup.rva){Check(count==3&&args[0]==444&&args[1]==stun::RemoteFact&&!args[2],"stock boolean lookup");return remote;}
        if(pin.rva==stun::Box.rva){Check(count==2&&args[0]==1&&args[1]<=1,"stock type-1 boolean");boxed=true;boxedValue=args[1]!=0;return 555;}
        Check(pin.rva==stun::Set.rva&&count==3&&args[0]==actor&&args[1]==stun::RemoteFact&&args[2]==555&&boxed,"only the actor's remote stun can change");
        boxed=false;++sets;if(!denyWrite){remote=boxedValue;exists=true;}return 0;
    }
};
inline void Units(){
    r50_awareness_tests::Scene scene(32017,r50_awareness_tests::Clear);
    auto actor=scene.npc;Game game{actor.id};stun::Facts facts{game};stun::GuestFacts mirror;
    auto f=std::make_unique<Pair>();f->host.target.hostId=31408;f->guest.target.hostId=31408;f->host.npc.id=31408;
    const auto subject=stun::SubjectOf(f->guest.target,Pair::Link(false,Pair::G));
    std::vector<std::string_view> notes;
    auto note=[&](const auto&,const char* event){notes.push_back(event);};
    auto publish=[&](Id now,Stun value){f->p1.authority.ObserveHost(Pair::Link(true,now),Pair::HostScope,Pair::HostSlot,f->host,now,false,{},0,value);};
    publish(Pair::H,Stun::Active);f->Read(Pair::G);
    f->Round(Pair::H,Pair::G);const auto first=f->Read(Pair::G);
    Check(first&&first->stun==Stun::Unknown,"bind alone carries no native fact");
    auto active=f->Round(Pair::H+1,Pair::G+1);
    auto state=f->Read(Pair::G+1);Check(state&&state->stun==Stun::Active,"a zero-HP-event stun needs no wound or sight");
    auto apply=[&](Id now){
        state=f->Read(now);
        mirror.Follow(0,1,subject,actor,state?&*state:nullptr,now,facts,[&]{return bool(state);},note);
    };
    apply(Pair::G+1);apply(Pair::G+2);
    Check(game.remote&&game.sets==1,"duplicate proof has one write and a native readback");
    f->p1.authority.UpdateHostStun(Pair::Link(true,Pair::H+8),Pair::HostScope,Pair::HostSlot,f->host,Pair::H+8,Stun::Clear);
    auto clear=f->Send(true,Pair::H+8);f->Deliver(clear,false,Pair::G+8);
    f->Deliver(active,false,Pair::G+9);apply(Pair::G+9);
    Check(state&&state->stun==Stun::Clear&&!game.remote&&game.sets==2,"a delayed onset cannot override a newer release");
    auto mark=[&](Id expiry){
        standalone::r20_awareness::State sample{};sample.origin=1;sample.expiresAt=expiry;sample.stun=Stun::Active;
        mirror.Follow(0,1,subject,actor,&sample,10,facts,[]{return true;},note);
    };
    game.remote=true;mark(90);mirror.Sweep(1,91,true,facts,note);
    Check(game.remote&&game.sets==2,"a positive fact supplied independently is never claimed or cleared");
    game.remote=false;game.denyWrite=true;mark(90);game.denyWrite=false;mark(90);
    Check(game.remote&&game.sets==4,"an unconfirmed setter retries on the next fresh read");
    game.dictionary=false;mirror.Sweep(1,91,true,facts,note);game.dictionary=true;mirror.Sweep(1,92,true,facts,note);
    Check(!game.remote&&game.sets==5,"a delayed cleanup survives a temporarily unavailable dictionary");
    mark(200);mirror.Sweep(2,12,false,facts,note);
    Check(!game.remote&&game.sets==7,"room change or disconnect releases only the copied fact");
    mark(200);r50_awareness_tests::Write(scene.binding.actor+0x94,actor.handle.generation+1);
    mirror.Sweep(2,201,false,facts,note);Check(game.remote&&game.sets==8,"a recycled actor cannot receive the old actor's clear");
    Check(std::count(notes.begin(),notes.end(),"guest-clear-readback")==1&&
          std::count(notes.begin(),notes.end(),"guest-cleanup-readback")==2,"a local cleanup is reported separately from an explicit host release");
    // Old request and response packets have exactly the same length, with an ordinary ticket and untagged age.
    auto legacy=std::make_unique<Pair>();legacy->Observe(Pair::H,true);
    legacy->Read(Pair::G);auto req=legacy->Send(false,Pair::G);
    auto sign=[&](auto& packet){const auto hash=legacy->signer.Mac(std::span<const std::uint8_t>(packet).first(packet.size()-32));
        std::copy(hash.begin(),hash.end(),packet.end()-32);};
    req[65]&=0x7f;sign(req);legacy->Deliver(req,true,Pair::H);auto bind=legacy->Send(true,Pair::H);
    Check(bind.size()==136,"legacy guest request is understood");
    std::copy_n(bind.begin()+66,8,req.begin()+66);++req[58];sign(req);
    legacy->p1.authority.ObserveHost(Pair::Link(true,Pair::H+1),Pair::HostScope,Pair::HostSlot,legacy->host,Pair::H+1,true,{},0,Stun::Active);
    legacy->Deliver(req,true,Pair::H+1);auto legacyAnswer=legacy->Send(true,Pair::H+1);
    Check(legacyAnswer.size()==136&&!(legacyAnswer[83]&0xc0),"old guest receives the original response encoding");
    auto unknown=clear;unknown[83]&=0x3f;unknown[74]+=8;sign(unknown);f->Deliver(unknown,false,Pair::G+12);
    Check(f->Read(Pair::G+12)->stun==Stun::Unknown,"old host response leaves the new guest's remote fact unobserved");
    std::cout<<"PASS r75 stun ownership, stock boolean readback, replacement, retries, expiry and legacy peers\n";
}
inline void Endpoint(bool guest,unsigned port){
    namespace net=encounter_join;
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"open enemy stun fixture");
    net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Pair>();auto& binding=guest?f->guest:f->host;
    binding.target.hostId=31408;binding.target.guestId=931408;binding.npc.id=guest?931408:31408;
    r50_awareness_tests::Scene scene(binding.npc.id,r50_awareness_tests::Clear);
    Game game{binding.npc.id};stun::Facts facts{game};stun::GuestFacts mirror;
    const std::array<Stun,4> hostState{Stun::Clear,Stun::Active,Stun::Active,Stun::Clear};
    std::array<unsigned,4> observations{};
    for(unsigned n=0;n<hostState.size();++n){
        const auto now=(guest?Pair::G:Pair::H)+n*190;
        if(!guest){
            game.nativeStun=hostState[n]==Stun::Active;
            const auto value=stun::ReadHost(game,scene.npc.id);Check(value==hostState[n],"host native read");
            f->p1.authority.ObserveHost(Pair::Link(true,now),Pair::HostScope,Pair::HostSlot,binding,now,false,{},0,value);
            f->Deliver(r50_awareness_tests::Receive(udp,peer),true,now);
            auto reply=f->Send(true,now);Check(reply.size()==136&&udp.Send(peer,reply),"host stun snapshot");
            observations[n]=unsigned(game.nativeStun);
        }else{
            f->Read(now);auto query=f->Send(false,now);Check(query.size()==106&&udp.Send(peer,query),"guest stun request");
            auto reply=r50_awareness_tests::Receive(udp,peer);f->Deliver(reply,false,now);f->Deliver(reply,false,now);
            auto state=f->Read(now);
            mirror.Follow(0,Pair::GuestScope,stun::SubjectOf(binding.target,Pair::Link(false,now)),scene.npc,state?&*state:nullptr,now,facts,
                [&]{return state&&f->p2.authority.Revision(Pair::GuestSlot)==state->revision;},[](const auto&,const char*){});
            observations[n]=unsigned(game.remote);
        }
    }
    Check(observations==std::array<unsigned,4>{0,1,1,0}&&game.sets==(guest?2u:0u),"Jackson remote on, readback, duplicate, clear");
    std::cout<<"{\"hostId\":31408,\"readbacks\":[0,1,1,0],\"hostReads\":"<<game.hostReads<<",\"writes\":"<<game.sets<<"}\n";
}
}
