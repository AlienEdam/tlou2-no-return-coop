#pragma once
#include "enemy_wound_protocol.hpp"
#include "enemy_wound_fiber.hpp"
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace standalone::enemy_wounds {
class Channel {
    struct Delivery {
        Header h{};
        Outcome fields{};
        Id at{},next{},fingerprint{};
        bool busy{};std::uint32_t generation{};const char* waiting{};bool deferred{},firstSend{};
    };
    struct Seen {
        Id serial{},fingerprint{},previous{};
        hits::Target target{};
        bool settled{},injuryShown{};
        std::uint16_t regions{};
        Id joint{};
    };
    struct Chain {hits::Target target{};unsigned type{};Id serial{},at{};};
    struct Count {Id queued{},sent{},received{},acknowledged{},presented{},refused{},expired{},deferred{},resumed{},deferredExpired{},beforeFrameDeath{};};
    struct Observation {Header h{};Id fingerprint{},at{};const char* stage{};std::uint32_t generation{};std::optional<Outcome> fields;const char* reason{};const char* nativeResult{};};
    mutable std::mutex lock_;
    Room room_{};bool usable_{};
    Id helloSent_{},helloReceived_{},signedRoomMiss_{},restored_{};
    std::vector<Delivery> out_,in_;
    std::vector<Header> receipts_;
    std::array<Seen,Capacity*2> seen_{};
    std::array<Chain,Capacity*2> sentTo_{},shownOn_{};
    std::array<Count,2> counts_{};
    std::array<Observation,256> history_{};
    Id highest_{},nextSerial_{},historyCount_{},duplicates_{},mismatch_{},full_{};
    unsigned localFeatures_{},peerFeatures_{},echoedFeatures_{};
    Id helloDue_{},heardAt_{},surfaceHeardAt_{},surfaceDue_{};
    bool localSurface_{};
    Id nextEpoch_{};std::atomic<Id> publishedEpoch_{};
    void PublishEpoch(Id now,bool renewed=false){
        const bool active=(localFeatures_&peerFeatures_)&&heardAt_&&LocalObservationAge(now,heardAt_)<=4500&&(usable_&&room_.Ready(now));
        const auto prior=publishedEpoch_.load(std::memory_order_relaxed);
        if(active&&(renewed||!prior))publishedEpoch_.store(++nextEpoch_,std::memory_order_release);
        else if(!active&&prior)publishedEpoch_.store(0,std::memory_order_release);
    }
    bool Negotiated(unsigned flag,Id now)const{
        return (usable_&&room_.Ready(now))&&heardAt_&&LocalObservationAge(now,heardAt_)<=4500&&
            (localFeatures_&peerFeatures_&echoedFeatures_&flag)==flag;
    }
    void Note(const Header& h,Id fingerprint,Id now,const char* stage,const Outcome* fields=nullptr,std::uint32_t generation=0,const char* reason=nullptr,const char* nativeResult=nullptr){
        history_[historyCount_++%history_.size()]={h,fingerprint,now,stage,generation,fields?std::optional(*fields):std::nullopt,reason,nativeResult};
    }
    static Id Age(const Delivery& d,Id now){return d.h.age+LocalObservationAge(now,d.at);}
    static Chain& For(std::array<Chain,Capacity*2>& rows,const Header& h){
        const auto matches=std::find_if(rows.begin(),rows.end(),[&](const Chain& c){return c.target==h.target&&c.type==h.type;});
        if(matches!=rows.end())return *matches;
        auto oldest=std::min_element(rows.begin(),rows.end(),[](const Chain& a,const Chain& b){return a.at<b.at;});
        *oldest={h.target,h.type};return *oldest;
    }
    bool Ready(const Delivery& d,Id now)const{
        if(d.busy||now<d.next)return false;
        // Blood submissions are independent. A region-changing injury still depends on its predecessor.
        if(d.h.type==1||!d.h.previous)return true;
        const auto& prior=seen_[d.h.previous%seen_.size()];
        if(prior.serial==d.h.previous){
            if(prior.settled)return true;
            // Do not pass a previous native presentation that is still in progress or awaiting resources.
            if(std::any_of(in_.begin(),in_.end(),[&](const Delivery& p){return p.h.serial==d.h.previous;}))return false;
        }
        // Give several datagram retries time to recover a reordered effect. A missing old packet cannot starve this wound.
        return LocalObservationAge(now,d.at)>=4*RetryMs;
    }
    bool WouldRewindInjury(const Delivery& d){
        if(d.h.type!=0||For(shownOn_,d.h).serial<d.h.serial)return false;
        const auto& injury=std::get<enemy_wound_native::Fields>(d.fields);
        if(!injury.changedRegions||highest_-d.h.serial>=seen_.size())return true;
        for(const auto& later:seen_)if(later.injuryShown&&later.serial>d.h.serial&&later.target==d.h.target&&
            (!later.regions||later.joint==injury.joint||(later.regions&injury.changedRegions)))return true;
        // The independent joint must still match its recorded local pre-state in the native applier.
        return false;
    }
    void Expire(auto& rows,Id now){
        std::erase_if(rows,[&](const Delivery& d){
            if(d.busy||Age(d,now)<LifetimeMs)return false;
            if(d.deferred)++counts_[d.h.type].deferredExpired;
            ++counts_[d.h.type].expired;Note(d.h,d.fingerprint,now,"expired",nullptr,d.generation,d.waiting?d.waiting:"effect lifetime elapsed");return true;
        });
    }
    bool Acknowledge(Header h){
        if(std::any_of(receipts_.begin(),receipts_.end(),[&](const Header& a){return a.serial==h.serial;}))return true;
        if(receipts_.size()>=Capacity)return false;
        h.kind=Kind::Receipt;h.age=0;h.host=room_.link.host;receipts_.push_back(h);return true;
    }
    bool Next(Id now,Header& h,Outcome& fields){
        std::lock_guard lock(lock_);
        Expire(out_,now);
        if(!(usable_&&room_.Ready(now)))return false;
        if(localFeatures_&&now>=helloDue_){
            h={Scope(room_.link),room_.bodies,{},1,0,0,Kind::Hello,localFeatures_|(peerFeatures_<<2),room_.link.host};
            ++helloSent_;helloDue_=now+((heardAt_&&(echoedFeatures_&localFeatures_)==localFeatures_)?1500:250);return true;
        }
        if(localSurface_&&now>=surfaceDue_){
            h={Scope(room_.link),room_.bodies,{},1,0,0,Kind::SurfaceGeometry,0,room_.link.host};
            surfaceDue_=now+1500;return true;
        }
        if(!receipts_.empty()){h=receipts_.back();receipts_.pop_back();return true;}
        for(auto& d:out_)if(now>=d.next){
            if(d.deferred){
                if(!Negotiated(1u<<d.h.type,now))continue;
                d.deferred=false;d.waiting=nullptr;++counts_[d.h.type].resumed;
                Note(d.h,d.fingerprint,now,"capability restored for witnessed output",nullptr,d.generation);
            }
            h=d.h;fields=d.fields;h.age=static_cast<unsigned>(Age(d,now));d.next=now+RetryMs;
            if(!d.firstSend){
                d.firstSend=true;Note(h,d.fingerprint,now,"first send",nullptr,d.generation);
            }
            ++counts_[h.type].sent;return true;
        }
        return false;
    }
public:
    void Set(Room r,Id now){
        std::lock_guard lock(lock_);
        // The body-presence and encounter clocks are independent. During an observation
        // gap no effect may be applied or authored. Resume pending signed work only
        // after the original pair returns; a new room or body clears it below.
        const auto& l=r.link;
        const bool encounter=r.generation&&l.enabled&&l.connected&&l.run&&l.encounter&&
            l.hostBoot&&l.joinBoot&&l.hostBoot!=l.joinBoot;
        if(encounter&&r.SameEncounter(room_)&&!r.Ready(now)){
            usable_=false;PublishEpoch(now);return;
        }
        const bool changed=!r.Same(room_);
        if(!changed&&!usable_&&r.Ready(now))++restored_;
        if(changed){
            for(const auto& d:out_){if(d.deferred)++counts_[d.h.type].deferredExpired;++counts_[d.h.type].expired;Note(d.h,d.fingerprint,now,"room-ended",nullptr,0,"sender room changed");}
            for(const auto& d:in_){++counts_[d.h.type].expired;Note(d.h,d.fingerprint,now,"room-ended",nullptr,0,"observer room changed");}
            out_.clear();in_.clear();receipts_.clear();sentTo_={};shownOn_={};
            peerFeatures_=echoedFeatures_=0;helloDue_=heardAt_=surfaceDue_=surfaceHeardAt_=0;
            // Sequence numbers never restart for a sender process. Preserve its window on reconnect.
            const Id boot=r.link.host?r.link.joinBoot:r.link.hostBoot;
            if(boot&&boot!=peerBoot_){peerBoot_=boot;seen_={};highest_=0;}
        }
        room_=r;usable_=r.Ready(now);PublishEpoch(now,changed);
    }
    void EnableSurfaceGeometry(){std::lock_guard lock(lock_);localSurface_=true;}
    bool SurfaceGeometry(const hits::Scope& scope,Id now)const{
        std::lock_guard lock(lock_);
        return localSurface_&&surfaceHeardAt_&&LocalObservationAge(now,surfaceHeardAt_)<=4500&&
            usable_&&room_.Ready(now)&&Scope(room_.link)==scope;
    }
    Id Epoch()const{return publishedEpoch_.load(std::memory_order_acquire);}
    void SetLocalFeatures(unsigned mask){
        std::lock_guard lock(lock_);mask&=3;
        if(mask!=localFeatures_){localFeatures_=mask;helloDue_=0;PublishEpoch(room_.link.at,true);}
    }
    bool Supports(Feature feature,Id now)const{
        std::lock_guard lock(lock_);return Negotiated(static_cast<unsigned>(feature),now);
    }
    CaptureResult QueueEffect(hits::Scope scope,hits::Target target,const Outcome& fields,Id now,std::uint32_t generation,Id observedAt=0,bool physicalWitness=false){
        if(!observedAt)observedAt=now;
        if(now<observedAt||now-observedAt>=LifetimeMs)return {0,"owner output expired before target binding"};
        if(!scope||!target)return {0,"effect lacks paired occurrence"};
        if(!Valid(fields))return {0,"invalid native effect fields"};
        std::lock_guard lock(lock_);
        const auto flag=1u<<fields.index();
        const bool deferred=!Negotiated(flag,now);
        if(Scope(room_.link)!=scope)return {0,"capture room changed"};
        if(deferred&&(!physicalWitness||!generation||!room_.generation||!room_.bodies[0]||!room_.bodies[1]||
           !heardAt_||LocalObservationAge(now,heardAt_)>4500+LifetimeMs||
           (localFeatures_&peerFeatures_&echoedFeatures_&flag)!=flag))
            return {0,"effect capability unavailable"};
        if(nextSerial_==UINT64_MAX)return {0,"effect serial exhausted"};
        Expire(out_,now);
        if(out_.size()>=Capacity){++full_;return {0,"outgoing effect queue full"};}
        Header h{scope,room_.bodies,target,++nextSerial_,0,0,Kind::Offer,static_cast<unsigned>(fields.index()),room_.link.host};
        auto& last=For(sentTo_,h);
        if(last.serial&&LocalObservationAge(now,last.at)<LifetimeMs)h.previous=last.serial;
        last.serial=h.serial;last.at=now;
        const auto fingerprint=Fingerprint(fields);
        const char* waiting=deferred?"awaiting original peer capability":nullptr;
        out_.push_back({h,fields,observedAt,now,fingerprint,false,generation,waiting,deferred});
        if(deferred)++counts_[h.type].deferred;
        ++counts_[h.type].queued;Note(h,fingerprint,now,"queued",&fields,generation,waiting);
        return {h.serial,nullptr};
    }
    Id Queue(hits::Scope scope,hits::Target target,const Outcome& fields,Id now,std::uint32_t generation=0){
        return QueueEffect(scope,target,fields,now,generation).serial;
    }
    template<class Verify> bool Receive(Bytes bytes,Id now,Verify verify){
        if(bytes.size()<Prefix+MacSize||bytes.size()>Maximum||!Marker(bytes))return false;
        const auto plain=bytes.first(bytes.size()-MacSize);
        if(!verify(plain,bytes.last(MacSize)))return false;
        Header h{};Outcome fields{};
        if(!Decode(plain,h,fields))return false;
        std::lock_guard lock(lock_);
        const auto reject=[&](const char* reason){
            if(h.kind==Kind::Offer||h.kind==Kind::Receipt)Note(h,0,now,"wire-refused",nullptr,0,reason);
            return false;
        };
        if(!(usable_&&room_.Ready(now))||!Fits(h,room_)){++signedRoomMiss_;return reject("signed room, seat or encounter differs");}
        if(h.kind==Kind::SurfaceGeometry){surfaceHeardAt_=now;return true;}
        if(h.kind==Kind::Hello){
            ++helloReceived_;const unsigned offered=h.type&3,echo=h.type>>2;
            const bool changed=peerFeatures_!=offered;
            if(!heardAt_||changed||echoedFeatures_!=echo)helloDue_=now;
            heardAt_=now;peerFeatures_=offered;echoedFeatures_=echo;PublishEpoch(now,changed);return true;
        }
        if(!(localFeatures_&peerFeatures_&(1u<<h.type)))return reject("effect type unavailable on this pair");
        if(h.kind==Kind::Receipt){
            const auto it=std::find_if(out_.begin(),out_.end(),[&](const Delivery& d){return d.h.serial==h.serial;});
            if(it==out_.end())return true;
            if(it->h.target!=h.target||it->h.type!=h.type||it->h.previous!=h.previous){++mismatch_;return reject("receipt does not match offered effect");}
            ++counts_[h.type].acknowledged;Note(h,it->fingerprint,now,"acknowledged");out_.erase(it);return true;
        }
        const auto fingerprint=Fingerprint(fields);
        auto& used=seen_[h.serial%seen_.size()];
        if(used.serial==h.serial){
            if(used.target!=h.target||used.fingerprint!=fingerprint||used.previous!=h.previous){++mismatch_;return reject("serial already identifies a different effect");}
            ++duplicates_;return Acknowledge(h)||reject("receipt queue full");
        }
        if(h.serial<highest_&&highest_-h.serial>=seen_.size()){++duplicates_;return reject("serial predates retained offers");}
        Expire(in_,now);
        if(in_.size()>=Capacity){++full_;return reject("incoming effect queue full");}
        if(!Acknowledge(h))return reject("receipt queue full");
        in_.push_back({h,fields,now,now,fingerprint});
        highest_=std::max(highest_,h.serial);used={h.serial,fingerprint,h.previous,h.target};
        ++counts_[h.type].received;Note(h,fingerprint,now,"received",&fields);return true;
    }
    template<class Sign,class Tx> void Send(Id now,Sign sign,Tx&& transmit){
        for(unsigned i=0;i<24;++i){
            Header h{};Outcome f{};if(!Next(now,h,f))break;
            Buffer bytes{};const unsigned n=Encode(bytes,h,f);if(!n)continue;
            const auto mac=sign(Bytes(bytes).first(n));std::copy(mac.begin(),mac.end(),bytes.begin()+n);
            transmit(Bytes(bytes).first(n+MacSize));
        }
    }
    bool Current(const Header& h,Id localEpoch,Id now)const{
        std::lock_guard lock(lock_);return (usable_&&room_.Ready(now))&&room_.generation==localEpoch&&Fits(h,room_);
    }
    template<class Show> void Drain(Id now,Show&& show){
        for(unsigned i=0;i<12;++i){
            Delivery event{};Id epoch{};
            {
                std::lock_guard lock(lock_);if(!(usable_&&room_.Ready(now)))return;
                Expire(in_,now);
                const auto it=std::find_if(in_.begin(),in_.end(),[&](const Delivery& d){return Ready(d,now);});
                if(it==in_.end())return;
                if(WouldRewindInjury(*it)){
                    auto& seen=seen_[it->h.serial%seen_.size()];if(seen.serial==it->h.serial)seen.settled=true;
                    ++counts_[it->h.type].refused;Note(it->h,it->fingerprint,now,"late-predecessor",nullptr,0,"would rewind a newer injury");in_.erase(it);continue;
                }
                it->busy=true;event=*it;epoch=room_.generation;
            }
            std::uint32_t generation{};const Verdict result=show(event.h,event.fields,epoch,generation);
            std::lock_guard lock(lock_);
            if(room_.generation!=epoch||!Fits(event.h,room_))continue;
            const auto it=std::find_if(in_.begin(),in_.end(),[&](const Delivery& d){return d.h.serial==event.h.serial;});
            if(it==in_.end())continue;
            if(result==Decision::Pending){it->busy=false;it->next=now+20;it->generation=generation;it->waiting=result.reason;continue;}
            auto& seen=seen_[event.h.serial%seen_.size()];if(seen.serial==event.h.serial)seen.settled=true;
            if(event.h.type==0&&result==Decision::Presented){
                auto& last=For(shownOn_,event.h);last.serial=(std::max)(last.serial,event.h.serial);last.at=now;
                if(seen.serial==event.h.serial){
                    const auto& injury=std::get<enemy_wound_native::Fields>(event.fields);
                    seen.injuryShown=true;seen.regions=injury.changedRegions;seen.joint=injury.joint;
                }
            }
            auto& count=counts_[event.h.type];
            if(result==Decision::Presented)++count.presented;else ++count.refused;
            Note(event.h,event.fingerprint,now,result==Decision::Presented?"presented":"refused",&event.fields,generation,result.reason,result.nativeResult);in_.erase(it);
        }
    }
    void AfterFrameDeath(const Header& h,Id epoch,Id now,unsigned generation){
        std::lock_guard lock(lock_);
        if(epoch!=room_.generation||!Fits(h,room_)||h.type>=counts_.size())return;
        ++counts_[h.type].beforeFrameDeath;
        Note(h,0,now,"living presentation followed by same-frame zero HP",nullptr,generation);
    }
    std::string Json()const{
        decltype(history_) history;decltype(counts_) counts;Id duplicates{},mismatch{},full{},total{},helloSent{},helloReceived{},roomMiss{},restored{};std::size_t outgoing{},incoming{};unsigned local{},peer{},echo{};
        {std::lock_guard lock(lock_);history=history_;counts=counts_;duplicates=duplicates_;mismatch=mismatch_;
         full=full_;helloSent=helloSent_;helloReceived=helloReceived_;roomMiss=signedRoomMiss_;restored=restored_;
         total=historyCount_;outgoing=out_.size();incoming=in_.size();local=localFeatures_;peer=peerFeatures_;echo=echoedFeatures_;}
        std::string s="{\"helloSent\":"+std::to_string(helloSent)+",\"helloReceived\":"+std::to_string(helloReceived)+
            ",\"signedRoomMiss\":"+std::to_string(roomMiss)+",\"presenceRestored\":"+std::to_string(restored)+
            ",\"duplicates\":"+std::to_string(duplicates)+",\"mismatch\":"+std::to_string(mismatch)+
            ",\"full\":"+std::to_string(full)+",\"outgoing\":"+std::to_string(outgoing)+",\"incoming\":"+std::to_string(incoming)+
            ",\"localFeatures\":"+std::to_string(local)+",\"peerFeatures\":"+std::to_string(peer)+",\"peerEcho\":"+std::to_string(echo);
        for(unsigned i=0;i<2;++i){
            const auto& c=counts[i];s+=i?",\"blood\":{":",\"injury\":{";
            s+="\"captured\":"+std::to_string(c.queued)+",\"sent\":"+std::to_string(c.sent)+",\"acknowledged\":"+
                std::to_string(c.acknowledged)+",\"received\":"+std::to_string(c.received)+",\"presented\":"+
                std::to_string(c.presented)+",\"refused\":"+std::to_string(c.refused)+",\"expired\":"+std::to_string(c.expired)+",\"witnessedDuringCapabilityGap\":"+
                std::to_string(c.deferred)+",\"resumedAfterGap\":"+std::to_string(c.resumed)+",\"expiredDuringGap\":"+std::to_string(c.deferredExpired)+",\"presentedBeforeSameFrameDeath\":"+std::to_string(c.beforeFrameDeath)+"}";
        }
        s+=",\"historyTotal\":"+std::to_string(total)+",\"history\":[";
        const Id first=total>history.size()?total-history.size():0;
        for(Id i=first;i<total;++i){
            const auto& item=history[i%history.size()];const Header& h=item.h;if(i>first)s+=",";
            const bool hostShot=h.kind==Kind::Receipt?!h.host:h.host;
            s+="{\"serial\":"+std::to_string(h.serial)+",\"hostShot\":"+(hostShot?"true":"false")+
                ",\"run\":"+std::to_string(h.scope.run)+",\"encounter\":"+
                std::to_string(h.scope.encounter)+",\"hostBoot\":"+std::to_string(h.scope.hostBoot)+",\"guestBoot\":"+
                std::to_string(h.scope.guestBoot)+",\"spawner\":"+std::to_string(h.target.spawner)+",\"occurrence\":"+
                std::to_string(h.target.occurrence)+",\"hostEnemy\":"+std::to_string(h.target.hostId)+",\"guestEnemy\":"+
                std::to_string(h.target.guestId)+",\"kind\":"+std::to_string(h.type)+",\"hash\":"+std::to_string(item.fingerprint)+
                ",\"previous\":"+std::to_string(h.previous)+",\"localGeneration\":"+std::to_string(item.generation)+
                ",\"at\":"+std::to_string(item.at)+",\"stage\":\""+item.stage+"\"";
            if(item.reason)s+=",\"reason\":\""+std::string(item.reason)+"\"";
            if(item.nativeResult)s+=",\"nativeResult\":\""+std::string(item.nativeResult)+"\"";
            if(item.fields)s+=",\"effect\":"+std::visit([](const auto& v)->std::string{
                if constexpr(requires{Details(v);})return Details(v);else return "{}";},*item.fields);
            s+="}";
        }
        return s+"]}";
    }
private:
    Id peerBoot_{};
};
inline Channel channel;
inline Id Epoch(){return channel.Epoch();}
inline bool PeerCapable(Feature feature,Id now){return channel.Supports(feature,now);}
inline enemy_wound_fiber::ReplayIdentity presenting;
struct Presenting {
    enemy_wound_fiber::ReplayIdentity::Scope binding{presenting,1};
};
using CaptureFn=CaptureResult(*)(std::uintptr_t,std::uintptr_t,const Outcome&,Id,Id);
inline std::atomic<CaptureFn> routeCapture{};
inline CaptureResult Capture(std::uintptr_t shooter,std::uintptr_t victim,const Outcome& fields,Id now,Id trace=0){
    const auto route=routeCapture.load(std::memory_order_acquire);
    if(presenting)return {0,"observer replay cannot author effects"};
    if(!route)return {0,"capture route unavailable"};
    if(!shooter||!victim||shooter==victim)return {0,"invalid shooter or victim"};
    return route(shooter,victim,fields,now,trace);
}
}
