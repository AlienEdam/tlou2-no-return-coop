#pragma once
#include "paired_down.hpp"
#include "bystander_pair.hpp"
#include "knee_reaction.hpp"
#include "engaged_interrupt.hpp"
#include "terminal_tracks.hpp"
#include "grab.hpp"
#include "bystander_attack_option.hpp"
#include "lib/enemy/wire.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <bit>
#include <deque>
#include <mutex>
#include <optional>

namespace standalone::bystander {
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned PayloadBytes=184,TagBytes=32;
inline constexpr unsigned TicketPayloadBytes=PayloadBytes+40;
inline constexpr unsigned GrabPayloadBytes=TicketPayloadBytes+28;
inline bool ReferenceFormat(unsigned format){return format=='9'||format=='A';}
inline bool Marker(Bytes b){return b.size()>=4&&b[0]=='N'&&b[1]=='B'&&b[2]=='P'&&((b[3]>='1'&&b[3]<='8')||ReferenceFormat(b[3]));}
inline bool HostFormat(unsigned format){return format=='A'||format=='4'||format=='6'||format=='8';}
inline unsigned PayloadSize(unsigned format){
    if(ReferenceFormat(format))return TicketPayloadBytes+8;
    if(format=='1')return PayloadBytes;
    if(format>='7')return GrabPayloadBytes+8+64+16;
    if(format>='5')return GrabPayloadBytes+8;
    return format=='2'?TicketPayloadBytes:GrabPayloadBytes;
}
inline bool Valid(const Frame& f){
    const auto& s=f.move;
    return f.sequence&&s.target&&s.action&&s.action<=s.stage&&s.stage<=f.sequence&&s.move&&
        s.victim<2&&std::isfinite(f.elapsed)&&f.elapsed>=0&&ValidPose(f.infected)&&ValidPose(s.reference)&&
        std::all_of(s.seconds.begin(),s.seconds.end(),[](float t){return t==0||Duration(t);})&&
        (!s.solved||(s.enemyMove&&s.clips[0]&&s.clips[1]&&Duration(s.seconds[0])&&Duration(s.seconds[1])));
}
inline auto Encode(const nr_enemy::Link& link,const Frame& f,bool ack,unsigned age,bool withTicket=false,
                   bool withGrabRoots=false,bool hostOwned=false,bool withPlayerLayer=false,bool withTerminalRoles=false,bool withEscapeRoots=false,bool withReference=false){
    nr_enemy::pose::Out w;
    const auto& s=f.move;
    const bool measured=withGrabRoots&&withTicket&&GrabPairSample(f);
    const bool layer=withTicket&&withGrabRoots&&withPlayerLayer&&(f.playerLayer.Valid()||(hostOwned&&s.victim==1));
    const bool terminal=withTerminalRoles&&withPlayerLayer&&withGrabRoots&&withTicket&&ValidTerminalMeasurement(f)&&(s.victim==1||withEscapeRoots);
    const bool reference=withTicket&&withReference&&f.referencePhases.has_value();
    const unsigned format=reference?(hostOwned?'A':'9'):terminal?(hostOwned?'8':'7'):layer?(hostOwned?'6':'5'):hostOwned?'4':measured?'3':withTicket?'2':'1';
    w.Put((format<<24)|0x0050424eu,4);w.Put(ack,1);
    w.Put((f.measurementOnly?16u:0u)|(measured&&!reference?8u:0u)|(s.victim<<2)|(s.solved?2u:0u)|(f.released?1u:0u),1);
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
    if(reference){for(float phase:*f.referencePhases)number(phase);return w.bytes;}
    if(format>='3'){
        const auto player=measured?*f.grabbedPlayer:Pose{};
        for(unsigned i=0;i<3;++i)number(player.position[i]);
        for(float n:player.rotation)number(n);
    }
    if(layer||terminal){number(f.playerLayer.phase);number(f.playerLayer.seconds);}
    if(terminal){
        w.Put(f.terminalRoles->wire,8);w.Put(f.terminalRoles->render,8);
        for(unsigned i=0;i<2;++i){
            const auto& roles=*f.terminalRoles;number(roles.phase[i]);
            for(unsigned j=0;j<3;++j)number(roles.world[i].position[j]);
            for(float q:roles.world[i].rotation)number(q);
        }
    }
    return w.bytes;
}
struct Received {Frame frame{};Id at{};unsigned queueMs{};};
inline bool FreshRunnerSample(const Received& row,Id now,Id transitMs,Id lifetime){
    return row.at&&now>=row.at&&transitMs<=lifetime&&row.queueMs<=lifetime-transitMs&&
           now-row.at<=lifetime-transitMs-row.queueMs;
}
// Total age allowed for an owner measurement, travel included. Up to 20 ms one way keeps the original 150 ms.
// A slower link still gets 130 ms after arrival, so its proofs do not lapse between two packets.
inline constexpr Id BaseSampleLife=150,TravelAllowance=130;
inline Id SampleLife(Id transitMs){return BaseSampleLife+(transitMs>20?(std::min)(transitMs-20,TravelAllowance):0);}
inline bool FreshRunnerSample(const Received& row,Id now,Id transitMs){return FreshRunnerSample(row,now,transitMs,SampleLife(transitMs));}
inline bool Decode(Bytes b,const nr_enemy::Link& link,Received& incoming,bool allowProcessed=false){
    if(!Marker(b)||b.size()!=PayloadSize(b[3]))return false;
    nr_enemy::pose::In r{b};
    r.Get(4);
    const bool hostOwned=HostFormat(b[3]);
    const auto ack=r.Get(1);
    if(ack!=static_cast<unsigned>(link.host==hostOwned)&&!(allowProcessed&&ack==2&&link.host==hostOwned))return false;
    auto& f=incoming.frame;auto& s=f.move;
    const auto flags=r.Get(1);
    f.measurementOnly=(flags&16)!=0;
    if((flags&~16u)>(!ReferenceFormat(b[3])&&b[3]>='3'?15u:7u))return false;
    s.victim=unsigned((flags>>2)&1u);s.solved=(flags&2)!=0;f.released=(flags&1)!=0;
    f.grabbedPlayer.reset();f.terminalRoles.reset();
    s.target.occurrence=static_cast<std::uint16_t>(r.Get(2));
    if(r.Get(8)!=link.hostBoot||r.Get(8)!=link.joinBoot||r.Get(4)!=link.run||r.Get(4)!=link.encounter)return false;
    for(Id* id:{&f.sequence,&s.action,&s.stage,&s.target.spawner,&s.target.host,&s.target.guest,&s.move,&s.enemyMove,&s.clips[0],&s.clips[1]})*id=r.Get(8);
    const auto number=[&]{return std::bit_cast<float>(static_cast<std::uint32_t>(r.Get(4)));};
    s.seconds={number(),number()};f.elapsed=number();incoming.queueMs=static_cast<unsigned>(r.Get(4));
    for(auto* p:{&s.reference,&f.infected}){
        for(unsigned i=0;i<3;++i)p->position[i]=number();
        for(auto& n:p->rotation)n=number();
    }
    if(b[3]!='1'){
        s.ticket.allocation=r.Get(8);s.ticket.playerWire=r.Get(8);s.ticket.infectedWire=r.Get(8);
        for(auto& generation:s.ticket.generation)generation=static_cast<std::uint32_t>(r.Get(4));
        s.ticket.observedVictimPhase=number();s.ticket.referencePhase=number();
        const auto validPhase=[](float p){return p==-1.f||(p>=0.f&&p<=1.f);};
        if(!s.ticket.allocation||s.ticket.allocation>s.stage||!s.ticket.generation[0]||
           (s.solved&&!s.ticket.generation[1])||!validPhase(s.ticket.observedVictimPhase)||!validPhase(s.ticket.referencePhase))return false;
    }
    if(f.measurementOnly&&(s.victim!=1||!s.ticket.playerWire||!s.solved||ReferenceFormat(b[3])||
       (!f.released&&b[3]<'7')||terminal_tracks::Matches(s.clips)))return false;
    f.referencePhases.reset();
    if(ReferenceFormat(b[3])){
        f.playerLayer={};
        auto& phases=f.referencePhases.emplace();
        for(float& phase:phases){
            phase=number();
            if(!(phase==-1.f||(phase>=0.f&&phase<=1.f)))return false;
        }
        return r.ok&&r.at==b.size()&&Valid(f);
    }
    if(b[3]>='3'){
        Pose player{};
        for(unsigned i=0;i<3;++i)player.position[i]=number();
        for(auto& n:player.rotation)n=number();
        if(s.victim!=0&&b[3]<'5')return false;
        if(flags&8u){
            f.grabbedPlayer=player;
            if(!GrabPairSample(f))return false;
        }else if((!hostOwned&&b[3]<'5')||player!=Pose{})return false;
    }
    f.playerLayer={};
    if(b[3]>='5'){
        f.playerLayer={number(),number()};
        if(f.playerLayer.Valid()){
            if(!s.clips[0]||f.released)return false;
        }else if(f.playerLayer.phase!=-1.f||f.playerLayer.seconds!=0.f||(b[3]<'7'&&!hostOwned)||(s.victim!=1&&(b[3]<'7'||!StandingEscapePair(s))))return false;
    }
    f.terminalRoles.reset();
    if(b[3]>='7'){
        auto& measured=f.terminalRoles.emplace();measured.wire=r.Get(8);measured.render=r.Get(8);
        for(unsigned i=0;i<2;++i){
            measured.phase[i]=number();
            for(unsigned j=0;j<3;++j)measured.world[i].position[j]=number();
            for(float& q:measured.world[i].rotation)q=number();
        }
        if(!ValidTerminalMeasurement(f))return false;
    }
    return r.ok&&r.at==b.size()&&Valid(f);
}
// The existing peer transport sends current roots every frame. START and END
// are also retained for acknowledgment, including a short action between sends.
class Channel {
    bool hostOwned_{};
    std::mutex mutex_;
    Id scope_{},highest_{},sent_{},lastRetry_{};
    Stage grabStage_{};
    Id grabSince_{};
    Received latest_{},ack_{};
    // A release echo for an opted-in victim pair must pass the observer VM
    // before the owner treats it as a handback. A receipt is not a draw.
    Id processedRelease_{},echoedRelease_{},skippedRelease_{};
    Frame receivedStart_{},playedStart_{};
    static bool Follows(const Frame& start,const Frame& end){
        return start.sequence&&start.sequence<end.sequence&&!start.released&&!start.move.victim&&
            SameTerminal(start.move,end.move)&&start.move.move==end.move.move&&start.move.enemyMove==end.move.enemyMove;
    }
    static bool Deferred(Id scope,const Frame& f){
        return paired_down::Shared(scope)&&f.released&&!f.move.victim;
    }
    std::deque<Received> edges_,incoming_;
    void Engagement(Id scope,const Frame& frame,Id at,Id now)const{
        if(frame.measurementOnly||!scope||engaged::state.hostScope!=scope)return;
        const auto& m=frame.move;const auto& t=m.target;
        const auto grab=r28_grab::Classify(m.enemyMove);
        using S=engaged::Stage;
        const auto stage=grab==r28_grab::Phase::Escape?S::Escape:frame.released?S::End:
            r28_grab::Holds(grab)?S::Hold:m.victim==1&&terminal_tracks::Matches(m.clips)?S::LethalFinisher:S::Pair;
        engaged::state.Edge(scope,{t.spawner,t.occurrence,t.guest,t.host},hostOwned_,6u+unsigned(!hostOwned_),m.action,stage,at,now);
    }
    bool Select(Id scope){
        if(!scope||scope<scope_)return false;
        if(scope!=scope_){
            grabSince_=processedRelease_=echoedRelease_=skippedRelease_=0;receivedStart_=playedStart_={};
        }
        if(scope!=scope_){scope_=scope;highest_=sent_=lastRetry_=0;latest_=ack_={};edges_.clear();incoming_.clear();}
        return true;
    }
public:
    void Started(Id scope,const Frame& f){
        if(!paired_down::Shared(scope)||f.released||f.move.victim||!f.move.solved||!f.move.ticket.allocation)return;
        std::lock_guard lock(mutex_);
        if(scope_==scope&&f.sequence<=highest_&&f.sequence>playedStart_.sequence)playedStart_=f;
    }
    void Processed(Id scope,const Frame& f,bool clean=true){
        if(!Deferred(scope,f))return;
        std::lock_guard lock(mutex_);
        if(scope_!=scope||f.sequence>highest_||f.sequence<=processedRelease_||f.sequence<=skippedRelease_)return;
        if(clean&&Follows(playedStart_,f))processedRelease_=f.sequence;
        else{skippedRelease_=f.sequence;++paired_down::skipped;}
        if(playedStart_.sequence<f.sequence)playedStart_={};
    }
    bool HandedBack(Id scope,Id wire){
        std::lock_guard lock(mutex_);
        return scope_==scope&&wire&&echoedRelease_==wire;
    }
    explicit Channel(bool hostOwned=false):hostOwned_(hostOwned){}
    void TracePacket(Id scope,const Frame& f,bool owner)const{
        if(!melee_trace::memory.load())return;
        const auto& s=f.move;const auto& t=s.ticket;
        static thread_local std::array<std::array<Id,8>,4> previousByDirection{};
        auto& previous=previousByDirection[(hostOwned_?2u:0u)+(owner?1u:0u)];
        const std::array<Id,8> key{scope,s.target.host,s.action,s.stage,t.playerWire,t.infectedWire,t.allocation,f.released};
        if(key==previous)return;
        previous=key;
        melee_trace::Edge(melee_trace::Ticket,static_cast<melee_trace::H>(8|(owner?2:0)|(f.released?4:0)),s.action,s.stage,
            {t.allocation,t.playerWire,t.infectedWire,melee_trace::Pack(t.generation[0],t.generation[1]),s.target.host},scope);
    }
    void Publish(Id scope,Id now,const Frame& f,bool edge){
        if(!Valid(f))return;
        std::lock_guard lock(mutex_);
        if(!Select(scope)||f.sequence<=latest_.frame.sequence)return;
        if(hostOwned_)Engagement(scope,f,now,now);
        TracePacket(scope,f,true);
        latest_={f,now};
        const auto& target=f.move.target;
        knee_reaction::OwnershipScan::Arrival({scope,target.spawner,target.occurrence,target.host,target.guest});
        if(edge){
            if(edges_.size()==64)edges_.pop_front();
            edges_.push_back(latest_);
        }
    }
    template<class Verify> bool Receive(Bytes bytes,const nr_enemy::Link& link,Id scope,Id now,Verify verify,bool withTicket=false,bool withGrabRoots=false,bool withPlayerLayer=false,bool withTerminalRoles=false,bool withEscapeRoots=false,bool withReference=false){
        Received row{};row.at=now;
        if(!link.Fresh(now)||!Marker(bytes)||HostFormat(bytes[3])!=hostOwned_||(bytes[3]>='5'&&!withPlayerLayer)||(bytes[3]>='7'&&!withTerminalRoles)||
           (bytes[3]!='1'&&!withTicket)||(bytes[3]>='3'&&!withGrabRoots))return false;
        if(ReferenceFormat(bytes[3])&&!withReference)return false;
        const unsigned size=PayloadSize(bytes[3]);
        if(bytes.size()!=size+TagBytes||!verify(bytes.first(size),bytes.last(TagBytes))||!Decode(bytes.first(size),link,row,paired_down::Shared(scope)))return false;
        if(row.frame.terminalRoles&&row.frame.move.victim==0&&!withEscapeRoots)return false;
        if(link.host&&!row.frame.measurementOnly)row.frame.move.playerAttacksMode=ReadAttackMode(scope,row.frame.move.action,true)?1:0;
        std::lock_guard lock(mutex_);
        if(!Select(scope))return false;
        const auto& f=row.frame;
        if(link.host==hostOwned_){
            // Acknowledgment is cumulative. A new state supersedes any older edge.
            if(f.sequence>latest_.frame.sequence)return false;
            if(bytes[4]==2&&(!Deferred(scope,f)||!f.move.ticket.allocation))return false;
            if(Deferred(scope,f)&&latest_.frame.sequence==f.sequence&&latest_.frame.released&&
               SameTerminal(latest_.frame.move,f.move)){
                if(bytes[4]==2)echoedRelease_=f.sequence;
                else ++paired_down::receipts;
            }
            while(!edges_.empty()&&edges_.front().frame.sequence<=f.sequence)edges_.pop_front();
            return true;
        }
        if(f.sequence<=highest_){if(!ack_.frame.sequence)ack_=row;return true;}
        if(Deferred(scope,f)&&!Follows(receivedStart_,f)){
            ++paired_down::skipped;return true; // Do not advance past a reordered START.
        }
        if(paired_down::Shared(scope)&&!f.released&&!f.move.victim)receivedStart_=f;
        if(link.host&&row.queueMs<=now)Engagement(scope,f,now-row.queueMs,now);
        TracePacket(scope,f,false);
        highest_=f.sequence;ack_=row;
        // Track uninterrupted refreshes before queue coalescing or an ACK can hide a replacement.
        const auto& s=f.move;
        if(f.released||!f.terminalRoles||f.terminalRoles->wire!=f.sequence)grabSince_=0;
        else if(!grabSince_||!SameTerminal(grabStage_,s)||s.move!=grabStage_.move||s.enemyMove!=grabStage_.enemyMove||
                s.victim!=grabStage_.victim||s.ticket.playerWire!=grabStage_.ticket.playerWire||
                s.ticket.infectedWire!=grabStage_.ticket.infectedWire){grabStage_=s;grabSince_=f.sequence;}
        const auto& target=f.move.target;
        knee_reaction::OwnershipScan::Arrival({scope,target.spawner,target.occurrence,target.host,target.guest});
        if(!incoming_.empty()&&incoming_.back().frame.move.stage==f.move.stage&&
           incoming_.back().frame.released==f.released)incoming_.back()=row;
        else{if(incoming_.size()==64)incoming_.pop_front();incoming_.push_back(row);}
        return true;
    }
    bool CurrentGrab(Id scope,Id sequence){
        std::lock_guard lock(mutex_);
        return scope&&scope==scope_&&grabSince_&&sequence>=grabSince_&&sequence<=highest_;
    }
    bool WoundConflict(Id scope,const hits::Target& t,Id grab,bool* busy,const std::optional<Received>* observed=nullptr){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){if(busy)*busy=true;return true;}
        if(scope!=scope_)return false;
        const auto match=[&](const Received& r){
            const auto& a=r.frame.move.target;
            if(r.frame.measurementOnly&&(!grab||r.frame.move.ticket.playerWire!=grab||
               (observed?(!grabSince_||r.frame.sequence<grabSince_):latest_.frame.released||latest_.frame.move.ticket.playerWire!=grab)))return false;
            return !r.frame.released&&a.spawner==t.spawner&&a.occurrence==t.occurrence&&a.host==t.hostId&&a.guest==t.guestId;
        };
        return (observed&&*observed&&match(**observed))||std::any_of(incoming_.begin(),incoming_.end(),match)||
               std::any_of(edges_.begin(),edges_.end(),match);
    }
    std::optional<Received> Pop(Id scope,bool measurementsOnly=false){
        std::lock_guard lock(mutex_);
        if(!Select(scope)||incoming_.empty()||(measurementsOnly&&!incoming_.front().frame.measurementOnly))return {};
        auto row=incoming_.front();incoming_.pop_front();return row;
    }
    template<class Sign,class Send> void SendFrames(const nr_enemy::Link& link,Id scope,Id now,Sign sign,Send transmit,bool withTicket=false,bool withGrabRoots=false,bool withPlayerLayer=false,bool withTerminalRoles=false,bool withEscapeRoots=false,bool withReference=false){
        if(!link.Fresh(now)||(hostOwned_&&(!withTicket||!withGrabRoots)))return;
        const bool ack=link.host!=hostOwned_;
        std::array<Received,2> send{};unsigned count{};bool processed=false;
        {
            std::lock_guard lock(mutex_);if(!Select(scope))return;
            if(ack&&Deferred(scope,ack_.frame)){
                processed=processedRelease_==ack_.frame.sequence;
                if(!processed&&skippedRelease_!=ack_.frame.sequence)return;
            }
            if(ack){if(ack_.frame.sequence){send[count++]=ack_;ack_={};}}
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
            auto packet=Encode(link,row.frame,ack,static_cast<unsigned>((std::min<Id>)(now>=row.at?now-row.at:0,UINT32_MAX)),
                               withTicket&&row.frame.move.ticket.allocation,withGrabRoots,hostOwned_,withPlayerLayer,withTerminalRoles,withEscapeRoots,withReference);
            // Direction byte 2 is an authenticated VM handback. A peer that
            // missed the offer can only return an ordinary receipt (1).
            if(processed)packet[4]=2;
            const auto mac=sign(Bytes(packet));packet.insert(packet.end(),mac.begin(),mac.end());transmit(Bytes(packet));
        }
    }
};
inline Channel channel,hostGrabs{true};
inline Channel& FromOwner(bool host){return host?hostGrabs:channel;}
}
