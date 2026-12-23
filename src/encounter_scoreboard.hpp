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
// Hundredths of one percent. Zero is a result, so absence has its own wire value.
inline constexpr unsigned UnknownAccuracy=UINT32_MAX;
constexpr bool ValidAccuracy(unsigned count){return count<=10000||count==UnknownAccuracy;}
struct AccuracyRead {
    Id statistics{},last{};
    unsigned attempts{},refusals{},count{UnknownAccuracy};
    const char* refusal{};
    bool Due(Id now)const{
        return statistics&&now>=statistics&&now-statistics<4000&&attempts<40&&count==UnknownAccuracy&&
               (!last||(now>=last&&now-last>=100));
    }
    bool operator==(const AccuracyRead&)const=default;
};
struct Board {
    std::array<Personal,2> player{};
    std::array<unsigned,2> kills{},grabs{};
    std::array<unsigned,2> accuracy{UnknownAccuracy,UnknownAccuracy};
    bool operator==(const Board&)const=default;
    // Revives are completed downed revives only: the patient confirms its own
    // restoration. Grab rescues stay in grabs and are not shown.
    unsigned Revives(Seat who)const{return player[Index(Other(who))].restored;}
};
struct Life {
    Id spawner{},actor{};
    unsigned occurrence{};
    bool operator==(const Life&)const=default;
};
struct Display {Room room{};unsigned boardIndex{};Board board{};bool ready{},ending{},capable{};Id token{};bool retired{};Seat local{};AccuracyRead read{};};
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
struct Packet {Kind kind{};Seat sender{};Room room{};Id seq{};Board board{};bool ended{};unsigned boardIndex{};};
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
    AccuracyRead read_{};
    bool peerCap_{},peerReport_{},ended_{},peerEnded_{},receivedFinal_{};
    void Clear(){
        board_={};read_={};victims_={};savedHold_={};lastRestore_=0;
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
    // A verified tab may End the raw counters early. Only the Statistics event
    // arms native reads, including on a disconnected result with a retained token.
    void Statistics(Room room,Id token,Id now){
        std::lock_guard guard(lock_);
        if(!room||room!=room_||!token||token!=token_||retired_||read_.statistics)return;
        read_.statistics=now;
        if(!ended_){ended_=true;lastSend_=0;}
    }
    void RecordAccuracy(const Display& d,Id now,Id currentToken,unsigned count,const char* refusal){
        std::lock_guard guard(lock_);
        if(!room_||d.room!=room_||!token_||d.token!=token_||d.boardIndex!=boardIndex_||d.local!=local_||
           !ended_||retired_||!read_.Due(now)||d.read.statistics!=read_.statistics)return;
        read_.last=now;++read_.attempts;
        if(currentToken!=token_)refusal="result changed";
        if(refusal||count>10000){++read_.refusals;read_.refusal=refusal?refusal:"count out of range";return;}
        read_.count=count;
        // The guest publishes its own value only once the host echoes it.
        if(local_==Seat::Host)board_.accuracy[0]=count;
        lastSend_=0;
    }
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
    Display View()const{std::lock_guard guard(lock_);return {room_,boardIndex_,board_,Ready(),ended_,peerCap_,token_,retired_,local_,read_};}
    std::optional<Packet> Send(Room r,Id now){
        std::lock_guard guard(lock_);
        if(!r||r!=room_||(lastSend_&&now>=lastSend_&&now-lastSend_<(peerCap_?200u:1500u)))return {};
        lastSend_=now;Packet p{Kind::Offer,local_,r,++sent_};
        p.boardIndex=boardIndex_;
        if(peerCap_){
            if(local_==Seat::Host){
                p.kind=Kind::Board;p.board=board_;p.ended=Ready();
                if(!p.ended)p.board.accuracy=Board{}.accuracy;
            }else{
                p.kind=Kind::Personal;p.board.player[1]=board_.player[1];p.ended=ended_;
                p.board.accuracy[1]=read_.count;
            }
        }
        return p;
    }
    bool Receive(const Packet& p){
        std::lock_guard guard(lock_);
        if(!room_||p.room!=room_||p.boardIndex!=boardIndex_||p.sender!=Other(local_)||!p.seq||p.seq<=received_)return false;
        const auto& b=p.board;
        for(auto count:b.accuracy)if(!ValidAccuracy(count)||(!p.ended&&count!=UnknownAccuracy))return false;
        if(p.kind==Kind::Personal&&(local_!=Seat::Host||b.accuracy[0]!=UnknownAccuracy))return false;
        if(p.kind==Kind::Board&&local_!=Seat::Guest)return false;
        if(!peerCap_)lastSend_=0;
        // Keep the signed sequence watermark even when the final echo fails.
        received_=p.seq;peerCap_=true;
        if(p.kind==Kind::Personal){
            if(peerEnded_&&(!p.ended||b.player[1]!=board_.player[1]))return false;
            if(board_.accuracy[1]!=UnknownAccuracy&&b.accuracy[1]!=board_.accuracy[1])return false;
            if(!peerEnded_){board_.player[1]=b.player[1];peerEnded_=p.ended;peerReport_=true;}
            if(b.accuracy[1]!=board_.accuracy[1]){board_.accuracy[1]=b.accuracy[1];lastSend_=0;}
        }else if(p.kind==Kind::Board){
            if(!p.ended){
                if(receivedFinal_)return false;
                if(b.player[0].look)board_.player[0].look=b.player[0].look;
            }else{
                // A final already in flight can still omit a just-submitted
                // count. Verify every actual echo and never change settled totals.
                if(!ended_||b.player[1]!=board_.player[1]||
                   (b.accuracy[1]!=UnknownAccuracy&&b.accuracy[1]!=read_.count))return false;
                if(receivedFinal_){
                    if(b.player!=board_.player||b.kills!=board_.kills||b.grabs!=board_.grabs)return false;
                    for(unsigned i=0;i<2;++i)
                        if(board_.accuracy[i]!=UnknownAccuracy&&board_.accuracy[i]!=b.accuracy[i])return false;
                }
                board_=b;receivedFinal_=true;
            }
        }
        return true;
    }
};
inline Ledger ledger;
}
