#pragma once
#include "../src/lib/join-run/control.hpp"
#include <cstdio>
#include <stdexcept>

namespace r257_inventory_tests {
namespace eq=standalone::equipment;
using Id=eq::GearId;
using native_join::Presence;
constexpr Id Revolver=0x21d2b5c6f7ea3877ULL,Beretta=0x226cdcf298320a8cULL,Stick=0xcae096b9f46d66d0ULL;
inline void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline Presence Player(){
    Presence p;p.scene=native_join::Scene::Hub;p.place={10,20,0};p.look=31;p.rules=53;
    p.bodyReady=true;p.body.v={0,0,0,1,0,0,0,1};p.boardKnown=true;p.board[0]=9;
    p.inventory.valid=true;
    Check(p.inventory.Add({Stick,1,true})&&p.inventory.Add({Revolver,0,true}),"base and crafted owner inventory");
    return p;
}
struct Pair {
    native_join::Control tx,rx;
    native_join::ControlMessage msg;
    join_flow::Bytes32 key{};
    join_flow::Datagram state,page;
    explicit Pair(bool client){key[0]=71;tx.Start(key,client);rx.Start(key,!client);}
    void Sample(Presence& p,Id now){p.inventoryAt=now;Heartbeat(p,now);}
    void Heartbeat(const Presence& p,Id now){
        state=tx.Encode(native_join::ControlKind::State,p,now);page=tx.EncodeInventory(p,now);
    }
    bool State(Id at){return rx.Receive(state,at,msg);}
    bool Page(Id at){return rx.ReceiveInventory(page,at);}
};
inline void RoundTrip(bool client){
    Pair pair(client);
    auto owner=Player();
    pair.Sample(owner,1000);
    Check(!pair.page.empty()&&pair.Page(9000)&&!pair.rx.Peer().inventory.valid&&pair.State(9001),"inventory can precede its exact signed state");
    const auto& observed=pair.rx.Peer();
    Check(observed.inventory==owner.inventory&&observed.inventory.Find(Stick)->upgrades==1&&
          !observed.held.valid&&!observed.carry.valid,"backpacked and upgraded weapons need no held or worn state");
    const auto snapshot=pair.page;
    Check(!pair.Page(9011)&&observed.inventoryUntil==9350,"duplicates cannot extend validity");
    pair.Sample(owner,1050);
    Check(pair.page.empty()&&pair.State(9050)&&observed.inventory==owner.inventory,"unchanged inventory needs no second packet this heartbeat");
    const auto gunMask=eq::AllowedUpgradeMask(Beretta);
    const auto upgrade=gunMask&(~gunMask+1);
    Check(gunMask&&owner.inventory.Add({Beretta,upgrade,true}),"a newly owned handgun can carry a retail upgrade");
    pair.Sample(owner,1100);
    Check(pair.State(9100)&&pair.Page(9101)&&observed.inventory.Find(Beretta)->upgrades==upgrade,"pickup arrives even before first selection");
    auto& blade=owner.inventory.items[owner.inventory.count-1];
    Check(blade.weapon==Stick,"canonical sorted fixture");
    blade.upgrades=0;blade.upgradesKnown=false;
    pair.Sample(owner,1150);
    Check(pair.State(9150)&&pair.Page(9151)&&!observed.inventory.Find(Stick)->upgradesKnown,"an unreadable upgrade is distinct from a plain stick");
    blade.upgradesKnown=true;
    pair.Sample(owner,1200);
    Check(pair.State(9200)&&pair.Page(9201)&&observed.inventory.Find(Stick)->upgradesKnown&&
          !observed.inventory.Find(Stick)->upgrades,"the owner can clear a previous upgrade");
    owner.inventory={};
    pair.Sample(owner,1250);
    Check(pair.State(9250)&&pair.Page(9251)&&!observed.inventory.valid&&!observed.inventoryUntil,"a failed read withdraws ownership authority");
    owner.inventory.valid=true;
    pair.Sample(owner,1300);
    Check(pair.Page(9300)&&pair.State(9301)&&observed.inventory.valid&&!observed.inventory.count,"a complete empty inventory is explicit");
    Check(!pair.rx.ReceiveInventory(snapshot,9310)&&!observed.inventory.Find(Stick),"a delayed pickup cannot undo a drop");
    pair.Heartbeat(owner,1700);
    Check(pair.State(9700)&&pair.Page(9701)&&!observed.inventory.valid,"an expired owner sample cannot be signed again");
}
inline void Ordering(bool client){
    Pair pair(client);
    auto owner=Player();
    pair.Sample(owner,1000);Check(pair.State(5000),"receive signed presence");
    Check(!pair.Page(5350)&&!pair.rx.Peer().inventory.valid,"an old heartbeat cannot admit a late initial inventory");
    pair.Sample(owner,1500);Check(pair.Page(5500)&&pair.State(5501),"fresh inventory recovers without a new selection");
    ++owner.character;pair.Sample(owner,1525);
    Check(!pair.page.empty()&&pair.State(5525)&&!pair.rx.Peer().inventory.valid&&pair.Page(5526),
          "a different character using the same look cannot inherit stale inventory");
    ++owner.fxIncarnation;owner.look+=1;owner.board[0]+=1;
    pair.Sample(owner,1550);const auto changed=pair.page;
    Check(!changed.empty()&&pair.State(5550)&&!pair.rx.Peer().inventory.valid,"look, board or body replacement retires old ownership immediately");
    owner.place={10,21,2};owner.scene=native_join::Scene::Encounter;
    pair.Sample(owner,1600);
    Check(pair.State(5600)&&!pair.rx.ReceiveInventory(changed,5601)&&pair.Page(5602),"an old scene's payload cannot authorize the new partner");
    pair.state=pair.tx.Encode(native_join::ControlKind::State,owner,1620);
    auto newOwner=owner;newOwner.look++;newOwner.inventory.items[1].upgrades=0;
    Check(pair.tx.EncodeInventory(newOwner,1620).empty(),"the included inventory must belong to the signed owner");
    owner.scene=native_join::Scene::Loading;
    pair.Sample(owner,1650);
    Check(pair.page.empty()&&pair.State(5650)&&!pair.rx.Peer().inventory.valid,"loading retires the partner's inventory");
    owner.scene=native_join::Scene::Encounter;
    pair.Sample(owner,1950);
    Check(pair.Page(5950)&&!pair.rx.Peer().inventory.valid,"a future scope stays private until its heartbeat");
    pair.Sample(owner,2000);
    Check(pair.State(6000)&&!pair.rx.Peer().inventory.valid,"a skipped anchor heartbeat never applies a queued packet");
}
inline void CheckValidation(){
    Pair pair(false);auto p=Player();pair.Sample(p,2000);
    const auto original=pair.page;
    auto corrupt=original;corrupt.back()^=0x80;
    Check(!pair.rx.ReceiveInventory(corrupt,8000)&&!pair.tx.ReceiveInventory(original,8000),"tampered and reflected packets are refused");
    auto signedChange=[&](unsigned offset,std::uint8_t value){
        auto wire=original;wire[offset]=value;
        const auto size=wire.size()-32;
        const auto tag=join_flow::Sha(pair.key,{join_flow::Text("standalone-owner-inventory-r257-v1"),{wire.data(),size}});
        std::copy(tag.begin(),tag.end(),wire.begin()+size);
        return wire;
    };
    for(auto bad:{signedChange(4,2),signedChange(6,97),signedChange(7,0),signedChange(18,1),signedChange(20,255),
             signedChange(21,2),signedChange(22,original[20]),signedChange(23,1),signedChange(23,0xc1)})
        Check(!pair.rx.ReceiveInventory(bad,8000),"invalid signed version, size, scope, order or upgrade was accepted");
    auto cut=original;cut.pop_back();
    Check(!pair.rx.ReceiveInventory(cut,8000)&&pair.Page(8000)&&pair.State(8001),"a malformed packet cannot poison a later valid copy");
    join_flow::Bytes32 changedKey{};changedKey[0]=73;
    pair.rx.Start(changedKey,true);
    Check(!pair.rx.Peer().inventory.valid&&!pair.rx.ReceiveInventory(original,8002),"reconnect retires both buffered inventory and its key");
    eq::Inventory many;many.valid=true;
    for(unsigned i=0;i<eq::InventoryLimit;++i)
        Check(many.Add({encounter_join::WeaponArtPlans[i].weapon,0,false}),"all known types fit the bounded snapshot");
    Check(many.Sane()&&!many.Add({encounter_join::WeaponArtPlans[eq::InventoryLimit].weapon,0,false}),"over-limit enumeration fails rather than truncating");
    p.inventory=many;pair.Sample(p,2500);
    Check(pair.page.size()==52+2*eq::InventoryLimit&&pair.page.size()<=244,"maximum owner inventory fits a single compact UDP datagram");
    native_join::Control full;full.Start(pair.key,true);
    Check(full.ReceiveInventory(pair.page,8500)&&full.Receive(pair.state,8501,pair.msg)&&full.Peer().inventory==many,"the full 96-item inventory arrives atomically");
}
inline void Run(){
    RoundTrip(false);RoundTrip(true);Ordering(false);Ordering(true);CheckValidation();
    std::puts("PASS r257 authenticated full owner inventory syncs pickups and per-weapon upgrades on both roles");
}
}
