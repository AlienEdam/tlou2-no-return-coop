#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace nr_runner {
using U64=std::uint64_t;
constexpr U64 Append(U64 h,char c){return (h^static_cast<unsigned char>(c))*0x100000001b3ULL;}
constexpr U64 Sid(std::string_view text){U64 h=0xcbf29ce484222325ULL;for(char c:text)h=Append(h,c);return h;}
inline constexpr auto RunnerNames=[]{
    std::array<U64,65> ids{};ids[0]=Sid("npc-infected-runner");
    for(unsigned i=1;i<ids.size();++i){auto h=Append(ids[0],'-');
        if(i>=10)h=Append(h,static_cast<char>('0'+i/10));
        ids[i]=Append(h,static_cast<char>('0'+i%10));}
    return ids;
}();
inline bool Runner(U64 sid){return std::find(RunnerNames.begin(),RunnerNames.end(),sid)!=RunnerNames.end();}
inline constexpr std::array Punches{Sid("fist-light-attack-1"),Sid("fist-light-attack-2"),Sid("fist-light-attack-3"),
    Sid("fist-light-attack-4-punch"),Sid("fist-light-attack-left-1"),Sid("fist-light-attack-right-1"),
    Sid("fist-light-attack-left-2"),Sid("fist-light-attack-right-2")};
inline bool LightPunch(U64 sid){return std::find(Punches.begin(),Punches.end(),sid)!=Punches.end();}
inline constexpr std::array BladeOpeners{Sid("switchblade-light-attack-1"),Sid("switchblade-light-attack-1-far"),
    Sid("switchblade-light-attack-2"),Sid("switchblade-light-attack-3"),Sid("switchblade-light-attack-4"),Sid("switchblade-sprinting-attack-1")};
