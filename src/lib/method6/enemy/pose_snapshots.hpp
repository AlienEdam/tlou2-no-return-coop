#pragma once
// Receiver-side AnimCmd pose snapshots, adapted from Twelve Weeks anim-rx.cpp (GPL-3.0).
// A submitted job retains the addresses of these blocks. Published storage lives until process exit.
#include "player_assets.hpp"
#include "../../../infected_pose_recovery.hpp"
#include <atomic>
#include <array>
#include <new>
#include <string>

namespace nr_pose_snap {
using Word=std::uint32_t;
struct alignas(16) Store {void* joints; void* floats; void* masks; Word hierarchyId, reserved;};
static_assert(sizeof(Store)==32 && offsetof(Store,hierarchyId)==24);
struct Key {std::int64_t time{}; Word sequence{}; bool operator==(const Key&) const=default;};
struct Node {
    std::atomic<std::uintptr_t> actor{};std::uintptr_t skeleton{},hierarchy{};
    std::uint64_t generation{};
    Store pose[3]{}; // two authoritative endpoints and the receiver's last native gap pose
    struct Gap {
        std::uint64_t stream{},revision{},drawnUs{},recoverUs{};
        std::int64_t source{},display{};
        std::uint64_t timeline{};
    } gap{};
    standalone::infected_pose_recovery::Sample locomotion{};
    std::uint64_t localDraws{};
    SRWLOCK writer=SRWLOCK_INIT;
    Key key[2]{};
    std::uint64_t revision{},look{};
    std::int64_t clock{};
};
struct Counts {std::atomic<std::uint64_t> captures{},blends{},cachedDraws{},single{},unavailable{},discontinuities{};};
inline std::array<Counts,3> stats{}; // player, infected, human
inline std::array<std::atomic<Node*>,34> nodes{};
inline std::atomic<bool> enabled{};
inline std::atomic<std::size_t> usedBytes{};
inline SRWLOCK allocationLock=SRWLOCK_INIT;
inline constexpr std::size_t Budget=32u*1024*1024;
inline constexpr std::int64_t MaxSpanUs=150000;
inline void Configure(std::uintptr_t base){
    enabled=base && ::standalone::pin_match::Matches(base,{"pose snapshot",0x169c9c7,40,0x198dc07c06e7e05dull})
        && ::standalone::pin_match::Matches(base,{"pose snapshot",0x169c97a,40,0x217b3665a47be825ull})
        && ::standalone::pin_match::Matches(base,{"pose snapshot",0x218af30,40,0xc5781d81cd282835ull})
        && ::standalone::pin_match::Matches(base,{"pose snapshot",0x218aa20,40,0xda59fa541584131bull});
}
inline bool CopyBind(void* dst,std::uintptr_t src,std::size_t size){
    __try{std::memcpy(dst,reinterpret_cast<const void*>(src),size);return true;}
    __except(NR_FREEZE_FILTER(32, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Matches(Node* n,std::uintptr_t actor,std::uintptr_t skel,std::uintptr_t hier,std::uint64_t generation){
    return n&&n->actor==actor&&n->skeleton==skel&&n->hierarchy==hier&&n->generation==generation;
}
// Game thread only. One aligned allocation per binding, including both stores and interpreter overrun padding.
inline void Service(unsigned slot,std::uintptr_t actor,std::uintptr_t expectedHierarchy,std::uint64_t generation){
    if(!enabled.load(std::memory_order_relaxed)||!actor||!expectedHierarchy||slot>=nodes.size())return;
    std::uintptr_t instance{},skel{},hier{};
    using nr_player_assets::Read;
    if(!nr_player_assets::Rig(actor,instance,skel)||!Read(skel+0x50,hier)||hier!=expectedHierarchy
        ||Matches(nodes[slot].load(std::memory_order_acquire),actor,skel,hier,generation))return;
    Word id{},bind{},floatBind{};std::uint16_t nj{},nf{},nv{};
    if(!Read(hier+4,id)||!id||!Read(hier+0x12,nj)||!nj||nj>1024||!Read(hier+0x14,nf)||nf>4096
        ||!Read(hier+0x18,nv)||nv>1024||!Read(hier+0x20,bind)||!bind||!Read(hier+0x24,floatBind))return;
    const std::size_t joints=48u*(nj+1u),floats=nf?((4u*nf+31u)&~15u):0u,masks=16u*((nv?nv:1u)+2u);
    const auto size=sizeof(Node)+3*(joints+floats+masks);
    if(!TryAcquireSRWLockExclusive(&allocationLock))return;
    struct Unlock {~Unlock(){ReleaseSRWLockExclusive(&allocationLock);}} unlock;
    if(Matches(nodes[slot].load(std::memory_order_acquire),actor,skel,hier,generation)||usedBytes.load()+size>Budget)return;
    auto* mem=static_cast<unsigned char*>(_aligned_malloc(size,16));if(!mem)return;
    std::memset(mem,0,size);auto* n=new(mem) Node{};auto* dst=mem+sizeof(Node);
    n->actor=actor;n->skeleton=skel;n->hierarchy=hier;n->generation=generation;
    for(auto& p:n->pose){
        p={dst,nf?dst+joints:nullptr,dst+joints+floats,id,0};
        if(!CopyBind(p.joints,hier+bind,48u*nj)||(nf&&floatBind&&!CopyBind(p.floats,hier+floatBind,4u*nf))){
            n->~Node();_aligned_free(mem);return;
        }
        dst+=joints+floats+masks;
    }
    usedBytes+=size;nodes[slot].store(n,std::memory_order_release);
}
struct Access {
    Node* node{};
    ~Access(){if(node)ReleaseSRWLockExclusive(&node->writer);}
    bool Lock(unsigned slot,std::uintptr_t actor,std::uintptr_t skel,std::uintptr_t hier,std::uint64_t binding,Counts& count,
              const std::uint64_t* playerLook=nullptr){
        if(!enabled.load(std::memory_order_relaxed))return false;
        auto* n=nodes[slot].load(std::memory_order_acquire);
        if(!Matches(n,actor,skel,hier,binding)||!TryAcquireSRWLockExclusive(&n->writer)){++count.unavailable;return false;}
        node=n;
        if(playerLook&&n->look!=*playerLook){
            n->look=*playerLook;n->key[0]={};n->key[1]={};n->gap={};
        }
        return true;
    }
    bool Open(unsigned slot,std::uintptr_t actor,std::uintptr_t skel,std::uintptr_t hier,std::uint64_t binding,
              std::uint64_t revision,std::int64_t time,Counts& count,const std::uint64_t* playerLook=nullptr){
        if(!Lock(slot,actor,skel,hier,binding,count,playerLook))return false;
        auto* n=node;
        if(n->revision!=revision||(n->clock&&(time<n->clock||time-n->clock>MaxSpanUs))){
            n->key[0]={};n->key[1]={};++count.discontinuities;
        }
        n->revision=revision;n->clock=time;return true;
    }
    int Find(Key key)const {for(int i=0;i<2;++i)if(node->key[i]==key)return i;return -1;}
};
// Only the receiver synthesizes these opcodes. Network lists continue to reject external snapshot pointers.
inline unsigned Ref(Word* d,Word opcode,Word slot,const Store& pose){
    d[0]=nr_census::MakeCmd(opcode,4);d[1]=slot;const auto address=reinterpret_cast<std::uintptr_t>(&pose);
    std::memcpy(d+2,&address,sizeof(address));return 4;
}
inline unsigned Blend(Word* d,const Store& older,const Store& newer,float alpha){
    unsigned n=Ref(d,0x21,0,newer);n+=Ref(d+n,0x21,1,older);
    d[n++]=nr_census::MakeCmd(nr_census::OpBlend,6);d[n++]=0;d[n++]=1;d[n++]=0;d[n++]=1;
    const float olderWeight=1.f-alpha;std::memcpy(d+n,&olderWeight,sizeof(olderWeight));return n+1;
}
// Slot zero already holds the current native graph result; fade the saved visual pose out of slot one.
inline unsigned Recover(Word* d,const Store& previous,float progress){
    unsigned n=Ref(d,0x21,1,previous);
    d[n++]=nr_census::MakeCmd(nr_census::OpBlend,6);d[n++]=0;d[n++]=1;d[n++]=0;d[n++]=1;
    const float weight=1.f-progress;std::memcpy(d+n,&weight,sizeof(weight));return n+1;
}
// Keep all endpoint evaluations in the submitted job. Append the masked pose
// blend and then capture its result for the next ordinary draw.
inline unsigned LocomotionTail(Word* out,unsigned capacity,const Word* input,unsigned n,const Store& pose,
                               const standalone::infected_pose_recovery::Sample& last,
                               const standalone::infected_pose_recovery::Sample& next){
    const bool fade=next.shown!=next.source;
    const unsigned extra=fade?14u:4u;
    if(n<4 || n>capacity || extra>capacity-n)return 0;
    unsigned len=n-2;
    std::memcpy(out,input,len*sizeof(*out));
    if(fade){
        out[1]=(std::max)(out[1],2u);
        len+=Recover(out+len,pose,standalone::infected_pose_recovery::Weight(last,next));
    }
    len+=Ref(out+len,0x22,0,pose);
    out[len++]=nr_census::MakeCmd(nr_census::OpTerm,2);out[len++]=0;
    return len;
}
inline std::string Json(unsigned group){
    const auto& c=stats[group];
    return "{\"enabled\":"+std::string(enabled.load()?"true":"false")+",\"captures\":"+std::to_string(c.captures.load())
        +",\"blendedDraws\":"+std::to_string(c.blends.load())+",\"cachedDraws\":"+std::to_string(c.cachedDraws.load())
        +",\"singleDraws\":"+std::to_string(c.single.load())+",\"storageUnavailable\":"+std::to_string(c.unavailable.load())
        +",\"resets\":"+std::to_string(c.discontinuities.load())+"}";
}
}
