#pragma once
#include "bystander_pair.hpp"
#include "world-sync/native-enemy-candidate-v15/wire.hpp"
#include "world-sync/native-enemy-candidate-v15/pose_wire.hpp"
#include <bit>
#include <deque>
#include <mutex>
#include <optional>

namespace standalone::bystander {
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned PayloadBytes=184,TagBytes=32;
inline constexpr unsigned TicketPayloadBytes=PayloadBytes+40;
inline bool Marker(Bytes b){return b.size()>=4&&b[0]=='N'&&b[1]=='B'&&b[2]=='P'&&(b[3]=='1'||b[3]=='2');}
inline bool Valid(const Frame& f){
    const auto& s=f.move;
    return f.sequence&&s.target&&s.action&&s.action<=s.stage&&s.stage<=f.sequence&&s.move&&
        s.victim<2&&std::isfinite(f.elapsed)&&f.elapsed>=0&&ValidPose(f.infected)&&ValidPose(s.reference)&&
        std::all_of(s.seconds.begin(),s.seconds.end(),[](float t){return t==0||Duration(t);})&&
        (!s.solved||(s.enemyMove&&s.clips[0]&&s.clips[1]&&Duration(s.seconds[0])&&Duration(s.seconds[1])));
}
inline auto Encode(const nr_enemy::Link& link,const Frame& f,bool ack,unsigned age,bool withTicket=false){
    nr_enemy::pose::Out w;
    const auto& s=f.move;
    w.Put(withTicket?0x3250424e:0x3150424e,4);w.Put(ack,1);w.Put((s.victim<<2)|(s.solved?2u:0u)|(f.released?1u:0u),1);
    w.Put(s.target.occurrence,2);
    w.Put(link.hostBoot,8);w.Put(link.joinBoot,8);w.Put(link.run,4);w.Put(link.encounter,4);
    for(Id id:{f.sequence,s.action,s.stage,s.target.spawner,s.target.host,s.target.guest,s.move,s.enemyMove,s.clips[0],s.clips[1]})w.Put(id,8);
    const auto number=[&](float n){w.Put(std::bit_cast<std::uint32_t>(n),4);};
    number(s.seconds[0]);number(s.seconds[1]);number(f.elapsed);w.Put(age,4);
    for(const auto* p:{&s.reference,&f.infected}){
        for(unsigned i=0;i<3;++i)number(p->position[i]);
        for(float n:p->rotation)number(n);
    }
    if(withTicket){
        w.Put(s.ticket.allocation,8);w.Put(s.ticket.playerWire,8);w.Put(s.ticket.infectedWire,8);
        for(auto generation:s.ticket.generation)w.Put(generation,4);
        number(s.ticket.observedVictimPhase);number(s.ticket.referencePhase);
    }
    return w.bytes;
}
struct Received {Frame frame{};Id at{};unsigned queueMs{};};
inline bool FreshRunnerSample(const Received& row,Id now,Id transitMs,Id lifetime){
    return row.at&&now>=row.at&&transitMs<=lifetime&&row.queueMs<=lifetime-transitMs&&
           now-row.at<=lifetime-transitMs-row.queueMs;
}
inline bool Decode(Bytes b,const nr_enemy::Link& link,Received& incoming){
    if(!Marker(b)||b.size()!=(b[3]=='2'?TicketPayloadBytes:PayloadBytes))return false;
    nr_enemy::pose::In r{b};
    r.Get(4);
    if(r.Get(1)!=static_cast<unsigned>(!link.host))return false;
    auto& f=incoming.frame;auto& s=f.move;
    const auto flags=r.Get(1);
    if(flags>7)return false;
    s.victim=unsigned(flags>>2);s.solved=(flags&2)!=0;f.released=(flags&1)!=0;
    s.target.occurrence=static_cast<std::uint16_t>(r.Get(2));
    if(r.Get(8)!=link.hostBoot||r.Get(8)!=link.joinBoot||r.Get(4)!=link.run||r.Get(4)!=link.encounter)return false;
    for(Id* id:{&f.sequence,&s.action,&s.stage,&s.target.spawner,&s.target.host,&s.target.guest,&s.move,&s.enemyMove,&s.clips[0],&s.clips[1]})*id=r.Get(8);
    const auto number=[&]{return std::bit_cast<float>(static_cast<std::uint32_t>(r.Get(4)));};
    s.seconds={number(),number()};f.elapsed=number();incoming.queueMs=static_cast<unsigned>(r.Get(4));
    for(auto* p:{&s.reference,&f.infected}){
        for(unsigned i=0;i<3;++i)p->position[i]=number();
        for(auto& n:p->rotation)n=number();
    }
    if(b[3]=='2'){
        s.ticket.allocation=r.Get(8);s.ticket.playerWire=r.Get(8);s.ticket.infectedWire=r.Get(8);
        for(auto& generation:s.ticket.generation)generation=static_cast<std::uint32_t>(r.Get(4));
        s.ticket.observedVictimPhase=number();s.ticket.referencePhase=number();
        const auto validPhase=[](float p){return p==-1.f||(p>=0.f&&p<=1.f);};
        if(!s.ticket.allocation||s.ticket.allocation>s.stage||!s.ticket.generation[0]||
           (s.solved&&!s.ticket.generation[1])||!validPhase(s.ticket.observedVictimPhase)||!validPhase(s.ticket.referencePhase))return false;
    }
    return Valid(f);
}
// The existing peer transport sends current roots every frame. START and END
// are also retained for acknowledgment, including a short action between sends.
class Channel {
    std::mutex mutex_;
    Id scope_{},highest_{},sent_{},lastRetry_{};
    Received latest_{},ack_{};
    std::deque<Received> edges_,incoming_;
    bool Select(Id scope){
        if(!scope||scope<scope_)return false;
        if(scope!=scope_){scope_=scope;highest_=sent_=lastRetry_=0;latest_=ack_={};edges_.clear();incoming_.clear();}
        return true;
    }
public:
    void Publish(Id scope,Id now,const Frame& f,bool edge){
        if(!Valid(f))return;
        std::lock_guard lock(mutex_);
        if(!Select(scope)||f.sequence<=latest_.frame.sequence)return;
        latest_={f,now};
        if(edge){
            if(edges_.size()==64)edges_.pop_front();
            edges_.push_back(latest_);
        }
    }
    template<class Verify> bool Receive(Bytes bytes,const nr_enemy::Link& link,Id scope,Id now,Verify verify,bool withTicket=false){
        Received row{};row.at=now;
        if(!link.Fresh(now)||!Marker(bytes)||(bytes[3]=='2'&&!withTicket))return false;
        const unsigned size=bytes[3]=='2'?TicketPayloadBytes:PayloadBytes;
        if(bytes.size()!=size+TagBytes||!verify(bytes.first(size),bytes.last(TagBytes))||!Decode(bytes.first(size),link,row))return false;
        std::lock_guard lock(mutex_);
        if(!Select(scope))return false;
        const auto& f=row.frame;
        if(!link.host){
            // Acknowledgment is cumulative. A new state supersedes any older edge.
            if(f.sequence>latest_.frame.sequence)return false;
            while(!edges_.empty()&&edges_.front().frame.sequence<=f.sequence)edges_.pop_front();
            return true;
        }
        if(f.sequence<=highest_){if(!ack_.frame.sequence)ack_=row;return true;}
        highest_=f.sequence;ack_=row;
        if(!incoming_.empty()&&incoming_.back().frame.move.stage==f.move.stage&&
           incoming_.back().frame.released==f.released)incoming_.back()=row;
        else{if(incoming_.size()==64)incoming_.pop_front();incoming_.push_back(row);}
        return true;
    }
    std::optional<Received> Pop(Id scope){
        std::lock_guard lock(mutex_);
        if(!Select(scope)||incoming_.empty())return {};
        auto row=incoming_.front();incoming_.pop_front();return row;
    }
    template<class Sign,class Send> void SendFrames(const nr_enemy::Link& link,Id scope,Id now,Sign sign,Send transmit,bool withTicket=false){
        if(!link.Fresh(now))return;
        std::array<Received,2> send{};unsigned count{};
        {
            std::lock_guard lock(mutex_);if(!Select(scope))return;
            if(link.host){if(ack_.frame.sequence){send[count++]=ack_;ack_={};}}
            else{
                if(!edges_.empty()&&(!lastRetry_||now-lastRetry_>=35)){
                    send[count++]=edges_.front();lastRetry_=now;
                }
                if(latest_.frame.sequence>sent_){
                    if(!count||send[0].frame.sequence!=latest_.frame.sequence)send[count++]=latest_;
                    sent_=latest_.frame.sequence;
                }
            }
        }
        for(unsigned i=0;i<count;++i){
            const auto& row=send[i];
            auto packet=Encode(link,row.frame,link.host,static_cast<unsigned>((std::min<Id>)(now>=row.at?now-row.at:0,UINT32_MAX)),
                               withTicket&&row.frame.move.ticket.allocation);
            const auto mac=sign(Bytes(packet));packet.insert(packet.end(),mac.begin(),mac.end());transmit(Bytes(packet));
        }
    }
};
inline Channel channel;
}
