#pragma once
#include "../src/stun_finder_trace.hpp"

namespace stun_finder_tests {
inline void Run(){
    namespace state=standalone::r20_awareness;
    namespace trace=standalone::stun_finder;
    using Pair=r15_awareness_fixture::EngagementPair;
    std::array<state::Authority::StunnedCopy,state::Capacity> copies{};
    for(auto recipe:{8646814886783720135ULL,301ULL}){
        auto pair=std::make_unique<Pair>();
        pair->guest.target.spawner=pair->host.target.spawner=recipe;
        const auto guest=Pair::Link(false,Pair::G+1);
        pair->p1.authority.ObserveHost(Pair::Link(true,Pair::H),Pair::HostScope,Pair::HostSlot,
            pair->host,Pair::H,false,{},0,state::Stun::Active);
        pair->Read(Pair::G);pair->Round(Pair::H,Pair::G);pair->Round(Pair::H+1,Pair::G+1);
        auto& auth=pair->p2.authority;
        Check(auth.TryStunnedCopies(guest,Pair::GuestScope,Pair::G+1,copies)==1u&&
              copies[0].binding==pair->guest&&copies[0].revision==auth.Revision(Pair::GuestSlot),
              "fresh signed life enters unbound press observation");
        auto other=guest;++other.encounter;
        Check(!auth.TryStunnedCopies(other,Pair::GuestScope,Pair::G+1,copies),"other encounter excluded");
        const auto expiry=copies[0].until;
        Check(auth.TryStunnedCopies(Pair::Link(false,expiry),Pair::GuestScope,expiry,copies)==0u,"expired stun excluded");
        pair->p1.authority.UpdateHostStun(Pair::Link(true,Pair::H+8),Pair::HostScope,Pair::HostSlot,pair->host,Pair::H+8,state::Stun::Clear);
        pair->Deliver(pair->Send(true,Pair::H+8),false,Pair::G+8);
        Check(auth.TryStunnedCopies(guest,Pair::GuestScope,Pair::G+8,copies)==0u,"cleared occurrence excluded");
    }
    native_join::Body player{},target{};player.v[7]=1.f;target.v[2]=2.f;
    Check(trace::RootFacing(player,target)==1.f,"press-time forward direction");
    target.v[2]=-2.f;Check(trace::RootFacing(player,target)==-1.f,"press-time target behind player");
    target.v[2]=0.f;Check(!trace::RootFacing(player,target),"coincident roots have no direction");
    trace::Pass p{123};
    p.facing={{},2.0f,1.0f,true};
    std::ostringstream out;trace::WritePass(out,p);
    Check(out.str().find("\"rejected\":1")!=std::string::npos&&
          out.str().find("\"finderRangeMeters\":null")!=std::string::npos,"direction rejection preserves unvisited range");
    p.range={{},1.2f,1.2f,true};p.nativeWindow=0;p.stockFact=1;std::ostringstream r;
    trace::WritePass(r,p);
    Check(r.str().find("\"rejected\":0")!=std::string::npos&&r.str().find("\"finderNativeStunAndTiming\":0")!=std::string::npos,
          "range equality passes with independently observed native and fact inputs");
    standalone::clicker_strike_choice::Journal journal;
    journal.Target({7,123,400,4,71,3,0,true,p});
    journal.Press({},7,123,401,4,false);
    Check(journal.Json().find("\"finderNativeStunAndTiming\":0")!=std::string::npos,
          "a selected candidate exports its finder operands without an unbound snapshot");
    std::puts("PASS r407 unbound stun presses retain fresh lives and stock finder predicates");
}
}
