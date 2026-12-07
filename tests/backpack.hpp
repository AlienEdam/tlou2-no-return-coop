#pragma once
#include "r264_inventory.hpp"
namespace r267_backpack_tests {
namespace bag=standalone::partner_backpack;
namespace inv=standalone::partner_hideout;
namespace state=standalone::tw_state;
using r263_body_bag_tests::Check;
using r263_body_bag_tests::Put;
struct DrawFixture {
    std::array<std::byte,0x100> control{};
    std::array<std::array<std::byte,0x390>,2> rows{};
    bag::Ptr At()const{return reinterpret_cast<bag::Ptr>(control.data());}
    explicit DrawFixture(bag::Ptr object,std::uint64_t art){
        Put(object+0x1b0,At());Put(At()+8,reinterpret_cast<bag::Ptr>(rows.data()));Put(At()+0x14,2u);
        const std::array<std::uint8_t,3> flags{3,3,3};Put(At()+0x48,flags);
        Put(reinterpret_cast<bag::Ptr>(rows[0].data())+0x28,art);
        Put(reinterpret_cast<bag::Ptr>(rows[1].data())+0x28,inv::Sid("unrelated part"));
        for(auto& r:rows){r[0x384]=std::byte{3};r[0x386]=std::byte{3};}
    }
};
inline void Run(){
    constexpr std::array art{0xde9b4cc92a73dff0ULL,0xf766b37def3387d5ULL};
    constexpr std::array worn{inv::Sid("abby-backpack"),inv::Sid("ellie-backpack")};
    constexpr bag::Ptr base=0x140000000; const auto previous=bag::mem::game;bag::mem::game=base;
    for(unsigned seat=0;seat<2;++seat){
        r263_body_bag_tests::Player physical(base,17,art[seat]),other(base,41,art[1-seat]);
        const auto peer=other.Bind(base),viewer=physical.Bind(base);
        const auto sample=r264_inventory_tests::Sample(seat!=0);
        state::Frame frame{};frame.seq=17;frame.ownerAlive=true;frame.locator.rotation[3]=1;frame.details.inventory=sample;
        auto payload=state::Encode(frame,true,true,true);join_flow::Bytes32 key{};key[0]=57;
        state::Header header{state::Kind::State,frame.owner,17,3000},opened{};state::Span bytes{};state::Frame remote{};
        const auto packet=state::Wrap(header,seat!=0,key,payload);
        Check(state::Open(packet,seat==0,key,opened,bytes)&&state::Decode(bytes,remote)&&
              remote.details.inventory.bag.art==peer.art&&remote.details.inventory.bag.art!=viewer.art&&
              inv::Track(remote.details.inventory.bag)&&inv::GripValid(remote.details.inventory.body.grip),
              "each signed inventory retains the physical owner's prop, floor transform, body and hand sockets");
        DrawFixture body(peer.actor,worn[1-seat]),prop(peer.prop,peer.art),own(viewer.prop,viewer.art);
        bag::DrawParts drawn{};
        Check(bag::Parts(peer.prop,drawn)&&bag::SubmittedPart(drawn)==bag::DrawState::Visible,"private prop actually has draw rows");
        Put(peer.prop+0x611,std::uint8_t{1});Put(prop.At()+0x48,std::uint8_t{0});Put(peer.control+0x190,std::uint8_t{1});
        Check(other.Bind(base).active&&other.Bind(base).visible&&bag::Parts(peer.prop,drawn)&&
              bag::SubmittedPart(drawn)==bag::DrawState::Hidden,"r266's logical success is compatible with a completely hidden floor prop");
        Put(prop.At()+0x48,std::uint8_t{1});prop.rows[0][0x386]=prop.rows[1][0x386]=std::byte{2};
        Check(bag::Parts(peer.prop,drawn)&&bag::SubmittedPart(drawn)==bag::DrawState::Hidden,"secondary row or camera masks still own visibility");
        Check(bag::Parts(peer.actor,drawn)&&bag::SubmittedPart(drawn,worn[1-seat])==bag::DrawState::Visible&&
              bag::SubmittedPart(drawn,worn[seat])==bag::DrawState::Unavailable,"a character's own authored worn mesh is distinct from another model");
        Check(bag::Parts(viewer.prop,drawn)&&bag::SubmittedPart(drawn)==bag::DrawState::Visible,"viewer and second visible camera were untouched");
        bag::DrawParts peerBody{},peerBag{};
        Check(bag::Parts(peer.actor,peerBody)&&bag::Parts(peer.prop,peerBag)&&bag::PrivateDraws(viewer,peer,peerBody,peerBag),
              "distinct physical and observer draw groups admitted");
        Put(own.At()+8,peerBag.rows);
        Check(!bag::PrivateDraws(viewer,peer,peerBody,peerBag),"different process objects sharing one mutable model row array cannot change the physical player's visibility");
        Put(own.At()+8,reinterpret_cast<bag::Ptr>(own.rows.data()));
        std::array<std::uint64_t,32> descriptor{},initial{};
        const auto d=reinterpret_cast<bag::Ptr>(descriptor.data()),p=reinterpret_cast<bag::Ptr>(initial.data());
        Put(d,base+0x2afb630);Put(d+8,0x7811ffd978bca914ULL);Put(d+0x28,p);Put(p,0xd00dad00u);Put(p+0x30,peer.actor);
        Check(bag::Descriptor(d,peer.actor)&&!bag::Descriptor(d,viewer.actor),"descriptor must carry the correctly typed actor's own creation data");
        Put(d+8,inv::Sid("other process"));Check(!bag::Descriptor(d,peer.actor),"another process can never borrow an authenticated backpack art");
    }
    Check(bag::PassiveStow(1,base+0xafb838,base)&&bag::PassiveStow(1,base+0xb00b62,base)&&bag::PassiveStow(0,base+0xcafe,base)&&
          !bag::PassiveStow(1,base+0xafb837,base)&&!bag::PassiveStow(1,base+0xb00b61,base)&&
          !bag::PassiveStow(2,base+0xafb838,base),"force is exempt only at the two audited ordinary inventory/locomotion calls");
    bag::mem::game=previous;
    std::puts("PASS r267 signed bilateral inventory keeps the private floor prop drawn and separates worn model ownership from controller flags");
}
}
