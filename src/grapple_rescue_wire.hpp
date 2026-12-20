#pragma once
#include "rescue_speech.hpp"
#include "rescue_alignment.hpp"
#include "grapple_rescue.hpp"
#include "hostage.hpp"

namespace standalone::grapple_rescue {
using speech::ChangeRescue;
namespace alignlog=rescue_alignment;
inline alignlog::Identity AlignmentKey(Id scope,const Grab& g){
    return {scope,g.token,g.target.spawner,g.target.host,g.target.guest,
        (Id(g.target.occurrence)<<2)|(Id(g.variant)<<1)|Id(g.victimHost)};
}
inline void AlignmentEdge(const Attempt& id,const char* event,Id scope,Id life=2000,Id tap=0){
    if(!id.press||!alignlog::journal.Open())return;
    alignlog::Row row(event);row.key=AlignmentKey(scope,id.grab);row.press=id.press;row.detail=tap;
    alignlog::journal.Add(row,0,false,true,life);
}
inline void AlignmentTap(const Attempt& tap,const Attempt& running,Id scope){
    AlignmentEdge(running.press?running:tap,"press",scope,0,tap.press);
}
inline void AlignmentOffer(const Message& m,const nr_enemy::Link& link,Id scope,Id age,Id receipt=0){
    if(m.step!=Step::Offer||m.hostDecision||m.id.grab.victimHost||!alignlog::journal.Open())return;
    alignlog::Row r(receipt?"receive":"send");
    r.key=AlignmentKey(scope,m.id.grab);r.link={link.hostBoot,link.joinBoot,(Id(link.run)<<32)|link.encounter};
    r.utc=receipt;r.sequence=m.sequence;r.age=age;r.detail=static_cast<Id>(Step::Offer);
    r.flags=alignlog::ClockOffer|(link.host?alignlog::Host:0u);
    alignlog::journal.Add(r,0,false,true);
}
inline void AlignmentPacket(const Message& m,Id scope,const char* event,Id age,bool decision,Id utc=0){
    if(!m.id.press||!alignlog::journal.Open())return;
    alignlog::Row r(event);r.key=AlignmentKey(scope,m.id.grab);r.press=m.id.press;r.utc=utc;
    r.sequence=m.sequence;r.detail=static_cast<Id>(m.step);r.age=age;
    const auto& move=m.id.grab.Stock(m.family);
    r.clip=move.intro;
    const bool end=m.step==Step::Released||m.step==Step::Cancel||m.step==Step::Ordinary;
    const bool edge=decision||m.step!=Step::Phase;
    if(decision&&r.Is("publish"))r.flags|=alignlog::RenewOnly;
    if(decision&&m.step==Step::Released)r.flags|=alignlog::HelperRelease;
    alignlog::journal.Add(r,0,false,edge,decision?(end?alignlog::TailMs:m.step==Step::Phase?900:2200):0);
    if(!decision)return;
    if(m.step==Step::Started){
        for(unsigned i=0;i<4;++i){
            auto opening=r;std::memset(opening.event,0,sizeof opening.event);opening.Text(opening.event,"selected clip");
            opening.role=i==3?0:i;opening.clip=i==3?move.intro:move.clips[i];
            opening.Text(opening.reason,i==3?"intro":"main");alignlog::journal.Add(opening,0,false,true);
        }
    }
    if(m.step==Step::Request&&m.hostHold){
        auto sample=r;sample.role=0;sample.Pose(m.hostHold->helper);alignlog::journal.Add(sample,0,false,true);
        if(m.hostHold->assist==Assist::Placed){sample.role=2;sample.Pose(m.hostHold->grabber);alignlog::journal.Add(sample,0,false,true);}
    }
    if(m.reference){
        auto ref=r;std::memset(ref.event,0,sizeof ref.event);ref.Text(ref.event,"signed reference");
        ref.role=1;ref.Pose(*m.reference);alignlog::journal.Add(ref,0,false,true);
    }
    if(m.CarriesPlacement())for(unsigned i=0;i<3;++i){
        const auto& d=m.draws[i];auto sample=r;sample.role=i;sample.clip=d.clip;sample.phase=d.phase;
        if(d.clip||m.step==Step::Started)sample.Pose(d.world);
        else {sample.flags|=alignlog::Ambiguous;sample.phase=-1;}
        alignlog::journal.Add(sample,0,false,true);
    }
}
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned HeaderBytes=86,DecisionBytes=2,DrawBytes=40,MacBytes=32;
inline constexpr unsigned HoldBytes=HeaderBytes+DecisionBytes+12,PressBytes=HoldBytes+8+28;
inline bool RescueBody(Bytes b){
    return (b.size()==HeaderBytes||b.size()==HeaderBytes+DecisionBytes||b.size()==HoldBytes||b.size()==PressBytes||b.size()==PressBytes+28||b.size()==HeaderBytes+3*DrawBytes||b.size()==HeaderBytes+3*DrawBytes+28)&&
        b[0]=='N'&&b[1]=='G'&&b[2]=='R'&&b[3]=='1';
}
// The legacy guest hit reaction shares this tag. Both dispatchers see signed packets.
// NSV1 is independent of rescue sequences, action lanes and victim quiet. Echo uses the guest clock.
enum class SaveResult {Retry,Skipped,Issued};
struct SaveNotice {
    Id magic=0x3156534e,host{},guest{},run{},encounter{},echo{},speaker{},voice{},event{},take{};
    Id token{},press{},spawner{},hostLife{},guestLife{},occurrence{},variant{};
    bool operator==(const SaveNotice&)const=default;
    bool Fresh(Id now)const{return echo&&now>=echo&&now-echo<=1000;}
};
static_assert(sizeof(SaveNotice)==17*8);
inline SaveNotice Notice(const nr_enemy::Link& l,const Attempt& id,Id echo,const voice_rows::Choice& line){
    const auto& g=id.grab;const auto& t=g.target;
    return {SaveNotice{}.magic,l.hostBoot,l.joinBoot,l.run,l.encounter,echo,!g.victimHost,line.voice,line.event,line.take,
        g.token,id.press,t.spawner,t.host,t.guest,t.occurrence,Id(g.variant)};
}
inline bool SaveMarker(Bytes b){return b.size()==sizeof(SaveNotice)+MacBytes&&!std::memcmp(b.data(),"NSV1",4);}
inline bool Marker(Bytes b){return b.size()>=MacBytes&&(SaveMarker(b)||RescueBody(b.first(b.size()-MacBytes))||
    (b.size()==HeaderBytes+1+MacBytes&&RescueBody(b.first(HeaderBytes))));}
inline auto Encode(const nr_enemy::Link& link,const Message& m,unsigned age){
    nr_enemy::pose::Out out;
    const auto& g=m.id.grab;
    out.Put(0x3152474e,4);out.Put(static_cast<unsigned>(m.step),1);out.Put(link.host,1);
    out.Put(MoveIndex(g.variant,m.family),1);out.Put(unsigned(g.victimHost)|(unsigned(m.hostDecision)<<1)|(unsigned(m.ownerEvent)<<4)|(m.hostHold?(unsigned(m.hostHold->assist)<<2)|(unsigned(m.hostHold->sprint)<<5):0u),1);
    out.Put(link.hostBoot,8);out.Put(link.joinBoot,8);out.Put(link.run,4);out.Put(link.encounter,4);
    out.Put(m.sequence,8);out.Put(g.token,8);out.Put(m.id.press,8);
    out.Put(g.target.spawner,8);out.Put(g.target.host,8);out.Put(g.target.guest,8);
    out.Put(g.target.occurrence,2);out.Put(age,4);
    if(m.decision){out.Put(m.decision->families,1);out.Put(static_cast<unsigned>(m.decision->refusal),1);}
    if(m.hostHold){
        const auto& h=*m.hostHold;
        out.Put(h.hold.episode,8);out.Put(h.hold.generation,4);
        if(m.step==Step::Request){
            out.Put(h.tick,8);
            for(unsigned i=0;i<3;++i)out.F32(h.helper.position[i]);
            for(float q:h.helper.rotation)out.F32(q);
            if(h.assist==Assist::Placed){
                for(unsigned i=0;i<3;++i)out.F32(h.grabber.position[i]);
                for(float q:h.grabber.rotation)out.F32(q);
            }
        }
    }
    if(m.CarriesPlacement())for(const auto& d:m.draws){
        out.Put(d.clip,8);out.Put(std::bit_cast<std::uint32_t>(d.phase),4);
        for(unsigned i=0;i<3;++i)out.Put(std::bit_cast<std::uint32_t>(d.world.position[i]),4);
        for(float q:d.world.rotation)out.Put(std::bit_cast<std::uint32_t>(q),4);
    }
    if(m.reference){
        for(unsigned i=0;i<3;++i)out.Put(std::bit_cast<std::uint32_t>(m.reference->position[i]),4);
        for(float q:m.reference->rotation)out.Put(std::bit_cast<std::uint32_t>(q),4);
    }
    return out.bytes;
}
inline bool Decode(Bytes bytes,const nr_enemy::Link& link,Message& m){
    if(!RescueBody(bytes))return false;
    nr_enemy::pose::In in{bytes};in.Get(4);m.step=static_cast<Step>(in.Get(1));
    if(in.Get(1)!=static_cast<unsigned>(!link.host))return false;
    auto& g=m.id.grab;const auto index=in.Get(1);
    if(index>=Moves.size())return false;
    g.variant=static_cast<Variant>(index%2);m.family=static_cast<Family>(index/2);
    const auto owner=in.Get(1);if(owner&~63u)return false;
    m.ownerEvent=(owner&16u)!=0;const auto assist=static_cast<Assist>((owner>>2)&3u);
    if(assist>Assist::Placed)return false;g.victimHost=(owner&1)!=0;m.hostDecision=(owner&2)!=0;
    if(in.Get(8)!=link.hostBoot||in.Get(8)!=link.joinBoot||in.Get(4)!=link.run||in.Get(4)!=link.encounter)return false;
    m.sequence=in.Get(8);g.token=in.Get(8);m.id.press=in.Get(8);
    g.target.spawner=in.Get(8);g.target.host=in.Get(8);g.target.guest=in.Get(8);
    g.target.occurrence=static_cast<std::uint16_t>(in.Get(2));m.age=static_cast<unsigned>(in.Get(4));
    const bool placedPress=bytes.size()==PressBytes+28;
    if(placedPress!=(assist==Assist::Placed))return false;
    const bool withHold=bytes.size()==HoldBytes||bytes.size()==PressBytes||placedPress;
    if((assist!=Assist::Off||(owner&32u))&&!withHold)return false;
    m.decision.reset();m.hostHold.reset();
    if(withHold||bytes.size()==HeaderBytes+DecisionBytes)
        m.decision=ClipDecision{static_cast<unsigned>(in.Get(1)),static_cast<Refusal>(in.Get(1))};
    if(withHold){
        auto& h=m.hostHold.emplace();h.assist=assist;h.sprint=(owner&32u)!=0;
        if(bytes.size()==HoldBytes?m.step!=Step::Offer:m.step!=Step::Request)return false;
        h.hold={in.Get(8),static_cast<std::uint32_t>(in.Get(4))};
        if(m.step==Step::Request){
            h.tick=in.Get(8);
            for(unsigned i=0;i<3;++i)h.helper.position[i]=in.F32();
            for(float& q:h.helper.rotation)q=in.F32();
            if(placedPress){
                for(unsigned i=0;i<3;++i)h.grabber.position[i]=in.F32();
                for(float& q:h.grabber.rotation)q=in.F32();
            }
        }
    }
    m.placement=in.at<bytes.size();
    if(m.placement)for(auto& d:m.draws){
        d.clip=in.Get(8);d.phase=in.F32();for(unsigned i=0;i<3;++i)d.world.position[i]=in.F32();
        for(auto& q:d.world.rotation)q=in.F32();
    }
    m.reference.reset();
    if(bytes.size()==HeaderBytes+3*DrawBytes+28){
        auto& ref=m.reference.emplace();
        for(unsigned i=0;i<3;++i)ref.position[i]=in.F32();
        for(auto& q:ref.rotation)q=in.F32();
    }
    return in.ok&&in.at==bytes.size()&&Valid(m,!link.host);
}
// Independent, monotonic snapshots. A lost request, decision or END is repeated.
// A retry carries the age of its original publication, even if it is the receiver's first copy.
class Channel {
    friend struct CameraReadFixture;
    std::mutex lock_;
    Id scope_{},sequence_{};
    std::array<Message,4> outgoing_{},incoming_{};
    std::array<Id,4> sent_{};
    // A speech check is a bare victim offer followed by ask, yes or gone.
    // Its sequence is the asking PC's tick. It never enters a gameplay lane.
    enum Check : unsigned char {Ask=1,Yes,Gone};
    SaveNotice voice_{};Id voiceAt_{},voiceNext_{},heard_[2]{},skipped_[2]{};
    Message question_{};
    std::array<Id,6> asked_{};Id lastAsk_{},askIndex_{};
    Message CheckHold(bool host,Id now,Check& kind){
        const auto& m=incoming_[0];
        if(question_.sequence){
            const auto& own=outgoing_[0];
            const bool same=own.id.grab==question_.id.grab&&own.sequence&&
                (host||(own.decision&&own.decision->families));
            if(!same||own.received>question_.received){
                kind=same?Yes:Gone;
                return std::exchange(question_,Message{});
            }
        }
        if(m.sequence&&m.id.grab.victimHost!=host&&!m.withdrawn&&m.Fresh(now,OfferLife)&&now-lastAsk_>=40){
            asked_[askIndex_++%asked_.size()]=lastAsk_=now;
            kind=Ask;return {m.id,Step::Offer,{},now};
        }
        return {};
    }
    // A direct pass must not overwrite an outstanding request or a later tap's diagnosis.
    struct Passed {Message message{};Id sent{};};
    std::array<Passed,32> passed_{};
    std::array<Id,32> receivedPass_{};
    // Offers describe a struggle. Terminal rows and sent times are retry
    // history. Only an outstanding request is a local input reservation.
    static Grab Reservation(const Message& row){
        return row.step==Step::Request?row.id.grab:Grab{};
    }
    // The move callback only marks the press. Materialize Cancel under the
    // existing writer lock before a script or sender can take another copy.
    void FlushInterruption(Id now){
        auto& row=outgoing_[1];
        if(row.step!=Step::Request||!row.hostHold||!row.hostHold->sprint||!InterruptedSprint(scope_,row.id))return;
        ChangeRescue(now,{row.id.grab},[&]{
            row=Message{row.id,Step::Cancel,{},++sequence_,now,0,false,Family::Knife,
                    ClipDecision{0,Refusal::Expired},{},{},true};
            AlignmentPacket(row,scope_,"publish",0,true);
            sent_[1]=0;
        });
    }
    bool Select(Id scope){
        if(!scope||scope<scope_)return false;
        if(scope!=scope_)ChangeRescue(GetTickCount64(),{Reservation(outgoing_[1])},[&]{
            question_={};asked_={};lastAsk_=0;voice_={};voiceAt_=voiceNext_=heard_[0]=heard_[1]=skipped_[0]=skipped_[1]=0;
            scope_=scope;sequence_=0;outgoing_={};incoming_={};sent_={};passed_={};receivedPass_={};
        });
        return true;
    }
public:
    void Announce(Id scope,Id now,SaveNotice v){
        std::lock_guard guard(lock_);if(scope==scope_){voice_=v;voiceAt_=now;voiceNext_=0;}
    }
    SaveNotice Voice(Id scope,Id now){
        std::lock_guard guard(lock_);return scope==scope_&&voice_.Fresh(now)?voice_:SaveNotice{};
    }
    void FinishVoice(Id scope,const SaveNotice& v,SaveResult result){
        if(result==SaveResult::Retry)return;
        std::lock_guard guard(lock_);if(scope!=scope_)return;
        if(result==SaveResult::Issued)heard_[v.speaker]=v.press;
        else skipped_[v.speaker]=v.press;
        if(voice_.press==v.press&&voice_.speaker==v.speaker)voice_={};
    }
    void Publish(Id scope,Id now,Attempt id,Step step,const RescueDraws& draws={},bool placement=false,Family family=Family::Knife,std::optional<ClipDecision> decision={},std::optional<bystander::Pose> reference={},std::optional<RescuePress> hostHold={},bool hostDecision=false,bool ownerEvent=false){
        std::lock_guard guard(lock_);if(!Select(scope))return;
        if(step==Step::Request&&hostHold&&hostHold->sprint&&hostHold->assist==Assist::Placed){
            const auto& prior=outgoing_[1];
            if((prior.id==id&&prior.step==Step::Cancel)||InterruptedSprint(scope,id))return;
        }
        Message next{id,step,draws,++sequence_,now,0,placement,family,decision,reference,hostHold,hostDecision||hostHold.has_value(),ownerEvent};
        if(step==Step::Passed){passed_[id.press%passed_.size()]={next,0};return;}
        auto& row=outgoing_[Lane(step)];
        const auto publish=[&]{
            if(row.id!=id||row.step!=step)sent_[Lane(step)]=0;
            row=next;
            AlignmentPacket(next,scope,"publish",0,true);
        };
        // A request may carry the original button time, a release an old pose time.
        if(step==Step::Offer)publish();
        else ChangeRescue(GetTickCount64(),{Reservation(row),id.grab},publish);
    }
    // A fresh physical tap can update the pose of one still-pending rescue.
    // Keep the attempt ID so the host can commit it at most once.
    bool RefreshPress(Id scope,const Attempt& pending,const Attempt& edge,const RescuePress& press){
        std::lock_guard guard(lock_);
        auto& row=outgoing_[1];
        if(!scope||scope!=scope_||row.step!=Step::Request||row.id!=pending||
           edge.grab!=pending.grab||edge.press<=pending.press||!row.hostHold||
           row.hostHold->assist!=Assist::Off||press.assist!=Assist::Off||row.hostHold->hold!=press.hold||press.tick<=row.hostHold->tick)return false;
        ChangeRescue(GetTickCount64(),{pending.grab},[&]{
            row.hostHold=press;
            row.received=press.tick;
            row.sequence=++sequence_;
            AlignmentPacket(row,scope,"publish",0,true);
            sent_[1]=0;
        });
        return true;
    }
    void Clear(Id scope,unsigned lane){
        std::lock_guard guard(lock_);if(!Select(scope))return;
        auto& row=outgoing_[lane];
        ChangeRescue(GetTickCount64(),{Reservation(row)},[&]{row={};});
    }
    std::optional<Message> TraceOffer(Id scope,bool host){
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard||scope!=scope_)return {};
        return host?incoming_[0]:outgoing_[0];
    }
    Message Published(Id scope,unsigned lane){
        std::lock_guard guard(lock_);if(!Select(scope))return {};
        if(lane==1)FlushInterruption(GetTickCount64());
        return outgoing_[lane];
    }
    Message Latest(Id scope,unsigned lane){
        std::lock_guard guard(lock_);return Select(scope)?incoming_[lane]:Message{};
    }
    // A newer contact for this tap needs its own fit. Cancel and a different
    // tap retire this search. Never hold the packet lock across a stock call.
    Refusal CheckSprint(Id scope,bool local,const Message& sample,bool& resample){
        if(!sample.hostHold||!sample.hostHold->sprint)return Refusal::None;
        std::lock_guard guard(lock_);
        if(!scope||scope!=scope_)return Refusal::Encounter;
        const auto& latest=local?outgoing_[1]:incoming_[1];
        if(latest.id!=sample.id)return Refusal::Changed;
        if(latest.step!=Step::Request)return Refusal::Canceled;
        if(local&&InterruptedSprint(scope,sample.id))return Refusal::Occupied;
        if(latest.sequence==sample.sequence)return Refusal::None;
        resample=latest.hostHold&&latest.hostHold->sprint&&latest.hostHold->hold==sample.hostHold->hold;
        // Keep the original sample and grant. A heartbeat alone changes neither fit nor authority.
        if(resample&&latest.hostHold->assist==Assist::Placed&&sample.hostHold->assist==Assist::Placed&&
           latest.decision==sample.decision&&latest.family==sample.family&&
           latest.hostDecision==sample.hostDecision&&latest.ownerEvent==sample.ownerEvent&&
           latest.hostHold->helper.position==sample.hostHold->helper.position&&
           latest.hostHold->helper.rotation==sample.hostHold->helper.rotation&&
           latest.hostHold->grabber.position==sample.hostHold->grabber.position&&
           latest.hostHold->grabber.rotation==sample.hostHold->grabber.rotation){
            resample=false;return Refusal::None;
        }
        return Refusal::Changed;
    }
    Message Reply(Id scope){
        std::lock_guard guard(lock_);if(!Select(scope))return {};
        return incoming_[2].sequence>incoming_[3].sequence?incoming_[2]:incoming_[3];
    }
private:
    Message ReplyLocked(const Attempt& id)const{
        const auto& start=incoming_[2];const auto& phase=incoming_[3];
        if(phase.id==id&&(start.id!=id||phase.sequence>start.sequence))return phase;
        return start.id==id?start:Message{};
    }
public:
    Message Reply(Id scope,const Attempt& id){
        std::lock_guard guard(lock_);if(!Select(scope))return {};
        return ReplyLocked(id);
    }
    // A camera read must never open a room or wait for a packet writer.
    const char* PhaseRefusal(Id scope,const Message& sample){
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard)return "phase read busy";
        if(!scope||scope_!=scope)return "phase room changed";
        const auto latest=ReplyLocked(sample.id);
        return latest.step==Step::Phase&&latest.sequence==sample.sequence?nullptr:"phase superseded";
    }
    template<class Sign,class Send> void SendFrames(const nr_enemy::Link& link,Id scope,Id now,Sign sign,Send send,bool check=false){
        std::array<Message,4> rows{};
        SaveNotice voice{};std::vector<Message> passRows;Message test{};Check kind{};
        {std::lock_guard guard(lock_);if(!link.Fresh(now)||!Select(scope))return;
         FlushInterruption(now);
         if(link.host&&voiceAt_&&now-voiceAt_<=500&&now>=voiceNext_){voice=voice_;voiceNext_=now+50;}
         if(check)test=CheckHold(link.host,now,kind);
         for(unsigned i=0;i<outgoing_.size();++i){
             const auto& row=outgoing_[i];if(!row.sequence||now<row.received)continue;
             const auto age=now-row.received;
             if(row.step==Step::Started&&age>2000)continue;
             if(link.host&&row.hostDecision&&!row.id.grab.victimHost&&i==1)continue; // local helper's request
             const unsigned interval=age>1500?1000u:row.step==Step::Phase?25u:40u;
             if(sent_[i]&&now-sent_[i]<interval)continue;
             rows[i]=row;sent_[i]=now;
         }
         for(auto& item:passed_){
             if(!item.message.Fresh(now,2000)||(item.sent&&now-item.sent<100))continue;
             passRows.push_back(item.message);item.sent=now;
         }}
        if(voice.press)voice.echo=(std::max)(voice.echo,hostage::channel.PeerTick(scope));
        if(voice.press&&voice.echo){
            std::array<std::uint8_t,sizeof(voice)+MacBytes> bytes{};std::memcpy(bytes.data(),&voice,sizeof voice);
            const auto tag=sign(Bytes(bytes).first(sizeof voice));std::copy(tag.begin(),tag.end(),bytes.begin()+sizeof voice);send(Bytes(bytes));
        }
        if(test.sequence){
            auto victim=link;victim.host=test.id.grab.victimHost;
            auto bytes=Encode(victim,test,0);bytes.push_back(kind);
            const auto tag=sign(Bytes(bytes));bytes.insert(bytes.end(),tag.begin(),tag.end());send(Bytes(bytes));
        }
        const auto transmit=[&](const Message& m){
            auto bytes=Encode(link,m,static_cast<unsigned>((std::min<Id>)(now-m.received,UINT32_MAX)));
            const auto tag=sign(Bytes(bytes));bytes.insert(bytes.end(),tag.begin(),tag.end());
            AlignmentOffer(m,link,scope,now-m.received);
            AlignmentPacket(m,scope,"send",now-m.received,false);
            send(Bytes(bytes));
            speech::Packet(link,scope,m,"signed send",now-m.received);
        };
        for(const auto& m:rows)if(m.sequence)transmit(m);
        for(const auto& m:passRows)transmit(m);
    }
    template<class Verify> bool Receive(Bytes bytes,const nr_enemy::Link& link,Id scope,Id now,Verify verify,bool extended=false,bool decisions=false,
                                     void (*notePassed)(Id,const Message&)=nullptr,bool withReference=false,bool hostRescue=false,bool assist=false,bool check=false,bool saves=false){
        if(!link.Fresh(now)||!Marker(bytes))return false;
        const auto receipt=alignlog::journal.Open()?alignlog::Utc():0;
        const auto body=bytes.first(bytes.size()-MacBytes);Message next{};
        if(!verify(body,bytes.last(MacBytes)))return false;
        if(SaveMarker(bytes)){
            SaveNotice v;std::memcpy(&v,body.data(),sizeof v);
            if(!saves||link.host||!v.Fresh(now)||v.host!=link.hostBoot||v.guest!=link.joinBoot||v.run!=link.run||
               v.encounter!=link.encounter||v.speaker>1||!v.token||!v.press||!v.voice||!v.event||!v.take)return false;
            std::lock_guard guard(lock_);
            if(scope!=scope_||!scope||v.press<=heard_[v.speaker]||v.press<=skipped_[v.speaker]||v.echo<=voice_.echo)return false;
            if(v.speaker==voice_.speaker&&v.press<voice_.press)return false;
            voice_=v;return true;
        }
        if(body.size()==HeaderBytes+1){
            auto other=link;const auto kind=body.back();
            if(kind==Ask)other.host=!link.host;
            if(!check||kind<Ask||kind>Gone||!Decode(body.first(HeaderBytes),other,next)||next.step!=Step::Offer||
               next.hostDecision||next.id.grab.victimHost==other.host)return false;
            std::lock_guard guard(lock_);if(!Select(scope))return false;
            auto& m=incoming_[0];
            if(kind==Ask){
                if(!question_.sequence||next.id!=question_.id){next.received=now;question_=next;}
            }else if(m.id.grab==next.id.grab&&std::find(asked_.begin(),asked_.end(),next.sequence)!=asked_.end()){
                if(kind==Gone)m.withdrawn=true;
                else m.confirmed=(std::max)(m.confirmed,next.sequence);
            }
            return true;
        }
        if(!Decode(body,link,next)||(!extended&&next.family!=Family::Knife)||
           (!assist&&(next.step==Step::Approach||(next.hostHold&&next.hostHold->assist!=Assist::Off)))||
           (next.hostDecision&&!hostRescue)||(next.decision&&!decisions)||(next.reference&&!withReference))return false;
        std::unique_lock guard(lock_);if(!Select(scope))return false;
        if(next.step==Step::Passed){
            auto& seen=receivedPass_[next.id.press%receivedPass_.size()];
            if(next.id.press>seen&&next.age<=2000){
                speech::Packet(link,scope,next,"signed pass",next.age);
                seen=next.id.press;guard.unlock();
                if(notePassed)notePassed(scope,next);
            }else speech::Packet(link,scope,next,next.age>2000?"expired pass":"repeat pass",next.age);
            return true;
        }
        auto& last=incoming_[Lane(next.step)];
        speech::Packet(link,scope,next,next.sequence>last.sequence?"signed receive":next.sequence==last.sequence?"duplicate sequence":"older sequence",next.age);
        if(next.sequence>last.sequence){
            const auto accept=[&]{next.received=now;last=next;AlignmentPacket(next,scope,"receive",next.age,true,receipt);};
            if(next.step==Step::Offer){
                if(next.id.grab==last.id.grab){next.confirmed=last.confirmed;next.withdrawn=last.withdrawn;}
                else asked_={};
                accept();AlignmentOffer(next,link,scope,next.age,receipt);}
            else if(next.step==Step::Released||next.step==Step::Started||next.step==Step::Phase||next.step==Step::Cancel)accept();
            else ChangeRescue(now,{next.id.grab},accept);
        }
        return true;
    }
};
inline Channel channel;
}
