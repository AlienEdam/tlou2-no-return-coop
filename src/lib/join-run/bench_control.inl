// Signed companion to exactly one accepted hub heartbeat. A reordered page
// waits for its own heartbeat and can never extend an older visit's lifetime.
class BenchControl {
    using Id=std::uint64_t;
    using State=standalone::bench::State;
    using Table=standalone::bench::Table;
    using Desk=standalone::bench::Desk;
    static constexpr unsigned Size=64,Extended=Size+16;
    static constexpr Id Lifetime=standalone::bench::Lifetime;
    struct Page {Id sequence{},arrived{},remaining{};State state{};Table table{};};
    Page pending_{},current_{};
    PresenceScope scope_{};
    Id anchor_{},sent_{},acceptedAt_{},until_{},seen_{};
    unsigned stops_{};
    static bool HubReady(const Presence& p){
        return p.scene==Scene::Hub&&IdentifyHub(p.place.node,p.place.sub)!=Hub::Unknown&&
               p.bodyReady&&p.look&&p.boardKnown&&p.rules&&ValidBody(p.body);
    }
    static auto Mac(const join_flow::Bytes32& key,join_flow::Span data){
        return join_flow::Sha(key,{join_flow::Text("no-return-bench-display-v1"),data});
    }
    void Publish(Presence& p,Id now){
        p.bench={};p.table={};
        if(current_.sequence&&now<until_&&current_.state.Valid(p.body))
            p.bench={current_.state,until_};
        if(current_.sequence&&now<until_&&current_.table.visit){
            p.table=current_.table;p.table.until=until_;
        }
    }
    bool Commit(Page page,Presence& p,Id now){
        if(!scope_.look||page.sequence!=anchor_||page.sequence<=current_.sequence||
           now<page.arrived||now<acceptedAt_||!page.state.Valid(p.body))return false;
        const auto first=(std::min)(page.arrived,acceptedAt_);
        if(now-first>=page.remaining||first>UINT64_MAX-page.remaining)return false;
        until_=first+page.remaining;
        current_=page;Publish(p,now);standalone::bench::Count(standalone::bench::counts.received);return true;
    }
public:
    void Anchor(Presence& p,Id seq,Id now,bool state){
        const auto scope=state&&HubReady(p)?p.Context():PresenceScope{};
        if(!scope.look||scope!=scope_){current_={};until_=0;}
        scope_=scope;anchor_=seq;acceptedAt_=now;
        if(pending_.sequence<=seq){
            if(pending_.sequence==seq)Commit(pending_,p,now);
            pending_={};
        }
        Publish(p,now);
    }
    join_flow::Datagram Encode(const Presence& p,Id seq,Id now,bool client,const join_flow::Bytes32& key){
        if(!seq||seq<=sent_||!HubReady(p))return {};
        State value{};
        if(p.bench.at&&p.benchScope==p.Context()&&now>=p.bench.at&&now-p.bench.at<Lifetime&&p.bench.state.Valid(p.body))value=p.bench.state;
        const auto sync=p.table.Current(now)&&p.tableScope==p.Context()?p.table:Table{};
        if(value.weapon)stops_=3;
        else if(stops_)--stops_;
        else if(!sync.visit)return {};
        sent_=seq;
        const unsigned size=sync.visit?Extended:Size;
        join_flow::Datagram b(size+32);
        if(sync.visit){
            b[5]=static_cast<std::uint8_t>(sync.phase);
            Put(b.data()+Size,sync.visit,8);Put(b.data()+Size+8,sync.echo,8);
        }
        std::memcpy(b.data(),"NWB1",4);b[4]=client;
        Put(b.data()+6,value.weapon?now-p.bench.at:0,2);
        Put(b.data()+8,seq,8);Put(b.data()+16,value.weapon,8);Put(b.data()+24,value.upgrades,8);
        std::memcpy(b.data()+32,value.pose.v.data(),32);
        const auto tag=Mac(key,join_flow::Span(b.data(),size));std::copy(tag.begin(),tag.end(),b.begin()+size);
        standalone::bench::Count(standalone::bench::counts.sent);return b;
    }
    bool Receive(join_flow::Span b,Id now,bool client,const join_flow::Bytes32& key,Presence& p){
        if((b.size()!=Size+32&&b.size()!=Extended+32)||std::memcmp(b.data(),"NWB1",4)||b[4]!=unsigned(!client))return false;
        const auto size=b.size()-32;
        if((size==Size)!=(b[5]==0)||b[5]>static_cast<unsigned>(Desk::Failed))return false;
        join_flow::Bytes32 tag{};std::copy_n(b.data()+size,32,tag.begin());
        if(!join_flow::Same(tag,Mac(key,b.first(size))))return false;
        const auto age=Get(b.data()+6,2),seq=Get(b.data()+8,8);
        if(!seq||seq<anchor_||seq-anchor_>32||seq<=seen_||age>=Lifetime||now>UINT64_MAX-Lifetime)return false;
        // Consume the signed sequence on first arrival, even if its heartbeat
        // later misses the deadline. A duplicate must never reset the clock.
        Table table{};
        if(size==Extended){
            table={Get(b.data()+Size,8),Get(b.data()+Size+8,8),0,static_cast<Desk>(b[5])};
            if(!table.visit||(table.Present()&&!table.echo))return false;
        }
        seen_=seq;
        Page page{seq,now,Lifetime-age,{Get(b.data()+16,8),Get(b.data()+24,8)}};
        page.table=table;std::memcpy(page.state.pose.v.data(),b.data()+32,32);
        if(seq==anchor_)return Commit(page,p,now);
        pending_=page;return true;
    }
};
