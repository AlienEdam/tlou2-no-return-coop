#pragma once
#include "enemy_ping_wire.hpp"
#include "enemy_ping_frame_timing.hpp"
#include <atomic>
#include <mutex>
#include <vector>

namespace standalone::enemy_ping {
enum class VoiceResult { Pending, Played, Dropped };
struct Visual {Target target{};Resolved body{};Id serial{};bool local{};unsigned youngestAge{LifetimeMs};};
class Channel {
    struct Mark {
        Target target{};
        Id serial{},cue{},arrived{};
        unsigned initialAge{};
        bool local{},voicePending{},voiceBusy{};
        Id sid{};
        std::uint32_t book{};
        Id nextVoice{};bool waitForPair{};
        Id Age(Id now)const{return initialAge+LocalObservationAge(now,arrived);}
    };
    struct Outgoing {
        Target target{};
        Id serial{},cue{},born{},next{},challenge{};
        bool answer{},waitForPair{};
    };
    struct Incoming {
        Target target{};
        Id serial{},cue{},arrived{},next{},challenge{},issued{};
        unsigned initialAge{};
    };
    // Marking different enemies in quick succession permits out-of-order delivery.
    struct Window {
        static constexpr unsigned Size=Capacity*2;
        std::array<Id,Size> received{};
        Id highest{};
        bool Seen(Id id)const{return received[id%Size]==id||(id<highest&&highest-id>=Size);}
        void Take(Id id){received[id%Size]=id;highest=std::max(highest,id);}
    };
    static constexpr unsigned RetryMs=160,MaxRoundTripMs=1600;
    mutable std::mutex lock_;
    Room room_{};
    bool usable_{};
    std::vector<Mark> marks_;
    std::vector<Outgoing> out_;
    std::vector<Incoming> in_;
    Window seen_{};
    FrameTiming times_{};
    std::atomic<Id> missedGaps_{};
    Id nextSerial_{},nextChallenge_{};
    Id bankSequence_{},peerBankSequence_{},peerBankAt_{},nextBankAt_{},localBankAt_{};
    bool localBank_{},peerBank_{},bankSampled_{};
    static constexpr Target VoiceBankTarget{1,0};
    bool RecentBank(Id sample,Id now)const{return sample&&LocalObservationAge(now,sample)<2500;}
    bool PairedBank(Id now)const{
        return room_.directionalMarks&&localBank_&&peerBank_&&RecentBank(localBankAt_,now)&&RecentBank(peerBankAt_,now);
    }
    bool BankPacket(Id now,Datagram& packet){
        std::lock_guard guard(lock_);
        if(!bankSampled_||!usable_||!room_.Ready(now)||now<nextBankAt_||bankSequence_==UINT64_MAX)return false;
        nextBankAt_=now+750;
        packet=Packet(Kind::Offer,++bankSequence_,VoiceBankTarget,localBank_&&RecentBank(localBankAt_,now)?EnglishBankId:0,0,0);
        return true;
    }
    static bool SameEvent(const auto& a,const auto& b){
        return a.serial==b.serial&&a.target==b.target&&a.cue==b.cue;
    }
    static auto WithSerial(auto& rows,Id serial){
        return std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.serial==serial;});
    }
    bool In(const Room& expected,Id now)const{return usable_&&room_.Ready(now)&&room_.Same(expected);}
    void Expire(Id now){
        std::erase_if(marks_,[&](const auto& m){return m.Age(now)>=LifetimeMs;});
        std::erase_if(out_,[&](const auto& o){return LocalObservationAge(now,o.born)>=LifetimeMs;});
        std::erase_if(in_,[&](const auto& i){return i.initialAge+LocalObservationAge(now,i.arrived)>=LifetimeMs;});
    }
    void Forget(Target target){
        std::erase_if(marks_,[&](const auto& m){return m.target==target;});
        std::erase_if(out_,[&](const auto& o){return o.target==target;});
        std::erase_if(in_,[&](const auto& i){return i.target==target;});
    }
    void Reset(){
        room_={};usable_=false;marks_.clear();out_.clear();in_.clear();seen_={};
        peerBankSequence_=peerBankAt_=nextBankAt_=localBankAt_=0;
        localBank_=peerBank_=bankSampled_=false;
        // Retain serials and challenges through disconnects and encounter re-entry.
    }
    Datagram Packet(Kind kind,Id serial,Target target,Id cue,Id challenge,unsigned age)const{
        const auto& l=room_.link;
        return {kind,l.host,l.hostBoot,l.joinBoot,l.run,l.encounter,room_.bodies,serial,target,cue,challenge,age};
    }
    bool Next(Id now,Datagram& result){
        std::lock_guard guard(lock_);
        if(!usable_||!room_.Ready(now))return false;
        Expire(now);
        for(auto& i:in_){
            if(now<i.next)continue;
            if(!i.challenge||LocalObservationAge(now,i.issued)>=MaxRoundTripMs){
                if(nextChallenge_==UINT64_MAX)continue;
                i.challenge=++nextChallenge_;i.issued=now;
            }
            result=Packet(Kind::Probe,i.serial,i.target,i.cue,i.challenge,0);
            i.next=now+RetryMs;return true;
        }
        for(auto& o:out_){
            if(o.waitForPair||(o.challenge?!o.answer:now<o.next))continue;
            const auto age=static_cast<unsigned>(LocalObservationAge(now,o.born));
            result=Packet(o.challenge?Kind::Confirm:Kind::Offer,o.serial,o.target,o.cue,o.challenge,age);
            o.answer=false;o.next=now+RetryMs;return true;
        }
        return false;
    }
    bool Accept(const Datagram& d,Id now){
        std::lock_guard guard(lock_);
        if(!usable_||!room_.Ready(now)||!FromPartner(d,room_))return false;
        Expire(now);
        if(d.kind==Kind::Probe){
            const auto o=WithSerial(out_,d.serial);
            if(o==out_.end()||!SameEvent(*o,d)||d.challenge<o->challenge)return false;
            o->challenge=d.challenge;o->answer=true;
            return true;
        }
        if(seen_.Seen(d.serial))return true;
        const auto i=WithSerial(in_,d.serial);
        if(d.kind==Kind::Offer){
            if(i!=in_.end())return SameEvent(*i,d);
            if(in_.size()>=Capacity)return false;
            in_.push_back({d.target,d.serial,d.cue,now,now,0,0,d.age});
            return true;
        }
        if(i==in_.end()||!SameEvent(*i,d)||i->challenge!=d.challenge)return false;
        // The reply must have been sent after our probe. Its round-trip time bounds
        // the return transit even if the PCs have completely different uptime clocks.
        const auto roundTrip=LocalObservationAge(now,i->issued);
        if(roundTrip>=MaxRoundTripMs||d.age+roundTrip>=LifetimeMs)return false;
        const auto prior=std::find_if(marks_.begin(),marks_.end(),[&](const Mark& m){return !m.local&&m.target==d.target;});
        if(prior==marks_.end()&&marks_.size()>=Capacity*2)return false;
        seen_.Take(d.serial);in_.erase(i);
        if(prior!=marks_.end()&&prior->serial>=d.serial)return true;
        const Mark mark{d.target,d.serial,d.cue,now,static_cast<unsigned>(d.age+roundTrip),false,d.cue!=0};
        if(prior!=marks_.end())*prior=mark;else marks_.push_back(mark);
        times_.Accepted(room_,now,d.serial,d.target,false);
        return true;
    }
    auto FindMark(const Mark& work){
        return std::find_if(marks_.begin(),marks_.end(),[&](const Mark& m){
            return m.local==work.local&&m.serial==work.serial&&m.target==work.target;
        });
    }
