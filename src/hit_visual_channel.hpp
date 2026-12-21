#pragma once
#include "hit_visual_record.hpp"
#include "limb_record.hpp"
#include <map>
#include <tuple>
#include <mutex>
#include <atomic>
#include <optional>
#include <sstream>

namespace standalone::hit_visuals {
inline std::atomic<bool> available{};
struct Counts {
    Id hits{},stock{},derived{},sent{},received{},presented{},duplicates{},refused{},retried{},both{};
    std::map<std::string,Id> reasons;
    std::map<std::tuple<std::string,Id,Id,unsigned>,Id> woundRefusals;
    Id unclassifiedWoundRefusals{};
};
struct Sample {
    Key key{};unsigned ordinal{},localGeneration{};Id at{},fingerprint{};
    const char* stage{};const char* reason{};float hpBefore{-1},hpAfter{-1};
    unsigned family{},kind{};bool lethal{};Id component{},joint{},look{};unsigned packetAge{},skeleton{};Vec point{},ray{};bool located{};Id candidateResource{};
};
struct Result {
    Verdict verdict;
    unsigned generation{};
    float before{-1},after{-1};Id look{};unsigned skeleton{};
};
template<class Read,class Render> Result Isolated(unsigned generation,Read read,Render render){
    const float before=read();
    if(!std::isfinite(before)||before<0)return {{Decision::Pending,"numeric HP unavailable before visual"},generation};
    const auto result=render();const float after=read();
    if(after!=before||!std::isfinite(after))
        return {{Decision::Refused,after<0?"numeric HP unavailable after visual":"numeric HP changed during visual"},generation,before,after};
    return {result,generation,before,after};
}
class Channel {
    struct Outgoing {Packet header;std::vector<Component> parts;Id at{},next{};unsigned cursor{};bool sent{};};
    struct Incoming {
        Packet header;std::vector<Component> parts;
        std::uint64_t mask{},done{};Id expires{},next{};unsigned cursor{},shown{};
        std::array<Id,MaxComponents> retry{};std::array<const char*,MaxComponents> pending{};
        std::array<Id,MaxComponents> pendingLook{};std::array<unsigned,MaxComponents> pendingSkeleton{};
        bool ready{},busy{};
    };
    struct Seen {Key key;Id digest;unsigned total;Impact impact;Id sprays{},settled{};};
    mutable std::mutex mutex_;
    Room room_{};bool enabled_{},candidateCapable_{};
    std::vector<Outgoing> out_;
    std::vector<Incoming> in_;
    std::vector<Packet> acks_;
    std::vector<Seen> seen_,authored_;
    std::vector<std::pair<hits::Target,unsigned>> lives_;
    Id highest_{},ownerHighest_{};
    std::array<Counts,12> counts_{};
    std::array<Sample,512> samples_{};Id history_{};
    static constexpr unsigned ReplayWindow=512;
    static bool Old(Id serial,Id high){return serial<high&&high-serial>=ReplayWindow;}
    bool Active(const hits::Scope& s,Id now)const{return enabled_&&room_.Ready(now)&&enemy_wounds::Scope(room_.link)==s;}
    Counts& Count(const Key& k,const Impact& i){return counts_[(unsigned(k.host)*3+unsigned(i.family))*2+unsigned(i.hp.after==0)];}
    static Id Joint(const Packet& p){
        if(p.part.kind==Kind::Skin)return p.part.skin.joint;
        if(p.part.kind==Kind::Injury){
            if(const auto* fields=std::get_if<0>(&p.part.stock);fields&&fields->joint)return fields->joint;
        }
        return p.impact.joint;
    }
    static void WoundRefusal(Counts& count,const Packet& p,const char* why,Id look,unsigned skeleton){
        if(p.part.Blood()||(!p.digest)||(!p.part.Derived()&&!Valid(p.part)))return;
        auto key=std::make_tuple(std::string(why),Joint(p),look,skeleton);
        auto it=count.woundRefusals.find(key);
        if(it!=count.woundRefusals.end())++it->second;
        else if(count.woundRefusals.size()<256)count.woundRefusals.emplace(std::move(key),1);
        else ++count.unclassifiedWoundRefusals;
    }
public:
    // Pass values across unlock, never references into out_ or in_. This also
    // covers retirement, expiration, errors and early returns inside a batch.
    class Deliveries {
        struct Item {
            Key key;
            struct {Id weapon,joint;} impact;
            struct {Kind kind;} part;
            unsigned ordinal;
            const char* stage;
            float before,after;
        };
        std::array<std::optional<Item>,MaxComponents+2> pending;
        unsigned count{};
    public:
        Deliveries()=default;
        Deliveries(const Deliveries&)=delete;
        void Pass(const Packet& p,const char* stage,float before,float after){
            if(count<pending.size())
                pending[count]=Item{p.key,{p.impact.weapon,p.impact.joint},{p.part.kind},p.ordinal,stage,before,after};
            ++count;
        }
        ~Deliveries(){
            if(!count||!limb_record::enabled.load(std::memory_order_relaxed))return;
            if(count>pending.size())limb_record::partial+=count-pending.size();
            for(unsigned n=0;n<count&&n<pending.size();++n){
                const auto& item=*pending[n];
                limb_record::Delivery(item,item.stage,item.before,item.after);
            }
        }
    };
private:
    // Channel-only calls release the guard before the base publishes.
    // Owner calls pass a batch whose lifetime also covers the outer lock.
    struct Write:Deliveries {
        std::lock_guard<std::mutex> guard;
        explicit Write(std::mutex& mutex):guard(mutex){}
    };
    void Note(Deliveries& batch,const Packet& p,Id now,const char* stage,const char* reason=nullptr,unsigned gen=0,float before=-1,float after=-1,Id look=0,unsigned skeleton=0){
        const std::string_view tag=stage;
        if(tag=="refused"||tag=="sent"||tag=="received"||tag=="presented"||tag=="acknowledged")
            batch.Pass(p,stage,before,after);
        samples_[history_++%samples_.size()]={p.key,p.ordinal,gen,now,p.digest,stage,reason,before,after,unsigned(p.impact.family),p.part.kind==Kind::Blood&&std::get<1>(p.part.stock).kind==enemy_wound_blood::Kind::WorldDecal?5u:unsigned(p.part.kind),p.impact.hp.after==0,Mix(p.part),Joint(p),look,p.age,skeleton,p.impact.point,p.impact.ray,p.impact.located,p.part.kind==Kind::Candidate?p.part.candidate.group:0};
    }
    void Refuse(Deliveries& batch,const Packet& p,Id now,const char* why,Id look=0,unsigned skeleton=0){
        if(p.part.kind==Kind::Candidate)hit_candidates::Detail(p.part.candidate.group,why,hit_candidates::Transport);
        auto& c=Count(p.key,p.impact);++c.refused;++c.reasons[why];WoundRefusal(c,p,why,look,skeleton);Note(batch,p,now,"refused",why,0,-1,-1,look,skeleton);
    }
    static void Retain(std::vector<Seen>& rows,Id& high,const Packet& p){
        high=(std::max)(high,p.key.damage);
        std::erase_if(rows,[&](const Seen& s){return Old(s.key.damage,high);});
        rows.push_back({p.key,p.digest,p.total,p.impact});
    }
    void Ack(Packet p){
        if(acks_.size()>=enemy_wounds::Capacity||std::any_of(acks_.begin(),acks_.end(),[&](const Packet& a){return a.key==p.key;}))return;
        p.ack=true;p.age=p.ordinal=0;acks_.push_back(p);
    }
    void Expire(Deliveries& batch,Id now){
        std::erase_if(out_,[&](const Outgoing& o){
            if(now<o.at+enemy_wounds::LifetimeMs)return false;
            Refuse(batch,o.header,now,"offer expired");return true;});
        std::erase_if(in_,[&](const Incoming& i){
            if(i.busy||now<i.expires)return false;
            if(!i.ready){Refuse(batch,i.header,now,"incomplete record expired");return true;}
            for(unsigned n=0;n<i.header.total;++n)if(!(i.done&(Id{1}<<n))){auto p=i.header;p.ordinal=n;p.part=i.parts[n];
                Refuse(batch,p,now,i.pending[n]?i.pending[n]:"presentation expired",i.pendingLook[n],i.pendingSkeleton[n]);}return true;});
    }
public:
    void Set(Room r,bool capable,Id now,bool candidates=false){
        Write lock(mutex_);
        if(r.SameEncounter(room_)&&!r.Ready(now)&&r.generation){enabled_=false;return;}
        if(!r.Same(room_)){
            for(const auto& o:out_)Refuse(lock,o.header,now,"sender room retired");
            for(const auto& i:in_)Refuse(lock,i.header,now,"observer room retired");
            out_.clear();in_.clear();acks_.clear();seen_.clear();authored_.clear();lives_.clear();highest_=ownerHighest_=0;
        }
        room_=r;enabled_=capable;candidateCapable_=candidates;
    }
    Room CandidateRoom(Id now)const{
        std::lock_guard lock(mutex_);return enabled_&&candidateCapable_&&room_.Ready(now)?room_:Room{};
    }
    Room Current(Id now)const{std::lock_guard lock(mutex_);return enabled_&&room_.Ready(now)?room_:Room{};}
    bool Enabled(hits::Scope s,Id now)const{std::lock_guard lock(mutex_);return Active(s,now);}
    void Rejected(const Key& k,const Impact& i,Id now,const char* why,Deliveries& batch){
        std::lock_guard guard(mutex_);Packet p{};p.key=k;p.impact=i;Refuse(batch,p,now,why);
    }
    bool Queue(Key k,Impact i,std::vector<Component> parts,Id at,Id now){
        Deliveries batch;
        return Queue(k,i,std::move(parts),at,now,batch);
    }
    bool Queue(Key k,Impact i,std::vector<Component> parts,Id at,Id now,Deliveries& batch){
        std::lock_guard guard(mutex_);Packet p{};p.key=k;p.impact=i;p.seats=room_.bodies;
        const bool candidate=(k.child>>16)==0xffff;
        if(candidate){
            if(parts.size()!=1||parts.front().kind!=Kind::Candidate||!(k.child&65535))return false;
            p.part=parts.front();
            if(!candidateCapable_){Refuse(batch,p,now,"candidate peer capability unavailable");return false;}
        }else if(std::any_of(parts.begin(),parts.end(),[](const Component& c){return c.kind==Kind::Candidate;}))return false;
        if(!Active(k.scope,now)||room_.link.host!=k.host){Refuse(batch,p,now,"capability or sender room unavailable");return false;}
        if(!k.target||!k.damage||!k.generation||!Valid(i)||now<at||now-at>=enemy_wounds::LifetimeMs||
           !std::all_of(parts.begin(),parts.end(),[](const Component& c){return Valid(c)&&!c.Derived();})||(!candidate&&(k.child?(parts.size()!=1||parts.front().kind!=Kind::Blood||std::get<1>(parts.front().stock).kind!=enemy_wound_blood::Kind::WorldDecal):!Complete(parts)))){
            Refuse(batch,p,now,"invalid measured hit or component overflow");return false;}
        p.total=unsigned(parts.size());p.digest=Digest(parts);
        if(std::any_of(authored_.begin(),authored_.end(),[&](const Seen& a){return a.key==k;})||Old(k.damage,ownerHighest_)){
            ++Count(k,i).duplicates;Note(batch,p,now,"duplicate owner hit");return false;}
        Expire(batch,now);if(out_.size()>=enemy_wounds::Capacity){Refuse(batch,p,now,"sender queue full");return false;}
        Retain(authored_,ownerHighest_,p);auto& c=Count(k,i);if(!k.child)++c.hits;
        for(unsigned n=0;n<p.total;++n){auto row=p;row.ordinal=n;row.part=parts[n];
            if(row.part.Derived())++c.derived;else ++c.stock;Note(batch,row,now,row.part.Derived()?"requested":"captured");}
        out_.push_back({p,std::move(parts),at,now});Note(batch,p,now,"sealed");return true;
    }
    template<class Sign,class Tx> void Send(Id now,Sign sign,Tx tx){
        for(unsigned budget=0;budget<32;++budget){
            Packet p;
            {Write lock(mutex_);Expire(lock,now);
             if(!enabled_||!room_.Ready(now))return;
             if(!acks_.empty()){p=acks_.back();acks_.pop_back();}
             else{
                auto it=std::find_if(out_.begin(),out_.end(),[&](const Outgoing& o){return now>=o.next;});if(it==out_.end())return;
                p=it->header;p.ordinal=it->cursor;p.part=it->parts[it->cursor];p.age=unsigned(now-it->at);
                auto& c=Count(p.key,p.impact);if(it->sent)++c.retried;else{++c.sent;if(p.part.kind==Kind::Candidate)++hit_candidates::counts[hit_candidates::Index(p.part.candidate.group)].sent;Note(lock,p,now,"sent");}
                if(++it->cursor==p.total){it->cursor=0;it->sent=true;it->next=now+enemy_wounds::RetryMs;}
             }}
            auto bytes=Encode(p);const auto mac=sign(Bytes(bytes));bytes.insert(bytes.end(),mac.begin(),mac.end());tx(Bytes(bytes));
        }
    }
    template<class Verify> bool Receive(Bytes bytes,Id now,Verify verify){
        if(bytes.size()<enemy_wounds::MacSize||bytes.size()>416)return false;
        const auto plain=bytes.first(bytes.size()-enemy_wounds::MacSize);Packet p;
        if(!verify(plain,bytes.last(enemy_wounds::MacSize))||!Decode(plain,p))return false;
        Write lock(mutex_);
        if(!Active(p.key.scope,now)||p.seats!=room_.bodies||p.key.host!=(p.ack?room_.link.host:!room_.link.host)){
            if(!p.ack)Refuse(lock,p,now,"signed room, seat or direction differs");return false;}
        if(p.part.kind==Kind::Candidate&&!candidateCapable_){Refuse(lock,p,now,"candidate peer capability unavailable");return false;}
        if(p.ack){
            auto it=std::find_if(out_.begin(),out_.end(),[&](const auto& o){return o.header.key==p.key;});
            if(it==out_.end())return true;
            if(p.total!=it->header.total||p.digest!=it->header.digest)return false;
            Note(lock,it->header,now,"acknowledged");out_.erase(it);return true;
        }
        p.localStart=now>=p.age?now-p.age:0;
        auto& c=Count(p.key,p.impact);
        if(auto s=std::find_if(seen_.begin(),seen_.end(),[&](const Seen& v){return v.key==p.key;});s!=seen_.end()){
            if(s->digest!=p.digest||s->total!=p.total||s->impact!=p.impact){Refuse(lock,p,now,"conflicting sealed record");return false;}
            ++c.duplicates;Ack(p);return true;
        }
        if(Old(p.key.damage,highest_)){Refuse(lock,p,now,"hit predates replay window");return false;}
        auto life=std::find_if(lives_.begin(),lives_.end(),[&](const auto& v){return v.first==p.key.target;});
        if(life!=lives_.end()&&life->second!=p.key.generation){Refuse(lock,p,now,"sender life changed");return false;}
        Expire(lock,now);
        auto it=std::find_if(in_.begin(),in_.end(),[&](const auto& i){return i.header.key==p.key;});
        if(it==in_.end()){
            if(in_.size()>=enemy_wounds::Capacity){Refuse(lock,p,now,"observer queue full");return false;}
            if(life==lives_.end()){if(lives_.size()>=1024){Refuse(lock,p,now,"life registry full");return false;}lives_.push_back({p.key.target,p.key.generation});}
            Incoming i{};i.header=p;i.header.ordinal=0;i.parts.resize(p.total);i.expires=now+enemy_wounds::LifetimeMs-p.age;
            in_.push_back(std::move(i));it=std::prev(in_.end());
        }
        if(it->header.digest!=p.digest||it->header.total!=p.total||it->header.impact!=p.impact){Refuse(lock,p,now,"conflicting fragment");return false;}
        const auto bit=Id{1}<<p.ordinal;
        if(it->mask&bit){if(Mix(it->parts[p.ordinal])!=Mix(p.part)){Refuse(lock,p,now,"ordinal changed");return false;}++c.duplicates;return true;}
        it->parts[p.ordinal]=p.part;it->mask|=bit;++c.received;Note(lock,p,now,"received");
        if(it->mask==(UINT64_MAX>>(64-p.total))){
            if(Digest(it->parts)!=p.digest){Refuse(lock,p,now,"record fingerprint differs");in_.erase(it);return false;}
            it->ready=true;Retain(seen_,highest_,p);
            for(unsigned n=0;n<p.total;++n)if(it->parts[n].kind==Kind::Blood&&std::get<1>(it->parts[n].stock).kind==enemy_wound_blood::Kind::Spray)
                seen_.back().sprays|=Id{1}<<n;
            Ack(p);Note(lock,p,now,"authenticated");if(!p.key.child)++c.hits;
        }
        return true;
    }
    template<class Show> void Drain(Id now,Show show){
        for(unsigned budget=0;budget<16;++budget){
            Packet p;Id epoch{};
            {Write lock(mutex_);Expire(lock,now);if(!enabled_||!room_.Ready(now))return;
             auto it=std::find_if(in_.begin(),in_.end(),[&](const Incoming& i){return i.ready&&!i.busy&&now>=i.next;});
             if(it==in_.end())return;
             p=it->header;
             unsigned n=it->cursor;
             for(unsigned step=0;step<p.total;++step,n=(n+1)%p.total)if(!(it->done&(Id{1}<<n))&&it->retry[n]<=now)break;
             if((it->done&(Id{1}<<n))||it->retry[n]>now){it->next=now+1;continue;}
             p.ordinal=n;p.part=it->parts[n];it->cursor=(n+1)%p.total;
             if(p.key.child){
                 Key main=p.key;main.child=0;
                 auto parent=std::find_if(seen_.begin(),seen_.end(),[&](const Seen& s){return s.key==main;});
                 if(parent==seen_.end()){it->next=now+1;continue;}
                 if(p.part.kind==Kind::Candidate&&(!parent->settled||now<parent->settled+hit_candidates::StockWindowMs)){
                     it->pending[n]="waiting for local stock after parent presentation";
                     it->next=parent->settled?parent->settled+hit_candidates::StockWindowMs:now+1;
                     continue;
                 }
                 if(parent->impact!=p.impact||(p.part.kind!=Kind::Candidate&&!(parent->sprays&(Id{1}<<((p.key.child>>16)-1))))){
                     Refuse(lock,p,now,"child refers to a different parent emitter");in_.erase(it);continue;}
             }
             it->busy=true;epoch=room_.generation;}
            // The slot stays reserved across the entire callback. Only preparation may return Pending.
            const Result r=show(p,epoch);
            Write lock(mutex_);
            auto it=std::find_if(in_.begin(),in_.end(),[&](const Incoming& i){return i.header.key==p.key;});
            if(it==in_.end()||room_.generation!=epoch)continue;
            it->busy=false;
            if(r.verdict==Decision::Pending){it->retry[p.ordinal]=now+1;
                if(it->pending[p.ordinal]!=r.verdict.reason)Note(lock,p,now,"preparing",r.verdict.reason,r.generation);
                it->pending[p.ordinal]=r.verdict.reason;
                if(r.look)it->pendingLook[p.ordinal]=r.look;if(r.skeleton)it->pendingSkeleton[p.ordinal]=r.skeleton;continue;}
            it->done|=Id{1}<<p.ordinal;
            auto& c=Count(p.key,p.impact);
            if(r.verdict==Decision::Presented){++c.presented;
                if(p.part.kind!=Kind::Blood||std::get<1>(p.part.stock).kind==enemy_wound_blood::Kind::Spray)it->shown|=p.part.Blood()?1u:2u;}
            else{if(p.part.kind==Kind::Candidate)hit_candidates::Detail(p.part.candidate.group,r.verdict.reason,hit_candidates::Presentation);
                const char* why=r.verdict.reason?r.verdict.reason:"native refusal";++c.refused;++c.reasons[why];WoundRefusal(c,p,why,r.look,r.skeleton);}
            Note(lock,p,now,r.verdict==Decision::Presented?"presented":"refused",r.verdict.reason?r.verdict.reason:r.verdict.nativeResult,r.generation,r.before,r.after,r.look,r.skeleton);
            if(it->done==(UINT64_MAX>>(64-p.total))){
                if(!p.key.child){
                    if(it->shown==3)++c.both;
                    if(candidateCapable_){auto parent=std::find_if(seen_.begin(),seen_.end(),[&](const Seen& s){return s.key==p.key;});
                    if(parent!=seen_.end())parent->settled=now;}
                }
                in_.erase(it);
            }
        }
    }
    std::string Json()const{
        decltype(counts_) counts;std::vector<Sample> rows;
        {std::lock_guard lock(mutex_);counts=counts_;
         for(Id n=history_-(std::min<Id>)(history_,samples_.size());n<history_;++n)rows.push_back(samples_[n%samples_.size()]);}
        std::ostringstream o;o<<"{\"strata\":[";
        for(unsigned n=0;n<counts.size();++n){if(n)o<<',';const auto& c=counts[n];
            o<<"{\"hostShot\":"<<(n/6?"true":"false")<<",\"family\":"<<(n/2%3)<<",\"lethal\":"<<(n%2?"true":"false")
             <<",\"hits\":"<<c.hits<<",\"capturedStock\":"<<c.stock<<",\"synthesizedRequests\":"<<c.derived<<",\"sent\":"<<c.sent
             <<",\"received\":"<<c.received<<",\"presented\":"<<c.presented<<",\"bothChannels\":"<<c.both
             <<",\"duplicatesSuppressed\":"<<c.duplicates<<",\"retransmitted\":"<<c.retried<<",\"refused\":"<<c.refused<<",\"reasons\":{";
            bool comma=false;for(const auto& [reason,total]:c.reasons){if(comma)o<<',';comma=true;o<<'"'<<reason<<"\":"<<total;}o<<"},\"woundRefusals\":[";
            comma=false;for(const auto& [key,total]:c.woundRefusals){if(comma)o<<',';comma=true;
                o<<"{\"reason\":\""<<std::get<0>(key)<<"\",\"joint\":"<<std::get<1>(key)<<",\"bodyLook\":"<<std::get<2>(key)<<",\"skeleton\":"<<std::get<3>(key)<<",\"count\":"<<total<<'}';}
            o<<"],\"woundRefusalOverflow\":"<<c.unclassifiedWoundRefusals<<'}';}
        o<<"],\"history\":[";bool comma=false;
        for(const auto& s:rows){if(comma)o<<',';comma=true;const auto& k=s.key;
            o<<"{\"hostBoot\":"<<k.scope.hostBoot<<",\"guestBoot\":"<<k.scope.guestBoot<<",\"run\":"<<k.scope.run<<",\"encounter\":"<<k.scope.encounter
             <<",\"hostShot\":"<<(k.host?"true":"false")<<",\"spawner\":"<<k.target.spawner<<",\"occurrence\":"<<k.target.occurrence
             <<",\"guestEnemy\":"<<k.target.guestId<<",\"hostEnemy\":"<<k.target.hostId<<",\"damageSerial\":"<<k.damage
             <<",\"child\":"<<k.child<<",\"ownerGeneration\":"<<k.generation<<",\"localGeneration\":"<<s.localGeneration<<",\"ordinal\":"<<s.ordinal<<",\"planHash\":"<<s.fingerprint<<",\"componentHash\":"<<s.component<<",\"componentKind\":"<<s.kind
             <<",\"candidateResource\":"<<s.candidateResource
             <<",\"family\":"<<s.family<<",\"lethal\":"<<(s.lethal?"true":"false")
             <<",\"joint\":"<<s.joint<<",\"bodyLook\":"<<s.look<<",\"skeleton\":"<<s.skeleton<<",\"senderAgeAtSendMs\":"<<s.packetAge
             <<",\"located\":"<<(s.located?"true":"false")<<",\"bodyLocalPoint\":["<<s.point[0]<<','<<s.point[1]<<','<<s.point[2]
             <<"],\"bodyLocalRay\":["<<s.ray[0]<<','<<s.ray[1]<<','<<s.ray[2]<<']'
             <<",\"at\":"<<s.at<<",\"stage\":\""<<s.stage<<"\",\"reason\":\""<<(s.reason?s.reason:"")
             <<"\",\"hpBefore\":"<<s.hpBefore<<",\"hpAfter\":"<<s.hpAfter<<"}";}
        o<<"]}";return o.str();
    }
};
inline Channel channel;
}
