#pragma once
#include "body_bag.hpp"
namespace r264_inventory_tests {
using namespace r263_body_bag_tests;
using r263_body_bag_tests::Check;
namespace inv=standalone::partner_hideout;
using Phase=inv::InventoryPhase;
inline inv::Inventory Sample(bool joel){
    inv::Inventory v{};v.phase=Phase::Holding;
    v.bag={joel?16040498924694527984ULL:17827133528458102741ULL,true,false,true,{.22f,.38f,-.61f},{0,0,0,1}};
    v.body={joel?3262582432u:2583792150u,joel?2618103000u:532837007u};
    for(auto& q:v.body.rotation)q={0,0,0,1};v.body.rotation[3]=Raised(1.1f);v.body.rotation[5]=Raised(-1.4f);
    v.body.grip.mask=0xff;
    for(auto& j:v.body.grip.joints){j.rotation=Raised(.46f);j.position={.024f,-.082f,.111f};}
    v.mesh={5,6,7,inv::MaxBagJoints};
    for(auto& j:v.mesh.joints){j.rotation=Raised(.5f);j.position={.13f,.05f,.02f};}
    return v;
}
struct PropRig {
    std::array<std::byte,0x250> obj{},fg{},art{},hier{};
    std::array<std::array<std::uint64_t,2>,52> names{};
    std::array<std::array<float,12>,52> rows{};
    bag::Binding object{};
    PropRig(bool swapped=false){
        object.prop=reinterpret_cast<Ptr>(obj.data());object.art=inv::Sid("inventory-regression-prop");object.propHandle.generation=5;
        const auto f=reinterpret_cast<Ptr>(fg.data()),a=reinterpret_cast<Ptr>(art.data()),h=reinterpret_cast<Ptr>(hier.data());
        Put(object.prop+0x1c0,f);Put(f+0xe0,reinterpret_cast<Ptr>(rows.data()));Put(f+0x28,a);Put(f+0xd8,h);
        Put(a+0x34,101u);Put(a+0x50,h);Put(h+4,211u);Put(a+0x68,reinterpret_cast<Ptr>(names.data()));
        Put(a+0x44,static_cast<unsigned>(names.size()));Put(h+0x10,static_cast<std::uint16_t>(names.size()));
        for(unsigned i=0;i<names.size();++i){names[i][0]=std::uint64_t(i)+100;rows[i][7]=1;}
        names[51][0]=inv::Sid("lid_a");if(swapped)std::swap(names[5],names[7]);
    }
};
inline void Run(){
    for(bool guest:{false,true}){
        join_flow::Bytes32 key{};key[3]=62;
        auto v=Sample(!guest);tw_state::Frame f{};f.ownerAlive=true;f.flags[9]=1;f.seq=22;f.locator.rotation[3]=1;
        f.details.inventory=v;f.details.bag=v.bag;
        const auto old=tw_state::Encode(f,true,true,false),wire=tw_state::Encode(f,true,true,true);
        tw_state::Frame rx{};
        Check(tw_state::Decode(old,rx)&&!rx.details.bag.art&&!inv::IdleAction(f.flags),"r263 loses bag/body without independent head and spine, inventory fails idle admission");
        tw_state::Header h{tw_state::Kind::State,f.owner,22,7500},received{};auto signedPacket=tw_state::Wrap(h,guest,key,wire);
        tw_state::Span payload;
        Check(signedPacket.size()<=1200&&tw_state::Open(signedPacket,!guest,key,received,payload)&&tw_state::Decode(payload,rx),"headless signed inventory fits one MTU and preserves both directions");
        auto& p=rx.details.inventory;
        Check(p.phase==Phase::Holding&&p.bag.art==v.bag.art&&inv::Track(p.bag)&&inv::Valid(p.body)&&inv::MeshValid(p.mesh)&&
              p.body.rig==v.body.rig&&inv::GripValid(p.body.grip)&&p.body.grip.mask==0xff&&p.mesh.count==inv::MaxBagJoints,
              "decode physical rig, chest, both hand-prop sockets, real root and selected prop joints");
        signedPacket.back()^=1;
        Check(!tw_state::Open(signedPacket,!guest,key,received,payload),"bad packet signature cannot manipulate a bag");
        auto bad=wire;bad[tw_state::StateBytes+1]=255;
        Check(!tw_state::Decode(bad,rx),"invalid bag row count rejected");
        auto inconsistent=v;inconsistent.phase=Phase::Worn;
        Check(!inv::InventoryBytes(inconsistent),"a bag declared worn cannot request an off-body swap");
        f.details.inventory.phase=Phase::Worn;f.details.inventory.bag={v.bag.art,false};f.details.inventory.mesh={};
        Check(tw_state::Decode(tw_state::Encode(f,true,true,true),rx)&&rx.details.inventory.phase==Phase::Worn&&
              !inv::Valid(rx.details.inventory.body)&&!inv::Track(rx.details.inventory.bag),"close restores the bag and cannot replay held pose");
    }
    inv::InventoryClock clock;
    Check(clock.Sample(4,1,true,false,false)==Phase::Worn&&clock.Sample(4,5,true,true,false)==Phase::Opening&&
          clock.Sample(4,21,true,true,true)==Phase::Holding&&clock.Sample(4,130,true,false,true)==Phase::Returning&&
          clock.Sample(4,480,true,false,false)==Phase::Returning&&clock.Sample(4,2790,true,false,false)==Phase::Worn,"source opening, hold and complete measured return lifecycle");
    Check(clock.Sample(5,2801,true,true,true)==Phase::Holding&&clock.Sample(5,2803,false,true,true)==Phase::Unknown&&
          clock.Sample(6,3000,true,false,false)==Phase::Worn,"lock and rebound actor cancel the old phase");
    constexpr Ptr base=0x140000000;Player a(base,3,inv::Sid("owner-bag-a")),b(base,91,inv::Sid("owner-bag-b"));
    const auto own=a.Bind(base),peer=b.Bind(base);
    auto viewer=own;viewer.prop=0;viewer.propHandle={};viewer.art=0;
    Check(bag::PrivatePartner(viewer,peer)&&bag::Transition(viewer,peer,{peer.art,true})==bag::Change::Open,"viewer need not have created their own bag");
    auto missing=peer;missing.prop=0;missing.propHandle={};
    Check(bag::CanSpawn(viewer,missing,{peer.art,true})&&!bag::CanSpawn(viewer,missing,{peer.art,false}),"prepare the actual partner's prop only for an observed off-body handoff");
    missing.propHandle=own.propHandle;
    Check(!bag::CanSpawn(own,missing,{peer.art,true}),"in-progress or other-owned prop must not be replaced");
    bag::SwapLease lease{peer.owner,peer.propHandle,peer.control,1150};
    Check(lease.Holds(peer.owner,peer.propHandle,peer.control,1100)&&!lease.Holds(own.owner,own.propHandle,own.control,1100)&&
          !lease.Holds(peer.owner,peer.propHandle,peer.control,1150),"confirmed stock handoff protects the partner only and expires without authoritative samples");
    PropRig source,target,other(true);
    const auto bend=Raised(.85f);std::copy(bend.begin(),bend.end(),source.rows[51].begin()+4);source.rows[51][9]=.24f;
    const auto mesh=bag::CaptureMesh(source.object);
    Check(inv::MeshValid(mesh)&&mesh.count==inv::MaxBagJoints&&bag::DisplayMesh(target.object,mesh,[]{return true;}),
        "a private ProcessBackpack can mirror its sampled deforming mesh even beyond the ordinary row budget");
    Check(target.rows[51][6]==bend[2]&&target.rows[51][9]==.24f&&target.rows[50][9]==0&&
          !bag::DisplayMesh(other.object,mesh,[]{return true;})&&!bag::DisplayMesh(target.object,mesh,[]{return false;}),
          "late lid, unchanged unrelated joints, mismatched name map and revoked grant");
    Rig io(3262582432u,417,11,inv::Sid("owner")),shown(3262582432u,415,15,inv::Sid("owner"));
    for(unsigned i=4;i<8;++i){io.names[i+31][0]=inv::GripBones[i];shown.names[i+33][0]=inv::GripBones[i];}
    io.rows[38][8]=.22f;io.rows[38][9]=.31f;
    const auto interaction=inv::Capture(io.Actor(),true);
    Check(interaction.grip.mask==0xff&&inv::Apply(shown.Actor(),interaction,[]{return true;})&&
          shown.rows[40][8]==.22f&&shown.rows[40][9]==.31f,"inventory right-hand socket position follows the authored owner even when its rig's local indices differ");
    std::puts("PASS r264 signed inventory pose, owner backpack, rendered joints and reciprocal stock handoffs in both roles");
}
}
