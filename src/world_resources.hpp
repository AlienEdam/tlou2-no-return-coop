#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

namespace standalone::world_resources {
using Id=std::uint64_t;
enum class Kind : std::uint32_t {Pickup=1, Container};
inline bool Named(Id symbol){
    return symbol&&symbol!=0x3c0d17bad169557bULL&&symbol!=0xf8cff7598726a837ULL; // none, *invalid-symbol*
}
struct Anchor {
    Id level{},spawner{},item{};
    std::array<std::uint32_t,3> position{};
    Kind kind{};
    auto operator<=>(const Anchor&) const=default;
    bool Valid() const {
        if(spawner){
            if(!Named(level)||!Named(spawner)||item||(kind!=Kind::Pickup&&kind!=Kind::Container))return false;
        }else if(level||(kind==Kind::Pickup?!Named(item):(kind!=Kind::Container||item)))return false;
        for(auto bits:position){
            const auto v=std::bit_cast<float>(bits);
            if(!std::isfinite(v)||std::abs(v)>100000.f||bits==0x80000000u)return false;
        }
        return true;
    }
};
struct Key {
    Anchor anchor{};
    std::uint32_t occurrence{};
    auto operator<=>(const Key&) const=default;
    bool Valid() const{return occurrence&&anchor.Valid();}
};
inline Anchor MakeAnchor(Kind kind,Id level,Id spawner,Id item,const std::array<float,3>& position){
    // The two PCs can roll different stock contents at one authored slot.
    Anchor result{level,spawner,spawner?0:item,{},kind};
    for(unsigned i=0;i<3;++i)result.position[i]=std::bit_cast<std::uint32_t>(position[i]==0.f?0.f:position[i]);
    return result;
}
struct Room {
    Id seed{},node{},sub{};
    std::uint32_t start{};
    bool operator==(const Room&) const=default;
    explicit operator bool() const{return node&&sub;}
    bool Signs(const Room& before) const {
        return start&&!before.start&&bool(before)&&seed==before.seed&&node==before.node&&sub==before.sub;
    }
};
struct Pair {
    Id host{},guest{};
    bool operator==(const Pair&) const=default;
    explicit operator bool() const{return host&&guest&&host!=guest;}
};
enum class Op : unsigned {Poll=1, Claim, Taken, Release, Open, Reply, Entry};
struct Message {
    Op op{};
    Id number{},ticket{},cursor{};
    Key key{};
    bool operator==(const Message&) const=default;
};
struct Decision {
    enum Action {Stock, Wait, Refuse, Collect} action{Refuse};
    Id ticket{};
};
struct Hold {
    Id boot{},ticket{};
    bool operator==(const Hold&) const=default;
};
// The host serializes both seats against the same occurrence. A grant stays reserved
// until its owner reports either the stock retirement or a definite pre-grant refusal.
class Ledger {
    bool host_{},capable_{},connected_{},negotiated_{},replyDue_{};
    Room room_{};
    Pair pair_{};
    std::map<Key,Hold> held_;
    std::map<Key,Key> aliases_,legacy_;
    std::map<Key,Id> completed_;
    std::vector<Key> history_;
    Id next_{},received_{},peerCursor_{};
    std::deque<Message> commands_;
    Message reply_{};
    std::map<Key,Id> pending_;
    std::deque<Message> grants_;
    Id Queue(Op op,const Key& key,Id ticket=0){
        commands_.push_back({op,++next_,ticket,0,key});
        return next_;
    }
    Key Primary(const Key& key) const{
        auto it=aliases_.find(key);return it==aliases_.end()?key:it->second;
    }
    void Append(const Key& key){
        if(completed_.emplace(key,history_.size()+1).second)history_.push_back(key);
    }
    void Record(const Key& key){
        Append(key);
        if(auto it=legacy_.find(key);it!=legacy_.end())Append(it->second);
        held_.erase(key);
    }
    bool GuestCommand(const Message& m){
        const auto key=Primary(m.key);
        if(m.op==Op::Open){Record(key);return true;}
        if(Done(key))return false;
        if(m.op==Op::Claim)return held_.emplace(key,Hold{pair_.guest,m.number}).second;
        auto held=held_.find(key);
        if(held==held_.end()||held->second!=Hold{pair_.guest,m.ticket})return false;
        if(m.op==Op::Taken)Record(key);
        else held_.erase(held);
        return true;
    }
public:
    Room World() const{return room_;}
    Pair Peers() const{return pair_;}
    bool Host() const{return host_;}
    bool Online() const{return capable_&&connected_&&bool(room_)&&room_.start&&bool(pair_);}
    bool Enforced() const{return bool(room_)&&(negotiated_||capable_||host_);}
    bool Sharing() const{return bool(room_)&&(negotiated_||capable_);}
    bool Done(const Key& key) const{return completed_.contains(key);}
    const std::vector<Key>& History() const{return history_;}
    // Keep one reservation even when an old guest claims the host's original
    // item-and-position key. Both receipt spellings remain readable on rejoin.
    bool Alias(const Key& oldKey,const Key& canonicalKey){
        if(!host_||!oldKey.Valid()||!canonicalKey.Valid())return false;
        if(oldKey==canonicalKey)return true;
        if(auto it=aliases_.find(oldKey);it!=aliases_.end())return it->second==canonicalKey;
        if(legacy_.contains(canonicalKey))return false;
        if(held_.contains(oldKey)&&held_.contains(canonicalKey))return false;
        aliases_[oldKey]=canonicalKey;legacy_[canonicalKey]=oldKey;
        if(auto hold=held_.extract(oldKey);!hold.empty()){
            hold.key()=canonicalKey;held_.insert(std::move(hold));
        }
        if(Done(oldKey)||Done(canonicalKey))Record(canonicalKey);
        return true;
    }
    void Link(Room room,Pair pair,bool host,bool capable,bool connected){
        if(host!=host_||(room!=room_&&!room.Signs(room_)))*this=Ledger{};
        room_=room;host_=host;
        if(pair!=pair_){
            // Preserve the host's world, including a previous guest's outstanding grant.
            // A reboot cannot establish whether that PC already ran its stock pickup.
            if(!host_){held_.clear();completed_.clear();history_.clear();}
            next_=received_=peerCursor_=0;reply_={};replyDue_=negotiated_=false;commands_.clear();grants_.clear();pending_.clear();
            pair_=pair;
        }
        capable_=capable;connected_=connected;
        if(Online())negotiated_=true;
    }
    Decision Begin(const Key& key){
        if(!Enforced())return {Decision::Stock};
        if(!key.Valid()||Done(key))return {};
        if(host_){
            if(!held_.emplace(Primary(key),Hold{}).second)return {};
            return {Decision::Collect};
        }
        if(!Online()||pending_.contains(key))return {};
        const auto ticket=Queue(Op::Claim,key);
        pending_[key]=ticket;
        return {Decision::Wait,ticket};
    }
    bool Finish(const Key& key,Id ticket,bool retired){
        if(host_){
            const auto canonicalKey=Primary(key);
            auto held=held_.find(canonicalKey);
            if(ticket||held==held_.end()||held->second!=Hold{})return false;
            if(retired)Record(canonicalKey);else held_.erase(held);
        }else{
            auto pending=pending_.find(key);
            if(pending==pending_.end()||pending->second!=ticket)return false;
            Queue(retired?Op::Taken:Op::Release,key,ticket);
            pending_.erase(pending);
        }
        return true;
    }
    void Opened(const Key& key){
        if(!room_||key.anchor.kind!=Kind::Container||!key.Valid()||Done(key))return;
        if(host_)Record(key);
        else if(negotiated_&&!pending_.contains(key))pending_[key]=Queue(Op::Open,key);
    }
    std::optional<Message> PopGrant(){
        if(!Online()||grants_.empty())return {};
        auto m=grants_.front();grants_.pop_front();return m;
    }
    bool Pending(const Key& key,Id ticket) const{
        auto p=pending_.find(key);return p!=pending_.end()&&p->second==ticket;
    }
    bool Receive(const Message& m){
        if(!Online())return false;
        if(host_){
            if(m.op==Op::Entry||m.op==Op::Reply||m.cursor>history_.size())return false;
            peerCursor_=std::max(peerCursor_,m.cursor);
            replyDue_=m.op!=Op::Poll;
            if(m.op==Op::Poll)return true;
            if(m.number<=received_)return true;
            if(m.number!=received_+1)return false;
            const bool accepted=GuestCommand(m);
            reply_={Op::Reply,++received_,accepted?1u:0u,0,m.key};
            return true;
        }
        if(m.op==Op::Entry){
            if(m.number<=history_.size())return true;
            if(m.number!=history_.size()+1||Done(m.key))return false;
            Record(m.key);
            pending_.erase(m.key);
            return true;
        }
        if(m.op!=Op::Reply||commands_.empty())return false;
        auto command=commands_.front();
        if(command.number!=m.number||command.key!=m.key)return false;
        commands_.pop_front();
        if(command.op==Op::Claim){
            if(m.ticket&&Pending(m.key,m.number))grants_.push_back(command);
            else pending_.erase(m.key);
        }
        return true;
    }
    std::vector<Message> Outgoing() const{
        if(!Online())return {};
        if(!host_){
            Message m=commands_.empty()?Message{Op::Poll}:commands_.front();
            m.cursor=history_.size();return {m};
        }
        std::vector<Message> out;
        if(replyDue_&&reply_.number)out.push_back(reply_);
        for(auto i=peerCursor_;i<std::min<Id>(history_.size(),peerCursor_+8);++i)
            out.push_back({Op::Entry,i+1,0,0,history_[i]});
        return out;
    }
};
}
