#pragma once
#include "../src/clicker_reaction_wire.hpp"

namespace r231_tests {
using namespace standalone;
using namespace clicker_reaction;

inline StunRead Reading(unsigned index,float phase){
    StunRead r;for(auto& p:r.phases)p=0.f;
    if(index<r.phases.size())r.phases[index]=phase;
    return r;
}
inline void SearchControls(){
    const auto seconds=[](Id){return 2.f;};
    const auto run=[&](StunRead first,StunRead second,Id next=132u){
        StunSearch s;s.state=StunSearch::State::Searching;
        s.Observe(100,116,10,first,seconds);
        return s.Observe(100,next,11,second,seconds);
    };
    for(unsigned i=0;i<stunClips.size();++i){
        Check(run(Reading(i,.003f),Reading(i,.012f)),"every authored direction must really advance");
    }
    auto ambiguous=Reading(0,.003f);ambiguous.phases[1]=.01f;
    auto lost=Reading(0,.003f);lost.phases[2].reset();
    auto held=Reading(0,.003f);held.occupied=true;
    Check(!run(ambiguous,Reading(0,.012f))&&!run(lost,Reading(0,.012f))&&!run(held,Reading(0,.012f)),
          "ambiguous, unreadable and physically occupied layers cannot identify the wound");
    Check(!run(Reading(0,.4f),Reading(0,.408f))&&!run(Reading(0,.003f),Reading(0,.003f))&&
          !run(Reading(0,.003f),Reading(1,.012f))&&!run(Reading(0,.003f),Reading(0,.012f),226),
          "an older stun, frozen phase, different direction and expired evidence cannot qualify");
    StunSearch s;s.state=StunSearch::State::Searching;
    Check(!s.Observe(100,102,2,Reading(4,0),seconds)&&!s.Observe(100,116,3,Reading(2,.013f),seconds)&&
          !s.Observe(100,117,3,Reading(2,.014f),seconds)&&s.Observe(100,132,4,Reading(2,.022f),seconds),
          "a witnessed clear frame admits a new stun only after two distinct evaluated frames");
}
inline void Exchange(bool hostOrigin){
    const hits::Scope scope{23101,23102,1,1};
    const Key k{scope,{8646814886783720135ULL,0,17821508523882670250ULL,17821508523882670250ULL},1,hostOrigin};
    constexpr Id at=219400484;
    auto owner=std::make_unique<Ledger>();auto peer=std::make_unique<Ledger>();
    clicker_reaction::Sample missing{};missing.body=99;
    owner->Wound(k,hostOrigin,31,23267,99,missing,UINT32_MAX,at,true);
    // The first r230 wound has no recorded clip. These layer phases are supplied
    // by the fixture, independently of the measured victim and wound serial.
    auto read=[](const Row&,bool&){return std::optional<float>{0.f};};
    auto tick=[&](Id t,Id frame,float phase){
        owner->Evaluate(scope,t,frame,read,[&](const Row& row,StunSearch& search,Id now,Id render){
            Check(row.key==k&&row.body==99&&row.local.generation==23267,"probe stays on the recorded wound");
            search.Observe(row.at,now,render,Reading(2,phase),[](Id){return 2.f;});
        });
    };
    encounter_join::Digest secret{};secret[0]=231;
    unsigned packets{},starts{};Witness last{};
    auto emit=[&](const Key& key,const Witness& value){
        Key decoded;Witness w;auto packet=Encode(secret,key,value);
        Check(packet[3]=='2'&&Decode(secret,packet,decoded,w)&&decoded==k&&w.fromLayer&&
              !w.candidates&&w.index==UINT32_MAX&&w.symbol==stunClips[2],"wire carries the observed direction without inventing a selector index");
        auto altered=packet;altered[3]='1';Check(!Decode(secret,altered,decoded,w),"layer provenance is authenticated");
        peer->Peer(k,w,at+42);peer->Peer(k,w,at+43);last=w;++packets;return true;
    };
    tick(at+16,10801,.003f);owner->Pending(scope,at+16,emit,hostOrigin);
    Check(!packets,"one speculative frame sends nothing");
    tick(at+32,10802,.011f);owner->Pending(scope,at+33,emit,hostOrigin);
    Check(packets==1&&last.firstFrame==10802,"confirmed progressing layer gets its own numbered wound");
    peer->Wound(k,!hostOrigin,32,27170,110,{},UINT32_MAX,at+36);
    Check(!peer->CanStart(k,last.symbol,27170),"health must settle before presentation");
    peer->Settled(k);
    peer->Present(scope,at+45,[&](const Row& row){
        Check(peer->CanStart(k,last.symbol,27170)&&!peer->CanStart(k,last.symbol,27171),"only the live observer generation can start");
        auto p=row.playback;p.state=Presentation::Witness;++starts;return p;
    });
    Check(starts==1&&!peer->CanStart(k,last.symbol,27170),"duplicate packets cannot start a second playback");
    owner->Evaluate(scope,at+100,10806,read);owner->Pending(scope,at+101,emit,hostOrigin);
    Check(packets==2&&last.endTick==at+100,"the observed end is sent for the same measured layer");
    auto bad=last;bad.symbol=encounter_start::Sid("inf-hr-add-left");Key dk;Witness dw;
    Check(!Decode(secret,Encode(secret,k,bad),dk,dw),"a generic additive recoil cannot masquerade as a directional stun");
    auto blocked=std::make_unique<Ledger>();
    blocked->Wound(k,hostOrigin,31,23267,99,missing,UINT32_MAX,at,true);
    auto another=k;++another.serial;blocked->Wound(another,hostOrigin,31,23267,99,missing,UINT32_MAX,at+10,true);
    unsigned probes{};
    blocked->Evaluate(scope,at+16,12,read,[&](auto&&...){++probes;});
    auto lethal=k;lethal.target.occurrence=1;
    blocked->Wound(lethal,hostOrigin,32,23283,100,{},UINT32_MAX,at,false);
    blocked->Evaluate(scope,at+32,13,read,[&](auto&&...){++probes;});
    Check(!probes,"overlapping wounds, other clickers and lethal contacts cannot borrow the first stun");
}
inline void Run(){
    static_assert(stunClips[0]==416287019957668597ULL);
    SearchControls();Exchange(false);Exchange(true);
    std::cout<<"PASS r231 measured clicker bullet without a selector recovers the evaluated directional stun on both seats\n";
}
}
