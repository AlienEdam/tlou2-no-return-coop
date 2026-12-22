#pragma once
#include "holdout_start.hpp"
#include "assault_director.hpp"

namespace wave_stage_tests {
using holdout_start_tests::Id;
using holdout_start_tests::Bytes;
using holdout_start_tests::Packet;
using holdout_start_tests::Wire;
using holdout_start_tests::limit;
namespace m=standalone::r97_melee;
namespace ad=standalone::assault_director;
namespace ej=encounter_join;

// The offer and echo ride the already retried board decision. Lose the
// first reply and require the same negotiation on the repeated start.
inline void Board(bool modern){
    ej::Session host(ej::Role::Host,1),guest(ej::Role::Join,2);
    ej::BoardState board{true,{},2};
    ej::JoinLatch latch;
    ej::Signer signer(ej::Digest{});
    auto fresh=[&]{return board;};
    auto sink=[](const ej::Message&){};
    auto transfer=[&](const ej::Message& from){
        auto wire=signer.Sign(from);ej::Message to;
        Check(signer.Authentic(wire)&&ej::Decode(Bytes(wire).first(ej::PayloadBytes),to),"signed board message");
        return to;
    };
    ej::Message hello{};hello.sender=1;hello.receiver=2;
    guest.Receive(transfer(hello),1,&latch,fresh,sink);
    hello.sender=2;hello.receiver=1;hello.role=ej::Role::Join;
    host.Receive(transfer(hello),2,nullptr,fresh,sink);
    host.BeginStart(0,false,board,10);
    auto sendStart=[&](Id now){
        host.Tick(now,true,board,nullptr,[&](ej::Message msg){
            if(msg.type!=ej::Type::Start)return;
            Check(msg.loaded,"stage offer on every Start");
            msg.loaded=modern;
            guest.Receive(transfer(msg),now,&latch,fresh,[&](const ej::Message& reply){
                Check(reply.loaded==modern,"only echo a supported offer");
                if(now>20)host.Receive(transfer(reply),now+1,nullptr,fresh,sink);
            });
        });
    };
    sendStart(20);
    Check(latch.Begin()&&!host.SupportsWaveStages(),"no support from a lost reply");
    latch.Finish(40);guest.Tick(50,true,board,&latch,sink);
    sendStart(240);
    Check(guest.Following()&&host.Following()&&host.SupportsWaveStages()==modern&&
          guest.SupportsWaveStages()==modern,"stage support belongs to accepted start");
    ++hello.sender;host.Receive(transfer(hello),250,nullptr,fresh,sink);
    Check(!host.SupportsWaveStages(),"replacement guest cannot inherit support");
    host.BeginStart(1,false,board,260);
    Check(!host.SupportsWaveStages(),"next board starts unnegotiated");
}

struct Profile {Id lag[2];bool reorder,duplicate;};
constexpr Profile routes[]{{{16,16},false,false},{{150,150},true,false},
                           {{750,750},true,true},{{20,450},true,true},{{450,20},false,true}};
constexpr unsigned width=8,masks=1u<<width;
struct Stats {Id runs{},dropped{},duplicates{},overtakes{},maxMs{},retries{},periodic{},held{},guards{};};
struct Network {
    struct Flight {Id at,order;unsigned source;Packet bytes;};
    Profile route;
    unsigned mask;
    Stats& stats;
    std::vector<Flight> queue{};
    Id order{},highest[2]{};
    unsigned used{};
    void Send(unsigned from,Id now,Bytes data,bool inWindow){
        ++order;
        if(inWindow&&used<width&&(mask&(1u<<used++))){++stats.dropped;return;}
        const Id at=now+route.lag[from]+(route.reorder&&order%3==1?416:0);
        queue.push_back({at,order,from,{data.begin(),data.end()}});
        if(route.duplicate){
            queue.push_back({at+272,order,from,{data.begin(),data.end()}});++stats.duplicates;
        }
    }
    template<class Deliver> void Drain(Id now,Deliver deliver){
        for(std::size_t i=0;i<queue.size();){
            if(queue[i].at>now){++i;continue;}
            const auto& p=queue[i];
            if(p.order<highest[p.source])++stats.overtakes;
            highest[p.source]=(std::max)(highest[p.source],p.order);
            deliver(1-p.source,p.bytes);
            queue.erase(queue.begin()+i);
        }
    }
};
inline Id Serial(const Packet& p){
    Check(p.size()==72&&p[6]==0xfe,"signed Holdout state");
    Id result{};std::memcpy(&result,p.data()+32,8);return result;
}

// Reference model: each seat knows only the maximum stage delivered from
// the other. Both timers must end, then guest commits before host. Only the
// host's success and an empty guest roster can complete the guest.
struct Seat {
    m::Messages channel{m::Stream::PlayerDodges};
    unsigned phase{},seen{},ack{};
    Id version{},target{},timer{},last{},catalogue{};
    bool isHost{},up{true};
    void Connect(nr_enemy::Link room,bool live){
        room.host=isHost;room.connected=up;
        auto next=room;next.connected=live;
        channel.HoldoutLink(version,room,next,true,true);
        if(live!=up){++version;up=live;last=catalogue=0;}
    }
};
inline void Defense(Profile route,unsigned mask,unsigned window,Stats& stats){
    Network net{route,mask,stats};
    nr_enemy::Link room{1,2,1,1,1,true,false,true};Wire wire(room);
    Seat seats[2];
    auto& host=seats[0];auto& guest=seats[1];
    host.isHost=true;host.version=12;guest.version=18;
    host.target=50;guest.target=48;
    host.timer=window%2?704:512;guest.timer=window%2?512:704;
    for(auto& s:seats)s.Connect(room,true);
    Id commit{},win{},clear{},complete{};
    unsigned settled{};
    for(Id now=16;now<=32000;now+=16){
        // Cover setup before either seat has seen any stage, plus an
        // independent loss of presence on the host's exact winning frame.
        if(now==16||now==176)seats[window%2].Connect(room,now==176);
        if(win&&now==win)host.Connect(room,false);
        if(win&&now==win+240)host.Connect(room,true);
        net.Drain(now,[&](unsigned i,const Packet& p){
            auto& s=seats[i];if(!s.up)return;
            const auto state=Serial(p);
            s.seen=(std::max)(s.seen,static_cast<unsigned>(state&255));
            s.ack=(std::max)(s.ack,static_cast<unsigned>(state>>40));
            wire.Receive(s.channel,s.version,!i,now,p);
        });
        for(unsigned i:{0u,1u}){
            auto& s=seats[i];
            if(now==32){
                Check(s.channel.HoldoutSession(s.version),"verified setup with or without presence");
                s.channel.PrepareHoldout(s.version,s.target);
                s.phase=1;
            }
            if(now>=s.timer&&s.phase<3){
                const bool expected=s.up&&s.seen>=(i?2u:3u);
                const bool start=!s.channel.WaitHoldout(s.version,!i,now,limit,s.up);
                Check(start==expected,"actual countdown diverged from model");
                s.phase=start?3:2;
                if(start&&i){
                    Check(now>=(std::max)(host.timer,guest.timer)&&s.channel.HoldoutGuestGoal(s.version)==host.target,
                          "only the host goal after both timers");
                    commit=now;
                }
                if(start&&!i){
                    Check(commit&&now>commit,"guest commits first");
                    win=now+448;clear=win+(route.duplicate?2400:64);
                }
            }
        }
        if(now==win){
            host.channel.FinishHoldout(host.version,now);
            host.phase=4;
        }
        if(guest.phase==3){
            using R=m::Messages::DefenseResult;
            const bool alive=!clear||now<clear;
            const auto want=guest.seen<4?R::Stock:alive?R::Wait:R::Complete;
            const auto actual=guest.channel.HoldoutProgress(guest.version,now,50,alive,limit,guest.up);
            Check(actual==want&&guest.channel.PairedHoldout(guest.version),"no unassigned birth, timeout or premature win");
            ++stats.guards;
            if(actual==R::Wait)++stats.held;
            if(actual==R::Complete){
                Check(win&&now>=clear&&!complete,"single clear finish");
                complete=now;
                guest.channel.FinishHoldout(guest.version,now);guest.phase=4;
            }
        }
        for(unsigned i:{0u,1u}){
            auto& s=seats[i];if(!s.up||!s.phase)continue;
            const bool periodic=!s.catalogue||now-s.catalogue>=2000;
            const bool retry=s.last&&s.ack<s.phase&&now-s.last>=125;
            const auto packet=wire.Send(s.channel,s.version,!i,now);
            if(periodic)s.catalogue=now;
            Check(!packet.empty()||(!retry&&!periodic),"unacknowledged retry or periodic state missing");
            if(packet.empty())continue;
            Check(Serial(packet)==((Id{s.seen}<<40)|(s.target<<8)|s.phase),"signed state and cumulative receipt match model");
            if(retry)++stats.retries;
            if(periodic&&s.ack==4&&s.seen==4){++stats.periodic;settled|=1u<<i;}
            s.last=now;
            const bool active=window==0||(window==1&&now>=512)||(window==2&&commit)||(window==3&&win&&now>=win);
            net.Send(i,now,packet,active);
        }
        if(complete&&net.used==width&&settled==3){
            ++stats.runs;stats.maxMs=(std::max)(stats.maxMs,complete-win);
            return;
        }
    }
    Check(false,"Holdout did not reach acknowledged success within 32 seconds");
}


inline void Assault(Profile route,unsigned mask,unsigned window,Stats& stats){
    Network net{route,mask,stats};
    constexpr ad::Scope room{1,2,1,1};
    constexpr Id map=217;
    using Site=ad::Site;
    using A=ad::Answer;
    auto host=std::make_unique<ad::Director>(),guest=std::make_unique<ad::Director>();
    host->Link(room,true,true);guest->Link(room,false,true);
    nr_enemy::Signer signer(ej::Digest{});
    auto sign=[&](Bytes b){return signer.Mac(b);};
    auto verify=[&](Bytes b,Bytes tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    unsigned seen[2]{},acked[2]{},entered{},left{},periodic{};
    Id firstSuccess{};
    // The reference holds the maximum delivered phase per ordinal. A later
    // recovery or win covers all earlier polls, even if Active never arrived.
    for(Id now=16;now<=32000;now+=16){
        const unsigned wave=now<784?1:2;
        if(now==16||now==784)host->Gate(room,map,wave==1?Site::First:Site::Next,wave,0,now);
        if(now==272||now==1040){
            host->Birth(room,wave,100+wave,now);
            host->Hud(room,map,{standalone::assault_waves::Kind::Opening,1,1},now);
        }
        if(now==528||now==1296)host->Gate(room,map,Site::InRecovery,wave,0,now);
        if(now==1552)host->Gate(room,map,Site::InSuccess,wave,0,now);
        net.Drain(now,[&](unsigned i,const Packet& p){
            Check(p.size()==ad::PayloadSize+32,"wave packet size");
            const auto index=p[4]-1;
            Check(index==0||index==1,"known wave ordinal");
            auto& phase=i?seen[index]:acked[index];
            phase=(std::max)(phase,static_cast<unsigned>(p[6]));
            if(i)Check(p[3]=='1'&&guest->ReceivePacket(p,room,true,true,verify),"signed host wave accepted");
            else Check(p[3]=='3'&&host->ReceiveAck(p,room,verify),"signed guest wave receipt accepted");
        });
        const unsigned slots=now>=1440?2:now>=384?1:0;
        if(entered==left&&entered<2){
            const bool open=seen[entered]>=3||(seen[entered]==2&&slots>entered);
            Check(guest->Gate(room,map,entered?Site::Next:Site::First,entered+1,slots,now)==(open?A::Allow:A::Wait),
                  "entry follows host membership or later recovery");
            if(open)++entered;
        }
        if(entered>left){
            const bool close=seen[left]>=3;
            Check(guest->Gate(room,map,Site::Poll,entered,slots,now)==(close?A::Allow:A::Wait),"wave exit follows recovery");
            if(close)++left;
        }
        if(entered==2){
            const bool success=seen[1]==4;
            Check(guest->Gate(room,map,Site::EventSuccess,2,slots,now)==
                  (firstSuccess?A::Consumed:success?A::Allow:A::Wait),"only one signed host success");
            if(success&&!firstSuccess)firstSuccess=now;
        }
        for(unsigned i:{0u,1u}){
            (i?guest:host)->SendPacket(room,now,sign,[&](Bytes p){
                const auto index=p[4]-1;
                Check(index==0||index==1,"wave send ordinal");
                const unsigned phase=index?(now>=1552?4u:now>=1296?3u:now>=1040?2u:1u):
                                           (now>=528?3u:now>=272?2u:1u);
                Check(p[6]==(i?seen[index]:phase),"snapshot or receipt reflects latest stage");
                if(!i&&acked[index]==phase&&phase==(index?4u:3u)){++stats.periodic;periodic|=1u<<index;}
                if(!i&&acked[index]<phase)++stats.retries;
                net.Send(i,now,p,now>=16+256*window);
                return true;
            });
        }
        if(firstSuccess&&net.used==width&&periodic==3){
            Check(entered==2&&left==2&&acked[0]==3&&acked[1]==4,"both completed waves acknowledged");
            ++stats.runs;stats.maxMs=(std::max)(stats.maxMs,firstSuccess-1552);return;
        }
    }
    Check(false,"wave stages did not converge");
}

inline void Receipts(){
    nr_enemy::Link room{1,2,1,1,1,true,false,true};
    Wire wire(room);m::Messages h{m::Stream::PlayerDodges},g{m::Stream::PlayerDodges};
    g.HoldoutLink(18,room,room,true,true);
    room.host=true;h.HoldoutLink(12,room,room,true,true);
    h.PrepareHoldout(12,50);g.PrepareHoldout(18,49);
    const auto first=wire.Send(h,12,true,100);
    const auto other=wire.Send(g,18,false,100);
    wire.Receive(h,12,true,120,other);wire.Receive(g,18,false,120,first);
    const auto reply=wire.Send(g,18,false,120);
    Check(Serial(reply)>>40==1,"explicit receipt");
    auto bad=reply;bad.back()^=1;wire.Receive(h,12,true,124,bad);
    Check(!wire.Send(h,12,true,128).empty()&&!wire.Send(h,12,true,253).empty(),"equal phase and bad receipt do not acknowledge");
    wire.Receive(h,12,true,254,reply);
    Check(wire.Send(h,12,true,378).empty()&&!wire.Send(h,12,true,2100).empty(),"slow down only after ack and include state in catalogue");
    Check(h.WaitHoldout(12,true,2101,limit),"waiting for guest");
    wire.Send(h,12,true,2101);wire.Receive(h,12,true,2102,reply);
    Check(!wire.Send(h,12,true,2226).empty(),"old ack cannot acknowledge Ready");
    auto gap=room;gap.connected=false;
    h.HoldoutLink(12,room,gap,true,true);h.HoldoutLink(13,gap,gap,false);
    Check(!h.HoldoutScope(13),"revoked while already absent");
    auto next=room;++next.run;h.HoldoutLink(13,gap,next,true,true);
    Check(wire.Send(h,14,true,2400).empty(),"no echo to the next room");

    const ad::Scope scope{1,2,1,1};
    auto host=std::make_unique<ad::Director>(),guest=std::make_unique<ad::Director>();
    host->Link(scope,true,true);guest->Link(scope,false,true);
    auto sign=[&](Bytes b){return wire.auth.Mac(b);};
    auto verify=[&](Bytes b,Bytes tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    host->Gate(scope,7,ad::Site::First,1,0,1);guest->Gate(scope,7,ad::Site::First,1,0,1);
    Packet state,ack;
    auto send=[&](Id now){return host->SendPacket(scope,now,sign,[&](Bytes b){state.assign(b.begin(),b.end());return true;});};
    Check(send(1)&&guest->ReceivePacket(state,scope,true,true,verify),"wave offered");
    Check(guest->SendPacket(scope,2,sign,[&](Bytes b){ack.assign(b.begin(),b.end());return true;}),"wave echoed");
    auto corrupt=ack;corrupt.back()^=1;
    Check(!host->ReceiveAck(corrupt,scope,verify)&&!host->ReceiveAck(state,scope,verify)&&
          !guest->ReceivePacket(ack,scope,true,true,verify)&&!guest->ReceiveAck(ack,scope,verify)&&
          !host->ReceiveAck(ack,{1,2,1,2},verify),"wave ack requires correct role, signature and scope");
    Check(send(126)&&host->ReceiveAck(ack,scope,verify)&&!send(251)&&send(2126),"wave fast retry and periodic refresh");
    host->Birth(scope,1,100,2200);
    Check(send(2200)&&host->ReceiveAck(ack,scope,verify)&&send(2325),"new serial in same phase still needs a receipt");
    guest->Link(scope,false,false);
    Check(guest->ReceivePacket(state,scope,true,true,verify)&&!guest->SendPacket(scope,2326,sign,[](Bytes){return true;}),
          "legacy wave peer gets no new reply");
    std::puts("PASS r742 signed stage negotiation, lost reply, forged and delayed acknowledgements, legacy and room controls");
}
inline void Report(const char* label,const Stats& s,unsigned windows){
    Check(s.runs==std::size(routes)*windows*masks&&s.dropped==s.runs*width/2&&s.duplicates&&s.overtakes&&s.periodic&&s.retries,
          "every loss mask exercised with reordering, duplication and periodic state");
    std::cout<<"PASS r742 "<<label<<" schedules="<<s.runs<<" dropped="<<s.dropped<<" duplicates="<<s.duplicates
             <<" overtakes="<<s.overtakes<<" maxFinishMs="<<s.maxMs<<" unconfirmedSends="<<s.retries
             <<" periodic="<<s.periodic<<" liveWaits="<<s.held<<" guardedPolls="<<s.guards<<"\n";
}
inline void Run(){
    Board(true);Board(false);Receipts();
    Stats defense{},waves{};
    for(const auto& route:routes)for(unsigned mask=0;mask<masks;++mask){
        for(unsigned w=0;w<4;++w)Defense(route,mask,w,defense);
        for(unsigned w=0;w<7;++w)Assault(route,mask,w,waves);
    }
    Check(defense.held&&defense.guards,"living enemies and missing credit exercised");
    Report("Holdout",defense,4);Report("Assault",waves,7);
}
}
