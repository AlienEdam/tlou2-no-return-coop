#pragma once
#include "grapple_rescue.hpp"

namespace standalone::grapple_rescue {
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned HeaderBytes=86,DecisionBytes=2,DrawBytes=40,MacBytes=32;
inline constexpr unsigned HoldBytes=HeaderBytes+DecisionBytes+12,PressBytes=HoldBytes+8+28;
inline bool RescueBody(Bytes b){
    return (b.size()==HeaderBytes||b.size()==HeaderBytes+DecisionBytes||b.size()==HoldBytes||b.size()==PressBytes||b.size()==PressBytes+28||b.size()==HeaderBytes+3*DrawBytes||b.size()==HeaderBytes+3*DrawBytes+28)&&
        b[0]=='N'&&b[1]=='G'&&b[2]=='R'&&b[3]=='1';
}
// The legacy guest hit reaction shares this tag. Both dispatchers see signed packets.
inline bool Marker(Bytes b){return b.size()>=MacBytes&&RescueBody(b.first(b.size()-MacBytes));}
inline auto Encode(const nr_enemy::Link& link,const Message& m,unsigned age){
    nr_enemy::pose::Out out;
    const auto& g=m.id.grab;
    out.Put(0x3152474e,4);out.Put(static_cast<unsigned>(m.step),1);out.Put(link.host,1);
    out.Put(MoveIndex(g.variant,m.family),1);out.Put(unsigned(g.victimHost)|(unsigned(m.hostDecision)<<1)|(unsigned(m.ownerEvent)<<4)|(m.hostHold?unsigned(m.hostHold->assist)<<2:0u),1);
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
    const auto owner=in.Get(1);if(owner&~31u)return false;
    m.ownerEvent=(owner&16u)!=0;const auto assist=static_cast<Assist>((owner>>2)&3u);
    if(assist>Assist::Placed)return false;g.victimHost=(owner&1)!=0;m.hostDecision=(owner&2)!=0;
    if(in.Get(8)!=link.hostBoot||in.Get(8)!=link.joinBoot||in.Get(4)!=link.run||in.Get(4)!=link.encounter)return false;
    m.sequence=in.Get(8);g.token=in.Get(8);m.id.press=in.Get(8);
    g.target.spawner=in.Get(8);g.target.host=in.Get(8);g.target.guest=in.Get(8);
    g.target.occurrence=static_cast<std::uint16_t>(in.Get(2));m.age=static_cast<unsigned>(in.Get(4));
    const bool placedPress=bytes.size()==PressBytes+28;
    if(placedPress!=(assist==Assist::Placed))return false;
    const bool withHold=bytes.size()==HoldBytes||bytes.size()==PressBytes||placedPress;
    if(assist!=Assist::Off&&!withHold)return false;
    m.decision.reset();m.hostHold.reset();
    if(withHold||bytes.size()==HeaderBytes+DecisionBytes)
        m.decision=ClipDecision{static_cast<unsigned>(in.Get(1)),static_cast<Refusal>(in.Get(1))};
    if(withHold){
        auto& h=m.hostHold.emplace();h.assist=assist;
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
    std::mutex lock_;
    Id scope_{},sequence_{};
    std::array<Message,4> outgoing_{},incoming_{};
    std::array<Id,4> sent_{};
    // Busy refusals share the start lane. Preserve the guest's own contact
    // echo even when a later refusal reached that lane first.
    Attempt contact_{};
    Message contactStart_{},contactReply_{};
    Grab endedGrab_{};
    Id endedSequence_{},retiredOffer_{};
    // A direct pass must not overwrite an outstanding request or a later tap's diagnosis.
    struct Passed {Message message{};Id sent{};};
    std::array<Passed,32> passed_{};
    std::array<Id,32> receivedPass_{};
    bool Select(Id scope){
        if(!scope||scope<scope_)return false;
        if(scope!=scope_){scope_=scope;sequence_=0;outgoing_={};incoming_={};sent_={};passed_={};receivedPass_={};
            contact_={};contactStart_={};contactReply_={};endedGrab_={};endedSequence_=retiredOffer_=0;}
        return true;
    }
public:
    bool Publish(Id scope,Id now,Attempt id,Step step,const RescueDraws& draws={},bool placement=false,Family family=Family::Knife,std::optional<ClipDecision> decision={},std::optional<bystander::Pose> reference={},std::optional<RescuePress> hostHold={},bool hostDecision=false,bool ownerEvent=false,Id guestOffer=0){
        std::lock_guard guard(lock_);if(!Select(scope))return false;
        // Serialize the last offer check with receipt of Ended. The script's
        // cached candidate may still be visible to the input callback.
        if(guestOffer){
            const auto& offer=incoming_[0];
            if(offer.sequence<guestOffer||offer.id.grab!=id.grab||!offer.hostHold||!hostHold||
               offer.hostHold->hold!=hostHold->hold||!offer.Fresh(now,OfferLife))return false;
        }
        Message next{id,step,draws,++sequence_,now,0,placement,family,decision,reference,hostHold,hostDecision||hostHold.has_value(),ownerEvent};
        if(step==Step::Passed){passed_[id.press%passed_.size()]={next,0};return true;}
        auto& row=outgoing_[Lane(step)];
        // An older approach can finish on the script thread after the
        // input poll has already sent a new tap. Keep the newer request.
        if(next.hostDecision&&Lane(step)==1&&row.id.press>id.press)return false;
        if(step==Step::Request&&id.grab.victimHost&&hostHold&&hostHold->assist==Assist::Placed&&id!=contact_){
            contact_=id;contactStart_={};contactReply_={};
        }
        if(row.id!=id||row.step!=step)sent_[Lane(step)]=0;
        row=next;return true;
    }
    void Clear(Id scope,unsigned lane){
        std::lock_guard guard(lock_);if(Select(scope))outgoing_[lane]={};
    }
    Message Published(Id scope,unsigned lane){
        std::lock_guard guard(lock_);return Select(scope)?outgoing_[lane]:Message{};
    }
    Message Latest(Id scope,unsigned lane){
        std::lock_guard guard(lock_);return Select(scope)?incoming_[lane]:Message{};
    }
    Message Reply(Id scope){
        std::lock_guard guard(lock_);if(!Select(scope))return {};
        return incoming_[2].sequence>incoming_[3].sequence?incoming_[2]:incoming_[3];
    }
    Message ContactStart(Id scope,const Attempt& id){
        std::lock_guard guard(lock_);
        return Select(scope)&&id==contact_?contactStart_:Message{};
    }
    Message Reply(Id scope,const Attempt& id){
        std::lock_guard guard(lock_);if(!Select(scope))return {};
        if(id==contact_&&contactReply_.sequence)return contactReply_;
        const auto& start=incoming_[2];const auto& phase=incoming_[3];
        if(phase.id==id&&(start.id!=id||phase.sequence>start.sequence))return phase;
        return start.id==id?start:Message{};
    }
    template<class Sign,class Send> void SendFrames(const nr_enemy::Link& link,Id scope,Id now,Sign sign,Send send){
        std::array<Message,4> rows{};
        std::vector<Message> passRows;
        {std::lock_guard guard(lock_);if(!link.Fresh(now)||!Select(scope))return;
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
        const auto transmit=[&](const Message& m){
            auto bytes=Encode(link,m,static_cast<unsigned>((std::min<Id>)(now-m.received,UINT32_MAX)));
            const auto tag=sign(Bytes(bytes));bytes.insert(bytes.end(),tag.begin(),tag.end());send(Bytes(bytes));
        };
        for(const auto& m:rows)if(m.sequence)transmit(m);
        for(const auto& m:passRows)transmit(m);
    }
    template<class Verify> bool Receive(Bytes bytes,const nr_enemy::Link& link,Id scope,Id now,Verify verify,bool extended=false,bool decisions=false,
                                     void (*notePassed)(Id,const Message&)=nullptr,bool withReference=false,bool hostRescue=false,bool assist=false){
        if(!link.Fresh(now)||!Marker(bytes))return false;
        const auto body=bytes.first(bytes.size()-MacBytes);Message next{};
        if(!verify(body,bytes.last(MacBytes))||!Decode(body,link,next)||(!extended&&next.family!=Family::Knife)||
           (!assist&&(next.step==Step::Approach||(next.hostHold&&next.hostHold->assist!=Assist::Off)))||
           (next.hostDecision&&!hostRescue)||(next.decision&&!decisions)||(next.reference&&!withReference))return false;
        std::unique_lock guard(lock_);if(!Select(scope))return false;
        if(next.step==Step::Passed){
            auto& seen=receivedPass_[next.id.press%receivedPass_.size()];
            if(next.id.press>seen&&next.age<=2000){
                seen=next.id.press;guard.unlock();
                if(notePassed)notePassed(scope,next);
            }
            return true;
        }
        next.received=now;
        if(next.hostDecision&&next.id.grab.victimHost){
            if(next.step==Step::Ordinary&&next.decision&&next.decision->refusal==Refusal::Ended){
                auto& offer=incoming_[0];
                if(offer.id.grab==next.id.grab&&offer.sequence<next.sequence){
                    retiredOffer_=offer.sequence;
                    offer={};
                }
                if(next.sequence>endedSequence_){endedGrab_=next.id.grab;endedSequence_=next.sequence;}
            }
            if(next.step==Step::Offer&&(next.sequence<=retiredOffer_||
               (next.id.grab==endedGrab_&&next.sequence<=endedSequence_)))return true;
            if(next.id==contact_&&next.step!=Step::Approach){
                if(next.step==Step::Started&&next.sequence>contactStart_.sequence)contactStart_=next;
                if(next.sequence>contactReply_.sequence)contactReply_=next;
            }
        }
        auto& last=incoming_[Lane(next.step)];
        if(next.sequence>last.sequence)last=next;
        return true;
    }
};
inline Channel channel;
}
