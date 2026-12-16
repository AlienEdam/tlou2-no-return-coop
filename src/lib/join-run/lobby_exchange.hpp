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
    };
    struct Offer {
        Nonce request{},id{};
        std::uint64_t created{};
        Delivery delivery;
        bool live=true;
    };
    Cipher cipher_;
    Nonce request_{},answerTo_{};
    Delivery requestPost_,replyPost_;
    std::deque<Offer> offers_;
    std::uint64_t nextPost_{},nextPoll_{},retry_[2]{};
    unsigned failedRounds_{};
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
    template<class Transport>
    bool Deliver(Transport& transport,Delivery& delivery,unsigned i,std::uint64_t now) {
        if(delivery.confirmed[i])return true;
        if(now<retry_[i])return false;
        std::string cached;
        if(transport.Post(i,cipher_.topic,delivery.wire)&&transport.Get(i,cipher_.topic,cached)&&
           Contains(cached,delivery.wire)){
            delivery.confirmed[i]=true;
            return true;
        }
        retry_[i]=now+15000;
        return false;
    }
    void Handle(const Message& message,const State& state,const std::string& local,
                std::uint64_t now,std::uint64_t seconds,Result& result) {
        if(message.kind==Kind::Request&&state.phase==Phase::Ready&&!local.empty()){
            if(now<nextPost_||offers_.size()>=64)return;
            for(const auto& old:offers_)if(old.request==message.id)return;
            const auto response=New(Kind::Offer,message.id,local);
            offers_.push_back({message.id,response.id,now,{cipher_.Seal(response,seconds)}});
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
                return item.live&&item.id==message.answerTo;
            });
            if(match==offers_.end())return;
            const auto invite=direct::Code::Read(std::wstring(local.begin(),local.end()));
            if(!invite||!direct::Equal(direct::ReplyTag(invite->value,code->endpoint),code->value))return;
            match->live=false;
            match->delivery={};
        }
        result.remote=code;
    }
public:
    explicit Exchange(Code code):cipher_(code){}
    // Keep request tombstones through the timestamp acceptance window.
    void Suspend(){
        for(auto& item:offers_){item.live=false;item.delivery={};}
    }
    template<class Transport>
    Result Step(Transport& transport,const State& state,const std::string& local,std::uint64_t now,std::uint64_t seconds) {
        Result result;
        if(now>=state.deadline||state.phase==Phase::Off||state.phase==Phase::Fallback)return result;
        if(state.phase==Phase::Joining){
            if(local.empty()||!answered_)return result;
            if(replyPost_.wire.empty())replyPost_.wire=cipher_.Seal(New(Kind::Reply,answerTo_,local),seconds);
            for(unsigned i=0;i<2;++i)Deliver(transport,replyPost_,i,now);
            return result;
        }
        if(now<nextPoll_)return result;
        nextPoll_=now+(state.phase==Phase::Lookup?1500:5500);
        if(state.phase==Phase::Publishing){
            Delivery beacon{cipher_.Seal(New(Kind::Ready),seconds)};
            for(unsigned i=0;i<2;++i)if(Deliver(transport,beacon,i,now))result.ready=true;
            result.unavailable=!result.ready;
            nextPoll_=now+1000;
            return result;
        }
        if(state.phase==Phase::Lookup&&requestPost_.wire.empty()){
            const auto request=New(Kind::Request);
            requestPost_.wire=cipher_.Seal(request,seconds);
            request_=request.id;
        }
        while(!offers_.empty()&&now-offers_.front().created>=125000)offers_.pop_front();
        for(auto& item:offers_)if(item.live&&now-item.created>=90000){item.live=false;item.delivery={};}

        bool attempted=false,online=false;
        for(unsigned i=0;i<2&&!result.remote;++i){
            if(now<retry_[i])continue;
            attempted=true;
            if(state.phase==Phase::Lookup&&!Deliver(transport,requestPost_,i,now))continue;
            std::string body;
            if(!transport.Get(i,cipher_.topic,body)){retry_[i]=now+15000;continue;}
            online=true;
            std::string_view lines=body;
            for(unsigned count=0;count<64&&!lines.empty()&&!result.remote;++count){
                const auto end=lines.find('\n');
                auto line=lines.substr(0,end);
                if(line.ends_with('\r'))line.remove_suffix(1);
                if(auto message=cipher_.Open(line,seconds))Handle(*message,state,local,now,seconds,result);
                if(end==lines.npos)break;
                lines.remove_prefix(end+1);
            }
        }
        if(online)failedRounds_=0;
        else if(attempted)++failedRounds_;
        if(state.phase==Phase::Ready){
            for(auto& item:offers_)if(item.live)
                for(unsigned i=0;i<2;++i)Deliver(transport,item.delivery,i,now);
            result.unavailable=failedRounds_>=2;
            result.ready=online;
        }
        return result;
    }
};
}
