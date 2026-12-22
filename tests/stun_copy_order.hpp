// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "stun_acknowledgements.hpp"
#include "../src/stun_follow.hpp"

namespace stun_copy_tests {
using namespace stun_ack_tests;

// Guest shot 6, play2 run 2. Preserve the actual reading and also move
// the acknowledgement past evaluation so only the leg joint is available.
constexpr Id recipe=5454861603677196160ULL,clip=8477816573693144805ULL;
constexpr unsigned phase=994520307;
constexpr Id tick=3010,window=3921;
constexpr Id Sent(unsigned i){return 3014+85*i;}
struct Batch {
    std::array<std::array<cr::Witness,2>,8> decoded{};
    void Capture(cr::Ledger& sender,cr::Key key,unsigned legAt,unsigned numbersAt){
        const bool positive=legAt==0;
        const bool firearm=key.target.spawner==recipe;
        wd::Input in{};in.joint=3667529950116343141ULL;
        Require(in.joint==encounter_start::Sid("r_knee"),"saved joint");
        cr::Sample s{8,7,6,clip,3000,1,0,true};
        sender.Wound(key,key.hostOrigin,32,180412,8,s,0,3000,true,firearm,false,in);
        sender.Evaluate(key.scope,tick,39476,[&](const cr::Row&,bool&,unsigned& stun,cr::NativeWindow& w,bool& knee){
            stun=2;w={512,3921};knee=positive;return std::optional<float>(std::bit_cast<float>(phase));
        });
        unsigned count{};
        for(unsigned i=0;i<9;++i){
            const auto now=Sent(i);
            sender.Pending(key.scope,now,[&](const auto& id,const cr::Witness& w){
                Require(id==key&&i==count&&i<8&&w.copyNumber==i+1,"per-hit emission count");
                const bool numbered=i+1>=numbersAt;
                auto wire=cr::Encode({},id,w,true,now,positive,i+1>=legAt);
                Require(wire[112]==i+1&&wire[113]==0xa0,"send escaped numbering");
                if(!numbered)wire=Legacy(wire);
                Require(wire[3]==(positive?'5':i+1>=legAt?'6':firearm?'3':'1'),"copy format changed");
                for(bool support:{false,true}){
                    cr::Key got;
                    auto& r=decoded[i][support];
                    Require(cr::Decode({},wire,got,r,true,support,support)&&got==key&&r.symbol==clip&&
                        r.generation==180412&&r.firstFrame==39476&&std::bit_cast<unsigned>(r.firstPhase)==phase&&
                        r.copyNumber==(numbered?i+1:0)&&r.window.milliseconds==tick+window-now&&
                        !r.withdrawn&&r.candidates==1&&r.index==0,"saved evaluation changed");
                }
                ++count;return true;
            },key.hostOrigin);
        }
        Require(count==8,"missing or extra send");
    }
};

struct Observer {
    Id now{},issued{},deadline{};
    unsigned calls{},unexpected{};
    bool busy{};
    Id Controller()const{return 7;}
    Id Now()const{return now;}
    Id Frame()const{return now;}
    const char* Blocked()const{return nullptr;}
    bool Adopt()const{return false;}
    static std::int64_t Clock(Id t){return static_cast<std::int64_t>(t)*6442450944LL/5;}
    std::optional<cr::TimerSample> Timer(Id)const{return cr::TimerSample{1,512,Clock(deadline),Clock(now)};}
    bool Shorten(const cr::Playback& p,std::int64_t end){
        Require(p.nativeDeadline==Clock(deadline)&&end<Clock(deadline)&&end>Clock(now),"unexpected timer change");
        deadline=now+static_cast<Id>(((end-Clock(now))*5+4)/6442450944LL);
        return true;
    }
    void End(const cr::Playback&){++unexpected;}
    template<class F> std::int64_t Reenter(Id,const char*&,F){++unexpected;return 0;}
    void Check(cr::Ledger& book,const cr::Key& key,Id at,Id arrival,Id limit,bool knee,bool leg,unsigned latest,bool service){
        now=at;
        bool seen{};
        book.Present(key.scope,now,[&](const cr::Row& row){
            seen=true;
            Require(row.key==key&&row.peerAt==arrival&&row.peer.leg==leg&&row.peer.knee==knee&&
                row.latestCopy==latest&&!row.kneeWithdrawn&&!row.peer.endTick&&!row.followReplaced&&
                row.OwnerStun()==(leg||knee),"copy changed initial permission or cancelled stun");
            auto p=row.playback;
            if(!calls)Require(cr::OrdinaryStun(row,p,at,10).milliseconds==limit-at,"pending deadline diverged");
            if(!service)return p;
            cr::ApplyNativeStun(row,p,now,10,[]{return cr::ControlRead{cr::Control::Free};},[&](auto w){
                auto issue=[&](auto value){
                    Require(!calls&&value.Valid()&&value.flags==512&&value.milliseconds==limit-at,"wrong first request");
                    ++calls;issued=now;deadline=now+value.milliseconds;return Clock(deadline);
                };
                if(row.OwnerStun()){
                    cr::RequestOwnerStun(book,row,p,*this,7,now,w,[&](const char*& reason,auto refresh){
                        reason="accepted";return issue(refresh());
                    });
                }else{
                    Require(book.ReserveNative(row),"ordinary reservation lost");
                    p.nativeRequested=true;p.nativeDeadline=issue(w);
                    p.stunReceipt.tick=now;p.stunReceipt.requested=w;
                }
            });
            p.state=cr::Presentation::Witness;
            wd::Probe probe{};
            cr::FollowStun(book,row,p,*this,probe);
            Require(!unexpected&&calls==1&&p.stunReceipt.tick==issued&&p.follow.active==(leg||knee)&&
                    (!(leg||knee)||deadline==limit),"running deadline or ownership diverged");
            return p;
        });
        Require(seen,"missed evaluation");
    }
};

// With eight sends, the strictly increasing record highs of any delivery
// order form one of 255 nonempty subsets. After each high, exercise every
// smaller number and that number again. Each must be a self-loop, even if
// its transit estimate alone would exhaust the timer. This also covers any
// repetition of those loops. A delayed reply can first affect any send or
// any receive. The first receipt alone selects the playback route.
inline void Orders(){
    auto sender=std::make_unique<cr::Ledger>(),book=std::make_unique<cr::Ledger>();
    unsigned serial{},paths{},arrivals{},loops{};
    infected_archetype::registry.Begin(31);
    infected_archetype::registry.Observe(31,105,encounter_start::Sid("infected-clicker"));
    for(bool host:{false,true})for(bool clicker:{false,true})
    for(unsigned legAt=0;legAt<=9;++legAt)for(unsigned numbersAt=1;numbersAt<=9;++numbersAt){
        cr::Key key{{11,22,3,++serial},{clicker?105ULL:recipe,0,9001,9002},6,host};
        Batch batch;
        batch.Capture(*sender,key,legAt,numbersAt);
        for(unsigned mask=1;mask<256;++mask)
        for(int grant=0;grant<=std::popcount(mask);++grant)for(bool early:{false,true}){
            // Queue the batch until the last send has crossed the wire.
            // Only the encounter number differs between independent replays.
            key.scope.encounter=++serial;
            book->Wound(key,!host,46,10,12,{},0,3618,true,!clicker);
            book->Settled(key,true,0,false,{4,10,46,64});
            Observer observer;
            Id first{},limit{};
            bool followKnee{},followLeg{};
            unsigned step{};
            for(unsigned i=0;i<8;++i)if(mask&(1u<<i)){
                const auto at=3620+Id(step++)*5;
                const bool agreed=step>static_cast<unsigned>(grant);
                const auto& w=batch.decoded[i][agreed];
                const bool numbered=i+1>=numbersAt;
                const bool marked=i+1>=legAt;
                // Reference clock from the saved evaluation and send index,
                // independent of the decoded window and ledger arithmetic.
                const auto due=at+window-(Sent(i)-tick)-10;
                if(!first){
                    first=at;limit=due;
                    followKnee=agreed&&!legAt;
                    followLeg=agreed&&legAt&&marked;
                }else if(marked||numbered)limit=(std::min)(limit,due);
                book->Peer(key,w,at,marked||numbered?10:0);
                ++arrivals;
                const auto latest=numbered?i+1:0;
                observer.Check(*book,key,at,first,limit,followKnee,followLeg,latest,early);
                for(unsigned j=0;j<=i;++j){
                    book->Peer(key,batch.decoded[j][agreed],at+1,5000);
                    if(!agreed)book->Peer(key,batch.decoded[j][true],at+1,5000);
                    ++loops;
                }
                observer.Check(*book,key,at+2,first,limit,followKnee,followLeg,latest,early||!(mask>>(i+1)));
            }
            Require(observer.issued==(early?first:3622+Id(step-1)*5),"wrong service time");
            ++paths;
        }
    }
    Require(paths==920880&&arrivals==4055040&&loops==18247680,"incomplete copy graph");
    std::cout<<"PASS r746 "<<paths<<" saved-shot paths, "<<arrivals<<" new highest copies, "<<loops<<" stale or duplicate checks\n";
}

}
