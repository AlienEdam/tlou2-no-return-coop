#pragma once
#include "lib/run-join/encounter-join/join_core.hpp"
#include <cmath>
#include <mutex>

namespace standalone::encounter_spawn {
using Id=std::uint64_t;
using encounter_start::Sid;
inline constexpr Id Boss=Sid("ss-boss-manager");
inline constexpr Id Begin=Sid("nr-encounter-spawn-begin"), Anchor=Sid("nr-encounter-spawn-anchor"),
                    Landing=Sid("nr-encounter-spawn-landing");
inline constexpr Id Wait=1;
struct Point {float x{},y{},z{};};
inline bool Valid(Point p){return std::abs(p.x)<100000.f&&std::abs(p.y)<100000.f&&std::abs(p.z)<100000.f;}
inline float Flat(Point a,Point b){const float x=b.x-a.x,z=b.z-a.z;return x*x+z*z;}
inline bool Near(Point a,Point b,float radius,float height){
    return Valid(a)&&Valid(b)&&Flat(a,b)<=radius*radius&&std::abs(a.y-b.y)<=height;
}
inline bool Beside(Point anchor,Point p){
    return Near(anchor,p,3.f,.65f)&&Flat(anchor,p)>=1.05f*1.05f;
}
struct Scope {
    Id host{},guest{};std::uint32_t seq{};bool hosting{};
    bool operator==(const Scope&)const=default;
    explicit operator bool()const{return host&&guest&&seq;}
};
struct Place {Id node{},sub{};bool operator==(const Place&)const=default;};
// Hello carries a scoped fingerprint. The guest can only select a spawner it finds locally.
inline Id Mix(Id hash,Id word){
    for(unsigned i=0;i<8;++i){hash=(hash^(word&255))*0x100000001b3ULL;word>>=8;}
    return hash;
}
inline Id Signature(Scope s,Place p,Id group,Id marker){
    Id h=0xcbf29ce484222325ULL;
    for(Id x:{s.host,s.guest,Id{s.seq},p.node,p.sub,group,marker})h=Mix(h,x);
    return h;
}
// The boss uses the level checkpoint. Compare quarter-metre cells locally,
// including adjacent cells for rounding. The guest resolves a checkpoint in its own level.
inline Id Cell(int x,int y,int z){return Mix(Mix(Mix(Sid("boss-entry"),static_cast<Id>(x)),static_cast<Id>(y)),static_cast<Id>(z));}
inline int Grid(float n){return static_cast<int>(std::floor(n*4));}
inline Id Checkpoint(Point p){return Valid(p)?Cell(Grid(p.x),Grid(p.y),Grid(p.z)):0;}
inline bool MatchesCheckpoint(Scope s,Place place,Point p,Id signature){
    if(!Valid(p)||!signature)return false;
    for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)
        if(Signature(s,place,Boss,Cell(Grid(p.x)+x,Grid(p.y)+y,Grid(p.z)+z))==signature)return true;
    return false;
}
inline constexpr unsigned Directions=8, SearchCount=1+2*Directions;
inline Point SearchPoint(Point a,unsigned i){
    constexpr float d=.70710678f;
    constexpr Point steps[]={{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{d,0,d},{-d,0,d},{d,0,-d},{-d,0,-d}};
    const auto v=steps[(i-1)%Directions];const float radius=i<=Directions?1.4f:2.25f;
    return {a.x+radius*v.x,a.y,a.z+radius*v.z};
}
struct Casts {Id frame{};unsigned pool{},body{},path{};};
// A sweep from the landing back to the anchor can legitimately end on P1's replica.
// Only its verified first hit close to the far endpoint is equivalent to a clear path.
inline bool AnchorContact(Point origin,Point anchor,Point replica,float hitFraction){
    if(!Near(replica,anchor,.35f,.45f)||!(hitFraction>0.f&&hitFraction<=1.f))return false;
    const float remaining=1.f-hitFraction;
    return Flat(origin,anchor)*remaining*remaining<=.8f*.8f;
}
enum class Clearance {Pending,Blocked,Clear};
struct Request {
    Id token{},group{},ownerSlot{},deadline{},marker{};unsigned generation{},next{};
    Place place{};Point opening{},anchor{},preferred{},candidate{};bool havePreferred{},testing{};Casts casts{};
};
struct State {
    Scope scope{};Id expires{},offer{},serial{};
    bool entered{};Request request{};
    void Link(Scope s,Id until,Id peerOffer){
        if(s!=scope){scope=s;offer=0;entered=false;request={};}
        expires=until;
        if(!until){request={};return;}
        if(!s.hosting&&peerOffer&&!offer)offer=peerOffer;
    }
    bool Authorized(Id now)const{return scope&&now<expires;}
    Id Sync(const encounter_join::Session& session,bool admitted,Id now){
        const bool host=session.GetRole()==encounter_join::Role::Host;
        const Scope next{host?session.Boot():session.PeerBoot(),host?session.PeerBoot():session.Boot(),session.CurrentSeq(),host};
        const bool paired=admitted&&session.PeerPresent(now)&&!session.SameRole()&&session.Following();
        const bool negotiated=session.SupportsEncounterSpawn();
        const auto& peer=session.PeerProgress();
        // Keep the host's one stock choice if the addressed capability Hello arrives after its entry.
        Link(next,paired&&(host||negotiated)?session.PeerSeen()+encounter_join::PeerLostMs:0,
             negotiated&&peer.seq==next.seq?peer.spawn:0);
        return paired&&host&&negotiated?offer:0;
    }
    template<class Game> Id Open(Id now,Place p,Id group,Id stock,Game& game){
        if(!Authorized(now)||entered||!p.node||!p.sub)return 0;
        entered=true;
        if(scope.hosting){
            Point checkpoint{};
            const Id marker=group!=Boss?stock:(game.PlayerPoint(checkpoint)?Checkpoint(checkpoint):0);
            offer=Signature(scope,p,group,marker);
            return 0; // P1 continues its original action.
        }
        const auto owner=game.Owner();
        if(!owner.slot||!owner.generation)return 0;
        request={};request.token=++serial+1;request.group=group;request.place=p;
        request.ownerSlot=owner.slot;request.generation=owner.generation;request.deadline=now+encounter_join::EntryWaitMs;
        if(group==Boss&&!game.PlayerPoint(request.opening)){request={};return 0;}
        return request.token;
    }
    template<class Game> bool Current(Id token,Place p,Id now,Game& game)const{
        const auto owner=game.Owner();
        Point checkpoint{};
        return token>Wait&&token==request.token&&request.place==p&&Authorized(now)&&!scope.hosting&&
            now<request.deadline&&owner.slot==request.ownerSlot&&owner.generation==request.generation&&
            (request.group!=Boss||(game.PlayerPoint(checkpoint)&&Near(request.opening,checkpoint,.25f,.25f)));
    }
    template<class Game> Id Resolve(Game& game){
        if(!offer)return Wait;
        auto& r=request;
        if(offer==Signature(scope,r.place,r.group,0))return 0;
        if(r.group==Boss){
            r.anchor=r.opening;
            const auto matches=[&](Point p){return MatchesCheckpoint(scope,r.place,p,offer);};
            r.marker=matches(r.anchor)?Boss:game.FindCheckpoint(matches,r.anchor);
            if(!r.marker)return 0;
        }else{
            r.marker=game.FindMarker(r.group,[&](Id id){return Signature(scope,r.place,r.group,id)==offer;});
            if(!r.marker||!game.MarkerPoint(r.marker,r.anchor))return 0;
        }
        r.havePreferred=game.BuddyPoint(r.group,r.anchor,r.preferred)&&Beside(r.anchor,r.preferred);
        return r.marker;
    }
    template<class Game> Id PlaceGuest(Game& game){
        auto& r=request;
        if(!r.marker)return 0;
        if(r.testing){
            const auto clear=game.Poll(r.casts,r.candidate,r.anchor);
            if(clear==Clearance::Pending)return Wait;
            r.testing=false;
            if(clear==Clearance::Clear){
                Point fresh{};const Id frame=game.Project(r.marker,r.candidate,fresh);
                if(frame&&Near(r.candidate,fresh,.015f,.015f)&&Beside(r.anchor,fresh)){
                    r.token=0;return frame;
                }
            }
        }
        if(r.next<SearchCount){
            if(!r.next&&!r.havePreferred)++r.next;
            const unsigned i=r.next++;
            const auto sample=i?SearchPoint(r.anchor,i):r.preferred;
            Point floor{};
            if(game.Project(r.marker,sample,floor)&&Near(sample,floor,.55f,.5f)&&Beside(r.anchor,floor)&&
               game.Probe(r.anchor,floor,r.casts)){r.candidate=floor;r.testing=true;}
            return Wait;
        }
        r.token=0;return 0;
    }
};
inline State state;
inline std::mutex mutex;
}
