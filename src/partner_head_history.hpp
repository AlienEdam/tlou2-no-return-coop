// Local status only. Both PCs sample the same signed movement sequences.
#pragma once
#include "partner_head_native.hpp"
#include <vector>

namespace standalone::partner_head {
struct TargetEvidence {
    std::uint64_t partnerLook{},slot{},generation{},actor{};
    Target object{},interest{};
    bool operator==(const TargetEvidence&)const=default;
};
inline TargetEvidence ReadTarget(std::uintptr_t owner){
    if(!targetVerified.load(std::memory_order_relaxed)||!partner_input::enabled.load(std::memory_order_relaxed))return {};
    const auto peer=partner_input::Current().life;
    if(peer.run||!peer.outfit||!peer.generation||!San(peer.handle)||!San(peer.actor)||peer.actor==owner||
       Rd<std::uintptr_t>(peer.handle+8)!=peer.actor||Rd<unsigned>(peer.actor+0x94)!=peer.generation||
       Rd<std::uint64_t>(peer.actor+0x180)!=peer.outfit)return {};
    unsigned char flags{};
    if(!SafeRW(peer.actor+0x0c,&flags,1,false)||(flags&1))return {};
    // Compare identities only. Never follow the look controller's object pointer.
    const auto classify=[&](std::uintptr_t offset){
        std::uintptr_t slot{};unsigned generation{};
        if(!SafeRW(owner+offset,&slot,sizeof slot,false)||
           !SafeRW(owner+offset+8,&generation,sizeof generation,false))return Target::Unknown;
        if(!slot&&!generation)return Target::Empty;
        if(!slot||!generation)return Target::Unknown;
        if(slot!=peer.handle)return Target::DifferentSlot;
        return generation==peer.generation?Target::Partner:Target::Stale;
    };
    // The chosen point of interest can outlive its use. Only the final
    // object destination identifies an object the controller is following.
    return {peer.outfit,peer.handle,peer.generation,peer.actor,classify(0x4a88),classify(0x3bd0)};
}

class History {
    enum class Result { Sent, NoHead, Missing, Refused, Unreadable, Different, Matched, Expired, Busy, Received };
    struct Source {
        std::uint64_t at{};
        SampleKey key{};
        Result result{};
        Pose pose{};
        Selection target{};
    };
    struct Draw {
        std::uint64_t at{};
        SampleKey key{};
        Result result{};
        Pose read{};
        SampleKey applied{};
        bool missing{},held{};
        Pose attempted{};
    };
    static void Rotations(std::ostream& out,const Pose& pose){
        out<<','<<pose.skeleton<<','<<pose.hierarchy;
        for(const auto& q:pose.rotation)for(float x:q)out<<','<<std::bit_cast<unsigned>(x);
    }
    static void Key(std::ostream& out,const SampleKey& k){
        out<<','<<k.look<<','<<k.stream<<','<<k.life<<','<<k.lower<<','<<k.upper
           <<','<<std::bit_cast<unsigned>(k.fraction);
    }
    static void Fields(std::ostream& out,const Source& row){
        Rotations(out,row.pose);
        out<<','<<row.target.at<<','<<row.target.partnerLook<<','<<unsigned(row.target.object)<<','<<unsigned(row.target.interest);
    }
    static void Fields(std::ostream& out,const Draw& row){
        Rotations(out,row.read);
        Key(out,row.applied);
        out<<','<<unsigned(row.missing)<<','<<unsigned(row.held);
        Rotations(out,row.key.first);Rotations(out,row.key.second);
        Rotations(out,row.attempted);
    }
    template<class Row,unsigned Capacity> struct Lane {
        std::mutex mutex;
        std::uint64_t total{};
        std::atomic<std::uint64_t> busy{};
        std::array<Row,Capacity> rows{};
        auto TryLock(){
            std::unique_lock lock(mutex,std::try_to_lock);
            if(!lock)++busy;
            return lock;
        }
        void Record(const Row& row){
            auto lock=TryLock();
            if(lock)AppendLocked(row);
        }
        void AppendLocked(const Row& row){
            if constexpr(std::is_same_v<Row,Draw>){
                // Repeated draws of a frozen endpoint cannot evict an entire turn.
                // Never suppress a changed result or a different applied sample.
                if(total){
                    const auto& last=rows[(total-1)%Capacity];
                    const auto same=[](const SampleKey& a,const SampleKey& b){
                        return a.look==b.look&&a.stream==b.stream&&a.life==b.life&&
                               a.lower==b.lower&&a.upper==b.upper&&a.fraction==b.fraction;
                    };
                    if(same(last.key,row.key)&&same(last.applied,row.applied)&&last.result==row.result&&
                       last.missing==row.missing&&last.held==row.held&&last.read.rotation==row.read.rotation)return;
                }
            }
            rows[total++%Capacity]=row;
        }
        void Write(std::ostream& out){
            std::vector<Row> copy;
            copy.reserve(Capacity);
            std::uint64_t first{};
            {
                std::lock_guard lock(mutex);
                first=total>Capacity?total-Capacity:0;
                for(auto i=first;i<total;++i)copy.push_back(rows[i%Capacity]);
            }
            out<<"{\"overwritten\":"<<first<<",\"busy\":"<<busy.load()<<",\"rows\":[";
            bool comma=false;
            for(const auto& row:copy){
                if(comma)out<<',';
                comma=true;
                out<<'['<<row.at;Key(out,row.key);out<<','<<unsigned(row.result);
                Fields(out,row);out<<']';
            }
            out<<"]}";
        }
    };
    Lane<Source,1536> sent_,received_;
    Lane<Draw,3072> display_;
    // Protected by the display lane. A fresh pose after expiry must have
    // a later publication time because the previous one aged past 100 ms.
    std::uint64_t expiredAt_{};
    // Last request logged as Expired. A frozen request whose stock head keeps
    // moving must not append one Expired row per callback.
    SampleKey expiredKey_{};
    static bool SameKey(const SampleKey& a,const SampleKey& b){
        return a.look==b.look&&a.stream==b.stream&&a.life==b.life&&
               a.lower==b.lower&&a.upper==b.upper&&a.fraction==b.fraction;
    }
    Latest request_; // independent of the 100 ms playback hold
    std::atomic<std::uint64_t> publication_{};
public:
    void Sent(const SampleKey& key,const Pose& pose,Selection target){
        if(Sampled(key)&&partner_input::enabled)
            sent_.Record({GetTickCount64(),key,Valid(pose)?Result::Sent:Result::NoHead,pose,target});
    }
    void Received(const SampleKey& key,const Pose& pose){
        if(Sampled(key)&&partner_input::enabled)
            received_.Record({GetTickCount64(),key,Valid(pose)?Result::Received:Result::NoHead,pose});
    }
    void Retire(){request_.Retire();}
    // One game-thread publisher. A worker crossing an update must never
    // combine a prior request with a new pose, or delay the normal write.
    void BeginRequest(){++publication_;}
    void Request(const Snapshot& v){
        if(!v.sample.stream||!partner_input::enabled)Retire();
        else if(!request_.Set(v)){Retire();++display_.busy;}
        ++publication_;
    }
    std::uint64_t Publication()const{return publication_.load();}
    Snapshot Requested(std::uint64_t start,std::uintptr_t actor,unsigned generation,std::uint64_t look,
                       std::uint64_t epoch,std::uint64_t now){
        if(!partner_input::enabled)return {};
        Snapshot old{};bool busy{};
        auto v=request_.Get(actor,generation,look,epoch,now,&old,&busy);
        if(busy||(start&1)||start!=Publication()){++display_.busy;return {};}
        return v.actor?v:old;
    }
    template<class Current> void Display(const Snapshot& request,const Snapshot& pose,const Snapshot& expired,
                                          bool busy,bool written,Current current){
        if(!partner_input::enabled)return;
        const auto& v=request;
        if(!v.actor)return;
        const bool sampled=Sampled(v.sample)||Sampled(pose.sample);
        if(!sampled&&!expired.actor)return;
        auto lock=display_.TryLock();
        if(!lock)return;
        // Expiry itself merits one row. The old pose must never lend its
        // sequence to later requests once it can no longer be written.
        if(!sampled&&expiredAt_==expired.at)return;
        // After the first Expired row, the same request needs a new sample
        // before the same expired outcome is logged again.
        if(!pose.actor&&!busy&&expired.actor&&expiredAt_==expired.at&&SameKey(expiredKey_,v.sample))return;
        Draw row{GetTickCount64(),v.sample,Result::Missing};
        row.missing=!Valid(v.pose);
        if(pose.actor){
            row.attempted=pose.pose;
            row.result=written?Result::Unreadable:Result::Refused;
            if(written){
                row.applied=pose.sample;
                row.held=row.missing||pose.at!=v.at||pose.sample.stream!=v.sample.stream||pose.sample.life!=v.sample.life||
                         pose.sample.look!=v.sample.look||pose.sample.lower!=v.sample.lower||
                         pose.sample.upper!=v.sample.upper||pose.sample.fraction!=v.sample.fraction;
            }
        }else if(busy)row.result=Result::Busy;
        else if(expired.actor)row.result=Result::Expired;
        // Observe after all normal writers, even if no managed pose was available.
        // A partial write can be visible. Neither lookup may warm, invalidate
        // or delay the worker's playback cache.
        if(current()){
            const auto view=Inspect<FindJointRows>(v.actor);
            if(view.rows&&view.look==v.look&&view.generation==v.generation){
                Pose read{view.skeleton,view.hierarchy};
                bool ok=true;
                for(unsigned i=0;i<view.joint.size();++i)
                    if(!SafeRW(view.rows+48ull*view.joint[i]+16,read.rotation[i].data(),sizeof(Q4),false)){ok=false;break;}
                if(ok&&view==Inspect<FindJointRows>(v.actor)&&current()){
                    row.read=read;
                    if(written)row.result=SameRig(read,pose.pose)&&read.rotation==pose.pose.rotation?Result::Matched:Result::Different;
                }
            }
        }
        if(expired.actor)expiredAt_=expired.at;
        if(row.result==Result::Expired)expiredKey_=v.sample;
        display_.AppendLocked(row);
    }
    void Write(std::ostream& out){
        out<<"{\"stride\":"<<Stride<<",\"targetVerified\":"<<unsigned(targetVerified.load())<<",\"sent\":";
        sent_.Write(out);out<<",\"received\":";received_.Write(out);out<<",\"display\":";display_.Write(out);out<<'}';
    }
};
inline History history;
}
