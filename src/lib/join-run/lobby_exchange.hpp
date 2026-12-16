#pragma once
#include "lobby.hpp"
#include <deque>

namespace native_join::lobby {
struct Result {
    bool ready{},unavailable{};
    std::optional<direct::Code> remote;
};

// The host only releases its offer in response to a fresh guest request.
// Each answer names its challenge, so cached offers cannot start a later join.
class Exchange {
    Cipher cipher_;
    Nonce request_{},offer_{};
    std::deque<std::pair<Nonce,std::uint64_t>> seen_;
    std::uint64_t nextPost_{},nextPoll_{},retry_[2]{};
    bool published_{},requested_{},answered_{};
    unsigned failures_{};
    static Message New(Kind kind,Nonce answerTo={},std::string payload={}) {
        Message m{kind,{},answerTo,std::move(payload)};
        Random(m.id.data(),m.id.size());
        return m;
    }
    template<class Transport>
    bool Post(Transport& transport,const Message& message,std::uint64_t now,std::uint64_t seconds) {
        const auto body=cipher_.Seal(message,seconds);
        bool delivered=false;
        for(unsigned i=0;i<2;++i){
            if(now<retry_[i])continue;
            if(transport.Post(i,cipher_.topic,body))delivered=true;
            else retry_[i]=now+15000;
        }
        return delivered;
    }
    template<class Transport>
    void Handle(Transport& transport,const Message& message,const State& state,const std::string& local,
                std::uint64_t now,std::uint64_t seconds,Result& result) {
        if(message.kind==Kind::Request&&state.phase==Phase::Ready&&!local.empty()){
            if(now<nextPost_)return;
            while(!seen_.empty()&&now>=seen_.front().second)seen_.pop_front();
            if(seen_.size()>=64)return;
            for(const auto& old:seen_)if(old.first==message.id)return;
            nextPost_=now+2000;
            const auto response=New(Kind::Offer,message.id,local);
            if(Post(transport,response,now,seconds)){
                seen_.emplace_back(message.id,now+125000);
                offer_=response.id;
                nextPoll_=now+1000;
            }
            return;
        }
        const bool guest=state.phase==Phase::Lookup;
        if(guest){
            if(message.kind!=Kind::Offer||message.answerTo!=request_||!requested_||answered_)return;
        }else if(state.phase!=Phase::Ready||message.kind!=Kind::Reply||offer_==Nonce{}||message.answerTo!=offer_)return;
        const auto code=direct::Code::Read(std::wstring(message.payload.begin(),message.payload.end()));
        if(!code||code->reply==guest)return;
        if(guest){offer_=message.id;answered_=true;}
        else {
            const auto invite=direct::Code::Read(std::wstring(local.begin(),local.end()));
            if(!invite||!direct::Equal(direct::ReplyTag(invite->value,code->endpoint),code->value))return;
            offer_={};
        }
        result.remote=code;
    }
public:
    explicit Exchange(Code code):cipher_(code){}
    void Suspend(){offer_={};}
    template<class Transport>
    Result Step(Transport& transport,const State& state,const std::string& local,std::uint64_t now,std::uint64_t seconds) {
        Result result;
        if(now>=state.deadline||state.phase==Phase::Off||state.phase==Phase::Fallback)return result;
        if(state.phase==Phase::Joining){
            if(!local.empty()&&!published_&&now>=nextPost_){
                nextPost_=now+5000;
                published_=Post(transport,New(Kind::Reply,offer_,local),now,seconds);
            }
            return result;
        }
        if(now<nextPoll_)return result;
        nextPoll_=now+(state.phase==Phase::Lookup?1500:5500);
        if(state.phase==Phase::Publishing){
            // Check anonymous reads and writes before showing a short code.
            const auto beacon=cipher_.Seal(New(Kind::Ready),seconds);
            for(unsigned i=0;i<2;++i){
                std::string cached;
                if(transport.Post(i,cipher_.topic,beacon)&&transport.Get(i,cipher_.topic,cached)&&
                   cached.find(beacon)!=std::string::npos)result.ready=true;
                else retry_[i]=now+15000;
            }
            result.unavailable=!result.ready;
            nextPoll_=now+1000;
            return result;
        }
        if(state.phase==Phase::Lookup&&!requested_){
            const auto request=New(Kind::Request);
            requested_=Post(transport,request,now,seconds);
            request_=request.id;
            if(!requested_){result.unavailable=true;return result;}
        }
        bool online=false;
        for(unsigned i=0;i<2&&!result.remote;++i){
            if(now<retry_[i])continue;
            std::string body;
            if(!transport.Get(i,cipher_.topic,body)){retry_[i]=now+15000;continue;}
            online=true;
            std::string_view lines=body;
            for(unsigned count=0;count<64&&!lines.empty()&&!result.remote;++count){
                const auto end=lines.find('\n');
                auto line=lines.substr(0,end);
                if(line.ends_with('\r'))line.remove_suffix(1);
                if(auto message=cipher_.Open(line,seconds))
                    Handle(transport,*message,state,local,now,seconds,result);
                if(end==lines.npos)break;
                lines.remove_prefix(end+1);
            }
        }
        if(online)failures_=0;
        else if(++failures_>=3)result.unavailable=true;
        return result;
    }
};
}
