#pragma once
#include "lobby.hpp"
#include <deque>

namespace native_join::lobby {
struct Result {
    bool ready{},unavailable{};
    std::optional<direct::Code> remote;
};

// Keep the original authenticated bytes until each provider has returned them.
// A successful HTTP status alone does not prove that a poll can see a post.
class Exchange {
    struct Delivery {
        std::string wire;
        bool confirmed[2]{};
        std::uint64_t retry[2]{};
    };
    struct Offer {
        Nonce request{},id{};
        std::uint64_t created{};
        Delivery delivery;
        bool live=true;
        bool requested[2]{};
        std::uint64_t requestTime{};
        std::optional<direct::Code> pending{};
        void Retire(){live=false;delivery={};pending.reset();}
    };
    Cipher cipher_;
    Nonce request_{},answerTo_{};
    Delivery requestPost_,replyPost_;
    std::deque<Offer> offers_;
    std::uint64_t nextPost_{},nextPoll_{},retry_[2]{};
    unsigned failedRounds_{},failedWrites_{};
    std::uint64_t pairEpoch_{};
    bool answered_{};

    static Message New(Kind kind,Nonce answerTo={},std::string payload={}) {
        Message m{kind,{},answerTo,std::move(payload)};
        Random(m.id.data(),m.id.size());
        return m;
    }
    static bool Contains(std::string_view lines,std::string_view wire) {
        while(!lines.empty()){
            const auto end=lines.find('\n');
            auto line=lines.substr(0,end);
            if(line.ends_with('\r'))line.remove_suffix(1);
            if(line==wire)return true;
            if(end==lines.npos)break;
            lines.remove_prefix(end+1);
        }
        return false;
    }
    template<class Transport,class Clock>
    bool Deliver(Transport& transport,Delivery& delivery,unsigned i,const Clock& clock,std::uint64_t until) {
        if(delivery.confirmed[i])return true;
        if(clock()<retry_[i]||clock()<delivery.retry[i]||clock()>=until)return false;
        std::string cached;
        if(transport.Post(i,cipher_.topic,delivery.wire)&&clock()<until&&
           transport.Get(i,cipher_.topic,cached)&&Contains(cached,delivery.wire)){
            delivery.confirmed[i]=true;
            return true;
        }
        // A failed write must not suppress polling or another guest's first send.
        if(clock()<until)delivery.retry[i]=clock()+15000;
        return false;
    }
    // Reserve each provider for its newest unanswered request, including
    // during write backoff. A confirmed copy elsewhere cannot satisfy it.
    template<class Transport,class Clock>
    void SendOffer(Transport& transport,const Clock& clock,std::uint64_t deadline) {
        const auto newer=[](const Offer& a,const Offer& b){
            return std::pair{a.requestTime,a.created}>std::pair{b.requestTime,b.created};
        };
        Offer* waiting[2]{};
        Offer* backup=nullptr;
        const auto now=clock();
        for(auto& item:offers_){
            if(!item.live||item.pending||now>=item.created+90000)continue;
            for(unsigned i=0;i<2;++i){
                if(item.delivery.confirmed[i])continue;
                if(item.requested[i]){
                    if(!waiting[i]||newer(item,*waiting[i]))waiting[i]=&item;
                }else if(!backup&&now>=retry_[i]&&now>=item.delivery.retry[i])backup=&item;
            }
        }
        // One offer per pass. Service the requesting route before any spare copy.
        Offer* picked=nullptr;
        unsigned first=0;
        for(unsigned i=0;i<2;++i){
            if(!waiting[i]||now<retry_[i]||now<waiting[i]->delivery.retry[i])continue;
            if(!picked||newer(*waiting[i],*picked)){picked=waiting[i];first=i;}
        }
        if(!picked&&!waiting[0]&&!waiting[1])picked=backup;
        if(!picked)return;
        auto& delivery=picked->delivery;
        const auto until=(std::min)(deadline,picked->created+90000);
        bool attempted=false,stored=false;
        for(unsigned i:{first,1u-first}){
            const auto at=clock();
            if(at>=until)break;
            if((waiting[i]&&waiting[i]!=picked)||delivery.confirmed[i]||at<retry_[i]||at<delivery.retry[i])continue;
            attempted=true;
            if(Deliver(transport,delivery,i,clock,until))stored=true;
        }
        if(stored)failedWrites_=0;
        else if(attempted&&!delivery.confirmed[0]&&!delivery.confirmed[1]&&clock()<until)++failedWrites_;
    }
    void Handle(unsigned provider,const Message& message,const State& state,const std::string& local,
                std::uint64_t now,std::uint64_t seconds,Result& result) {
        if(message.kind==Kind::Request&&state.phase==Phase::Ready&&!local.empty()){
            // The second feed can contain the same request in this very poll.
            for(auto& old:offers_)if(old.request==message.id){
                old.requested[provider]=true;
                return;
            }
            if(now<nextPost_||offers_.size()>=64)return;
            const auto response=New(Kind::Offer,message.id,local);
            offers_.push_back({message.id,response.id,now,{cipher_.Seal(response,seconds)}});
            offers_.back().requested[provider]=true;
            offers_.back().requestTime=message.sent;
            nextPost_=now+2000;
            nextPoll_=now+1000;
            return;
        }
        const bool guest=state.phase==Phase::Lookup;
        if(guest){
            if(message.kind!=Kind::Offer||message.answerTo!=request_||answered_)return;
        }else if(state.phase!=Phase::Ready||message.kind!=Kind::Reply)return;
        const auto code=direct::Code::Read(std::wstring(message.payload.begin(),message.payload.end()));
        if(!code||code->reply==guest)return;
        if(guest){
            answerTo_=message.id;answered_=true;
        }else{
            const auto match=std::find_if(offers_.begin(),offers_.end(),[&](const Offer& item){
                return item.live&&!item.pending&&now<item.created+90000&&item.id==message.answerTo;
            });
            if(match==offers_.end())return;
            const auto invite=direct::Code::Read(std::wstring(local.begin(),local.end()));
            if(!invite||!direct::Equal(direct::ReplyTag(invite->value,code->endpoint),code->value))return;
            // Commit only after the same unpaired host accepts under the join lock.
            match->pending=code;
        }
        result.remote=code;
    }
public:
    explicit Exchange(Code code):cipher_(code){}
    // The worker owns these records. A transient menu reset pauses the worker
    // without changing the invite or the pair epoch. Keep replay tombstones.
    void Sync(const State& state,bool paired,std::uint64_t now){
        while(!offers_.empty()&&now-offers_.front().created>=125000)offers_.pop_front();
        const bool retire=paired||pairEpoch_!=state.pairEpoch||now>=state.deadline;
        for(auto& item:offers_)if(item.live&&(retire||now>=item.created+90000))item.Retire();
        if(retire)failedWrites_=0;
        pairEpoch_=state.pairEpoch;
    }
    // Called under the join lock. A full route list can defer a new endpoint
    // without blocking another reply for a route that already exists.
    void AcceptPending(direct::Path& path,std::uint64_t now){
        for(auto& item:offers_)if(item.pending){
            if(now>=item.created+90000||path.Answer(*item.pending,now))item.Retire();
        }
    }
    template<class Transport>
    Result Step(Transport& transport,const State& state,const std::string& local,std::uint64_t now,std::uint64_t seconds) {
        Result result;
        const auto clock=[&]() -> std::uint64_t {
            if constexpr(requires{transport.Now();})return transport.Now();
            else return now;
        };
        if(now>=state.deadline||state.phase==Phase::Off||state.phase==Phase::Fallback)return result;
        Sync(state,false,now);
        if(state.phase==Phase::Joining){
            if(local.empty()||!answered_)return result;
            if(replyPost_.wire.empty())replyPost_.wire=cipher_.Seal(New(Kind::Reply,answerTo_,local),seconds);
            for(unsigned i=0;i<2;++i)Deliver(transport,replyPost_,i,clock,state.deadline);
            return result;
        }
        if(now<nextPoll_)return result;
        nextPoll_=now+(state.phase==Phase::Lookup?1500:5500);
        if(state.phase==Phase::Publishing){
            Delivery beacon{cipher_.Seal(New(Kind::Ready),seconds)};
            for(unsigned i=0;i<2;++i)if(Deliver(transport,beacon,i,clock,state.deadline))result.ready=true;
            result.unavailable=!result.ready;
            nextPoll_=now+1000;
            return result;
        }
        if(state.phase==Phase::Lookup&&requestPost_.wire.empty()){
            const auto request=New(Kind::Request);
            requestPost_.wire=cipher_.Seal(request,seconds);
            request_=request.id;
        }
        bool attempted=false,online=false;
        for(unsigned i=0;i<2&&!result.remote;++i){
            if(clock()>=state.deadline)break;
            if(clock()<retry_[i])continue;
            attempted=true;
            if(state.phase==Phase::Lookup&&!Deliver(transport,requestPost_,i,clock,state.deadline))continue;
            std::string body;
            if(clock()>=state.deadline)break;
            if(!transport.Get(i,cipher_.topic,body)){retry_[i]=clock()+15000;continue;}
            online=true;
            std::string_view lines=body;
            for(unsigned count=0;count<64&&!lines.empty()&&!result.remote;++count){
                const auto end=lines.find('\n');
                auto line=lines.substr(0,end);
                if(line.ends_with('\r'))line.remove_suffix(1);
                const auto at=clock();
                if(at>=state.deadline)break;
                const auto wall=seconds+(at-now)/1000;
                if(auto message=cipher_.Open(line,wall))Handle(i,*message,state,local,at,wall,result);
                if(end==lines.npos)break;
                lines.remove_prefix(end+1);
            }
        }
        if(online)failedRounds_=0;
        else if(attempted)++failedRounds_;
        if(state.phase==Phase::Ready){
            if(result.remote)nextPoll_=clock(); // Never put retries ahead of a validated reply.
            else SendOffer(transport,clock,state.deadline);
            result.unavailable=failedRounds_>=2||failedWrites_>=2;
            result.ready=online&&!result.unavailable;
        }
        return result;
    }
};
}
