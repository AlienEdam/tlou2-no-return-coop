// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/stun_follow.hpp"
#include "../src/clicker_reaction_wire.hpp"
#include "../src/hostage.hpp"
#include "stun_copy_order.hpp"
#include <functional>
#include <thread>
#include <iostream>
#include <stdexcept>

namespace stun_schedule_tests {
using namespace standalone;
namespace cr=clicker_reaction;
using Id=std::uint64_t;

// Four consecutive passes. Each can carry a repeat, a clear and a lock
// conflict together, or one of the three irreversible interruptions.
struct Event {
    unsigned remaining{},lock{};
    bool clear{},newer{},grab{},end{};
    bool otherLives{};
    static constexpr unsigned count=28;
    static Event Decode(unsigned n){
        if(n==27)return {0,0,false,false,false,false,true};
        if(n>=24)return {0,0,false,n==24,n==25,n==26};
        constexpr unsigned times[]{0,40,175,900};
        return {times[n/6],n%3,((n/3)%2)!=0};
    }
};

// Independent millisecond model. Keep the history of signed observations,
// not a simulated controller or ledger. A new call spends one allowance only
// when the target is free, the deadline is live and the call actually runs.
struct Reference {
    std::array<Id,5> ends{1700};
    unsigned used=1,retries{};
    Id first{},firstMs{},last{},lastMs{};
    bool active{},closed{},pending{};
    Id End()const{return *std::min_element(ends.begin(),ends.begin()+used);}
    void Step(Id at,Event e){
        if(e.remaining)ends[used++]=at+e.remaining;
        if(e.clear)active=false;
        pending=false;
        if(closed||e.newer||e.grab||e.end||at>=End()||(!first&&at>1125)){
            active=false;closed=true;return;
        }
        if(e.lock){pending=!first;return;}
        if(!first){first=at;firstMs=End()-at;active=true;return;}
        if(active||(last&&at-last<125))return;
        if(retries==3){closed=true;return;}
        ++retries;last=at;lastMs=End()-at;active=true;
    }
};

// Inject only the try-lock outcome. Every available read and reservation
// goes through the production ledger, including its per-life accounting.
struct Book : cr::Ledger {
    bool contended{};
    Permit FollowCurrent(const cr::Row& r,const cr::Playback& p,Id tick,Id& end,Decision step=Decision::Observe){
        if(!contended)return cr::Ledger::FollowCurrent(r,p,tick,end,step);
        end=r.AllowedEnd(p);
        return Permit::Busy;
    }
};
struct Receiver {
    Book& book;
    cr::Key key{};
    cr::Witness packet{};
    cr::TimerSample timer{};
    cr::Playback play{};
    static constexpr hits::Stamp life{4,10,32,64};
    Id now{},first{},firstMs{},last{},lastMs{};
    unsigned retries{},layers{},attempts{};
    bool busy{},grab{};
    bool otherLives{};
    unsigned checks{},cleanups{};
    std::function<const char*(unsigned)> duringCheck;
    Receiver(Book& b,cr::Key id,const cr::Witness& evaluation,bool impact):book(b),key(id),packet(evaluation){
        book.Wound(key,!key.hostOrigin,32,10,8,{},0,3053,!impact,!impact,impact,{},impact?life:hits::Stamp{});
        book.Settled(key,!impact,impact?packet.generation:0u,false,impact?hits::Stamp{}:life);
    }
    explicit Receiver(Book& b,unsigned serial,bool host=true,bool human=true,bool impact=false,unsigned ms=720):book(b){
        key={{101,202,3,serial},{human?77ULL:8410816843716098218ULL,1,9001,9002},1,host};
        packet.symbol=451;packet.onset=900;packet.firstTick=950;packet.firstFrame=17;
        packet.firstPhase=.01f;packet.index=0;packet.candidates=1;packet.generation=12;
        packet.nativeStun=2;packet.leg=packet.firearmWitness=!impact;packet.thrownImpact=impact;
        packet.window={impact?524288u:512u,ms};
        book.Wound(key,!host,32,10,8,{},0,990,!impact,!impact,impact,{},impact?life:hits::Stamp{});
        book.Settled(key,!impact,impact?12u:0u,false,impact?hits::Stamp{}:life);
        book.Peer(key,packet,1000,20);
    }
    static std::int64_t Clock(Id at){return static_cast<std::int64_t>(at)*12884901888LL/10;}
    Id Now()const{return now;}
    Id Frame()const{return now;}
    Id Controller()const{return 7;}
    const char* Blocked(){
        if(duringCheck)return duringCheck(++checks);
        if(otherLives){
            const auto& t=key.target;
            knee_reaction::OwnershipScan scan({33,t.spawner,t.occurrence,t.hostId,t.guestId});
            knee_reaction::OwnershipScan::Arrival({33,t.spawner,2,t.hostId,t.guestId});
            knee_reaction::OwnershipScan::Arrival({33,t.spawner,1,t.hostId+1,t.guestId});
            if(!scan||!scan.Stable())throw std::runtime_error("unrelated update spent a recheck");
            ++checks;
        }
        return grab?"grab":busy?"guard lock":nullptr;
    }
    bool Adopt()const{return false;}
    std::optional<cr::TimerSample> Timer(Id ctl)const{
        if(ctl!=Controller())throw std::runtime_error("wrong stun controller");
        return timer;
    }
    bool Shorten(const cr::Playback& p,std::int64_t earlier){
        if(p.nativeDeadline!=timer.deadline||earlier>=timer.deadline||earlier<=timer.clock)
            throw std::runtime_error("wrong timer comparison");
        timer.deadline=earlier;return true;
    }
    void End(const cr::Playback& p){
        if(p.nativeDeadline!=timer.deadline)throw std::runtime_error("lost timer after shortening");
        ++cleanups;timer.action=3;timer.deadline=timer.clock;
    }
    template<class Refresh> std::int64_t Issue(bool original,const char*& reason,Refresh refresh){
        const auto w=refresh();
        if(!w.Valid())return 0;
        if(busy||book.contended||grab||timer.Active()||w.flags!=packet.window.flags||original==bool(first))
            throw std::runtime_error("unverified or duplicate stun call");
        if(original){first=now;firstMs=w.milliseconds;}
        else{++retries;last=now;lastMs=w.milliseconds;}
        timer={1,w.flags,Clock(now+w.milliseconds),Clock(now)};
        reason="accepted";
        return timer.deadline;
    }
    template<class Refresh> std::int64_t Reenter(Id,const char*& reason,Refresh refresh){
        ++attempts;
        return Issue(false,reason,refresh);
    }
    void Step(Id at,Event e){
        now=at;timer.clock=Clock(now);
        otherLives=e.otherLives;grab=e.grab;busy=e.lock==1;book.contended=e.lock==2;
        if(e.clear||timer.clock>=timer.deadline)timer.action=3;
        if(e.remaining||e.end){
            auto repeat=packet;
            if(e.end)repeat.endTick=now;
            else repeat.window.milliseconds=e.remaining+20;
            book.Peer(key,repeat,now,20);
        }
        if(e.newer){auto next=key;++next.serial;book.AppliedHit(next,life);}
        book.Present(key.scope,now,[&](const cr::Row& r,wd::Probe& probe){
            auto p=r.playback;
            cr::ApplyNativeStun(r,p,now,20.f,[]{return cr::ControlRead{cr::Control::Free};},
                [&](auto w){
                    if(!r.OwnerStun()){
                        if(!book.ReserveNative(r))throw std::runtime_error("lost ordinary reservation");
                        const char* result{};
                        p.nativeDeadline=Issue(true,result,[&]{return w;});
                        p.nativeRequested=true;p.stunReceipt.tick=now;p.stunReceipt.requested=w;
                        return;
                    }
                    cr::RequestOwnerStun(book,r,p,*this,Controller(),now,w,
                        [&](const char*& reason,auto refresh){return Issue(true,reason,refresh);});
                });
            // One short layer. Its end must not kill a pending first call.
            if(p.state==cr::Presentation::Waiting){++layers;p.began=now;p.state=cr::Presentation::Witness;}
            else p.state=cr::Presentation::Ended;
            cr::FollowStun(book,r,p,*this,probe);
            play=p;return p;
        });
    }
    void Compare(const Reference& expected,unsigned schedule)const{
        const bool live=timer.Active()&&timer.deadline>timer.clock;
        if(first==expected.first&&firstMs==expected.firstMs&&retries==expected.retries&&
           last==expected.last&&lastMs==expected.lastMs&&live==expected.active&&
           (!live||timer.deadline==Clock(expected.End()))&&play.firstPending==expected.pending&&
           play.stunReceipt.tick==first&&play.stunReceipt.requested.milliseconds==firstMs&&layers<=1)return;
        std::cerr<<"schedule "<<schedule<<" tick "<<now<<" first "<<first<<"/"<<expected.first
                 <<" retries "<<retries<<"/"<<expected.retries<<" active "<<live<<"/"<<expected.active
                 <<" pending "<<play.firstPending<<"/"<<expected.pending<<" due "<<timer.deadline
                 <<"/"<<Clock(expected.End())<<" last "<<last<<"/"<<expected.last<<" ms "<<lastMs<<"/"<<expected.lastMs<<"\n";
        throw std::runtime_error("stun schedule diverged from reference");
    }
};
// Saved bottle 1.1-G8 and guest shot 6. Use the real send queue both
// before evaluation and after every change. A rejected batch is retried
// on the same tick. It must not consume a copy number.
struct Publications {
    cr::Key key{};
    std::array<cr::Witness,4> current{},legacy{},raw{};
    std::array<Id,4> sent{};
    cr::Witness ordinary{};
    Id duration{};
    Publications(cr::Ledger& source,bool host,bool impact,unsigned age,unsigned serial){
        using stun_ack_tests::Require;
        key={{101,202,3,serial},{impact?8410816843716098218ULL:stun_copy_tests::recipe,1,9001,9002},1,host};
        const unsigned generation=impact?49275:180412;
        const auto symbol=impact?5021244703167384502ULL:stun_copy_tests::clip;
        const unsigned phase=impact?994781679:stun_copy_tests::phase;
        const unsigned flags=impact?524288:512;
        const unsigned ms=impact?5981:3921;
        duration=ms;
        cr::Sample selected{8,7,6,symbol,3032,1,0,true};
        source.Wound(key,host,46,generation,8,selected,0,3032,!impact,!impact,impact);
        auto evaluate=[&](Id at,bool knee,bool end){
            source.Evaluate(key.scope,at,impact?14692:39476,[&](const cr::Row&,bool& ended,unsigned& stun,
                                                                cr::NativeWindow& win,bool& verified){
                ended=end;verified=knee;stun=2;win={flags,ms};
                return std::optional<float>(std::bit_cast<float>(phase));
            });
        };
        sent={3035,3063+Id(age),3063+age+85ULL,3063+age+101ULL};
        for(unsigned i=0;i<4;++i){
            if(i==1)evaluate(3063,!impact,false);
            if(i==3)evaluate(sent[i],false,impact); // Withdrawal while the knee clip continues, or END.
            unsigned visits{};
            for(bool accept:{false,true})source.Pending(key.scope,sent[i],[&](auto id,const auto& sample){
                ++visits;
                Require(id==key&&sample.copyNumber==i+1,"stage reset or failed batch consumed sequence");
                raw[i]=sample;
                const auto wire=cr::Encode({},id,sample,true,sent[i],!impact);
                const bool withdrawn=i==3&&!impact;
                Require(wire[112]==i+1&&wire[113]==(withdrawn?0xa1:0xa0),"missing signed sequence or stop");
                cr::Key got;
                Require(cr::Decode({},wire,got,current[i],true,true)&&got==key&&current[i].copyNumber==i+1&&
                    current[i].withdrawn==withdrawn&&current[i].firstTick==(i?3063u:0u)&&
                    current[i].hasSendAge==bool(i&&!withdrawn),"wrong stage or evaluation age");
                // Older senders can signal an explicit end, but no separate
                // knee withdrawal. Reproduce that end for the terminal case.
                auto old=sample;
                if(withdrawn)Require(cr::Decode({},stun_ack_tests::Legacy(wire),got,ordinary,true,true)&&
                        got==key&&!ordinary.knee&&!ordinary.withdrawn&&!ordinary.endTick,"missing marker fixture");
                if(withdrawn){old.endTick=sent[i];old.withdrawn=false;}
                const auto prior=stun_ack_tests::Legacy(cr::Encode({},id,old,true,sent[i],!impact));
                Require(cr::Decode({},prior,got,legacy[i],true,true)&&got==key&&!legacy[i].copyNumber&&
                        !legacy[i].withdrawn&&bool(legacy[i].endTick)==(i==3),"invalid legacy fixture");
                return accept;
            },host);
            Require(visits==2,"missing pre-evaluation or changed send");
        }
    }
};

// Independently project the owner's publication history. A selection has
// no clock. Each delivered evaluation supplies an absolute upper bound.
// A delivered stop remains final regardless of later service or arrivals.
struct StageModel {
    Id arrival{},due{},issued{},ms{};
    bool stopped{};
    void Deliver(const Publications& source,unsigned index,Id at){
        if(!index||stopped)return;
        if(index==3){stopped=true;return;}
        const auto end=at-20+3063+source.duration-source.sent[index];
        if(!arrival)arrival=at;
        due=due?(std::min)(due,end):end;
    }
    void Serve(Id at){
        if(arrival&&!issued&&!stopped){issued=at;ms=due-at;}
    }
};
// Each distinct prefix of a permutation with two copies of every
// publication is a delivery history with loss, including total loss.
template<class Check> void EachOrder(Check check){
    std::array<unsigned,8> order{};
    std::array<unsigned,4> used{};
    auto visit=[&](auto&& self,unsigned len)->void{
        check(order,len);
        for(unsigned i=0;i<4;++i)if(used[i]<2){
            ++used[i];order[len]=i;self(self,len+1);--used[i];
        }
    };
    visit(visit,0);
}
inline void StageOrders(){
    using stun_ack_tests::Require;
    auto source=std::make_unique<cr::Ledger>();
    auto book=std::make_unique<Book>();
    unsigned serial{},paths{},checks{},early{},stale{},recoveries{},legacyClears{};
    for(bool host:{false,true})for(bool impact:{false,true})for(unsigned age:{0u,1u,16u}){
        Publications batch(*source,host,impact,age,++serial);
        EachOrder([&](const auto& order,unsigned len){
            for(unsigned route=0;route<3;++route)for(bool immediate:{false,true}){
                const bool numbered=route==0;
                const bool unmarked=route==2&&!impact;
                if(route==2){
                    if(impact)continue;
                    const auto first=std::find_if(order.begin(),order.begin()+len,[](unsigned v){return v!=0;});
                    if(first!=order.begin()+len&&*first==3)continue; // Missing marker after a positive knee.
                }
                auto key=batch.key;key.scope.encounter=++serial;
                Receiver player(*book,key,batch.current[1],impact);
                StageModel model;
                auto service=[&](Id at){
                    model.Serve(at);player.Step(at,{});
                    Require(player.first==model.issued&&player.firstMs==model.ms&&!player.retries&&
                        player.timer.Active()==bool(model.issued&&!model.stopped)&&
                        (!player.timer.Active()||player.timer.deadline==Receiver::Clock(model.due)),
                        "selection, deadline or terminal state changed a request");
                    ++checks;
                };
                for(unsigned n=0;n<len;++n){
                    const auto index=order[n];
                    const Id at=3220+5*n;
                    if(model.stopped&&index<3)++stale;
                    // Route 2 represents an old ordinary repeat with no
                    // marker. It cannot cancel a knee or prove a withdrawal.
                    const auto& w=unmarked&&index==3?batch.ordinary:
                        numbered?batch.current[index]:batch.legacy[index];
                    book->Peer(key,w,at,20);
                    if(!unmarked||index!=3)model.Deliver(batch,index,at);
                    if(immediate)service(at);
                }
                service(3260);
                if(model.issued&&model.stopped)++early;
                // A fresh clear after delivery tests actual re-entry. A
                // delayed selection, older evaluation and even a later
                // positive copy cannot reopen a withdrawn permission.
                if(model.stopped){
                    book->Peer(key,batch.current[0],3261,20);
                    book->Peer(key,batch.current[1],3262,20);
                    auto later=batch.current[2];later.copyNumber=6;
                    book->Peer(key,later,3263,20);
                }
                player.Step(3276,{0,0,true});
                const bool retry=model.issued&&!model.stopped&&(numbered||impact);
                Require(player.first==model.issued&&player.firstMs==model.ms&&player.retries==unsigned(retry)&&player.attempts==player.retries&&
                    player.timer.Active()==retry&&(!retry||(player.last==3276&&player.lastMs==model.due-3276)),
                    "stale copy or local clear changed retry authorization");
                recoveries+=retry;
                legacyClears+=!impact&&!numbered&&model.issued&&!model.stopped;
                ++paths;
            }
        });
    }
    Require(paths==48*7365+12*4911&&early&&stale&&recoveries&&legacyClears,"missing publication schedules");
    std::cout<<"PASS r746 "<<paths<<" selection and stop schedules, "<<checks<<" service comparisons, "
             <<stale<<" deliveries after stop, "<<early<<" stopped after issue, "<<recoveries
             <<" valid retries, "<<legacyClears<<" unnumbered knee clears without retry\n";
}

// Negotiate once, change either local connection number or both, then
// restore the delayed signed offer and the knee acknowledgements. Cache
// each signed packet as decoded before, during and after the interruption.
struct Reconnect {
    struct State { Id epoch{}; bool sendKnee{},receiveKnee{},receiveSigned{}; };
    std::array<State,3> state{};
    std::optional<cr::Witness> decoded[3][3][4]{};
    Reconnect(const Publications& batch,unsigned sides){
        using namespace stun_ack_tests;
        auto x=std::make_unique<Exchange>(batch.key.hostOrigin);
        Id tx=31,rx=38;
        const bool sender=sides&1,observer=sides&2;
        const auto exchange=[&](Id now,bool gap){
            x->a.at=x->b.at=now;
            std::array<std::vector<std::uint8_t>,4> offers;
            for(bool forward:{true,false}){
                auto collect=[&](Bytes bytes){
                    if(bytes[6]==17||bytes[6]==0xfc)
                        offers[(forward?0:2)+(bytes[6]==0xfc)].assign(bytes.begin(),bytes.end());
                    return true;
                };
                (forward?x->tx:x->rx).Send(forward?x->a:x->b,forward?tx:rx,now,Exchange::Sign,collect,
                    true,true,true,true,true,true,true,true,true,true);
            }
            for(unsigned i=0;i<offers.size();++i){
                Require(!offers[i].empty(),"missing reconnect offer");
                // During the gap the sender may still have the old agreement.
                if(gap&&((i==0&&observer)||i==3))continue;
                const bool forward=i<2;
                Require((forward?x->rx:x->tx).Receive(offers[i],forward?x->b:x->a,forward?rx:tx,now+8,
                    Exchange::Verify),"reconnect offer refused");
            }
        };
        const auto snapshot=[&]{
            Require(x->tx.SupportsSignedStun(tx),"shooter did not receive signed support");
            return State{rx,x->tx.SupportsKnee(tx),x->rx.SupportsKnee(rx,false),x->rx.SupportsSignedStun(rx)};
        };
        exchange(1000,false);exchange(3000,false);state[0]=snapshot();
        if(sender)tx+=2;
        if(observer)rx+=2;
        exchange(5000,true);state[1]=snapshot();
        exchange(7000,false);exchange(9000,false);state[2]=snapshot();
        for(unsigned i:{0u,2u})Require(state[i].sendKnee&&state[i].receiveKnee&&state[i].receiveSigned,
            "missing initial or restored agreement");
        Require(state[1].sendKnee==!sender&&!state[1].receiveKnee&&state[1].receiveSigned==!observer,
            "wrong one-sided agreement");
        for(unsigned sent=0;sent<3;++sent)for(unsigned received=sent;received<3;++received)
        for(unsigned i=0;i<4;++i){
            auto packet=cr::Encode({},batch.key,batch.raw[i],true,batch.sent[i],state[sent].sendKnee);
            cr::Key key;cr::Witness w;
            const auto& link=state[received];
            const bool ok=cr::Decode({},packet,key,w,link.receiveSigned,link.receiveKnee);
            // An ordinary timed packet requires signed support at decode.
            const bool plain=(i==1||i==2)&&sender&&sent==1;
            Require(ok==!(plain&&observer&&received==1),"wrong reconnect wire admission");
            if(ok){
                Require(key==batch.key&&w.copyNumber==i+1,"reconnect renumbered a packet");
                decoded[sent][received][i]=w;
            }
        }
    }
};

// Derive the first call and its duration from publication times, link
// changes and delivery history alone. The first playable evaluation fixes
// the route. Each usable positive can supply the missing permission once.
struct ReconnectModel {
    Id due{},first{},duration{};
    bool follow{},stopped{};
    void Deliver(const Publications& batch,unsigned i,Id at,bool signedSupport,bool marked,bool agreed){
        if(!i||stopped)return;
        if(i==3){stopped=true;return;}
        if(!marked&&!signedSupport)return;
        const auto end=at-20+3063+batch.duration-batch.sent[i];
        if(!due)follow=marked&&agreed;
        due=due?(std::min)(due,end):end;
        if(!first&&signedSupport&&at<due){first=at;duration=due-at;}
    }
};

inline void ReconnectOrders(){
    using stun_ack_tests::Require;
    auto source=std::make_unique<cr::Ledger>();
    auto book=std::make_unique<Book>();
    unsigned serial{},checks{},duplicates{},earlier{},stops{},clears{},expired{};
    std::array<unsigned,3> paths{};
    for(bool host:{false,true})for(unsigned sides=1;sides<=3;++sides){
        Publications batch(*source,host,false,0,++serial);
        const Reconnect link(batch,sides);
        const bool sender=sides&1,observer=sides&2;
        EachOrder([&](const auto& order,unsigned len){
            // Events 0..3 are the sends. Then come all arrivals, a local
            // clear and expiry. Include a lost reply and an immediate reply.
            const auto clear=4+len,expiry=clear+1;
            for(unsigned cut=0;cut<=expiry;++cut)for(unsigned back=cut;back<=expiry+1;++back){
                const auto phase=[&](unsigned event){return event<cut?0u:event<back?1u:2u;};
                auto key=batch.key;key.scope.encounter=++serial;
                Receiver player(*book,key,batch.current[1],false);
                ReconnectModel model;
                unsigned initial{};
                auto deliver=[&](unsigned i,unsigned event,Id at){
                    const auto send=phase(i),receive=phase(event);
                    const auto signedSupport=!observer||receive!=1;
                    const auto marked=!sender||send!=1;
                    const auto wasWaiting=model.due&&!model.first;
                    model.Deliver(batch,i,at,signedSupport,marked,receive!=1);
                    if(wasWaiting&&model.first){
                        duplicates+=initial==i;
                        earlier+=initial>i;
                    }
                    if(!initial&&model.due)initial=i;
                    const auto& packet=link.decoded[send][receive][i];
                    if(packet)book->Peer(key,*packet,at,20,link.state[receive].epoch);
                };
                for(unsigned n=0;n<len;++n){
                    const Id at=3220+5*n;
                    deliver(order[n],4+n,at);
                    player.Step(at,{});
                    Require(player.first==model.first&&player.firstMs==model.duration&&!player.retries&&
                        player.layers<=1&&player.play.stunReceipt.tick==model.first&&
                        player.play.follow.active==(model.follow&&!model.stopped)&&
                        (!player.play.follow.active||player.timer.deadline==Receiver::Clock(model.due)),
                        "reconnect changed first request, playback or active deadline");
                    ++checks;
                }
                // A clear can expose an extra retry after ordinary playback.
                // Probe again after expiry. Neither probe may revive a stop.
                if(model.first||model.stopped){
                    deliver(1,clear,3276);
                    player.Step(3276,{0,0,true});
                    const bool retry=model.follow&&!model.stopped;
                    Require(player.retries==unsigned(retry)&&player.attempts==player.retries&&
                        (!retry||(player.last==3276&&player.lastMs==model.due-3276)),
                        "reconnect changed retry permission");
                    clears+=retry;
                    stops+=model.stopped;
                }
                if(model.due||model.stopped){
                    deliver(2,expiry,7400);
                    player.Step(7400,{0,0,true});
                    Require(player.first==model.first&&player.firstMs==model.duration&&player.layers<=1&&
                        player.retries==unsigned(model.follow&&!model.stopped)&&!player.play.follow.active,
                        "stale delivery after expiry");
                    ++expired;
                }
                ++paths[sides-1];
            }
        });
    }
    Require(paths[0]==1510262&&paths[0]==paths[1]&&paths[1]==paths[2]&&duplicates&&earlier&&stops&&clears&&expired,
        "missing reconnect cases");
    std::cout<<"PASS r746 "<<paths[0]*3<<" reconnect schedules, "<<paths[0]<<" per side or both, "
             <<checks<<" arrival comparisons, "<<duplicates<<" duplicate releases, "<<earlier
             <<" reordered releases, "<<stops<<" stopped, "<<clears<<" allowed retries, "<<expired<<" expiry checks\n";
}

// A second reconnect between the deferred evaluation and the usable
// delivery must clear local ordering without reviving stale owner state.
inline void ReconnectControls(){
    using stun_ack_tests::Require;
    auto source=std::make_unique<cr::Ledger>();
    auto book=std::make_unique<Book>();
    unsigned rows{};
    for(bool host:{false,true})for(bool legacy:{false,true})for(unsigned test=0;test<8;++test){
        Publications batch(*source,host,false,0,++rows);
        const auto& key=batch.key;
        Receiver player(*book,key,batch.current[1],false);
        const auto wire=cr::Encode({},key,batch.raw[2],true,batch.sent[2],true);
        cr::Key id;cr::Witness waiting;
        Require(cr::Decode({},legacy?stun_ack_tests::Legacy(wire):wire,id,waiting,false,false)&&
            id==key&&waiting.deferred.Valid(),"missing pending timer");
        book->Peer(key,waiting,3220,20,40);
        player.Step(3220,{});
        auto earlier=legacy?batch.legacy[1]:batch.current[1];
        auto wrong=earlier;
        wrong.window.flags=524288;
        book->Peer(key,wrong,3221,20,42);
        if(!legacy){
            auto stale=batch.current[3];stale.copyNumber=2;
            book->Peer(key,stale,3222,20,42);
        }
        book->Present(key.scope,3223,[&](const cr::Row& r){
            Require(!r.kneeWithdrawn&&!r.peer.window.Valid()&&r.copyEpoch==42&&
                (legacy?(r.latestAge==1&&r.priorAge==86):(r.latestCopy==2&&r.priorCopy==3)),
                "wrong flags, stale withdrawal or connection order");
            return r.playback;
        });
        if(test==1)++earlier.generation;
        if(test==2)++earlier.firstFrame;
        if(test==3)++earlier.symbol;
        if(test==4)++earlier.candidates;
        if(test==5){auto next=key;++next.serial;book->AppliedHit(next,Receiver::life);}
        // Even an exhausted transit estimate on an old copy cannot replace
        // the later signed budget. Service still charges the live transit.
        book->Peer(key,earlier,3236,5000,44);
        const Id now=test==6?3361:test==7?3362:3236;
        player.Step(now,{});
        const bool issue=test==0||test==6;
        Require(player.layers==1&&player.first==(issue?now:0)&&(!issue||player.firstMs+now==7036)&&
            !player.play.follow.active,"reconnect changed identity, admission or deadline");
    }
    std::cout<<"PASS r746 "<<rows<<" repeated reconnects, identity, owner order and 125 ms admission checks\n";
}

// Deliver both renewals before a single scan finishes. The sender and the
// network worker use the real signed channel. Count even a successful rescan
// as a failure for a different life.
inline void Overlap(Book& book){
    using Scan=knee_reaction::OwnershipScan;
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("hostage overlap");};
    unsigned rows{},serial=700000;
    for(bool host:{true,false})for(bool human:{true,false})for(bool impact:{false,true})
    for(unsigned mode=0;mode<6;++mode){
        Receiver r(book,++serial,host,human,impact,3989);
        const auto& t=r.key.target;
        const hostage::Life target{t.spawner,t.occurrence,t.hostId,t.guestId},other{77,2,9021,9022};
        hostage::Channel local,peer;
        local.Connect(33,880);peer.Connect(33,880);
        nr_enemy::Link link{101,202,3,serial,890,true,!host,true};
        auto remote=link;remote.host=host;
        auto sign=[](auto bytes){return encounter_join::Hmac({},bytes);};
        auto verify=[&](auto bytes,auto tag){
            const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        };
        local.Send(link,33,900,sign,[&](auto bytes){require(peer.Receive(bytes,remote,33,910,verify));});
        const bool held=mode==4;
        if(held)local.Sample(33,999,target,10,4);
        const unsigned phase=mode==3?2:mode==5?3:1;
        const unsigned updates=mode==0||held?0:mode==1?1:2;
        unsigned accepted{};
        r.duringCheck=[&](unsigned check)->const char*{
            Scan scan({33,t.spawner,t.occurrence,t.hostId,t.guestId});
            require(bool(scan));
            if(!local.WoundFree(33,r.now,target))return "hostage";
            if(check==phase)for(unsigned i=0;i<updates;++i){
                const Id at=940+30*i;
                peer.Sample(33,at,other,11,5);
                peer.Send(remote,33,at,sign,[&](auto bytes){
                    std::thread worker([&]{if(local.Receive(bytes,link,33,r.now,verify))++accepted;});
                    worker.join();
                });
                require(accepted==i+1&&!local.WoundFree(33,r.now,other)&&local.WoundFree(33,r.now,target));
                require(scan.Stable());
            }
            return nullptr;
        };
        for(Id tick=1000;tick<=1144;tick+=16){
            r.Step(tick,{});
            require(r.first==(held?0u:1000u)&&r.firstMs==(held?0u:3969u)&&accepted==updates);
            require(!r.retries&&!r.cleanups&&!r.play.firstPending&&r.layers==1&&r.timer.Active()!=held);
        }
        ++rows;
    }
    require(rows==48);
    const knee_reaction::Life target{33,77,1,9002,9001};
    Scan scan(target);
    require(bool(scan));
    for(auto field:{&knee_reaction::Life::scope,&knee_reaction::Life::spawner,&knee_reaction::Life::occurrence,
                    &knee_reaction::Life::host,&knee_reaction::Life::guest}){
        auto other=target;
        ++(other.*field);
        Scan::Arrival(other);
        require(scan.Stable());
    }
    Scan::Arrival(target);
    require(!scan.Stable());
    scan.Arm();
    for(unsigned i=0;i<256;++i)Scan::Arrival({33,77,2,9002,9001});
    require(scan.Stable());
    Scan::Arrival(target);
    require(!scan.Stable());
    std::cout<<"PASS r746 48 hostage schedules, 40 immediate requests, 8 holds, no unrelated rechecks or cleanups\n";
}
inline void Run(){
    auto book=std::make_unique<Book>();
    constexpr auto n=Event::count;
    unsigned checks{},deferred{},recovered{},tightened{},overlaps{},original{};
    for(unsigned code=0;code<n*n*n*n;++code){
        Receiver receiver(*book,code+1);
        Reference ref;
        auto step=[&](Id at,Event e){
            const auto previous=ref.End();
            const bool waiting=ref.pending,held=ref.active;
            ref.Step(at,e);receiver.Step(at,e);receiver.Compare(ref,code);++checks;
            deferred+=ref.pending;
            recovered+=waiting&&ref.first==at;
            tightened+=held&&ref.active&&!e.clear&&ref.End()<previous;
        };
        unsigned path=code;
        bool added=false;
        for(Id tick:{1000,1015,1060,1125}){
            const auto event=Event::Decode(path%n);
            added|=event.otherLives;
            step(tick,event);path/=n;
        }
        original+=!added;overlaps+=receiver.checks;
        // Unlock, cross admission, clear at and around the retry intervals,
        // and run past every possible end. Terminal events must stay final.
        step(1130,{});
        for(Id tick:{1140,1265,1390,1515,1640,1705})step(tick,{0,0,true});
    }
    if(!deferred||!recovered||!tightened||!overlaps||original!=531441)throw std::runtime_error("missing stun schedule coverage");
    std::cout<<"PASS r746 "<<n*n*n*n<<" owner stun schedules, "<<checks<<" pass comparisons, "
             <<deferred<<" deferrals, "<<recovered<<" recovered first calls, "<<tightened<<" tighter active timers\n";
    std::cout<<"PASS r746 "<<original<<" original schedules and "<<overlaps<<" checks with unrelated updates\n";
    Overlap(*book);
    stun_ack_tests::Run();
    stun_copy_tests::Run();
    StageOrders();
    ReconnectControls();
    ReconnectOrders();
}
}
