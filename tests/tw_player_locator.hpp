#pragma once
#include "../src/tw_player_locator.hpp"
#include <cstring>
#include <limits>
#include <stdexcept>

namespace tw_player_locator_tests {
namespace locator=standalone::tw_player_locator;
namespace detail=locator::detail;
namespace mem=native_join::native;
using native_join::Body;

inline void Require(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
}
template<class T> inline std::uintptr_t Address(T& object){return reinterpret_cast<std::uintptr_t>(&object);}
template<class T> inline void Store(std::uintptr_t address,T value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof value);}

struct ContextFields {
    std::uint32_t index{},name{};
    std::uint64_t handle{};
    Body parentPose{};
};
struct FrameFields {ContextFields parent;Body local;};
static_assert(sizeof(ContextFields)==sizeof(detail::Parent)&&sizeof(FrameFields)==sizeof(detail::BoundFrame));
static_assert(offsetof(FrameFields,local)==0x30);

struct Playable {
    alignas(16) std::array<std::byte,0x5540> data{};
    std::array<std::uintptr_t,2> slot{};
    mem::Handle handle{};
    Playable(std::uintptr_t table,unsigned index,unsigned generation){
        const auto addr=Address(data);
        slot[1]=addr;
        handle={Address(slot),generation};
        Store(addr,table);
        Store(addr+0x80,handle.slot);
        Store(addr+0x94,generation);
        Store(addr+0x5528,index);
    }
    FrameFields Pose() const {
        FrameFields result{};
        std::memcpy(&result,data.data()+0x100,sizeof result);
        return result;
    }
};

struct Trace {
    unsigned step{};
    bool good{true},failParent{},failFrame{},dropAfterFrame{},dropAfterSet{},corruptParent{},corruptLocal{};
    std::uintptr_t actor{};
    mem::Handle* seat{};
    Body expected{};
    const detail::Parent* parent{};
    const detail::BoundFrame* frame{};
    void Step(unsigned index){good&=++step==index;}
};
inline thread_local Trace* trace{};

inline detail::Parent* __fastcall InitParent(detail::Parent* parent,const void* entity){
    trace->Step(1);
    trace->good&=entity==nullptr&&(Address(*parent)&15)==0;
    const ContextFields stock{0x7fcccccc,0x7fcccccc,0,Body{{0,0,0,0,0,0,0,1}}};
    std::memcpy(parent->storage.data(),&stock,sizeof stock);
    trace->parent=parent;
    return trace->failParent?nullptr:parent;
}
inline detail::BoundFrame* __fastcall MakeFrame(detail::BoundFrame* frame,const Body* world,const detail::Parent* parent){
    trace->Step(2);
    trace->good&=parent==trace->parent&&(Address(*world)&15)==0&&(Address(*frame)&15)==0&&
                 world->v==trace->expected.v;
    FrameFields stock{};
    std::memcpy(&stock.parent,parent->storage.data(),sizeof stock.parent);
    stock.local=*world;
    if(trace->corruptParent)stock.parent.parentPose.v[1]=std::numeric_limits<float>::quiet_NaN();
    if(trace->corruptLocal)stock.local.v[4]=std::numeric_limits<float>::quiet_NaN();
    std::memcpy(frame->storage.data(),&stock,sizeof stock);
    trace->frame=frame;
    if(trace->dropAfterFrame)*trace->seat={};
    return trace->failFrame?nullptr:frame;
}
inline void __fastcall SetFrame(std::uintptr_t actor,const detail::BoundFrame* frame){
    trace->Step(3);
    trace->good&=actor==trace->actor&&frame==trace->frame;
    std::memcpy(reinterpret_cast<void*>(actor+0x100),frame->storage.data(),sizeof *frame);
    if(trace->dropAfterSet)*trace->seat={};
}
inline void __fastcall Finish(std::uintptr_t actor){
    trace->Step(4);
    trace->good&=actor==trace->actor;
}
inline constexpr detail::Calls mock{&InitParent,&MakeFrame,&SetFrame,&Finish};

struct Fixture {
    std::array<std::uintptr_t,0x248/8> vtable{};
    std::uintptr_t base=Address(vtable)-locator::PlayerVtable;
    Playable local{Address(vtable),0,31},remote{Address(vtable),1,39};
    std::array<mem::Handle,2> seats{local.handle,remote.handle};
    std::uintptr_t originalGame=mem::game;
    Trace state{};
    Fixture(){
        for(const auto& slot:locator::Slots)vtable[slot.offset/8]=base+slot.rva;
        mem::game=Address(seats)-0x41227b0;
        trace=&state;
        state.actor=Address(remote.data);
        state.seat=&seats[1];
    }
    ~Fixture(){trace=nullptr;mem::game=originalGame;}
    detail::Receiver Receiver(const Playable& actor) const {
        return {base,reinterpret_cast<std::uintptr_t>(actor.data.data()),local.handle,remote.handle};
    }
    void Select(const Body& desired){
        state.step=0;state.good=true;state.failParent=false;state.failFrame=false;
        state.dropAfterFrame=false;state.dropAfterSet=false;
        state.corruptParent=state.corruptLocal=false;
        state.expected=desired;
    }
    bool Apply(const Body& desired){
        return detail::ApplyTo(state.actor,desired,mock,Receiver(remote));
    }
};

