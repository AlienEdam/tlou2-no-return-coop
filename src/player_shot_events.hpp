#pragma once
#include "player_shot_wire.hpp"
#include "partner_fire.hpp"
#include "continuous_fire_trace.hpp"
#include "gunfire_audio.hpp"
#include "audio_identity.hpp"
#include <atomic>
#include <list>
#include <mutex>
#include <sstream>

namespace standalone::player_shots {
using Body=r15_audio::identity::Body;
enum class Presentation { Pending,Played,Dropped };
struct BodyPair {
    Body local{},remote{};
    explicit operator bool() const{return local&&remote&&local!=remote;}
    bool operator==(const BodyPair&) const=default;
};
struct HideoutGroundScope {
    Context context{};BodyPair bodies{};Id incarnation{},bodyAt{};
    bool InHub()const{return context.scene==native_join::Scene::Hub;}
    bool Ready(Id now)const{return InHub()&&context.Fresh(now)&&context.peerIncarnation&&incarnation&&bodies&&LocalObservationAge(now,bodyAt)<=500;}
    bool Same(const HideoutGroundScope& b)const{
        if(!InHub()||!b.InHub())return InHub()==b.InHub();
        return context.Same(b.context)&&context.binding==b.context.binding&&context.peerIncarnation==b.context.peerIncarnation&&
               incarnation==b.incarnation&&bodies==b.bodies;
    }
};
class Channel {
    enum Lane:unsigned {Lifecycle,Discharge,Detail,Lanes};
    static constexpr Lane Traffic(Kind k){
        switch(k){
        case Kind::Throw:case Kind::ThrowEnd:case Kind::MinePlace:case Kind::MineRemove:case Kind::ArrowBurst:case Kind::Flame:return Lifecycle;
        case Kind::Fire:case Kind::Sound:return Discharge;
        default:return Detail;
        }
    }
    static constexpr std::array<unsigned,Lanes> capacity{128,128,160};
    // Ordinals remain globally unique and ordered. Keep the last accepted serials in
    // each lane separately: a hundred pellet contacts cannot advance the mine window.
    struct SerialWindow {
        static constexpr unsigned limit=1024;
        std::array<Id,limit> seen{};
        unsigned first{},count{};
        Id floor{};
        Id& At(unsigned i){return seen[(first+i)%limit];}
        unsigned LowerBound(Id id){
            unsigned lo=0,hi=count;
            while(lo<hi){
                const unsigned mid=lo+(hi-lo)/2;
                if(At(mid)<id)lo=mid+1;else hi=mid;
            }
            return lo;
        }
        bool Take(Id id){
            if(id<=floor)return false;
            unsigned pos=count;
            if(count&&id<=At(count-1)){
                pos=LowerBound(id);
                if(At(pos)==id)return false;
            }
            if(count==limit){
                if(!pos)return false;
                floor=At(0);first=(first+1)%limit;--count;--pos;
            }
            for(unsigned i=count;i>pos;--i)At(i)=At(i-1);
            At(pos)=id;++count;return true;
        }
        void Clear(){first=count=0;floor=0;}
    };
    struct Out {Event event{};Id serial{},born{};unsigned sent{};bool busy{};Id failedAt{};};
    struct In {Event event{};Id serial{},arrived{},last{};unsigned age{};SoundAttempt attempt{};bool busy{};};
    mutable std::mutex mutex_;
    Context scope_{};
    BodyPair bodies_{};
    // The last signed pair survives presentation loss for terminal cleanup only.
    HideoutGroundScope cleanup_{};
    Id bodyAt_{},boundSince_{},binding_{},incarnation_{},next_{},seenHost_{},seenGuest_{};
    Id lastExpiry_{UINT64_MAX};
    bool seenHostRole_{},pairShots_{},tagTrails_{};
    std::atomic<bool> enabled_{};
    std::array<SerialWindow,Lanes> windows_{};
    std::list<Out> out_;
    std::list<In> in_;
    std::array<unsigned,Lanes> outUsed_{},inUsed_{};
    struct Count {std::atomic<Id> captured{},received{},played{},failed{},expired{};};
    std::array<Count,static_cast<unsigned>(Kind::Surface)> counts_{};
    static constexpr std::array<unsigned,5> retryAt{0,50,150,400,850};
    static constexpr unsigned Attempts(Kind kind){return kind==Kind::ThrowTrack?1u:((IsThrow(kind)||IsMine(kind))?5u:3u);}
    std::atomic<Id> duplicates_{},refused_{},full_{},sent_{};
    Count& Stats(Kind k){return counts_[static_cast<unsigned>(k)-1];}
    bool Bound(Id now) const{return bodies_&&scope_.Fresh(now)&&LocalObservationAge(now,bodyAt_)<=500;}
    // Declare before the channel guard. Only authenticated packets can
    // supply identifiers. Finish publication after releasing the guard.
    struct FlameResult {
        Id now{};
        const Context& context;
        const Event& event;
        Id serial{};
        unsigned age{};
        const char* stage{};
        ~FlameResult(){
            if(stage&&event.kind==Kind::Flame)continuous_fire::Wire(now,stage,context,event,serial,age);
        }
    };
    void ClearQueues(){
        ++binding_;out_.clear();in_.clear();outUsed_={};inUsed_={};
    }
    void Unbind(){
        ClearQueues();bodies_={};bodyAt_=boundSince_=0;
    }
    // One expiry pass can drain both lifecycle lanes and the incoming
    // discharge lane. Copy only the fields used by the journals. Declare this
    // before the guard so even a refusal or early return publishes unlocked.
    struct Expirations {
        struct Flame {Id stream,serial,age;std::uint8_t style;bool outgoing;};
        struct Audio {Id weapon,cue,issued;Kind kind;std::uint8_t style;};
        std::array<Flame,2*capacity[Lifecycle]> flames;
        std::array<Audio,capacity[Discharge]> audio;
        unsigned nf{},na{};
        Id now;
        Context context{};
        explicit Expirations(Id tick):now(tick){}
        ~Expirations(){
            using namespace gunfire_audio;
            for(unsigned i=0;i<na;++i){
                const auto& a=audio[i];
                if(a.kind==Kind::Fire)
                    journal.Note({a.weapon,0,0,Route::Fire,Bank::Unknown,a.style,0,a.cue},Result::Expired);
                else journal.Note({a.weapon,a.cue,a.issued,Route::SoundExpiry},Result::Expired);
            }
            for(unsigned i=0;i<nf;++i){
                const auto& f=flames[i];
                if(f.outgoing)continuous_fire::Wire(now,"send expired",context,f.stream,f.style,f.serial,f.age);
                else continuous_fire::network.Add(now,"receive expired","stream serial on age",f.stream,f.serial,f.style,f.age);
            }
        }
    };
    void Expire(Expirations& expired){
        const auto now=expired.now;
        if(lastExpiry_==now)return;
        lastExpiry_=now;
        in_.remove_if([&](const In& e){
            const auto elapsed=LocalObservationAge(now,e.arrived);
            if(elapsed<=Lifetime(e.event.kind)-e.age)return false;
            if(e.event.kind==Kind::Fire||e.event.kind==Kind::Sound)
                expired.audio[expired.na++]={e.attempt.observedWeapon,e.event.cue,e.attempt.issuedCue,e.event.kind,e.event.style};
            if(e.event.kind==Kind::Flame)
                expired.flames[expired.nf++]={e.event.objectId,e.serial,e.age+elapsed,e.event.style,false};
            ++Stats(e.event.kind).expired;--inUsed_[Traffic(e.event.kind)];return true;
        });
        out_.remove_if([&](const Out& e){
            const auto elapsed=LocalObservationAge(now,e.born);
            if(elapsed<=Lifetime(e.event.kind))return false;
            if(e.event.kind==Kind::Flame){
                expired.context=scope_;
                expired.flames[expired.nf++]={e.event.objectId,e.serial,elapsed,e.event.style,true};
            }
            --outUsed_[Traffic(e.event.kind)];return true;
        });
    }
    // Preserve arrival order unless the first batch would starve another lane.
    // With spare capacity any eligible lane can fill the whole batch.
    template<std::size_t N,class Rows,class Ready,class Use>
    static void Schedule(Rows& rows,const std::array<unsigned,Lanes>& reserve,Ready ready,Use use){
        using It=typename Rows::iterator;
        std::array<It,N*Lanes> candidates{};std::array<bool,N*Lanes> chosen{};
        std::array<unsigned,Lanes> available{},taken{};
        std::size_t count=0;
        for(auto it=rows.begin();it!=rows.end();++it){
            const auto lane=Traffic(it->event.kind);
            if(available[lane]>=N||!ready(*it))continue;
            candidates[count++]=it;++available[lane];
            if(count==candidates.size())break;
        }
        if(count<=N){for(std::size_t i=0;i<count;++i)use(candidates[i]);return;}
        std::size_t filled=0;
        for(std::size_t i=0;i<count;++i){
            const auto lane=Traffic(candidates[i]->event.kind);
            if(taken[lane]>=reserve[lane])continue;
            chosen[i]=true;++taken[lane];++filled;
        }
        for(std::size_t i=0;i<count&&filled<N;++i)if(!chosen[i]){chosen[i]=true;++filled;}
        for(std::size_t i=0;i<count;++i)if(chosen[i])use(candidates[i]);
    }
    using AuthBytes=std::array<std::uint8_t,MaxPayload+16>;
    static Span Authenticate(AuthBytes& bytes,Span payload,Id sender,Id receiver){
        std::copy(payload.begin(),payload.end(),bytes.begin());
        auto at=payload.size();
        for(const Id value:{sender,receiver})for(unsigned i=0;i<8;++i)bytes[at++]=static_cast<std::uint8_t>(value>>(8*i));
        return Span(bytes).first(at);
    }
public:
    bool Enabled() const{return enabled_.load(std::memory_order_acquire);}
    HideoutGroundScope CleanupBodies()const{
        std::lock_guard lock(mutex_);return cleanup_;
    }
    HideoutGroundScope BoundBodies()const{
        std::lock_guard lock(mutex_);return {scope_,bodies_,incarnation_,bodyAt_};
    }
    HideoutGroundScope HideoutGround(Id now)const{
        std::lock_guard lock(mutex_);
        if(scope_.scene!=native_join::Scene::Hub||!scope_.Fresh(now))return {};
        return {scope_,bodies_,incarnation_,bodyAt_};
    }
    Id AdvertisedIncarnation(Id now=GetTickCount64()) const{
        std::lock_guard lock(mutex_);return Bound(now)?incarnation_:0;
    }
    bool PairsShots(const Context& ctx,bool* trails=nullptr)const{
        std::lock_guard lock(mutex_);
        const bool paired=pairShots_&&scope_.Same(ctx)&&ctx.binding==binding_;
        if(trails)*trails=paired&&tagTrails_;
        return paired;
    }
    void SetContext(Context next,Id now,bool pairShots=false,bool tagTrails=true){
        const bool on=next.Fresh(now);
        std::lock_guard lock(mutex_);
        if(enabled_.load(std::memory_order_relaxed)!=on||(on&&!scope_.Same(next))){Unbind();cleanup_={};}
        else if(on&&scope_.peerIncarnation!=next.peerIncarnation)ClearQueues();
        if(on&&(next.link.hostBoot!=seenHost_||next.link.joinBoot!=seenGuest_||next.link.host!=seenHostRole_)){
            seenHost_=next.link.hostBoot;seenGuest_=next.link.joinBoot;seenHostRole_=next.link.host;
            for(auto& window:windows_)window.Clear();
        }
        if(cleanup_.bodies&&next.peerIncarnation&&cleanup_.context.peerIncarnation!=next.peerIncarnation)cleanup_={};
        if(on&&bodies_&&next.peerIncarnation)cleanup_={next,bodies_,incarnation_,bodyAt_};
        pairShots_=on&&pairShots;tagTrails_=pairShots_&&tagTrails;
        scope_=next;scope_.binding=binding_;enabled_.store(on,std::memory_order_release);
    }
    void SetBodies(BodyPair nowBound,Id now){
        if(!Enabled())return;
        std::lock_guard lock(mutex_);
        if(!scope_.Fresh(now))return;
        if(!nowBound)nowBound={};
        if(bodies_!=nowBound){
            Unbind();
            // Zero is reserved for an unbound peer. Never recycle a token in this process.
            if(nowBound)cleanup_={};
            if(nowBound&&incarnation_!=UINT64_MAX){++incarnation_;bodies_=nowBound;boundSince_=now;}
            scope_.binding=binding_;
        }
        bodyAt_=now;
        if(bodies_&&scope_.peerIncarnation)cleanup_={scope_,bodies_,incarnation_,now};
    }
    // Scopes enemy marks to the two current bodies already exchanged in signed presence.
    std::array<Id,2> EncounterIncarnations(const nr_enemy::Link& encounter,Id now,Body* localBody=nullptr) const{
        if(localBody)*localBody={};
        if(!encounter.Fresh(now)||!Enabled())return {};
        std::lock_guard lock(mutex_);
        if(!Bound(now)||!scope_.peerIncarnation||scope_.scene!=native_join::Scene::Encounter||
           scope_.link.hostBoot!=encounter.hostBoot||scope_.link.joinBoot!=encounter.joinBoot||
           scope_.link.host!=encounter.host||scope_.place.start!=encounter.run)return {};
        if(localBody)*localBody=bodies_.local;
        return encounter.host?std::array<Id,2>{incarnation_,scope_.peerIncarnation}:
                              std::array<Id,2>{scope_.peerIncarnation,incarnation_};
    }
    Context Current(Id now) const{
        std::lock_guard lock(mutex_);return scope_.Fresh(now)?scope_:Context{};
    }
    BodyPair Bodies(Id now) const{
        std::lock_guard lock(mutex_);return Bound(now)?bodies_:BodyPair{};
    }
    bool Publish(const Context& expected,const Event& event,Id now){
        FlameResult trace{now,expected,event,0,0,"publish disabled or invalid"};
        if(!Enabled()||!ReadyForWire(event))return false;
        trace.stage="publish unbound";
        Expirations expired(now);
        std::lock_guard lock(mutex_);
        if(!Bound(now)||!scope_.peerIncarnation||!expected.Same(scope_)||expected.binding!=binding_)return false;
        Expire(expired);
        const auto lane=Traffic(event.kind);
        if(outUsed_[lane]>=capacity[lane]||next_==UINT64_MAX){trace.stage="publish full";++full_;return false;}
        out_.push_back({event,++next_,now});++outUsed_[lane];++Stats(event.kind).captured;
        trace.serial=next_;trace.stage="published";return true;
    }
    template<class Sign,class Tx> void Send(Id now,Sign sign,Tx transmit){
        if(!Enabled())return;
        std::array<Packet,24> batch{};unsigned count{};Id version{},local{},peer{};
        {
            Expirations expired(now);
            std::lock_guard lock(mutex_);
            if(!Bound(now)||!scope_.peerIncarnation)return;
            Expire(expired);
            version=binding_;local=incarnation_;peer=scope_.peerIncarnation;
            Schedule<24>(out_,{6,5,3},[now](const Out& e){
                return !e.busy&&LocalObservationAge(now,e.born)>=retryAt[e.sent]&&
                       (!e.failedAt||LocalObservationAge(now,e.failedAt)>=16);
            },[&](auto it){
                it->busy=true;batch[count++]={scope_,it->serial,static_cast<unsigned>(LocalObservationAge(now,it->born)),it->event};
            });
        }
        for(unsigned i=0;i<count;++i){
            bool sent{};
            try{
                const auto payload=Encode(batch[i]);
                const auto len=PayloadSize(batch[i].event.kind);
                AuthBytes auth{};
                {
                    std::lock_guard lock(mutex_);
                    if(version!=binding_)return;
                }
                const auto tag=sign(Authenticate(auth,Span(payload).first(len),local,peer));
                std::array<std::uint8_t,MaxWireSize> wire{};
                std::copy_n(payload.begin(),len,wire.begin());std::copy(tag.begin(),tag.end(),wire.begin()+len);
                {
                    std::lock_guard lock(mutex_);
                    if(version!=binding_)return;
                }
                sent=transmit(Span(wire).first(len+32));
            }catch(...){
                // A signer or socket can throw before the batch finishes. Keep every
                // remaining original serial (a possibly delivered one is deduplicated).
                std::lock_guard lock(mutex_);
                if(version==binding_){
                    for(unsigned j=i;j<count;++j){
                        const auto it=std::find_if(out_.begin(),out_.end(),[&](const Out& e){return e.serial==batch[j].serial;});
                        if(it!=out_.end()){it->busy=false;if(j==i)it->failedAt=now;}
                    }
                }
                throw;
            }
            if(sent)++sent_;
            if(batch[i].event.kind==Kind::Flame)
                continuous_fire::Wire(now,sent?"sent":"send failed",batch[i].context,batch[i].event,batch[i].serial,batch[i].age);
            std::lock_guard lock(mutex_);
            if(version!=binding_)return;
            const auto it=std::find_if(out_.begin(),out_.end(),[&](const Out& e){return e.serial==batch[i].serial;});
            if(it==out_.end())continue;
            it->busy=false;it->failedAt=sent?0:now;
            if(sent&&++it->sent>=Attempts(it->event.kind)){
                --outUsed_[Traffic(it->event.kind)];out_.erase(it);
            }else out_.splice(out_.end(),out_,it);
        }
    }
    template<class Verify> bool Receive(Span wire,Id now,Verify verify){
        Packet p;
        if(wire.size()<WireSize||!Marker(wire)||wire.size()!=PayloadSize(static_cast<Kind>(wire[4]))+32u){
            ++refused_;return false;
        }
        const auto payload=wire.first(wire.size()-32);Id local{},peer{},version{};
        FlameResult trace{now,p.context,p.event};
        {
            std::lock_guard lock(mutex_);
            if(!Bound(now)||!scope_.peerIncarnation){++refused_;return false;}
            local=incarnation_;peer=scope_.peerIncarnation;version=binding_;
        }
        AuthBytes auth{};
        if(!verify(Authenticate(auth,payload,peer,local),wire.last(32))||!Decode(payload,p)){
            ++refused_;return false;
        }
        trace.serial=p.serial;trace.age=p.age;trace.stage="receive scope or age";
        Expirations expired(now);
        std::lock_guard lock(mutex_);
        if(!Bound(now)||binding_!=version||!scope_.FromPeer(p.context)||p.age>LocalObservationAge(now,boundSince_)){++refused_;return false;}
        Expire(expired);
        const auto lane=Traffic(p.event.kind);
        if(inUsed_[lane]>=capacity[lane]){trace.stage="receive full";++full_;return false;}
        if(!windows_[lane].Take(p.serial)){trace.stage="duplicate";++duplicates_;return false;}
        in_.push_back({p.event,p.serial,now,0,p.age});++inUsed_[lane];++Stats(p.event.kind).received;trace.stage="received";
        if(p.event.kind==Kind::Fire)partner_fire::shotAt.store(now,std::memory_order_relaxed);
        return true;
    }
    // The frame thread resolves local handles immediately before native playback.
    // Pending sound-bank attempts retain their process handle across frames. A visual
    // submitted once must never spawn another process on a network retry.
    template<class Draw> void Present(Id now,Draw draw){
        if(!Enabled())return;
        struct Work {In row{};BodyPair bodies{};Id version{};};
        std::array<Work,16> batch{};unsigned count{};
        {
            Expirations expired(now);
            std::lock_guard lock(mutex_);
            Expire(expired);
            if(!Bound(now)||!scope_.peerIncarnation)return;
            Schedule<16>(in_,{4,4,2},[now](const In& e){
                return !e.busy&&(!e.last||LocalObservationAge(now,e.last)>=24);
            },[&](auto it){it->busy=true;it->last=now;batch[count++]={*it,bodies_,binding_};});
        }
        for(unsigned i=0;i<count;++i){
            auto& work=batch[i];
            bool canDraw{};
            {
                std::lock_guard lock(mutex_);
                if(binding_!=work.version)continue;
                canDraw=Bound(now);
                work.row.attempt.oneWayMs=scope_.oneWayMs;
            }
            work.row.attempt.ageMs=static_cast<unsigned>(work.row.age+LocalObservationAge(now,work.row.arrived));
            work.row.attempt.serial=work.row.serial;
            Presentation outcome=Presentation::Pending;
            try{if(canDraw)outcome=draw(work.row.event,work.bodies,work.row.attempt);}
            catch(...){
                // An entered native presenter might already have produced an effect.
                // Retire only that serial and let the existing frame handler see the
                // exception. The other reserved work was never entered.
                std::lock_guard lock(mutex_);
                if(binding_==work.version){
                    for(unsigned j=i;j<count;++j){
                        const auto it=std::find_if(in_.begin(),in_.end(),[&](const In& e){return e.serial==batch[j].row.serial;});
                        if(it==in_.end())continue;
                        if(j==i){++Stats(it->event.kind).failed;--inUsed_[Traffic(it->event.kind)];in_.erase(it);}
                        else{it->busy=false;it->last=0;}
                    }
                }
                throw;
            }
            if(work.row.event.kind==Kind::Flame)continuous_fire::network.Add(now,
                !canDraw?"unbound":outcome==Presentation::Pending?"pending":outcome==Presentation::Played?"played":"dropped",
                "stream serial on age transit",work.row.event.objectId,work.row.serial,work.row.event.style,
                work.row.attempt.ageMs,work.row.attempt.oneWayMs);
            std::lock_guard lock(mutex_);
            if(binding_!=work.version)continue;
            const auto it=std::find_if(in_.begin(),in_.end(),[&](const In& e){return e.serial==work.row.serial;});
            if(it==in_.end())continue;
            if(outcome!=Presentation::Pending){
                auto& s=Stats(it->event.kind);if(outcome==Presentation::Played)++s.played;else ++s.failed;
                --inUsed_[Traffic(it->event.kind)];in_.erase(it);
            }else{it->attempt=work.row.attempt;it->busy=false;in_.splice(in_.end(),in_,it);}
        }
    }
    std::string Status() const{
        std::ostringstream out;out<<"{\"wire\":\"NPF2\"";
        constexpr std::array names{"sound","trail","muzzle","throwRelease","throwImpact","fire","throwTrack","arrowBurst","minePlace","mineRemove","flame","surface"};
        static_assert(names.size()==std::tuple_size_v<decltype(counts_)>);
        for(unsigned i=0;i<names.size();++i){
            const auto& c=counts_[i];out<<",\""<<names[i]<<"\":{\"captured\":"<<c.captured.load()<<",\"received\":"<<c.received.load()
                <<",\"played\":"<<c.played.load()<<",\"failed\":"<<c.failed.load()<<",\"expired\":"<<c.expired.load()<<"}";
        }
        out<<",\"datagramsSent\":"<<sent_.load()<<",\"duplicates\":"<<duplicates_.load()<<",\"refused\":"<<refused_.load()<<",\"full\":"<<full_.load()<<gunfire_audio::journal.Fields()<<"}";
        return out.str();
    }
};
inline Channel channel;
}