inline bool FistOpener(U64 move){return LightPunch(move)||move==Sid("fist-light-attack-1-far")||move==Sid("abby-fists-sprinting-attack-1");}
inline bool BladeOpener(U64 move){return std::find(BladeOpeners.begin(),BladeOpeners.end(),move)!=BladeOpeners.end();}
inline std::atomic<unsigned> perceptionSamples{},preferences{},openers{},openingSwings{},clearRays{},blockedPairs{},staleOrLocked{},openingHits{};
struct Vec {float x{},y{},z{};};
inline Vec Sub(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec Mix(Vec a,Vec b,float t){return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t)};}
inline float Dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float Norm2(Vec a){return Dot(a,a);}
inline bool Valid(Vec p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline bool FacingReach(Vec delta,float yaw){
    const float h=std::hypot(delta.x,delta.z);
    return Valid(delta)&&std::isfinite(yaw)&&h>.10f&&h<=2.1f&&std::fabs(delta.y)<=1.1f&&
        delta.x*std::sin(yaw)+delta.z*std::cos(yaw)>=.35f*h;
}
inline bool ViewCone(Vec from,Vec to,float yaw){
    const auto d=Sub(to,from);const float horizontal=std::hypot(d.x,d.z);
    return Valid(from)&&Valid(to)&&std::isfinite(yaw)&&horizontal>.05f&&Norm2(d)<=24.f*24.f&&
        std::fabs(d.y)<=horizontal*.9f+1.f&&(d.x*std::sin(yaw)+d.z*std::cos(yaw))>=horizontal*.50f;
}
inline bool RayInPreviousFrame(unsigned kicked,unsigned current,U64 ray,unsigned first,unsigned count){
    return kicked<2&&current==(kicked^1u)&&count<=200&&ray>=first&&ray-first<count;
}
struct Key {
    U64 host{},peer{},id{},spawner{};unsigned run{},encounter{},book{},generation{},occurrence{};
    bool operator==(const Key&)const=default;
    explicit operator bool()const{return host&&peer&&id&&generation&&run&&encounter&&book&&spawner;}
};
template<class Link,class Target> Key TargetKey(const Link& l,const Target& t){
    return {l.hostBoot,l.joinBoot,t.identity.id,t.key.spawner,t.key.run,t.key.encounter,t.key.book,t.identity.generation,t.key.occurrence};
}
inline unsigned ChooseOpponent(bool hostDetected,bool peerDetected,float hostDistance,float peerDistance,bool selectedPeer,float range=24.f){
    if(!peerDetected||!std::isfinite(peerDistance)||peerDistance>range)return hostDetected?1u:0u;
    if(!hostDetected||!std::isfinite(hostDistance))return 2;
    const float margin=selectedPeer?-.75f:1.25f;
    return peerDistance+margin<hostDistance?2u:1u;
}
struct Threat {
    Key key{};U64 peer{},lastSeen{},lastAlert{};unsigned peerGeneration{};
    bool Alert(Key k,U64 player,unsigned gen,U64 now,bool seesPeer,bool targetingPeer,bool seesHost,float d1,float d2){
        if(k!=key||peer!=player||peerGeneration!=gen||now<lastSeen){*this={};key=k;peer=player;peerGeneration=gen;}
        if(!k||!player||!gen||!seesPeer||!std::isfinite(d2)||d2>24.f)return false;
        const bool acquired=!lastSeen||now-lastSeen>800;lastSeen=now;
        if(targetingPeer||(!acquired&&seesHost&&!(d2+1.5f<d1)))return false;
        if(lastAlert&&now>=lastAlert&&now-lastAlert<2000)return false;
        lastAlert=now;return true;
    }
};
struct Frame {Vec self{},target{},pelvis{},neck{};std::array<Vec,2> hand{};std::array<bool,2> have{};float yaw{};};
inline bool Torso(const Frame& f){
    const float length2=Norm2(Sub(f.neck,f.pelvis));
    return Valid(f.self)&&Valid(f.target)&&Valid(f.neck)&&Valid(f.pelvis)&&std::isfinite(f.yaw)&&
        length2>.09f&&length2<1.45f&&Norm2(Sub(f.pelvis,f.target))<3.25f&&Norm2(Sub(f.neck,f.target))<5.3f;
}
inline bool Crossed(const Frame& prev,const Frame& cur,unsigned side){
    if(side>=2||!prev.have[side]||!cur.have[side]||!Torso(prev)||!Torso(cur))return false;
    const auto a=prev.hand[side],b=cur.hand[side];if(!Valid(a)||!Valid(b))return false;
    const auto target=Sub(cur.target,cur.self);const float radius=std::hypot(target.x,target.z);
    if(radius<.1f||radius>2.1f||std::fabs(target.y)>1.1f||
       target.x*std::sin(cur.yaw)+target.z*std::cos(cur.yaw)<radius*.12f)return false;
    const auto motion=Sub(Sub(b,a),Sub(cur.self,prev.self));
    auto torsoDistance=[](Vec hand,const Frame& body){
        const auto axis=Sub(body.neck,body.pelvis);
        const float u=std::clamp(Dot(Sub(hand,body.pelvis),axis)/Norm2(axis),0.f,1.f);
        return std::sqrt(Norm2(Sub(hand,Mix(body.pelvis,body.neck,u))));
    };
    const bool entering=torsoDistance(a,prev)>.27f&&torsoDistance(b,cur)<torsoDistance(a,prev)-.016f&&Norm2(motion)>.022f*.022f;
    if((!entering&&(motion.x*target.x+motion.z*target.z)/radius<.045f)||Norm2(Sub(b,a))>.72f*.72f||
        Norm2(Sub(cur.self,prev.self))>.45f*.45f||Norm2(Sub(cur.target,prev.target))>.6f*.6f)return false;
    if(Norm2(Sub(a,prev.self))>5.f||Norm2(Sub(b,cur.self))>5.f||Norm2(Sub(cur.neck,prev.neck))>.75f*.75f)return false;
    // Compare the moving fist and torso at the same sub-frame time.
    for(unsigned i=1;i<=8;++i){const float t=static_cast<float>(i)/8;
        const auto base=Mix(prev.pelvis,cur.pelvis,t),top=Mix(prev.neck,cur.neck,t),hand=Mix(a,b,t);
        const auto axis=Sub(top,base);const float squared=Norm2(axis);if(squared<.09f)continue;
        const float along=std::clamp(Dot(Sub(hand,base),axis)/squared,0.f,1.f);
        if(Norm2(Sub(hand,Mix(base,top,along)))<=.30f*.30f)return true;
    }
    return false;
}
struct Stroke {
    U64 move{},start{},last{},source{},touchAt{};unsigned sourceGeneration{};Key target{};Frame previous{};bool have{};
    void Begin(U64 action,U64 who,unsigned gen,U64 now){
        if(action!=move||source!=who||sourceGeneration!=gen||now<last){
            *this={};move=action;source=who;sourceGeneration=gen;start=now;}
    }
    bool Observe(Key k,U64 now,const Frame& frame){
        const bool continuous=have&&k==target&&now>last&&now-last<=120;
        if(!continuous)touchAt=0;
        const bool hit=continuous&&now>=start&&now-start>=80&&now-start<=510&&
            (Crossed(previous,frame,0)||Crossed(previous,frame,1));
        previous=frame;target=k;last=now;have=true;return hit;
    }
};
// The native damage callback and the geometry sampler can run on different threads.
// Claiming the hit and queueing it use one short critical section. A full queue can retry.
struct ContactClaims {
    std::mutex mutex;Key recentNative{},fallback{};U64 nativeAt{},fallbackAt{},owner{},swing{},nativeOwner{};unsigned gen{},nativeGen{};
    // Each callback samples its clock before taking this mutex. The callback
    // that wins the lock can therefore have the later timestamp.
    static bool SameStrokeTime(U64 stamp,U64 start,U64 observed,U64 grace){
        if(stamp<start)return start-stamp<=55;
        return stamp<=observed||stamp-observed<=grace;
    }
    template<class Send> bool Native(Key k,U64 source,unsigned generation,U64 now,Send send){
        std::lock_guard guard(mutex);
        const bool sameEncounter=fallback&&k.host==fallback.host&&k.peer==fallback.peer&&k.run==fallback.run&&k.encounter==fallback.encounter&&k.book==fallback.book;
        if(sameEncounter&&owner==source&&gen==generation&&SameStrokeTime(now,swing,fallbackAt,480))return true;
        if(!send())return false;
        recentNative=k;nativeAt=now;nativeOwner=source;nativeGen=generation;return true;
    }
    template<class Send> bool Assist(Key k,U64 source,unsigned generation,U64 start,U64 now,Send send){
        std::lock_guard guard(mutex);
        if(!k||!start||now<start||now-start>540)return false;
        const bool sameFight=recentNative.host==k.host&&recentNative.peer==k.peer&&recentNative.run==k.run&&
            recentNative.encounter==k.encounter&&recentNative.book==k.book;
        if(sameFight&&nativeOwner==source&&nativeGen==generation&&SameStrokeTime(nativeAt,start,now,120))return false;
        if(owner==source&&gen==generation&&swing==start&&fallback)return false;
        if(!send())return false;
        fallback=k;owner=source;gen=generation;swing=start;fallbackAt=now;return true;
    }
    void NewSwing(U64 source,unsigned generation,U64 start){
        std::lock_guard guard(mutex);
        if(owner==source&&gen==generation&&swing!=start)fallback={};
    }
    bool KnownFists(U64 host,U64 peer,U64 source,unsigned generation){
        std::lock_guard guard(mutex);
        return recentNative.host==host&&recentNative.peer==peer&&nativeOwner==source&&nativeGen==generation;
    }
};
struct AttackWindow {Key key{};U64 until{};};
struct Windows {
    std::mutex mutex;std::array<AttackWindow,128> slots{};
    void Set(unsigned slot,Key key,U64 now,bool ordinary){
        if(slot>=slots.size())return;
        std::lock_guard guard(mutex);slots[slot]={key,ordinary?now+1400:0};
    }
    bool Active(Key k,U64 now){
        if(!k)return false;
        std::lock_guard guard(mutex);
        for(const auto& item:slots)if(item.key==k&&item.until>now&&item.until-now<=1400)return true;
        return false;
    }
};
inline ContactClaims claims;
inline Windows windows;
struct Feedback {
    struct Pending {Key key{};U64 at{};};
    std::mutex mutex;std::array<Pending,24> pending{};
    void Post(Key key,U64 now){
        if(!key)return;
        std::lock_guard guard(mutex);
        for(auto& item:pending)if(!item.key||now<item.at||now-item.at>400){item={key,now};break;}
    }
    Key Take(U64 now){
        std::lock_guard guard(mutex);
        for(auto& item:pending)if(item.key){const auto p=item;item={};
            if(now>=p.at&&now-p.at<=400)return p.key;}
        return {};
    }
};
inline Feedback feedback;
inline std::atomic<unsigned> sightBoth{},sightPeer{},alerts{},crossings{},assistSent{},nativeFeedback{},confirmedAssists{};
}
