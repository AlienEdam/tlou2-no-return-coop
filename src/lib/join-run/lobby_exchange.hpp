#pragma once
#include "lobby.hpp"
#include <deque>
#include <vector>

namespace native_join::lobby {
inline constexpr std::uint64_t WorkerIntervalMs=150;
struct Result {
    bool ready{},unavailable{};
    std::optional<direct::Code> remote;
    bool atCapacity{};
};

// The servers allow sixty requests per internet address, then one more every five
// seconds. Count our own, so that a long wait still leaves room for a join. This
// outlives an invite: pressing HOST again does not refill anything.
class Allowance {
    static constexpr std::uint64_t Each=5000,Full=60*Each;
    std::uint64_t left_[2]{Full,Full},at_[2]{};
    void Refill(unsigned i,std::uint64_t now){
        if(now<=at_[i])return;
        left_[i]=(std::min)(Full,left_[i]+(now-at_[i]));at_[i]=now;
    }
public:
    std::uint64_t Left(unsigned i,std::uint64_t now){Refill(i,now);return left_[i]/Each;}
    void Spend(unsigned i,std::uint64_t now){Refill(i,now);left_[i]-=(std::min)(left_[i],Each);}
    void Empty(unsigned i,std::uint64_t now){Refill(i,now);left_[i]=0;} // The server refused one.
};

// Keep the original authenticated bytes until each provider has returned them.
// A successful HTTP status alone does not prove that a poll can see a post.
class Exchange {
    struct Delivery {
        std::string wire;
        bool confirmed[2]{},posted[2]{};
        std::uint64_t retry[2]{};
    };
    static constexpr std::size_t FeedLimit=64;
    struct Offer {
        Nonce request{},id{};
        bool provider[2]{};
        std::uint64_t expires{};
        Delivery delivery{};
        // A due requesting route never waits for a spare. If a spare
        // cannot fit before a requested retry, keep polling up to that retry.
        std::uint64_t Limit(unsigned i,std::uint64_t now) const {
            const auto other=delivery.retry[1-i];
            if(!other||(provider[i]&&delivery.retry[i]&&delivery.retry[i]<=now))return expires;
            return (std::min)(expires,other);
        }
        std::uint64_t Retry(std::uint64_t now,std::uint64_t budget) const {
            auto at=expires;
            for(unsigned i:{0u,1u}){
                const auto due=delivery.retry[i];
                if(due&&due<at&&(due>now||now+budget<=Limit(i,now)))at=due;
            }
            return at;
        }
    };
    struct Seen {Nonce instance;std::uint64_t attempt;};
    struct Admission {direct::Code code;std::uint64_t until,attempt;unsigned provider;};
    Cipher cipher_;
    const std::uint64_t budget_,retryMs_;
    Nonce request_{},answerTo_{};
    Delivery requestPost_,replyPost_,beacon_;
    std::optional<Offer> offer_;
    std::vector<Seen> seen_; // High water marks live as long as the invite, including across rejoin.
    std::deque<Admission> admissions_; // Already authenticated, waiting only for local UDP capacity.
    std::uint64_t nextPost_{},nextPoll_{},retry_[2]{};
    bool atCapacity_{};
    unsigned failedRounds_{},failedWrites_{};
    std::uint64_t pairEpoch_{};
    bool answered_{};
    unsigned replyProvider_{};
    trace::Context context_{};
    std::uint64_t guestAttempt_{};
    // A waiting menu HOST asks both servers at full speed while there is plenty left,
    // about the first minute. Then it asks them in turn. Most guests reach both.
    Allowance own_;
    Allowance* allowance_;
    unsigned turn_{},failsInRow_[2]{};
    std::uint64_t asked_[2]{};
    static constexpr std::uint64_t Plenty=30,Spare=20,Least=5,SameServerMs=2900,SavingMs=5500,AnswerMs=15000,RefusedMs=10000;
    template<class Transport> bool Refused(Transport& transport,unsigned i,std::uint64_t now){
        if constexpr(requires{transport.Limited(i);})if(transport.Limited(i)){
            allowance_->Empty(i,now);Note(now,"http","rate_limited",i);return true;
        }
        return false;
    }
    // A guest has been answered and its reply is on the way: do not make it wait.
    bool Expecting(std::uint64_t now)const{
        return offer_&&!offer_->delivery.wire.empty()&&now+90000<offer_->expires+AnswerMs;
    }
    // A guest is waiting for our offer, or its reply is due, on the server that works.
    // Trying the failing one again now would only delay it.
    bool Hold(unsigned i,std::uint64_t now)const{
        if(!failsInRow_[i]||!offer_||now>=offer_->expires)return false;
        const auto& d=offer_->delivery;
        return d.wire.empty()||(Expecting(now)&&!d.posted[i]&&!d.confirmed[i]);
    }
    bool Due(unsigned i,std::uint64_t now){
        const auto left=allowance_->Left(i,now);
        if(left>Plenty||(Expecting(now)&&left>=Least))return true;
        return !asked_[i]||now>=asked_[i]+(left>Spare?SameServerMs:left>=Least?SavingMs:RefusedMs);
    }
    void Note(std::uint64_t now,const char* step,const char* why,unsigned i)const{
        trace::Record(context_,now,step,why,i+1,guestAttempt_);
    }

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
    // Menu guests can use a shorter final request. Other callers reserve
    // a full operation, including the host's polling and retry slots.
    template<class Transport,class Clock>
    bool Deliver(Transport& transport,Delivery& d,unsigned i,const Clock& clock,std::uint64_t until,
                 std::string* feed=nullptr,bool menuGuest=false,std::uint64_t feedBy=0) {
        if(d.confirmed[i])return true;
        const auto now=clock();
        if(now<d.retry[i]||now>=until||(!menuGuest&&now+budget_>until))return false;
        d.retry[i]=0;
        const auto step=&d==&requestPost_?"lookup_sent":&d==&replyPost_?"reply_sent":
            offer_ && &d==&offer_->delivery?"offer_sent":"publication_sent";
        bool refused=false;
        if(!d.posted[i]){
            const auto end=(std::min)(now+budget_,until);
            allowance_->Spend(i,now);
            if constexpr(requires{transport.PostUntil(i,cipher_.topic,d.wire,end);})
                d.posted[i]=transport.PostUntil(i,cipher_.topic,d.wire,end);
            else d.posted[i]=transport.Post(i,cipher_.topic,d.wire);
            Note(clock(),step,d.posted[i]?"ok":clock()>=end?"timeout":"post_failed",i);
            if(!d.posted[i])refused=Refused(transport,i,clock());
        }
        if(d.posted[i]){
            const auto at=clock();
            // A late successful reply POST can still reach HOST. Do not
            // turn lack of time to confirm it into a service outage.
            if(at>=until||(at+budget_>until&&(!menuGuest||!feed)))return false;
            // A lookup confirmation also reads the offer feed. Admit it
            // before the lookup cutoff, then allow the normal read timeout.
            const auto end=(std::min)(at+budget_,feedBy?feedBy:until);
            std::string cached;
            auto& body=feed?*feed:cached;
            bool read;
            allowance_->Spend(i,at);
            if constexpr(requires{transport.GetUntil(i,cipher_.topic,body,end);})
                read=transport.GetUntil(i,cipher_.topic,body,end);
            else read=transport.Get(i,cipher_.topic,body);
            if(!read&&menuGuest)body.clear(); // Never parse a partial offer feed.
            if(read&&Contains(body,d.wire)){
                Note(clock(),step,"confirmed",i);
                d.confirmed[i]=true;
                return true;
            }
            Note(clock(),step,read?"missing_on_readback":clock()>=end?"timeout":"readback_failed",i);
            if(!read)refused=Refused(transport,i,clock());
        }
        // A provider can accept a beacon before its feed catches up. Keep the
        // same authenticated bytes and retry just the read after a good POST.
        if(&d==&beacon_){d.retry[i]=clock()+1000;return false;}
        d.posted[i]=false;
        // One more request is allowed five seconds after a refusal, never sooner.
        d.retry[i]=clock()+(refused?(std::max)(retryMs_,std::uint64_t{5000}):retryMs_);
        return false;
    }
    // Keep the most recent complete lines of each bounded response, in feed order.
    static std::string_view Recent(std::string_view body){
        if(body.ends_with('\n'))body.remove_suffix(1);
        auto end=body.size();
        for(std::size_t n=0;n<FeedLimit;++n){
            if(!end)return body;
            const auto split=body.rfind('\n',end-1);
            if(split==body.npos)return body;
            end=split;
        }
        return body.substr(end+1);
    }
    // Each launch orders its own attempts. Across launches the worker's
    // serial receipt order breaks ties, even within one clock tick. A lower
    // or equal attempt can never take the offer back from another launch.
    void ObserveRequest(const Message& message,unsigned provider,std::uint64_t now){
        const auto& id=message.id;
        if(offer_&&offer_->request==id){offer_->provider[provider]=true;return;}
        // A legacy guest has only a random request ID, with no relative order.
        const auto& instance=message.attempt?message.instance:id;
        const auto seen=std::find_if(seen_.begin(),seen_.end(),[&](const Seen& item){
            return item.instance==instance;
        });
        if(seen!=seen_.end()){
            if(message.attempt<=seen->attempt)return;
            seen->attempt=message.attempt;
        }else{
            if(seen_.size()>=512){if(!atCapacity_)Note(now,"lookup_received","launch_limit",provider);atCapacity_=true;return;} // Never evict a launch and admit an older attempt.
            seen_.push_back({instance,message.attempt});
        }
        if(offer_)Note(now,"reply","superseded",provider);
        guestAttempt_=message.attempt;
        Note(now,"lookup_received","ok",provider);
        Note(now,"request_decrypted","ok",provider);
        auto& current=offer_.emplace();
        current.request=id;
        current.provider[provider]=true;
        current.expires=now+90000;
    }
    template<class Transport,class Clock>
    void SendOffer(Transport& transport,const Clock& clock,std::uint64_t deadline,bool menu,std::uint64_t began,std::uint64_t seconds) {
        if(!offer_||offer_->delivery.wire.empty())return;
        auto& d=offer_->delivery;
        const auto until=(std::min)(deadline,offer_->expires);
        const unsigned first=offer_->provider[0]?0u:1u;
        bool failed=false;
        std::string feeds[2];
        for(unsigned i:{first,1u-first}){
            const auto now=clock();
            if(d.confirmed[i]||now<d.retry[i]||(!offer_->provider[i]&&!d.retry[i]&&now<retry_[i]))continue;
            const auto limit=(std::min)(until,offer_->Limit(i,now));
            if(!Deliver(transport,d,i,clock,limit,menu?&feeds[i]:nullptr)&&d.retry[i]>now)failed=true;
        }
        if(d.confirmed[0]||d.confirmed[1])failedWrites_=0;
        else if(failed)++failedWrites_;
        // The feed that confirmed this offer can already hold the request of a guest who
        // cancelled and pressed JOIN again. Answer that one instead of this. Ends d.
        const auto old=offer_->request;
        for(unsigned i:{0u,1u}){
            auto lines=Recent(feeds[i]);
            while(!lines.empty()){
                const auto end=lines.find('\n');
                auto line=lines.substr(0,end);
                if(line.ends_with('\r'))line.remove_suffix(1);
                const auto at=clock();
                if(auto message=cipher_.Open(line,seconds+(at-began)/1000);message&&message->kind==Kind::Request)
                    ObserveRequest(*message,i,at);
                if(end==lines.npos)break;
                lines.remove_prefix(end+1);
            }
        }
        if(offer_->request!=old)nextPoll_=clock();
    }
    void Handle(unsigned provider,const Message& message,const State& state,const std::string& local,
                std::uint64_t now,Result& result) {
        if(message.kind==Kind::Request&&state.phase==Phase::Ready&&!local.empty()){
            ObserveRequest(message,provider,now);
            return;
        }
        const bool guest=state.phase==Phase::Lookup;
        if(guest){
            if(message.kind!=Kind::Offer||message.answerTo!=request_||answered_)return;
        }else if(state.phase!=Phase::Ready||message.kind!=Kind::Reply)return;
        if(!guest&&(!offer_||offer_->delivery.wire.empty()||now>=offer_->expires||offer_->id!=message.answerTo))return;
        Note(now,guest?"offer_fetched":"reply_fetched","ok",provider);
        Note(now,guest?"offer_decrypted":"reply_decrypted","ok",provider);
        const auto code=direct::Code::Read(std::wstring(message.payload.begin(),message.payload.end()));
        if(!code||code->reply==guest){Note(now,"address","invalid_payload",provider);return;}
        if(guest){
            answerTo_=message.id;answered_=true;
            if(state.menuTag)replyProvider_=provider;
        }else{
            const auto invite=direct::Code::Read(std::wstring(local.begin(),local.end()));
            if(!invite||!direct::Equal(direct::ReplyTag(invite->value,code->endpoint),code->value)){Note(now,"address","reply_mismatch",provider);return;}
            if(admissions_.size()>=64){Note(now,"address","queue_full",provider);return;}
            admissions_.push_back({*code,offer_->expires,guestAttempt_,provider});
            offer_.reset();
        }
        result.remote=code;
    }
public:
    // Leave room in the menu race (RaceMs) for the second provider, a
    // readback and UDP authentication. INVITE retains its longer budgets.
    explicit Exchange(Code code,unsigned menuTag=0,Allowance* allowance=nullptr):cipher_(code,menuTag),
        budget_(menuTag?1500:RequestMs),retryMs_(menuTag?2000:15000),allowance_(allowance?allowance:&own_){}
    Exchange(const Exchange&)=delete;
    Exchange& operator=(const Exchange&)=delete;
    // The worker owns these records. A transient menu reset pauses the worker
    // without changing the invite or the pair epoch. Keep replay tombstones.
    void Sync(const State& state,bool paired,std::uint64_t now){
        if(paired||pairEpoch_!=state.pairEpoch||now>=state.deadline){
            offer_.reset();admissions_.clear();failedWrites_=0;
        }
        if(offer_&&now>=offer_->expires){
            trace::Record(context_,now,"reply","timeout",0,guestAttempt_);offer_.reset();
        }
        pairEpoch_=state.pairEpoch;
    }
    void AcceptPending(direct::Path& path,std::uint64_t now){
        std::erase_if(admissions_,[&](const Admission& item){
            const bool expired=now>=item.until;
            if(!expired&&!path.Answer(item.code,now))return false;
            if(!expired)if(auto* route=path.Find(item.code.endpoint)){
                route->shortReply=true;route->shortAttempt=item.attempt;route->punchLogged=false;
            }
            trace::Record(context_,now,expired?"address":"address_accepted",expired?"route_timeout":"ok",
                          item.provider+1,item.attempt);
            return true;
        });
    }
    template<class Transport>
    Result Step(Transport& transport,const State& state,const std::string& local,std::uint64_t now,std::uint64_t seconds) {
        Result result;
        context_=state.Trace();
        const auto clock=[&]() -> std::uint64_t {
            if constexpr(requires{transport.Now();})return transport.Now();
            else return now;
        };
        if(now>=state.deadline||state.phase==Phase::Off||state.phase==Phase::Fallback)return result;
        Sync(state,false,now);
        // Keep the original UDP deadline. Finish menu HTTP early enough to
        // apply a failure to the live attempt before the menu times out.
        const auto replyBy=state.menuTag&&state.deadline>WorkerIntervalMs?
            state.deadline-WorkerIntervalMs:state.deadline;
        if(state.phase==Phase::Joining){
            if(local.empty()||!answered_)return result;
            if(replyPost_.wire.empty())replyPost_.wire=cipher_.Seal(New(Kind::Reply,answerTo_,local),seconds);
            for(unsigned i:{replyProvider_,1u-replyProvider_})
                Deliver(transport,replyPost_,i,clock,replyBy,nullptr,state.menuTag!=0);
            if(state.menuTag){
                result.ready=replyPost_.confirmed[0]||replyPost_.confirmed[1];
                const bool failed=replyPost_.retry[0]||replyPost_.retry[1];
                const bool exhausted=(replyPost_.retry[0]&&replyPost_.retry[1])||clock()>=replyBy;
                result.unavailable=failed&&exhausted&&!replyPost_.posted[0]&&!replyPost_.posted[1];
            }
            return result;
        }
        // Do not wait for the next feed poll, or start another poll ahead of a retry.
        const unsigned failures=state.menuTag?3u:2u; // One bad moment is not an outage.
        if(offer_&&offer_->Retry(now,budget_)<=now){
            SendOffer(transport,clock,state.deadline,state.menuTag!=0,now,seconds);
            result.unavailable=failedRounds_>=failures||failedWrites_>=failures;
            result.ready=!result.unavailable&&failedRounds_==0;
            return result;
        }
        if(state.phase==Phase::Publishing&&now>=state.publishBy){result.unavailable=true;return result;}
        if(now<nextPoll_)return result;
        nextPoll_=now+(state.menuTag?(state.phase==Phase::Lookup?750:1500):state.phase==Phase::Lookup?1500:5500);
        const bool waiting=state.menuTag&&state.phase==Phase::Ready;
        // Repeated joins share one allowance. The first ones keep their full speed.
        if(state.menuTag&&state.phase==Phase::Lookup&&(std::min)(allowance_->Left(0,now),allowance_->Left(1,now))<Spare)
            nextPoll_=now+1500;
        if(state.phase==Phase::Publishing){
            if(beacon_.wire.empty())beacon_.wire=cipher_.Seal(New(Kind::Ready),seconds);
            for(unsigned i=0;i<2&&clock()<state.publishBy;++i){
                std::string body;
                if(Deliver(transport,beacon_,i,clock,state.publishBy,&body))result.ready=true;
                // A valid request can arrive before the beacon becomes visible.
                // Keep it for the Ready pass even if the provider evicts it.
                auto lines=Recent(body);
                while(!lines.empty()&&clock()<state.publishBy){
                    const auto end=lines.find('\n');
                    auto line=lines.substr(0,end);
                    if(line.ends_with('\r'))line.remove_suffix(1);
                    const auto at=clock();
                    if(auto msg=cipher_.Open(line,seconds+(at-now)/1000);msg&&msg->kind==Kind::Request){
                        ObserveRequest(*msg,i,at);
                        if(offer_)result.ready=true;
                    }
                    if(end==lines.npos)break;
                    lines.remove_prefix(end+1);
                }
            }
            if(clock()>=state.publishBy){result.ready=false;result.unavailable=true;}
            nextPoll_=result.ready?now+1000:(std::min)(clock()+1000,state.publishBy);
            return result;
        }
        if(state.phase==Phase::Lookup&&requestPost_.wire.empty()){
            const auto request=GuestRequest();
            requestPost_.wire=cipher_.Seal(request,seconds);
            request_=request.id;guestAttempt_=request.attempt;
        }
        // Stop starting lookups early. An admitted feed read can still
        // finish and wake the reply worker immediately, without a sleep.
        const bool menuLookup=state.menuTag&&state.phase==Phase::Lookup;
        const auto reserve=budget_+WorkerIntervalMs;
        const auto pollBy=menuLookup?(replyBy>reserve?replyBy-reserve:0):state.deadline;
        bool attempted=false,online=false;
        const bool both=waiting&&(Expecting(now)||(std::min)(allowance_->Left(0,now),allowance_->Left(1,now))>Plenty);
        // A server that fails is looked at again after the one that works, so it never delays a guest.
        const unsigned first=!waiting?0:failsInRow_[0]!=failsInRow_[1]?unsigned(failsInRow_[0]>failsInRow_[1]):turn_;
        for(unsigned n=0;n<2&&!result.remote;++n){
            const unsigned i=first^n;
            if(clock()<retry_[i])continue;
            if(waiting&&((online&&((!both&&!failsInRow_[i])||Hold(i,clock())))||!Due(i,clock())))continue;
            if(clock()+budget_>state.deadline)break;
            const auto until=offer_?(std::min)(pollBy,offer_->Retry(clock(),budget_)):pollBy;
            const auto begin=clock();
            if(begin>=until)break;
            const auto readBy=menuLookup?replyBy:until;
            bool confirmed=true;
            std::string body;
            if(state.phase==Phase::Lookup&&!requestPost_.confirmed[i]){
                if(state.menuTag&&clock()>=requestPost_.retry[i])attempted=true;
                if(!Deliver(transport,requestPost_,i,clock,until,&body,menuLookup,readBy)){
                    // A busy feed may already have evicted our request but
                    // still contain the authenticated offer answering it.
                    if(!menuLookup||body.empty())continue;
                    confirmed=false;
                }
            }else{
                bool read=false;
                allowance_->Spend(i,begin);asked_[i]=begin;
                if constexpr(requires{transport.GetUntil(i,cipher_.topic,body,until);})
                    read=transport.GetUntil(i,cipher_.topic,body,state.menuTag?(std::min)(readBy,begin+budget_):until);
                else if(begin+budget_<=readBy)read=transport.Get(i,cipher_.topic,body);
                else break;
                if(!read){
                    if(clock()>=until){
                        Note(clock(),"poll",until==pollBy?"timeout":"yield_to_retry",i);
                        if(menuLookup)attempted=true;
                        break;
                    }
                    Note(clock(),"poll","read_failed",i);
                    const bool refused=Refused(transport,i,clock());
                    ++failsInRow_[i];
                    attempted=true;
                    retry_[i]=clock()+(!state.menuTag?retryMs_:refused?waiting?RefusedMs:5000:retryMs_);
                    continue;
                }
            }
            attempted=true;
            auto lines=Recent(body);
            bool rejected=false;
            if(state.phase==Phase::Lookup)Note(clock(),"lookup_reply",body.empty()?"empty":"ok",i);
            for(std::size_t count=0;count<FeedLimit&&!lines.empty()&&!result.remote;++count){
                const auto end=lines.find('\n');
                auto line=lines.substr(0,end);
                if(line.ends_with('\r'))line.remove_suffix(1);
                const auto at=clock();
                if(at>=state.deadline)break;
                const auto wall=seconds+(at-now)/1000;
                if(auto message=cipher_.Open(line,wall))Handle(i,*message,state,local,at,result);
                else if(!line.empty()&&!rejected){
                    Note(at,"decrypt","invalid_or_expired_envelope",i);rejected=true;
                }
                if(end==lines.npos)break;
                lines.remove_prefix(end+1);
            }
            if(confirmed||result.remote)online=true;
            failsInRow_[i]=0;
            if(waiting)turn_=1-i;
        }
        if(online)failedRounds_=0;
        else if(attempted)++failedRounds_;
        if(state.menuTag&&state.phase==Phase::Lookup){
            result.ready=online;
            result.unavailable=failedRounds_!=0;
        }
        if(state.phase==Phase::Ready){
            if(result.remote)nextPoll_=clock(); // Never put retries ahead of a validated reply.
            else if(const auto at=clock();at<state.deadline){
                if(offer_&&offer_->delivery.wire.empty()&&at<offer_->expires){
                    if(at<nextPost_)nextPoll_=(std::min)(nextPoll_,nextPost_);
                    else if(!local.empty()){
                        const auto response=New(Kind::Offer,offer_->request,local);
                        offer_->id=response.id;
                        offer_->delivery.wire=cipher_.Seal(response,seconds+(at-now)/1000);
                        nextPost_=at+2000;
                        nextPoll_=at+1000;
                    }
                }
                SendOffer(transport,clock,state.deadline,state.menuTag!=0,now,seconds);
            }
            result.unavailable=failedRounds_>=failures||failedWrites_>=failures;
            result.ready=online&&!result.unavailable;
            result.atCapacity=atCapacity_;
        }
        return result;
    }
};
}