inline void Units(){
    Fixture f;
    const Body p1{{-14.25f,7.5f,26.f,1.f,.5f,-.5f,.5f,-.5f}};
    const Body p2{{19.5f,-4.f,.125f,1.f,-.5f,.5f,.5f,.5f}};
    for(const auto& world:{p1,p2}){
        // Model the old failure mode. A relative/world-only setter would leave this parent intact.
        FrameFields previouslyAttached{};
        previouslyAttached.parent.handle=0x3456;
        previouslyAttached.parent.parentPose={{40,50,60,0,.5f,.5f,.5f,.5f}};
        Store(Address(f.remote.data)+0x100,previouslyAttached);
        f.Select(world);
        Require(f.Apply(world)&&f.state.good&&f.state.step==4,"stock BoundFrame construction / set / completion order");
        const auto result=f.remote.Pose();
        Require(result.parent.handle==0&&result.parent.index==0x7fcccccc&&result.parent.name==0x7fcccccc&&
                result.parent.parentPose.v==Body{{0,0,0,0,0,0,0,1}}.v&&result.local.v==world.v,
                "remote locator receives a complete unparented frame with XYZ1 and quaternion XYZW");
        Require(f.local.Pose().local.v==Body{}.v,"locator fixture never writes to physical owner");
    }
    auto invalid=p1;
    invalid.v[3]=0;
    f.Select(invalid);
    Require(!f.Apply(invalid)&&f.state.step==0,"non-position vector rejected before native calls");
    invalid=p1;invalid.v[4]=std::numeric_limits<float>::quiet_NaN();
    Require(!f.Apply(invalid)&&f.state.step==0,"non-finite world rotation rejected before native calls");
    f.Select(p1);f.state.failParent=true;
    Require(!f.Apply(p1)&&f.state.step==1,"wrong parent constructor result prevents write");
    f.Select(p1);f.state.failFrame=true;
    Require(!f.Apply(p1)&&f.state.step==2,"wrong frame constructor result prevents write");
    f.Select(p1);f.state.corruptParent=true;
    Require(!f.Apply(p1)&&f.state.step==2,"invalid constructed parent refuses setter");
    f.Select(p1);f.state.corruptLocal=true;
    Require(!f.Apply(p1)&&f.state.step==2,"invalid constructed local refuses setter");
    f.Select(p1);f.state.dropAfterFrame=true;
    Require(!f.Apply(p1)&&f.state.step==2,"seat replaced during frame construction cannot be written");
    f.seats[1]=f.remote.handle;
    f.Select(p1);f.state.dropAfterSet=true;
    Require(!f.Apply(p1)&&f.state.step==3,"replaced seat cannot receive the completion virtual");
    f.seats[1]=f.remote.handle;
    Require(!f.Receiver(f.local)(),"physical owner excluded from receiver writes");
    f.seats[0]=f.remote.handle;
    Require(!f.Receiver(f.remote)(),"partner also resolved as owner excluded");
    f.seats[0]=f.local.handle;
    const auto actor=Address(f.remote.data);
    Store(actor+0x94,std::uint32_t{40});
    Require(!f.Receiver(f.remote)(),"recycled partner generation excluded");
    Store(actor+0x94,f.remote.handle.generation);
    Store(actor+0x5528,std::uint32_t{0});
    Require(!f.Receiver(f.remote)(),"mismatched playable cache index excluded");
    Store(actor+0x5528,std::uint32_t{1});
    Store(actor,Address(f.vtable)+8);
    Require(!f.Receiver(f.remote)(),"foreign vtable excluded");
    Store(actor,Address(f.vtable));
    for(const auto& slot:locator::Slots){
        auto& target=f.vtable[slot.offset/8];
        ++target;
        f.Select(p2);
        Require(!f.Apply(p2)&&f.state.step==0,"changed playable dispatch slot blocks native calls");
        --target;
    }
    Require(!locator::Verify(0)&&!locator::Apply(0,actor,p1),"unprepared native image rejected");
}
} // namespace tw_player_locator_tests
