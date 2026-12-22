// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "stun_copy_order.hpp"
#include "../src/hit_wire.hpp"
#include <set>
#include <tuple>

namespace stun_protocol_tests {
using namespace stun_ack_tests;

// Visit every edge, including self-loops, before merging equivalent prefixes.
// Stopping at any vertex loses any subset of the remaining messages. Nothing
// consumes a delivery, so there is no limit on duplicates or delayed copies.
template<class State,class List,class Step>
void Explore(State initial,const List& alphabet,Step step){
    using Path=std::vector<unsigned>;
    std::set<State> visited{initial};
    std::vector<std::pair<State,Path>> queue{{initial,{}}};
    for(size_t pos=0;pos<queue.size();++pos){
        auto [state,path]=queue[pos];
        for(unsigned i=0;i<alphabet.size();++i){
            path.push_back(i);
            const auto next=step(state,alphabet[i],path);
            if(visited.insert(next).second)queue.emplace_back(next,path);
            path.pop_back();
        }
    }
}
struct Counts {
    Id offers{},wires{},refused{},gaps{},old{},one{},two{},loops{},delayed{},stops{},issued{},retries{};
};
using Packet=std::vector<std::uint8_t>;

// A receiver can see offers from either connection and echoes of either
// local connection, including a delayed old acknowledgement after reset.
// Construct the messages with the actual two peers, never by editing bytes.
enum class Action { Offer, Reconnect, Signed, Thrown, Knee, Leg, Copies };
struct Message {Action action{};unsigned from{},echo{};Packet packet;};
struct Offers {
    std::vector<Message> messages{{Action::Offer,0,0,{}},{Action::Reconnect,0,0,{}}};
    static void Send(r97_melee::Messages& m,nr_enemy::Link& link,unsigned epoch,Id now,auto capture,bool advertise=true){
        link.at=now;
        m.Send(link,epoch,now,Exchange::Sign,capture,advertise,true,true,true,true,true,true,true,true,true);
    }
    explicit Offers(bool host){
        for(unsigned from:{31u,33u})for(unsigned echo:{38u,40u}){
            bool ack{};
            auto peers=std::make_unique<Exchange>(host);
            auto accept=[&](Bytes p){
                if(p[6]==17||p[6]==0xfc){
                    peers->a.at=1000;
                    Require(peers->tx.Receive(p,peers->a,from,1000,Exchange::Verify),"offer setup");
                }
                return true;
            };
            auto save=[&](Bytes p){
                const auto code=p[6];
                const auto tag=code==17?Action::Signed:code==18?Action::Thrown:code==0xfc?Action::Knee:
                               code==0xfa?Action::Leg:code==0xf9?Action::Copies:Action::Offer;
                if(tag==Action::Offer)return true;
                if(tag==Action::Knee||(!ack&&echo==38&&(from==31||tag==Action::Leg||tag==Action::Copies)))
                    messages.push_back({tag,from,ack?echo:0u,Packet(p.begin(),p.end())});
                return true;
            };
            if(echo==38)Send(peers->tx,peers->a,from,1000,save);
            Send(peers->rx,peers->b,echo,1000,accept);
            ack=true;
            Send(peers->tx,peers->a,from,3000,save);
        }
        Require(messages.size()==14,"missing capability or acknowledgement");
    }
};
enum Support : unsigned { Signed=1, Thrown=2, Knee=4, Leg=8, Copies=16, CanSendKnee=32 };
struct Negotiation {
    unsigned local{38},knee{},leg{},copies{};
    bool offered{},heard{},thrown{},ack{},echo{};
    auto operator<=>(const Negotiation&)const=default;
    void Deliver(const Message& m){
        switch(m.action){
        case Action::Reconnect:*this={};local=40;break;
        case Action::Offer:offered=true;echo=heard&&knee;break;
        case Action::Signed:heard=true;break;
        case Action::Thrown:thrown=true;break;
        case Action::Leg:leg=(std::max)(leg,m.from);break;
        case Action::Copies:copies=(std::max)(copies,m.from);break;
        case Action::Knee:
            if(m.from<knee)break;
            if(m.from>knee){knee=m.from;echo=ack=false;}
            ack|=offered&&m.echo==local;
            break;
        }
    }
    unsigned Permissions()const{
        if(!heard||!offered)return 0;
        unsigned mask=Signed;
        if(thrown)mask|=Thrown;
        if(ack)mask|=Knee;
        if(ack&&echo)mask|=CanSendKnee;
        if(ack&&echo&&leg==knee)mask|=Leg;
        if(copies&&copies>=knee)mask|=Copies;
        return mask;
    }
};
inline std::set<unsigned> Connections(bool host,Counts& c){
    const Offers bank(host);
    std::set<unsigned> permissions;
    Explore(Negotiation{},bank.messages,[&](Negotiation next,const Message& event,const auto& path){
        if(next.local==40&&event.action==Action::Reconnect)return next;
        next.Deliver(event);
        auto x=std::make_unique<Exchange>(host);
        unsigned local=38;
        Id tick=1000;
        auto drop=[](Bytes){return true;};
        for(auto i:path){
            const auto& m=bank.messages[i];
            tick+=2000;x->b.at=tick;
            if(m.action==Action::Reconnect)local=40;
            if(m.action==Action::Offer||m.action==Action::Reconnect)
                Offers::Send(x->rx,x->b,local,tick,drop,m.action==Action::Offer);
            else Require(x->rx.Receive(m.packet,x->b,local,tick,Exchange::Verify),"capability refused");
        }
        const auto actual=unsigned(x->rx.SupportsSignedStun(local))*Signed|unsigned(x->rx.SupportsThrownStun(local))*Thrown|
            unsigned(x->rx.SupportsKnee(local,false))*Knee|unsigned(x->rx.SupportsKnee(local))*CanSendKnee|
            unsigned(x->rx.SupportsLeg(local))*Leg|unsigned(x->rx.SupportsWoundCopies(local))*Copies;
        Require(actual==next.Permissions(),"offer or acknowledgement order changed permission");
        permissions.insert(next.Permissions());++c.offers;
        return next;
    });
    return permissions;
}

// The control streams have no hit state. Check every offer/echo transition
// above, then allow *any* resulting sender and receiver permissions at each
// copy independently. This also explores inconsistent combinations, e.g.
// an old in-flight leg packet before the first signed offer on a new link.
enum class Effect { Lost, Select, Visual, Deferred, Plain, Follow, Withdraw, End, Settle, Service, Reconnect };
struct Delivery {
    unsigned hit{},number{},sides{};
    Effect effect{};
    cr::Witness sample{};
};
constexpr Id at=3270;
constexpr hits::Stamp life{4,10,46,64};
constexpr Id clicker=105;
inline cr::Key Hit(unsigned format,bool host,unsigned room,unsigned index){
    return {{11,22,3,room},{format<=2?clicker:stun_copy_tests::recipe,1,9001,9002},6ULL+index,host};
}
inline void Bind(cr::Ledger& book,const cr::Key& id,bool impact){
    book.Wound(id,!id.hostOrigin,46,10,12,{},0,at-1,!impact,!impact,impact,{},impact?life:hits::Stamp{});
    book.AppliedHit(id,life);
    book.Settled(id,!impact,impact?180412u:0u,false,life);
}
inline cr::Witness Publish(unsigned format,unsigned n,bool withdrawal){
    cr::Witness p{};
    p.onset=3032;p.generation=180412;p.symbol=format==2?cr::stunClips[0]:stun_copy_tests::clip;
    p.copyNumber=n;p.fromLayer=format==2;p.firearmWitness=format>=3&&format!=4;
    p.thrownImpact=format==4;p.index=p.fromLayer?UINT32_MAX:0;p.candidates=p.fromLayer?0:1;
    if(n==1)return p;
    p.firstTick=3063;p.firstFrame=39476;p.firstPhase=std::bit_cast<float>(stun_copy_tests::phase);
    p.nativeStun=2;p.window={512,3921};
    p.knee=format==5&&!withdrawal;p.leg=format==6;
    if(withdrawal)p.withdrawn=true;
    else if(n>=4)p.endTick=3164;
    return p;
}
// This oracle sees only publication facts, sender permissions and delivered
// offers. It never inspects a decoded window, copy counter or ledger row.
inline Effect Meaning(unsigned format,unsigned n,bool withdraw,unsigned tx,unsigned rx,bool live){
    if(withdraw)return Effect::Withdraw;
    if(n>=4)return Effect::End;
    if(!live||(format==4&&!(rx&Thrown)))return Effect::Lost;
    if(n==1)return Effect::Select;
    if(!(tx&Signed))return Effect::Visual;
    if(format==5&&(tx&CanSendKnee)){
        if(!(rx&Signed))return Effect::Deferred;
        if(rx&Knee)return Effect::Follow;
    }
    if(!(rx&Signed))return Effect::Lost;
    if(format==4||(format==6&&(tx&Leg)&&(rx&Leg)))return Effect::Follow;
    return Effect::Plain;
}
inline unsigned Routes(unsigned format,unsigned mask,bool sending){
    return mask&(Signed|(format==4?Thrown:format==5?(sending?CanSendKnee:Knee):format==6?Leg:0u));
}
inline std::vector<Delivery> Alphabet(unsigned format,bool host,bool legacy,const std::set<unsigned>& masks,Counts& c){
    std::set<unsigned> send,receive;
    for(auto mask:masks){send.insert(Routes(format,mask,true));receive.insert(Routes(format,mask,false));}
    const auto origin=host?hits::Origin::Host:hits::Origin::Guest;
    auto channel=std::make_unique<hits::Channel>(origin);
    channel->Pair({});
    const std::string_view label=host?"Standalone-r41-host-enemy-hit":"Standalone-r23-guest-enemy-hit";
    const auto secret=encounter_join::Hmac({},{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    std::set<std::tuple<unsigned,Effect,unsigned>> unique;
    std::vector<Delivery> out;
    for(unsigned n=1;n<=6;++n)for(bool withdraw:{false,true}){
        if((n==1&&format==2)||(withdraw&&(legacy||n<4||format!=5)))continue;
        auto raw=Publish(format,n,withdraw);
        if(n==6)raw.copyNumber=1; // Even an earlier authenticated stop wins.
        const Id sent=n==1?3035:n==2?3063:n==3?3148:n==4?3164:3249;
        for(unsigned tx:send)for(unsigned rx:receive)for(unsigned gap=0;gap<(host?4u:3u);++gap){
            if(format==4&&!(tx&Thrown)&&n<4)continue; // No contact to send.
            const auto key=Hit(format,host,static_cast<unsigned>(++c.wires),0);
            auto wire=cr::Encode(secret,key,raw,tx&Signed,sent,tx&CanSendKnee,tx&Leg);
            if(legacy){
                wire[112]=wire[113]=0;
                const auto tag=encounter_join::Hmac(secret,std::span(wire).first(144));
                std::copy(tag.begin(),tag.end(),wire.begin()+144);
            }
            const auto code=format==5||format==6?(n==1||withdraw||!(tx&(format==5?CanSendKnee:Leg))?3u:format):format;
            Require(wire[3]==unsigned('0')+code,"sender chose wrong format");
            const auto expected=Meaning(format,n,withdraw,tx,rx,gap==0);
            const bool allowed=expected!=Effect::Lost;
            const bool stop=expected==Effect::End||expected==Effect::Withdraw;
            const cr::WoundAgreement support{!gap,bool(rx&Signed),bool(rx&Thrown),bool(rx&Knee),bool(rx&Leg)};
            cr::Key decoded;cr::Witness sample;
            if(cr::Decode(secret,wire,decoded,sample,support)!=allowed){
                std::cerr<<"format "<<format<<" copy "<<n<<" tx "<<tx<<" rx "<<rx<<" gap "<<gap
                         <<" expected "<<unsigned(expected)<<" host "<<host<<" legacy "<<legacy<<" withdrawal "<<withdraw<<"\n";
                throw std::runtime_error("wrong permission for a validated packet");
            }
            if(allowed){
                Require(decoded==key&&sample.copyNumber==(legacy?0:raw.copyNumber)&&bool(sample.endTick)==(expected==Effect::End)&&
                    sample.withdrawn==withdraw&&sample.deferred.Valid()==(expected==Effect::Deferred)&&
                    sample.window.Valid()==(expected==Effect::Plain||expected==Effect::Follow),"grant or stop changed on wire");
            }else ++c.refused;
            if(stop&&(gap||!(rx&Signed)))++c.gaps;
            // Exercise the real outer gates too. A fresh-but-unready link,
            // an aged link and missing host reactions are distinct.
            Bind(cr::ledger,key,format==4);
            channel->Link(key.scope,!host,gap==2?at-501:at,gap!=1,gap!=3,false,false,
                rx&Signed,rx&Thrown,true,rx&(Knee|Leg),rx&Leg,40);
            auto damaged=wire;damaged[94]^=1;
            Require(channel->Receive(damaged,at),"wrong direction");
            bool seen{};
            cr::ledger.Present(key.scope,at,[&](const cr::Row& r){seen=true;return r.playback;});
            Require(!seen&&channel->Receive(wire,at),"unauthenticated packet admitted");
            cr::ledger.Present(key.scope,at,[&](const cr::Row& r){
                seen=true;
                Require(r.latestCopy==(legacy?0:raw.copyNumber),"channel lost the evaluated copy number");
                Require(r.key==key&&bool(r.peer.endTick)==(expected==Effect::End)&&r.kneeWithdrawn==withdraw&&
                    r.peer.window.Valid()==(expected==Effect::Plain||expected==Effect::Follow),"channel changed stop or grant");
                return r.playback;
            });
            Require(seen==(allowed&&n!=1),"channel discarded an end or granted during gap");
            if(stop){
                auto invalid=wire;
                invalid[112]=0;invalid[113]=0xa0; // A stop cannot skip sequence validation.
                const auto tag=encounter_join::Hmac(secret,std::span(invalid).first(144));
                std::copy(tag.begin(),tag.end(),invalid.begin()+144);
                cr::Witness ignored;
                Require(!cr::Decode(secret,invalid,decoded,ignored,support),"invalid signed stop accepted");
            }
            if(unique.emplace(n,expected,code).second)out.push_back({0,n,0,expected,sample});
        }
    }
    out.push_back({0,0,0,Effect::Settle,{}});
    return out;
}

// Only the first evaluation selects a route. A waiting knee may get an
// ordinary timer on a later authorized copy. A stop is absorbing except
// for the owner's subsequent animation end. Two serials share one life.
struct HitState {
    Effect phase{};
    bool settled{},issued{};
    auto operator<=>(const HitState&)const=default;
    bool Seen()const{return phase!=Effect::Lost;}
    bool Stopped()const{return phase==Effect::End||phase==Effect::Withdraw;}
    void Apply(Effect input,bool replaced){
        if(input==Effect::Settle){settled=true;return;}
        if(input==Effect::Lost||phase==Effect::End)return;
        if(input==Effect::End||input==Effect::Withdraw){phase=input;return;}
        if(phase==Effect::Deferred&&!replaced&&(input==Effect::Plain||input==Effect::Follow))phase=Effect::Plain;
        if(!Seen()||phase==Effect::Select)phase=input;
    }
};
struct World {
    HitState hit[2]{};
    unsigned sender{},observer{};
    // Keep the grant order as well as the decision in the single-hit
    // projection. In the joint graph, ownership and settlement are the
    // only state shared between the two serials.
    unsigned first{},highest{};
    auto operator<=>(const World&)const=default;
    bool Replaced(unsigned i)const{return !i&&hit[1].settled;}
    bool MayStart(unsigned i)const{
        const auto& h=hit[i];
        return h.settled&&!h.issued&&!Replaced(i)&&
            (h.phase==Effect::Plain||(h.phase==Effect::Follow&&(i||!hit[1].Seen())));
    }
    void Apply(const Delivery& e,bool single){
        if(e.effect==Effect::Reconnect){sender+=e.sides&1;observer+=e.sides>>1;return;}
        if(e.effect==Effect::Service){
            for(unsigned i:{0u,1u})if(MayStart(i))hit[i].issued=true;
            return;
        }
        if(single&&!hit[0].Stopped()&&(e.effect==Effect::Plain||e.effect==Effect::Follow||
           e.effect==Effect::Visual||e.effect==Effect::Deferred)){
            if(!first)first=e.number;
            highest=(std::max)(highest,e.number);
        }
        hit[e.hit].Apply(e.effect,hit[e.hit].settled&&Replaced(e.hit));
    }
};
struct Replay {
    cr::Ledger& book;
    unsigned count;
    bool legacy;
    std::array<unsigned,2> formats;
    std::array<cr::Key,2> keys{};
    World state{};
    Counts& totals;
    void Deliver(const Delivery& e){
        if(e.effect==Effect::Service)Check(true);
        else if(e.effect==Effect::Settle){
            if(!state.hit[e.hit].settled)Bind(book,keys[e.hit],formats[e.hit]==4);
        }else if(e.effect!=Effect::Lost&&e.effect!=Effect::Reconnect){
            if(state.hit[e.hit].Stopped()&&e.number<4)++totals.delayed;
            book.Peer(keys[e.hit],e.sample,at,20,38+state.observer*2);
        }
        state.Apply(e,count==1);
    }
    void Check(bool reserve){
        unsigned seen{};
        book.Present(keys[0].scope,at,[&](const cr::Row& row){
            const unsigned i=row.key==keys[0]?0u:1u;
            Require(i<count&&row.key==keys[i]&&!(seen&(1u<<i)),"wrong hit on shared life");
            seen|=1u<<i;
            const auto& h=state.hit[i];
            const bool stop=row.peer.endTick||row.kneeWithdrawn;
            Require(stop==h.Stopped()&&bool(row.peer.endTick)==(h.phase==Effect::End),"stop lost or crossed hits");
            if(stop)++totals.stops;
            auto p=row.playback;
            Require(p.nativeRequested==h.issued,"lost or duplicated request");
            const bool can=state.MayStart(i);
            const auto request=cr::OrdinaryStun(row,p,at,20);
            Require(request.Valid()==can&&!cr::OrdinaryStun(row,p,at+126,20).Valid()&&
                cr::OrdinaryStun(row,p,at+125,20).Valid()==can,"grant without agreement or wrong admission");
            if(can&&count==1){
                const unsigned ceiling=3921-20-(state.first-2)*85;
                Require(request.milliseconds<=ceiling&&request.milliseconds>=3921-20-(state.highest-2)*85,
                    "grant changed the published time range");
            }
            if(can){
                Require(row.OwnerStun()==(h.phase==Effect::Follow)&&request.milliseconds<=3901,"wrong playback route");
                if(reserve){
                    Id through{};
                    Require(row.OwnerStun()?book.FollowCurrent(row,p,at,through,cr::Ledger::Decision::First)==cr::Ledger::Permit::Yes:
                        book.ReserveNative(row),"first reservation refused");
                    p.nativeRequested=true;p.stunReceipt.tick=at;p.stunReceipt.requested=request;++totals.issued;
                }
            }
            if(!reserve&&h.issued&&!(legacy&&formats[i]==5&&h.phase==Effect::Follow)){
                Id through{};
                const bool retry=h.phase==Effect::Follow&&(i||(!state.hit[1].Seen()&&!state.hit[1].settled));
                const auto allowed=book.FollowCurrent(row,p,at+16,through,cr::Ledger::Decision::Retry);
                Require((allowed==cr::Ledger::Permit::Yes)==retry,"retry or cleanup crossed a stop");
                if(retry)++totals.retries;
            }
            return p;
        });
        for(unsigned i=0;i<count;++i){
            const auto& h=state.hit[i];
            Require(bool(seen&(1u<<i))==(h.settled&&h.Seen()&&h.phase!=Effect::Select),"missing or premature settlement");
        }
    }
};
inline void Run(){
    Counts c;
    auto book=std::make_unique<cr::Ledger>();
    infected_archetype::registry.Begin(31);
    infected_archetype::registry.Observe(31,clicker,encounter_start::Sid("infected-clicker"));
    unsigned room{};
    for(bool host:{false,true}){
        const auto permissions=Connections(host,c);
        for(bool legacy:{false,true}){
            std::array<std::vector<Delivery>,7> packets;
            for(unsigned i=1;i<=6;++i)packets[i]=Alphabet(i,host,legacy,permissions,c);
            for(unsigned a=1;a<=6;++a)for(unsigned b=0;b<=6;++b){
                // Clicker layers and human firearm wounds belong to different
                // recipes. Pair only compatible serials on the very same life.
                if(b&&((a<=2)!=(b<=2)))continue;
                auto events=packets[a];
                for(auto e:packets[b]){e.hit=1;events.push_back(e);}
                for(unsigned sides:{1u,2u,3u})events.push_back({0,0,sides,Effect::Reconnect,{}});
                events.push_back({0,0,0,Effect::Service,{}});
                Explore(World{},events,[&](World next,const Delivery& e,const auto& path){
                    const unsigned limit=b?1:2;
                    if(e.effect==Effect::Reconnect&&(((e.sides&1)&&next.sender==limit)||((e.sides&2)&&next.observer==limit)))return next;
                    if(b)++c.two;else ++c.one;
                    if(legacy)++c.old;
                    ++room;
                    Replay test{*book,b?2u:1u,legacy,{a,b},{},{},c};
                    test.keys={Hit(a,host,room,0),Hit(b,host,room,1)};
                    for(auto index:path)test.Deliver(events[index]);
                    test.Check(false);
                    const auto before=next;
                    next.Apply(e,!b);
                    if(before==next)++c.loops;
                    Require(test.state==next,"history replay changed reference state");
                    return next;
                });
            }
        }
    }
    Require(c.offers==19440&&c.wires==3157&&c.two==2105018&&c.one&&c.old&&c.stops&&c.issued&&c.gaps&&c.refused&&c.delayed&&c.retries&&c.loops,"incomplete stun graph");
    std::cout<<"PASS r746 "<<c.offers<<" offer and acknowledgement transitions, "<<c.wires<<" signed channel cases, "
             <<c.refused<<" denied, "<<c.gaps<<" stops during gaps\n";
    std::cout<<"PASS r746 "<<c.one<<" one-stun transitions, "<<c.two<<" two-stun transitions, "
             <<c.old<<" legacy, "<<c.loops<<" self-loops, "<<c.delayed<<" delayed after stop, "
             <<c.stops<<" stops, "<<c.issued<<" starts, "<<c.retries<<" retry reservations\n";
}
}
