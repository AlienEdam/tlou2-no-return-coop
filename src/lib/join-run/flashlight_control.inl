// Companion to a signed NR14 presence. An older peer can ignore this entire datagram.
class FlashlightControl {
    using Id=std::uint64_t;
    using Light=standalone::partner_flashlight::State;
    static constexpr Id Lifetime=1500,Refresh=400;
    static constexpr unsigned Payload=24,OriginPayload=30;
    struct Scope {
        Scene scene{};Place place{};Id look{},life{},rules{};std::uint32_t character{};
        join_flow::Bytes32 board{};
        bool operator==(const Scope&)const=default;
    };
    static Scope Identity(const Presence& p){
        if(!p.bodyReady||!ValidBody(p.body)||!p.boardKnown||!p.look||!p.rules||
           !SamePlace(p.scene,p.place,p.scene,p.place))return {};
        return {p.scene,p.place,p.look,p.fxIncarnation,p.rules,p.character,p.board};
    }
    // Signed millimetres in this physical player's root space. The unit direction stays in world axes.
    using Offset=std::array<std::int16_t,3>;
    static bool OffsetValid(const Offset& offset){
        std::int64_t square{};for(auto v:offset)square+=std::int64_t(v)*v;
        return square<=4000LL*4000;
    }
    struct Page {Light light{};Id sequence{},at{},remaining{};bool origin{};Offset offset{};};
    Scope sender_{},observer_{};
    Id sent_{},sentAt_{},sendSequence_{},received_{},anchor_{},until_{},committed_{};
    Light previous_{},value_{};
    bool hasOrigin_{};Offset offset_{};
    Page pending_{};
    void Commit(const Page& page,Id now){
        const bool upgrade=page.sequence==committed_&&page.origin&&!hasOrigin_&&value_==page.light&&now<until_;
        if(page.sequence!=received_||page.sequence<committed_||(page.sequence==committed_&&!upgrade)||!observer_.look||now<page.at||now<anchor_)return;
        const auto first=(std::min)(anchor_,page.at);
        if(now-first>=page.remaining||first>UINT64_MAX-page.remaining)return;
        value_=page.light;committed_=page.sequence;hasOrigin_=page.origin;offset_=page.offset;
        until_=upgrade?(std::min)(until_,first+page.remaining):first+page.remaining;
        if(!upgrade)++standalone::partner_flashlight::signedLightStates;
        if(page.origin)++standalone::partner_flashlight::signedLightOrigins;
    }
    void Publish(Presence& p,Id now) const {
        if(now>=anchor_&&now<until_){
            p.flashlight=value_;p.flashlightUntil=until_;
            if(hasOrigin_&&p.bodyReady&&ValidBody(p.body)){
                p.flashlight.source=standalone::partner_flashlight::PlacedOrigin(p.body,{true,{offset_[0]*.001f,offset_[1]*.001f,offset_[2]*.001f}});
            }
        }
        else{p.flashlight={};p.flashlightUntil=0;}
    }
public:
    void SentState(const Presence& p,Id seq,bool state){
        const auto scope=state?Identity(p):Scope{};
        if(scope!=sender_){previous_={};sentAt_=0;}
        sender_=scope;sendSequence_=seq;
    }
    join_flow::Datagram Encode(const Presence& p,Id now,bool client,const join_flow::Bytes32& key){
        if(!sender_.look||!sendSequence_||sendSequence_==sent_||Identity(p)!=sender_||
           !p.flashlight.Sane()||!p.flashlightAt||now<p.flashlightAt||now-p.flashlightAt>=Lifetime)return {};
        // Absolute on/off gets the next heartbeat; a lit, moving beam can refresh its aim at 10 Hz.
        if(previous_.known&&previous_.on==p.flashlight.on&&now>=sentAt_&&
           now-sentAt_<(previous_==p.flashlight?Refresh:100))return {};
        join_flow::Datagram data(Payload+32,0);auto* b=data.data();
        std::memcpy(b,"NRL1",4);b[4]=1;b[5]=client;b[6]=p.flashlight.on;
        Put(b+8,sendSequence_,8);Put(b+16,now-p.flashlightAt,2);
        for(unsigned i=0;i<3;++i)Put(b+18+i*2,std::bit_cast<std::uint16_t>(p.flashlight.aim[i]),2);
        const auto tag=join_flow::Sha(key,{join_flow::Text("standalone-owner-flashlight-r261"),{b,Payload}});
        std::copy(tag.begin(),tag.end(),data.begin()+Payload);
        previous_=p.flashlight;sent_=sendSequence_;sentAt_=now;return data;
    }
    join_flow::Datagram EncodeOrigin(const Presence& p,Id now,bool client,const join_flow::Bytes32& key)const{
        if(!sender_.look||!sendSequence_||sent_!=sendSequence_||sentAt_!=now||previous_!=p.flashlight||Identity(p)!=sender_||
           !p.flashlight.Sane()||!p.flashlight.source.known||!p.flashlightAt||now<p.flashlightAt||now-p.flashlightAt>=Lifetime)return {};
        const auto local=standalone::partner_flashlight::RelativeOrigin(p.body,p.flashlight.source);
        if(!local.known)return {};
        Offset offset{};
        for(unsigned i=0;i<3;++i){
            offset[i]=static_cast<std::int16_t>(std::lround(local.offset[i]*1000.f));
        }
        if(!OffsetValid(offset))return {};
        join_flow::Datagram data(OriginPayload+32,0);auto* b=data.data();
        std::memcpy(b,"NRL2",4);b[4]=2;b[5]=client;b[6]=1;
        Put(b+8,sendSequence_,8);Put(b+16,now-p.flashlightAt,2);
        for(unsigned i=0;i<3;++i){Put(b+18+2*i,std::bit_cast<std::uint16_t>(p.flashlight.aim[i]),2);Put(b+24+2*i,std::bit_cast<std::uint16_t>(offset[i]),2);}
        const auto tag=join_flow::Sha(key,{join_flow::Text("standalone-projected-flashlight-r264"),{b,OriginPayload}});
        std::copy(tag.begin(),tag.end(),data.begin()+OriginPayload);return data;
    }
    void AcceptedState(Presence& p,Id seq,Id now,bool state){
        const auto scope=state?Identity(p):Scope{};
        if(!scope.look||scope!=observer_){value_={};until_=0;hasOrigin_=false;offset_={};}
        observer_=scope;received_=seq;anchor_=now;
        if(pending_.sequence&&pending_.sequence<=seq){Commit(pending_,now);pending_={};}
        Publish(p,now);
    }
    bool Receive(join_flow::Span wire,Id now,bool client,const join_flow::Bytes32& key,Presence& p){
        const bool origin=wire.size()==OriginPayload+32&&!std::memcmp(wire.data(),"NRL2",4)&&wire[4]==2;
        const auto payload=origin?OriginPayload:Payload;
        if((!origin&&(wire.size()!=Payload+32||std::memcmp(wire.data(),"NRL1",4)||wire[4]!=1))||
           wire[5]>1||wire[5]==static_cast<unsigned>(client)||wire[6]>1||wire[7])return false;
        join_flow::Bytes32 tag{};std::copy_n(wire.data()+payload,32,tag.begin());
        if(!join_flow::Same(tag,join_flow::Sha(key,{join_flow::Text(origin?"standalone-projected-flashlight-r264":"standalone-owner-flashlight-r261"),wire.first(payload)})))return false;
        const auto seq=Get(wire.data()+8,8),age=Get(wire.data()+16,2);
        if(!seq||seq<received_||seq<committed_||(seq==committed_&&(!origin||hasOrigin_))||age>=Lifetime||(received_&&seq-received_>32))return false;
        Page page{{true,wire[6]!=0,{}},seq,now,Lifetime-age};
        for(unsigned i=0;i<3;++i)page.light.aim[i]=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(Get(wire.data()+18+i*2,2)));
        if(!page.light.Sane())return false;
        if(origin){
            if(!page.light.on||page.light.aim==standalone::partner_flashlight::Aim{})return false;
            for(unsigned i=0;i<3;++i)page.offset[i]=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(Get(wire.data()+24+i*2,2)));
            if(!OffsetValid(page.offset))return false;
            page.origin=true;
        }
        if(seq==received_){
            Commit(page,now);
            if(committed_!=seq||(origin&&!hasOrigin_))return false;
            Publish(p,now);
        }else{
            if(pending_.sequence&&now>=pending_.at&&now-pending_.at<pending_.remaining){
                if(seq<pending_.sequence)return false;
                if(seq==pending_.sequence){
                    if(!origin||pending_.origin||pending_.light!=page.light)return false;
                    page.remaining=(std::min)(page.remaining,pending_.remaining-(now-pending_.at));
                }
            }
            pending_=page;
        }
        return true;
    }
};
