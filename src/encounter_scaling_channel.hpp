#pragma once
#include "encounter_scaling.hpp"
#include "lib/run-join/encounter-join/join_net.hpp"

namespace standalone::encounter_scaling {
struct Pair {
    Id host{},guest{},rules{};
    bool localHost{};
    explicit operator bool()const{return host&&guest&&host!=guest&&rules;}
    bool operator==(const Pair&) const=default;
};
class Channel {
    Pair pair_{};
    Settings chosen_{};
    Id sent_{},seen_{},received_{},lastSend_{},agreedAt_{};
    bool offered_{},echoed_{},peerHoldout_{},peerHoldoutGoal_{};
    // Keep the same sequence range in both roles because Link preserves the replay watermark.
    // Only an authenticated guest echo advertises Holdout support.
    static constexpr Id HoldoutCapability=Id{1}<<63;
    static constexpr Id HoldoutGoalCapability=Id{1}<<62;
    Id repliedTo_{},peerBoot_{};
    bool localCap_{true},peerCap_{};
    const char* admission_{"no pairing"};
    ExchangeEvidence exchange_{};
    static constexpr Id LeaseMs=1800;
    bool Fresh(Id now)const{return received_&&now>=received_&&now-received_<LeaseMs;}
public:
    void Link(Pair p,Settings local){
        if(p){
            const Id peer=p.localHost?p.guest:p.host;
            if(peer!=peerBoot_){
                peerBoot_=peer;
                peerHoldout_=peerHoldoutGoal_=false;
                seen_=0;
            }
            if(p.localHost&&!peerHoldout_)local.holdout=1;
        }
        if(p==pair_&&(!p.localHost||local==chosen_))return;
        // Preserve the replay watermark through a temporary loss of rules or capability.
        pair_=p;received_=lastSend_=repliedTo_=agreedAt_=0;offered_=echoed_=false;
        chosen_=p.localHost?local:Settings{};exchange_={};
        if(p.localHost){exchange_.hostValues=local;exchange_.hostKnown=true;}
    }
    const char* AdmissionReason()const{return admission_;}
    void NewAttempt(){*this=Channel{};}
    void Update(const encounter_join::Session& session,bool admitted,bool practice,bool capable,Settings local,Id now){
        const bool host=session.GetRole()==encounter_join::Role::Host;
        localCap_=capable;peerCap_=session.SupportsEncounterScaling();
        admission_=!admitted?"no pairing":practice?"practice":!session.PeerPresent(now)?"peer absent":
            session.SameRole()?"same role":!capable?"local rule unavailable":!peerCap_?"peer capability missing":
            !session.RulesId()||session.RulesId()!=session.PeerRulesId()?"rules differ":"eligible";
        const bool ready=admitted&&!practice&&session.PeerPresent(now)&&!session.SameRole()&&capable&&peerCap_&&
            session.RulesId()&&session.RulesId()==session.PeerRulesId();
        Link(ready?Pair{host?session.Boot():session.PeerBoot(),host?session.PeerBoot():session.Boot(),session.RulesId(),host}:Pair{},local);
        if(host){exchange_.hostValues=local;exchange_.hostKnown=true;}
    }
    void Record(EncounterHistory& journal,EncounterKey key,bool host,Id now)const{
        journal.Network(key,host,localCap_,peerCap_,admission_,exchange_,Current(now),Expiry(now),now);
    }
    Id Expiry(Id now)const{return pair_&&agreedAt_&&now>=agreedAt_&&now-agreedAt_<LeaseMs?agreedAt_+LeaseMs:0;}
    Settings Current(Id now)const{return Expiry(now)?chosen_:Settings{};}
    // Leave ordinary starts alone. The network pump keeps processing ECM1
    // while the selected boss waits, without sleeping on the script thread.
    bool BossStart(Id sub,bool supported,Id posted,Id now,Id& word)const{
        word=0;
        if(!boss_setup::HealthRoom(sub))return true;
        const bool agreed=supported&&pair_.localHost&&Expiry(now);
        if(!agreed&&posted&&(now<posted||now-posted<1000))return false;
        if(supported){
            const auto s=agreed?chosen_:Settings{};
            word=boss_setup::Choice{sub,s.boss,s.assault,agreed}.Encode();
        }
        return true;
    }
    bool HoldoutGoalAgreed(Id now)const{return Expiry(now)&&peerHoldoutGoal_;}
    static constexpr unsigned Bytes=48;
    static constexpr std::uint32_t Magic=0x314d4345; // ECM1
    template<class Send> void SendDue(const encounter_join::Signer& signer,Id now,Send send){
        if(!pair_||(lastSend_&&now-lastSend_<200)||(!pair_.localHost&&!Fresh(now)))return;
        // Each echo acknowledges a newly received host datagram. A lost confirmation
        // prompts another offer, and a one-way link cannot renew itself indefinitely.
        if(!pair_.localHost&&repliedTo_==seen_)return;
        unsigned phase=pair_.localHost?1:2;
        if(pair_.localHost&&Expiry(now)){
            if(repliedTo_!=seen_)phase=3;
            else if(now-received_<600)return;
        }
        std::array<std::uint8_t,Bytes+32> wire{};
        unsigned at{};
        auto put=[&](Id n,unsigned count){for(unsigned i=0;i<count;++i)wire[at++]=static_cast<std::uint8_t>(n>>(8*i));};
        put(Magic,4);put(phase,4);
        put(pair_.host,8);put(pair_.guest,8);put(pair_.rules,8);put(++sent_|HoldoutCapability|HoldoutGoalCapability,8);put(Pack(chosen_),8);
        auto mac=signer.ExtensionMac(std::span(wire).first(Bytes));
        std::copy(mac.begin(),mac.end(),wire.begin()+Bytes);
        lastSend_=now;
        if constexpr(std::is_same_v<decltype(send(wire)),bool>){if(!send(wire))return;}
        else send(wire);
        repliedTo_=seen_;if(phase==1)offered_=true;if(phase==2)echoed_=true;
        exchange_.phases[phase-1].Note(now,chosen_,pair_.rules);
    }
    bool Receive(const encounter_join::Signer& signer,std::span<const std::uint8_t> wire,Id now){
        if(wire.size()<4||std::memcmp(wire.data(),"ECM1",4))return false;
        if(!pair_||wire.size()!=Bytes+32)return true;
        unsigned at=4;
        auto get=[&](unsigned count){Id n{};for(unsigned i=0;i<count;++i)n|=Id{wire[at++]}<<(8*i);return n;};
        auto phase=get(4),host=get(8),guest=get(8),rules=get(8),seq=get(8),word=get(8);
        const Settings s=Unpack(word);
        if(host!=pair_.host||guest!=pair_.guest||rules!=pair_.rules||seq<=seen_||word!=Pack(s)||!s.Valid()||
           (pair_.localHost?(phase!=2||s!=chosen_):(phase!=1&&phase!=3)))return true;
        auto mac=signer.ExtensionMac(wire.first(Bytes));
        unsigned difference{};for(unsigned i=0;i<mac.size();++i)difference|=mac[i]^wire[Bytes+i];
        if(difference)return true;
        if((phase==2&&!offered_)||(phase==3&&(!echoed_||!offered_||s!=chosen_||!Fresh(now))))return true;
        if(phase==1){
            if(s!=chosen_)agreedAt_=0;
            offered_=true;echoed_=false;
        }else agreedAt_=now;
        if(phase==2&&(seq&HoldoutCapability))peerHoldout_=true;
        peerHoldoutGoal_=(seq&HoldoutGoalCapability)!=0;
        seen_=seq;received_=now;chosen_=s;
        exchange_.hostValues=s;exchange_.hostKnown=true;exchange_.phases[phase-1].Note(now,s,pair_.rules);
        return true;
    }
};
}
