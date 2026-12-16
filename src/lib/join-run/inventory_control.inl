// Included in native-join-run/control.hpp after the signed presence and its integer codec.
// The inventory packet uses the sequence of its accompanying authenticated presence.
// This ties a complete item list to a look, life, board and place without fragmenting it.
class InventoryControl {
    friend class BenchControl; // Both pages follow the same authenticated presence lifetime.
    using Inventory=standalone::equipment::Inventory;
    using Id=std::uint64_t;
    static constexpr Id Lifetime=standalone::equipment::FreshMs,Repeat=125;
    static constexpr unsigned Header=20,Row=2,Tag=32;
    static constexpr std::uint8_t KnownUpgrades=0x80;
    static constexpr auto Domain="standalone-owner-inventory-r257-v1";
    static_assert(Header+Row*standalone::equipment::InventoryLimit+Tag<=1200);
    static_assert(encounter_join::WeaponArtPlans.size()<=256);
    static_assert(std::all_of(standalone::equipment::UpgradePlans.begin(),standalone::equipment::UpgradePlans.end(),
        [](const auto& plan){return plan.count<=7;}));
    struct Scope {
        Scene scene{};Place place{};Id look{},incarnation{},rules{};std::uint32_t character{};
        join_flow::Bytes32 board{};bool boardKnown{};
        bool operator==(const Scope&)const=default;
    };
    static Scope ReadScope(const Presence& p){
        if(!p.bodyReady||!ValidBody(p.body)||!p.look||!SamePlace(p.scene,p.place,p.scene,p.place))return {};
        return {p.scene,p.place,p.look,p.fxIncarnation,p.rules,p.character,p.board,p.boardKnown};
    }
    struct Page {
        Inventory inventory{};
        Id seq{},arrived{},remaining{};
    };
    Scope sender_{},lastScope_{},receiver_{};
    Id sendSeq_{},lastSentSeq_{},lastSentAt_{},receiveSeq_{},stateAt_{};
    Inventory lastSent_{};
    Page pending_{},committed_{};
    Id until_{};
    void Publish(Presence& peer,Id now)const{
        if(committed_.inventory.valid&&now>=stateAt_&&now<until_){
            peer.inventory=committed_.inventory;peer.inventoryUntil=until_;
        }else{peer.inventory={};peer.inventoryUntil=0;}
    }
    bool Commit(const Page& page,Id now){
        if(!receiver_.look||page.seq!=receiveSeq_||page.seq<=committed_.seq||
           now<page.arrived||now<stateAt_)return false;
        // A late inventory datagram cannot restart the lifetime of an old heartbeat.
        const auto first=(std::min)(stateAt_,page.arrived);
        if(now-first>=page.remaining||first>UINT64_MAX-page.remaining)return false;
        committed_=page;until_=first+page.remaining;return true;
    }
public:
    void SentState(const Presence& p,Id sequence,bool state){
        const auto next=state?ReadScope(p):Scope{};
        if(next!=sender_){lastScope_={};lastSent_={};}
        sendSeq_=sequence;sender_=next;
    }
    join_flow::Datagram Encode(const Presence& p,Id now,bool client,const join_flow::Bytes32& key){
        if(!sendSeq_||lastSentSeq_==sendSeq_||!sender_.look||ReadScope(p)!=sender_)return {};
        const bool complete=p.inventory.valid&&p.inventoryAt&&now>=p.inventoryAt&&
            now-p.inventoryAt<Lifetime&&p.inventory.Sane();
        if(!complete&&(!lastSent_.valid||lastScope_!=sender_))return {};
        if(complete&&sender_==lastScope_&&lastSent_==p.inventory&&now>=lastSentAt_&&now-lastSentAt_<Repeat)return {};
        const unsigned count=complete?p.inventory.count:0;
        const auto size=Header+Row*count;
        join_flow::Datagram out(size+Tag,0);
        auto* data=out.data();
        std::memcpy(data,"NRI1",4);data[4]=1;data[5]=client;data[6]=static_cast<std::uint8_t>(count);data[7]=complete;
        Put(data+8,sendSeq_,8);Put(data+16,complete?now-p.inventoryAt:0,2);
        for(unsigned i=0;i<count;++i){
            const auto& item=p.inventory.items[i];
            const auto plan=encounter_join::FindWeaponArt(item.weapon);
            auto* row=data+Header+Row*i;
            row[0]=static_cast<std::uint8_t>(plan-encounter_join::WeaponArtPlans.data());
            row[1]=static_cast<std::uint8_t>(item.upgrades|(item.upgradesKnown?KnownUpgrades:0u));
        }
        const auto mac=join_flow::Sha(key,{join_flow::Text(Domain),{data,size}});
        std::copy(mac.begin(),mac.end(),out.begin()+size);
        lastScope_=sender_;lastSentSeq_=sendSeq_;lastSentAt_=now;lastSent_=complete?p.inventory:Inventory{};
        return out;
    }
    void AcceptedState(Presence& peer,Id sequence,Id now,bool state){
        const auto scope=state?ReadScope(peer):Scope{};
        if(!scope.look||scope!=receiver_){committed_={};until_=0;}
        receiver_=scope;receiveSeq_=sequence;stateAt_=now;
        if(pending_.seq&&pending_.seq<=sequence){
            if(pending_.seq==sequence)Commit(pending_,now);
            pending_={};
        }
        Publish(peer,now);
    }
    bool Receive(join_flow::Span wire,Id now,bool client,const join_flow::Bytes32& key,Presence& peer){
        if(wire.size()<Header+Tag||std::memcmp(wire.data(),"NRI1",4)||wire[4]!=1||
           wire[5]>1||wire[5]==static_cast<unsigned>(client)||wire[6]>standalone::equipment::InventoryLimit||
           wire[7]>1||(!wire[7]&&wire[6])||wire[18]||wire[19]||wire.size()!=Header+Row*wire[6]+Tag)return false;
        const auto bytes=wire.first(wire.size()-Tag);
        join_flow::Bytes32 tag{};std::copy_n(wire.data()+bytes.size(),Tag,tag.begin());
        if(!join_flow::Same(tag,join_flow::Sha(key,{join_flow::Text(Domain),bytes})))return false;
        const auto seq=Get(wire.data()+8,8),age=Get(wire.data()+16,2);
        if(!seq||seq<receiveSeq_||seq<=committed_.seq||age>=Lifetime||(!wire[7]&&age))return false;
        if(receiveSeq_&&seq>receiveSeq_&&seq-receiveSeq_>32)return false;
        Page page;page.seq=seq;page.arrived=now;page.remaining=Lifetime-age;
        page.inventory.valid=wire[7]!=0;page.inventory.count=wire[6];
        for(unsigned i=0;i<page.inventory.count;++i){
            const auto* row=wire.data()+Header+Row*i;
            if(row[0]>=encounter_join::WeaponArtPlans.size())return false;
            page.inventory.items[i]={encounter_join::WeaponArtPlans[row[0]].weapon,static_cast<Id>(row[1]&0x7fu),
                (row[1]&KnownUpgrades)!=0};
        }
        if(page.inventory.valid&&!page.inventory.Sane())return false;
        if(seq==receiveSeq_){
            if(!Commit(page,now))return false;
            Publish(peer,now);
        }else{
            if(pending_.seq&&now>=pending_.arrived&&now-pending_.arrived<pending_.remaining&&seq<=pending_.seq)return false;
            pending_=page;
        }
        return true;
    }
};
