#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>

namespace standalone::scoreboard {
using Id=std::uint64_t;
struct Room {
    Id host{},guest{};
    unsigned start{},encounter{};
    explicit operator bool()const{return host&&guest&&host!=guest&&start&&encounter;}
    bool operator==(const Room&)const=default;
};
template<class Link> Room From(const Link& link){return {link.hostBoot,link.joinBoot,link.run,link.encounter};}
enum class Seat : unsigned { Host,Guest };
constexpr unsigned Index(Seat s){return static_cast<unsigned>(s);}
constexpr Seat Other(Seat s){return s==Seat::Host?Seat::Guest:Seat::Host;}
// A patient confirms its own restoration. The other player earns that revive.
struct Personal {
    Id look{};
    unsigned fired{},hit{},head{},restored{};
    bool operator==(const Personal&)const=default;
};
struct Board {
    std::array<Personal,2> player{};
    std::array<unsigned,2> kills{},grabs{};
    bool operator==(const Board&)const=default;
    // Revives are completed downed revives only: the patient confirms its own
    // restoration. Grab rescues stay in grabs (wire unchanged) and are not shown.
    unsigned Revives(Seat who)const{return player[Index(Other(who))].restored;}
};
struct Life {
    Id spawner{},actor{};
    unsigned occurrence{};
    bool operator==(const Life&)const=default;
};
struct Display {Room room{};unsigned boardIndex{};Board board{};bool ready{},ending{},capable{};Id token{};bool retired{};Seat local{};};
inline bool SameShooter(Id slot,unsigned generation,Id localSlot,unsigned localGeneration){
    return slot&&generation&&slot==localSlot&&generation==localGeneration;
}
struct ShotCredit {bool count{},fired{},head{};};
inline ShotCredit StockShot(bool fired,int index,unsigned flags,int headIndex){
    return {index>=0,fired,!fired&&(flags&2)!=0&&headIndex>=0};
}
// Keep only the same result and endpoint across the stock failed-run detach.
struct ResultLease {
    Room room{};Id until{};
    void Renew(Room r,Id now){room=r;until=now+120000;}
    bool Allows(Room r,Id now)const{return room&&r==room&&now<until;}
};
enum class Kind : unsigned { Offer=1, Personal, Board };
struct Packet {Kind kind{};Seat sender{};Room room{};Id seq{};Board board{};bool ended{};};
// The network thread exchanges cumulative totals. A hit can precede or follow
// the host roster's death callback, including synchronous death inside damage.
class Ledger {
    struct Victim {Life life{};std::optional<Seat> lethal;unsigned rank{};bool dead{},counted{};};
    mutable std::mutex lock_;
    Room room_{};Seat local_{};unsigned boardIndex_{};
    Board board_{};std::array<Victim,256> victims_{};
    std::array<Id,2> savedHold_{};Id lastRestore_{};
    Id received_{},sent_{},lastSend_{},token_{};
    bool retired_{};
    bool peerCap_{},peerReport_{},ended_{},peerEnded_{},receivedFinal_{};
    void Clear(){
        board_={};victims_={};savedHold_={};lastRestore_=0;
        received_=sent_=lastSend_=token_=0;retired_=peerCap_=peerReport_=ended_=peerEnded_=receivedFinal_=false;
    }
    bool Ready()const{return local_==Seat::Host?ended_&&peerEnded_&&peerReport_:receivedFinal_;}
    void Credit(Victim& v,std::optional<Seat> killer,unsigned rank){
        if(killer&&rank>v.rank){
            if(v.counted){--board_.kills[Index(*v.lethal)];v.counted=false;}
            v.lethal=killer;v.rank=rank;
        }
        if(v.dead&&v.lethal&&!v.counted){++board_.kills[Index(*v.lethal)];v.counted=true;}
    }
public:
    void Begin(Room r,Seat seat,unsigned index,Id look,Id token=0){
        if(!r)return;
        std::lock_guard guard(lock_);
        if(room_!=r||local_!=seat){Clear();room_=r;local_=seat;boardIndex_=index;}
        if(token&&!token_)token_=token;
        if(look&&!ended_)board_.player[Index(local_)].look=look;
    }
    // Keep the last paired result through the stock failed-run disconnect.
    // An unrelated peer or new signed board start explicitly retires it.
    void Forget(){std::lock_guard guard(lock_);Clear();room_={};}
    void End(Room r){std::lock_guard guard(lock_);if(r&&r==room_&&!ended_){ended_=true;lastSend_=0;}}
    void Retire(Room r){std::lock_guard guard(lock_);if(r&&r==room_)retired_=true;}
    void Shot(Room r,bool fired,bool head){
        std::lock_guard guard(lock_);if(!r||r!=room_||ended_)return;
        auto& p=board_.player[Index(local_)];
        if(fired)++p.fired;
        else{++p.hit;if(head)++p.head;}
    }
    void Enemy(Room r,Life life,std::optional<Seat> killer,bool died){
        if(!r||!life.spawner||!life.actor)return;
        std::lock_guard guard(lock_);if(r!=room_||local_!=Seat::Host||Ready())return;
        for(auto& v:victims_){
            if(v.life.actor&&(v.life.actor!=life.actor||(v.life.spawner&&v.life!=life)))continue;
            v.life=life;v.dead|=died;
            Credit(v,killer,died?1:3);
            return;
        }
    }
    void NativeDeath(Room r,Id actor,Seat killer){
        std::lock_guard guard(lock_);
        if(!actor||!r||room_!=r||local_!=Seat::Host||Ready())return;
        // Stock may dispatch before or after the hostile roster's death edge.
        // A signed, independently witnessed fatal debit takes precedence.
        for(auto& v:victims_){
            if(v.life.actor&&v.life.actor!=actor)continue;
            v.life.actor=actor;Credit(v,killer,2);return;
        }
    }
    void Restore(Room r,Id episode){
        std::lock_guard guard(lock_);
        if(r&&r==room_&&!ended_&&episode>lastRestore_){lastRestore_=episode;++board_.player[Index(local_)].restored;}
    }
    void Freed(Room r,Seat helper,Id press){
        std::lock_guard guard(lock_);
        if(r&&r==room_&&local_==Seat::Host&&!ended_&&press>savedHold_[Index(helper)]){
            savedHold_[Index(helper)]=press;++board_.grabs[Index(helper)];
        }
    }
    Display View()const{std::lock_guard guard(lock_);return {room_,boardIndex_,board_,Ready(),ended_,peerCap_,token_,retired_,local_};}
    std::optional<Packet> Send(Room r,Id now){
        std::lock_guard guard(lock_);
        if(!r||r!=room_||(lastSend_&&now>=lastSend_&&now-lastSend_<(peerCap_?200u:1500u)))return {};
        lastSend_=now;Packet p{Kind::Offer,local_,r,++sent_};
        if(peerCap_){
            if(local_==Seat::Host){p.kind=Kind::Board;p.board=board_;p.ended=Ready();}
            else{p.kind=Kind::Personal;p.board.player[1]=board_.player[1];p.ended=ended_;}
        }
        return p;
    }
    bool Receive(const Packet& p){
        std::lock_guard guard(lock_);
        if(!room_||p.room!=room_||p.sender==local_||!p.seq||p.seq<=received_)return false;
        if(p.kind==Kind::Personal&&local_!=Seat::Host)return false;
        if(p.kind==Kind::Board&&local_!=Seat::Guest)return false;
        if(!peerCap_)lastSend_=0;
        received_=p.seq;peerCap_=true;
        if(p.kind==Kind::Personal&&!Ready()){
            board_.player[1]=p.board.player[1];peerEnded_=p.ended;peerReport_=true;
        }else if(p.kind==Kind::Board&&!p.ended&&!receivedFinal_){
            // A signed live look can identify the absent host. Never publish live totals.
            if(p.board.player[0].look)board_.player[0].look=p.board.player[0].look;
        }else if(p.kind==Kind::Board&&p.ended&&!receivedFinal_){
            // Publish exactly the host's finished board, including our echoed report.
            if(!ended_||p.board.player[1]!=board_.player[1])return false;
            board_=p.board;receivedFinal_=true;
        }
        return true;
    }
};
inline Ledger ledger;
}