public:
    Channel(){marks_.reserve(Capacity*2);out_.reserve(Capacity);in_.reserve(Capacity);}
    void Set(Room room,Id now){
        std::lock_guard guard(lock_);
        const auto& l=room.link;
        if(!room.generation||!l.enabled||!l.connected||!l.run||!l.encounter||!l.hostBoot||!l.joinBoot||l.hostBoot==l.joinBoot){
            if(room_.generation)Reset();
            return;
        }
        if(room_.generation&&!room.SameEncounter(room_))Reset();
        if(!room.Ready(now)){usable_=false;return;}
        if(room_.generation&&room.bodies!=room_.bodies)Reset();
        // A late network tick can outlast the 500 ms observation freshness window.
        // The same bodies may resume their original mark lease; missed time still counts.
        room_=room;usable_=true;
    }
    Room Current(Id now)const{
        std::lock_guard guard(lock_);
        if(!usable_||!room_.Ready(now))return {};
        auto result=room_;
        result.ellieMarks=PairedBank(now);
        return result;
    }
    void VoiceBank(const Room& expected,bool ready,Id now){
        std::lock_guard guard(lock_);
        if(!In(expected,now))return;
        if(!bankSampled_||ready!=localBank_)nextBankAt_=0;
        bankSampled_=true;localBank_=ready;localBankAt_=now;
    }
    bool Publish(const Room& expected,Target target,Id cue,Id now,const nr_enemy::Key& body={},bool waitForPair=false){
        return PublishChosen(expected,target,now,body,waitForPair,[cue](bool){return cue;});
    }
    template<class Choose> bool PublishChosen(const Room& expected,Target target,Id now,const nr_enemy::Key& body,
                                              bool waitForPair,Choose&& choose){
        if(!target||(waitForPair&&!body)||(body&&(body.run!=expected.link.run||body.encounter!=expected.link.encounter||body.spawner!=target.spawner||body.occurrence!=target.occurrence)))return false;
        std::lock_guard guard(lock_);
        if(!In(expected,now)||nextSerial_==UINT64_MAX)return false;
        Expire(now);
        if(out_.size()>=Capacity||marks_.size()>=Capacity*2||
           std::any_of(marks_.begin(),marks_.end(),[&](const Mark& m){return m.local&&m.target==target;}))return false;
        const Id cue=choose(PairedBank(now));
        const auto serial=++nextSerial_;
        marks_.push_back({target,serial,cue,now,0,true,cue!=0,false,body.id,body.book,0,waitForPair});
        out_.push_back({target,serial,cue,now,now,0,false,waitForPair});
        times_.Accepted(room_,now,serial,target,true);
        return true;
    }
    void ObserveFrameGap(Id previous,Id now){
        if(!previous||now<=previous||now-previous<FrameTiming::MinGapMs)return;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){missedGaps_.fetch_add(1,std::memory_order_relaxed);return;}
        if(room_.generation)times_.LongGap(previous,now);
    }
    FrameTiming Timing()const{
        std::lock_guard guard(lock_);
        auto result=times_;result.skippedGaps=missedGaps_.load(std::memory_order_relaxed);return result;
    }
    template<class Sign,class Tx> void Send(Id now,Sign&& sign,Tx&& transmit){
        const auto send=[&](const Datagram& d,bool bank){
            auto bytes=Encode(d);
            if(bank)bytes[2]='V';
            const auto tag=sign(Bytes(bytes).first(Payload));
            std::copy_n(tag.begin(),32,bytes.begin()+Payload);
            transmit(Bytes(bytes));
        };
        Datagram d;
        if(BankPacket(now,d))send(d,true);
        for(unsigned n=0;n<8&&Next(now,d);++n)send(d,false);
    }
    template<class Verify> bool Receive(Bytes bytes,Id now,Verify&& verify){
        Datagram d;
        if(bytes.size()!=WireSize||!verify(bytes.first(Payload),bytes.last(32)))return false;
        if(!VoiceBankMarker(bytes))return Decode(bytes,d)&&Accept(d,now);
        Buffer frame{};
        std::copy(bytes.begin(),bytes.end(),frame.begin());
        frame[2]='M';
        if(!Decode(frame,d)||d.kind!=Kind::Offer||d.target!=VoiceBankTarget||d.age)return false;
        std::lock_guard guard(lock_);
        if(!usable_||!room_.Ready(now)||!FromPartner(d,room_))return false;
        if(d.serial>peerBankSequence_){
            peerBankSequence_=d.serial;peerBank_=d.cue==EnglishBankId;peerBankAt_=now;
        }
        return true;
    }
    template<class ResolveFn,class Show,class Voice>
    void Present(const Room& expected,Id now,ResolveFn&& resolve,Show&& show,Voice&& voice){
        PresentTargets(expected,now,resolve,[&](const Visual& mark,unsigned age){show(mark.body.id,age);},voice);
    }
    template<class ResolveFn,class Show,class Voice>
    void PresentTargets(const Room& expected,Id now,ResolveFn&& resolve,Show&& show,Voice&& voice){
        // Both native callbacks run only on the caller's VM thread and outside the socket lock.
        static thread_local bool inside{};
        if(inside)return;
        struct Frame {bool& flag;~Frame(){flag=false;}} frame{inside};inside=true;
        static thread_local std::array<Mark,Capacity*2> work;
        static thread_local std::array<Id,Capacity*2> drawn;
        size_t count{},shown{};
        {
            std::lock_guard guard(lock_);
            if(!In(expected,now)||marks_.empty())return;
            Expire(now);count=marks_.size();std::copy(marks_.begin(),marks_.end(),work.begin());
        }
        for(size_t k=0;k<count;++k){
            const auto& m=work[k];
            const auto body=resolve(m.target);
            bool say{};
            {
                std::lock_guard guard(lock_);
                if(!In(expected,now))return;
                const auto row=FindMark(m);if(row==marks_.end())continue;
                if(body.state==Availability::Terminal||(row->sid&&body.state==Availability::UnverifiedFaction)||
                   (body.state==Availability::Live&&row->sid&&(row->sid!=body.id||row->book!=body.book))){
                    Forget(m.target);continue;
                }
                if(body.state!=Availability::Live||!body.id||!body.book)continue;
                row->sid=body.id;row->book=body.book;
                if(row->waitForPair){
                    const auto queued=WithSerial(out_,row->serial);if(queued!=out_.end())queued->waitForPair=false;
                    row->waitForPair=false;
                }
                say=row->voicePending&&!row->voiceBusy&&now>=row->nextVoice;
                if(say){row->voiceBusy=true;row->nextVoice=now+RetryMs;}
            }
            if(std::find(drawn.begin(),drawn.begin()+shown,body.id)==drawn.begin()+shown){
                auto age=m.Age(now);
                const auto other=std::find_if(work.begin()+k+1,work.begin()+count,[&](const Mark& candidate){
                    return candidate.target==m.target;
                });
                auto youngest=age;
                if(other!=work.begin()+count){
                    const auto otherAge=other->Age(now);youngest=std::min(age,otherAge);
                    if(Opacity(otherAge)>Opacity(age))age=otherAge;
                }
                drawn[shown++]=body.id;show(Visual{m.target,body,m.serial,m.local,static_cast<unsigned>(youngest)},static_cast<unsigned>(age));
            }
            if(say){
                const auto result=voice(m.local,m.cue,m.serial);
                std::lock_guard guard(lock_);
                if(!In(expected,now))return;
                const auto row=FindMark(m);if(row==marks_.end())continue;
                row->voiceBusy=false;row->voicePending=result==VoiceResult::Pending;
            }
        }
    }
};
inline Channel channel;
}
