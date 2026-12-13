#pragma once
#include <future>
// Included by tests.cpp after the retail-layout and signed animation fixtures.
namespace movement_fixture {
namespace pm=standalone::player_math;
inline bool Near(float a,float b){return std::abs(a-b)<.0001f;}
inline anim::Frame Pose(Place place,float x,float turn){
    auto f=MakePose(55,place,0);
    f.body=Sample(x);f.body.v[5]=turn;f.body.v[7]=std::sqrt(1-turn*turn);
    f.skeletonRoot=pm::MatrixFrom(anim::Transform(f.body));
    f.skeletonRoot[13]+=1.25f;
    auto& joint=f.joints[0];
    joint.local[5]=turn;joint.local[7]=f.body.v[7];joint.local[8]=x;
    joint.model=pm::MatrixFrom(anim::Transform(f.body),{2,3,4});
    return f;
}
inline auto Packet(anim::Frame f,std::uint64_t capture,std::uint64_t at,std::uint64_t seq){
    auto s=std::make_shared<anim::Sample>();
    s->f=std::move(f);s->f.captured=capture;s->at=at;s->ticket=7;s->sequence=seq;return s;
}
inline void ClockAndMotion(Place place,std::uint64_t owner,std::uint64_t receiver){
    anim::Timeline stream;
    auto first=Packet(Pose(place,2,0),owner,receiver,1);
    auto next=Packet(Pose(place,6,std::sqrt(.75f)),owner+32,receiver+32,2);
    // A quaternion and its negation describe the same facing.
    for(unsigned i=4;i<8;++i){next->f.body.v[i]=-next->f.body.v[i];next->f.joints[0].local[i]=-next->f.joints[0].local[i];}
    Check(stream.Push(first)&&stream.Push(next)&&!stream.Push(first),"the pose window refuses a late completed frame");
    auto middle=stream.Select(receiver+57,7,place,55);
    Check(middle.first==first&&middle.second==next&&Near(middle.fraction,.5f),"sender-time sampling at a fixed clock offset");
    anim::Frame blended;
    Check(anim::BlendFrame(middle.first->f,middle.second->f,middle.fraction,blended),"draw the selected samples");
    Check(Near(blended.body.v[0],4)&&Near(blended.body.v[5],.5f)&&Near(blended.body.v[7],std::sqrt(.75f))&&
          Near(blended.skeletonRoot[12],4)&&Near(blended.skeletonRoot[13],3.25f)&&Near(blended.skeletonRoot[0],.5f)&&
          Near(blended.skeletonRoot[2],-std::sqrt(.75f)),"actor and skin interpolate one translation and shortest-arc facing");
    const auto& joint=blended.joints[0];
    Check(Near(joint.local[8],4)&&Near(joint.local[5],.5f)&&Near(joint.model[0],1)&&
          Near(joint.model[2],-2*std::sqrt(.75f))&&Near(joint.model[5],3)&&Near(joint.model[12],4),
          "solved matrices retain scale while local quaternions and positions follow the same turn");
    Check(stream.Select(receiver+84,7,place,55).first==next&&!stream.Select(receiver+90,7,place,55).second,
          "hold the last real pose through a stop");
    auto backwards=stream.Select(receiver+75,7,place,55);
    Check(backwards.first==next&&!backwards.second,"a backwards render tick cannot rewind the actor");
    Check(!stream.Select(receiver+383,7,place,55).first&&!stream.Select(receiver+84,8,place,55).first&&
          !stream.Select(receiver+84,7,{place.node,88,1},55).first&&!stream.Select(receiver+84,7,place,56).first,
          "old, unrelated or differently dressed actors cannot borrow this pose");
    auto recycled=Packet(first->f,owner+64,receiver+64,3);++recycled->f.sourceGeneration;
    Check(stream.Push(recycled)&&stream.Select(receiver+65,7,place,55).first==recycled&&
          !stream.Select(receiver+65,7,place,55).second,"generation change cuts the old actor's history");
}
inline void Discontinuities(Place place){
    for(bool teleport:{false,true}){
        anim::Timeline stream;const auto gap=teleport?32u:200u;
        auto first=Packet(Pose(place,0,0),1000,5000,1);
        auto next=Packet(Pose(place,teleport?32.f:4.f,.5f),1000+gap,5000+gap,2);
        Check(stream.Push(first)&&stream.Push(next),"accept both sides of a discontinuity");
        auto held=stream.Select(5000+gap+10,7,place,55);
        Check(held.first==first&&!held.second&&stream.Select(5000+gap+45,7,place,55).first==next,
              "a teleport or long gap has no invented intermediate path");
        auto stale=Packet(first->f,1000,5000+gap+1,3);
        Check(!stream.Push(stale),"a newer envelope cannot restore an older capture");
        auto other=Packet(first->f,1100+gap,5100+gap,4);++other->f.place.sub;
        Check(stream.Push(other)&&!stream.Select(other->at,7,place,55).first&&
              stream.Select(other->at,7,other->f.place,55).first==other,"a level handoff starts a fresh window");
    }
    Body fallback{};
    auto a=Sample(2),b=Sample(6);b.v[5]=std::sqrt(.75f);b.v[7]=.5f;
    Check(anim::PresenceBody(a,100,b,150,175,fallback)&&Near(fallback.v[0],4)&&Near(fallback.v[5],.5f)&&
          !anim::PresenceBody(a,100,b,150,501,fallback),"heartbeat fallback interpolates turns and expires");
    b.v[0]=20;
    Check(anim::PresenceBody(a,100,b,150,151,fallback)&&fallback.v==b.v,"fallback preserves a teleport");
}
inline void Wire(Place place){
    auto f=Pose(place,15,.5f);const auto bytes=anim::Encode(f);anim::Frame out;
    Check(anim::Decode(bytes,out)&&out.body.v==f.body.v&&out.skeletonRoot==f.skeletonRoot&&
          out.sourceGeneration==f.sourceGeneration&&out.captured==f.captured,"body and offset rig root survive the signed frame format");
    auto bad=bytes;std::fill_n(bad.data()+88,16,std::uint8_t{});
    Check(!anim::Decode(bad,out),"an invalid actor quaternion cannot enter the renderer");
    bad=bytes;anim::Put(bad.data()+104+12*4,0x7fc00000u,4);
    Check(!anim::Decode(bad,out),"a non-finite world skeleton position cannot enter the renderer");
    bad=bytes;bad[68]=1;Check(!anim::Decode(bad,out),"unsupported motion flags rejected");
    f.jobUs=123456789012ULL;f.nativeAction=17;auto current=anim::Encode(f);
    Check(current.size()==bytes.size()+anim::JobTrailer&&anim::Decode(current,out)&&out.jobUs==f.jobUs&&out.nativeAction==17,
          "current player frames preserve the action and the owner's native job clock");
    current[bytes.size()]^=1;Check(!anim::Decode(current,out),"unknown player frame trailers cannot supply a native clock");
    f.body.v[3]=2;Check(anim::Encode(f).empty(),"owner must canonicalize the parented actor's homogeneous lane");
}
inline const anim::Matrix* expectedRoot{};
inline unsigned jointRebuilds{};
inline void* __fastcall Rebuild(void* root,unsigned joint){
    if(root&&*static_cast<const anim::Matrix*>(root)==*expectedRoot&&joint==jointRebuilds)++jointRebuilds;
    return root;
}
inline void VisualStorage(Place place){
    auto f=Pose(place,12,.5f);const auto size=f.rig.total;
    std::vector<anim::Bone> locals(size);std::vector<anim::Matrix> models(size);
    std::array<std::uint64_t,3> modelsMask{},worldsMask{};
    struct alignas(16) Instance {std::array<std::uint8_t,64> prefix{};anim::Matrix root{};} instance;
    anim::Layout b;b.rig=f.rig;b.instance=reinterpret_cast<std::uintptr_t>(&instance);
    b.locals=reinterpret_cast<std::uintptr_t>(locals.data());b.models=reinterpret_cast<std::uintptr_t>(models.data());
    b.modelMask=reinterpret_cast<std::uintptr_t>(modelsMask.data());b.worldMask=reinterpret_cast<std::uintptr_t>(worldsMask.data());
    expectedRoot=&f.skeletonRoot;jointRebuilds=0;
    Check(anim::WriteRig(b,f,Rebuild)&&jointRebuilds==f.rig.core&&instance.root==f.skeletonRoot&&models[0]==f.joints[0].model,
          "all world joints rebuild against the received root including its pelvis offset and facing");
    locals[5][4]=.5f;models[5][12]=2.f;
    Check(!anim::MatchesBones(b,f)&&instance.root==f.skeletonRoot,"a one-frame native arm pose is detected even when the actor and skin roots still match");
    jointRebuilds=0;
    Check(anim::WriteRig(b,f,Rebuild)&&jointRebuilds==f.rig.core&&locals[5]==f.joints[5].local&&models[5]==f.joints[5].model,
          "post-attachment repair restores the local and solved bone arrays");
    anim::Layout a,bogus;a.rig=bogus.rig=f.rig;
    a.instance=0x100000;a.locals=0x200000;a.models=0x300000;a.worlds=0x400000;a.modelMask=0x500000;a.worldMask=0x600000;
    bogus.instance=0xa00000;bogus.locals=0xb00000;bogus.models=0xc00000;bogus.worlds=0xd00000;bogus.modelMask=0xe00000;bogus.worldMask=0xf00000;
    Check(anim::SeparateStorage(a,bogus),"private local and replica storage");
    bogus.locals=a.models+64;Check(!anim::SeparateStorage(a,bogus),"overlapping local and partner arrays are protected");
    bogus.locals=0xb00000;bogus.instance=a.modelMask-0x40;
    Check(!anim::SeparateStorage(a,bogus),"a replica skeleton root cannot alias the primary player's masks");
}
struct RigMemory {
    using World=std::array<float,8>;
    static_assert(sizeof(World)==sizeof(anim::NativeWorld));
    struct alignas(16) Instance {std::array<std::uint8_t,64> header{};anim::Matrix root{};} instance;
    std::vector<anim::Bone> locals;
    std::vector<anim::Matrix> models;
    std::vector<World> worlds;
    std::array<std::uint64_t,(anim::MaxBones+63)/64> modelMask{},worldMask{};
    anim::Layout layout{};
    unsigned worldCalls{},modelCalls{},invalidations{};
    static inline thread_local RigMemory* current{};
    explicit RigMemory(const anim::Rig& rig):locals(rig.total),models(rig.total),worlds(rig.total){
        layout.rig=rig;layout.instance=reinterpret_cast<std::uintptr_t>(&instance);
        layout.locals=reinterpret_cast<std::uintptr_t>(locals.data());layout.models=reinterpret_cast<std::uintptr_t>(models.data());
        layout.worlds=reinterpret_cast<std::uintptr_t>(worlds.data());layout.modelMask=reinterpret_cast<std::uintptr_t>(modelMask.data());
        layout.worldMask=reinterpret_cast<std::uintptr_t>(worldMask.data());current=this;
    }
    ~RigMemory(){current=nullptr;}
    static void* __fastcall WorldJoint(void* root,unsigned i){
        auto& s=*current;
        if(root!=&s.instance.root||i>=s.layout.rig.core)return nullptr;
        auto& out=s.worlds[i];const auto& skin=s.instance.root;const auto& model=s.models[i];
        for(unsigned j=0;j<3;++j)out[j]=skin[12+j]+skin[j]*model[12]+skin[4+j]*model[13]+skin[8+j]*model[14];
        out[3]=1;std::copy_n(s.locals[i].begin()+4,4,out.begin()+4);
        s.worldMask[i/64]|=1ULL<<(i%64);++s.worldCalls;return &out;
    }
    static void* __fastcall ModelJoint(void* root,unsigned i){
        auto& s=*current;
        if(root!=&s.instance.root||i>=s.layout.rig.core)return nullptr;
        s.modelMask[i/64]|=1ULL<<(i%64);++s.modelCalls;return &s.models[i];
    }
    static void* __fastcall Unsolved(void* root,unsigned){return root;}
    static void* __fastcall OverwritePriorWorld(void* root,unsigned i){
        auto* result=WorldJoint(root,i);
        if(i+1u==current->layout.rig.core)current->worlds[0][0]+=9;
        return result;
    }
    static void* __fastcall OverwriteDuringPost(void* root,unsigned i){
        if(!current->invalidations)return WorldJoint(root,i);
        if(i+1u==current->layout.rig.core)--current->invalidations;
        return OverwritePriorWorld(root,i);
    }
    static void* __fastcall WrongWorldPointer(void* root,unsigned i){WorldJoint(root,i);return root;}
};
inline void VerifiedPostWork(Place place){
    using Work=anim::RigWork;
    const auto frame=Pose(place,12,.5f);RigMemory memory(frame.rig);anim::SolvedWorlds proof;
    const auto draw=std::make_shared<const anim::Draw>();const auto& b=memory.layout;
    const auto apply=[&](bool after){return anim::ApplyRig(proof,b,frame,draw,after,RigMemory::WorldJoint);};
    Check(apply(false)==Work::Written&&memory.worldCalls==frame.rig.core,"first write solves all owned core worlds");
    const auto expected=memory.worlds;
    memory.worldMask[1]|=1ULL<<40;memory.modelMask[2]=~0ULL;memory.worlds.back()[0]=1234;
    Check(apply(true)==Work::Intact&&memory.worldCalls==frame.rig.core&&memory.worlds.back()[0]==1234,
          "an unchanged post keeps solved worlds and allows independent secondary bones");
    const auto repair=[&]{
        const auto prior=memory.worldCalls;
        Check(apply(true)==Work::Repaired&&memory.worldCalls-prior==frame.rig.core&&anim::MatchesBones(b,frame)&&
              std::equal(expected.begin(),expected.begin()+frame.rig.core,memory.worlds.begin()),"any disturbed core input repairs the complete visible pose");
    };
    memory.worlds[72][5]=4;repair();memory.locals[11][7]=.1f;repair();memory.models[32][12]=99;repair();
    memory.instance.root[12]=88;repair();memory.modelMask[1]&=~1ULL;repair();memory.worldMask[0]&=~(1ULL<<63);repair();
    Check(anim::ApplyRig(proof,b,frame,draw,false,RigMemory::OverwritePriorWorld)==Work::Written&&!proof.draw&&
          memory.worlds[0]!=expected[0]&&apply(true)==Work::Written&&memory.worlds[0]==expected[0],
          "a later getter that overwrites an earlier world cannot certify it or bypass the post repair");
    Check(anim::ApplyRig(proof,b,frame,draw,false,RigMemory::WrongWorldPointer)==Work::Written&&!proof.draw&&apply(true)==Work::Written,
          "only getter results belonging to the audited rig world slots can authorize skipping the post solve");
    const auto postRace=[&](unsigned disruptions,bool liveLayout,bool expectAccepted,unsigned expectedPasses){
        const auto before=memory.worldCalls;memory.invalidations=disruptions;
        bool retried{};unsigned validations{};
        const auto nextDraw=std::make_shared<const anim::Draw>();
        const auto work=anim::ApplyBoundRig(proof,b,frame,nextDraw,true,RigMemory::OverwriteDuringPost,
            []{return true;},[&]{++validations;return liveLayout;},retried);
        Check((work!=Work::Failed)==expectAccepted&&validations>=1&&retried==(expectedPasses==2)&&
              memory.worldCalls-before==expectedPasses*b.rig.core&&(expectedPasses==0||(memory.worlds[0]==expected[0])==expectAccepted),
              "post-write world invalidation gets at most one retry, only in the same still-owned live layout");
    };
    postRace(1,true,true,2);postRace(3,true,false,2);postRace(1,false,false,0);
    const auto other=std::make_shared<const anim::Draw>();
    Check(anim::ApplyRig(proof,b,frame,other,true,RigMemory::WorldJoint)==Work::Written,
          "a visually identical but newly selected draw requires its own native solve");
    auto replacement=b;replacement.resource=123;
    Check(anim::ApplyRig(proof,replacement,frame,other,true,RigMemory::WorldJoint)==Work::Written,
          "a replaced rig cannot reuse old world provenance even at identical array addresses");
    Check(anim::ApplyRig(proof,b,frame,{},true,RigMemory::WorldJoint)==Work::Written&&
          anim::ApplyRig(proof,b,frame,{},true,RigMemory::WorldJoint)==Work::Written,
          "body-rebased held poses cannot inherit a previous visual's proof");
    auto missingWorld=b;missingWorld.worlds=0;
    Check(anim::ApplyRig(proof,missingWorld,frame,draw,false,RigMemory::WorldJoint)==Work::Written&&!proof.draw,
          "an unreadable world buffer cannot certify a future post");
    std::vector<anim::Joint> captured(frame.rig.core);unsigned built{};
    Check(anim::ReadJoints(b,captured.data(),RigMemory::ModelJoint,&built)&&!built&&!memory.modelCalls,
          "an already materialized 82-joint owner pose makes zero model calls");
    memory.modelMask[0]&=~(1ULL<<63);memory.modelMask[1]&=~1ULL;memory.modelMask[1]&=~(1ULL<<17);
    Check(anim::ReadJoints(b,captured.data(),RigMemory::ModelJoint,&built)&&built==3&&memory.modelCalls==3&&
          captured[64].model==frame.joints[64].model,"sparse missing models on both sides of a bitmap boundary still solve");
    auto noModel=b;noModel.modelMask=0;
    Check(!anim::ReadJoints(noModel,captured.data(),RigMemory::ModelJoint)&&memory.modelCalls==3,
          "an unreadable model bitmap never authorizes a capture");
    memory.modelMask[1]&=~4ULL;
    Check(!anim::ReadJoints(b,captured.data(),RigMemory::Unsolved),"a getter that leaves its core model invalid cannot publish a stale pose");
}
inline void RigWorkload(Place place){
    using Work=anim::RigWork;
    constexpr unsigned frames=1200;
    const std::array<anim::Frame,2> poses{Pose(place,2,.15f),Pose(place,3,.35f)};
    const std::array<anim::DrawPtr,2> draws{std::make_shared<const anim::Draw>(),std::make_shared<const anim::Draw>()};
    struct Result {long long us{};unsigned calls{},repairs{};};
    const auto run=[&](bool optimized){
        Result result;RigMemory memory(poses[0].rig);anim::SolvedWorlds proof;
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<frames;++i){
            const auto& f=poses[i%2];const auto& d=draws[i%2];const auto& b=memory.layout;
            const bool pre=optimized?anim::ApplyRig(proof,b,f,d,false,RigMemory::WorldJoint)==Work::Written:
                anim::WriteRig(b,f,RigMemory::WorldJoint);
            if(!pre)throw std::runtime_error("fixture pre-attachment failed");
            if(i%23==0)memory.locals[10][4]+=.2f;
            if(i%43==0)memory.worlds[65][2]+=8;
            if(i%79==0)memory.worldMask[1]&=~1ULL;
            if(optimized){
                const auto resultWork=anim::ApplyRig(proof,b,f,d,true,RigMemory::WorldJoint);
                if(resultWork==Work::Repaired)++result.repairs;
                else if(resultWork!=Work::Intact)throw std::runtime_error("fixture post-attachment failed");
            }else{
                if(!anim::MatchesBones(b,f))++result.repairs;
                if(!anim::WriteRig(b,f,RigMemory::WorldJoint))throw std::runtime_error("fixture r10 post-attachment failed");
            }
        }
        result.us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        result.calls=memory.worldCalls;return result;
    };
    // Interleave runs and retain the best duration on each path to limit scheduler noise.
    auto old=run(false),next=run(true);const auto repeatNext=run(true),repeatOld=run(false);
    old.us=(std::min)(old.us,repeatOld.us);next.us=(std::min)(next.us,repeatNext.us);
    unsigned damaged{};for(unsigned i=0;i<frames;++i)if(i%23==0||i%43==0||i%79==0)++damaged;
    Check(old.calls==2*frames*poses[0].rig.core&&next.calls==(frames+damaged)*poses[0].rig.core&&
          next.repairs==damaged&&old.repairs<damaged,"full native solves fall only on intact posts and all injected visible overwrites are repaired");
    std::cout<<"Player attachment workload, "<<frames<<" two-boundary draws x "<<poses[0].rig.core<<" joints, "<<damaged
             <<" damaged posts. r10 "<<old.calls<<" world getter calls / "<<old.us<<" us, r11 "<<next.calls
             <<" world getter calls / "<<next.us<<" us (in-memory fixture)\n";
}
inline void AttachmentCompletion(Place place){
    const anim::Binding binding{{0x11100,9,0},{0x22200,18,0},place,7,55,100,Sample(0)};
    const auto lease=std::make_shared<const anim::Lease>(binding);
    const auto other=std::make_shared<const anim::Lease>(binding);
    const auto frame=[&](float turn,std::uint64_t stamp){
        auto draw=std::make_shared<anim::Draw>();draw->lease=lease;draw->receivedAt=stamp;
        draw->sample.first=Packet(Pose(place,turn*2,turn),stamp,stamp,stamp);
        draw->root=draw->sample.first->f.body;return anim::DrawPtr(std::move(draw));
    };
    const auto prior=frame(.25f,100),later=frame(.50f,132);
    anim::PostQueue queue;std::mutex presentation;std::unique_lock writer(presentation);
    unsigned completions{};anim::DrawPtr after;
    auto contention=std::async(std::launch::async,[&]{
        std::unique_lock colliding(presentation,std::try_to_lock);
        if(colliding)return false;
        queue.Defer({lease,55,later},[&]{return lease;});
        queue.Defer({lease,55,prior},[&]{return lease;}); // the older native job completes last
        queue.Defer({other,77,{}},[&]{return lease;});   // old-address jobs cannot displace live work
        return true;
    });
    Check(contention.get(),"overlapping native completion can return to the game while the renderer is busy");
    queue.Drain(writer,[&](const anim::Completion& post){
        Check(post.actor==55&&post.lease==lease,"deferred completion belongs to the original actor");
        after=anim::CompletionDraw(post.draw,later,lease,150);++completions;
    });
    Check(!writer.owns_lock()&&completions==1&&after==later&&after->Visual()->joints[0].local[5]==.50f,
          "coalesced native completions leave the newest partner pose visible");
    unsigned crowded{};queue.Defer({lease,55,prior},[&]{return lease;});writer.lock();
    queue.Drain(writer,[&](const anim::Completion&){
        ++crowded;
        if(crowded<20)queue.Defer({lease,55,later},[&]{return lease;});
    });
    Check(!writer.owns_lock()&&crowded==anim::PostQueue::MaxRestores,
          "a render job yields after its restore budget when other completions continuously refill the queue");
    writer.lock();unsigned final{};
    queue.Drain(writer,[&](const anim::Completion& p){
        Check(anim::CompletionDraw(p.draw,later,lease,151)==later,"the final completion survives a busy handoff");++final;
    });
    Check(final==1&&!writer.owns_lock(),"the following natural attachment drains the last refill once");
    Check(!anim::CompletionDraw(prior,later,other,151)&&!anim::CompletionDraw(prior,later,lease,483),
          "a delayed post cannot write after rebind or the original 350ms receive deadline");
    anim::Layout old;old.actor=55;old.instance=0x34500;old.rig=prior->Visual()->rig;
    auto changed=old;changed.instance+=16;
    auto unrelated=std::make_shared<anim::Sample>(*later->sample.first);++unrelated->f.sourceGeneration;
    Check(anim::CanHold(prior,{},old,old,lease,449,later->sample.first)&&
          !anim::CanHold(prior,{},old,old,lease,451,later->sample.first)&&
          !anim::CanHold(prior,{},old,changed,lease,150,later->sample.first)&&
          !anim::CanHold(prior,{},old,old,lease,150,unrelated)&&
          !anim::CanHold(prior,{},old,old,other,150,later->sample.first),
          "a compatible visual can bridge a transient miss only on the same rig storage, lifetime and original receive clock");
    auto skin=Pose(place,0,0);skin.skeletonRoot[12]=2;skin.skeletonRoot[4]=.25f;skin.skeletonRoot[5]=2;
    auto reflected=skin.skeletonRoot;reflected[10]=-1;
    standalone::player_math::Pose visualRoot{};
    Check(standalone::player_math::RigidRoot(reflected,visualRoot)&&Near(visualRoot.position[0],2)&&
          Near(std::abs(visualRoot.rotation[3]),1),"post-attachment observation supports sheared and reflected skeleton roots");
    reflected[10]=0;
    Check(!standalone::player_math::RigidRoot(reflected,visualRoot),"collapsed skeleton cannot supply a visible facing");
    auto current=Sample(4);current.v[5]=current.v[7]=std::sqrt(.5f);
    anim::Frame rebased;
    Check(anim::HoldVisual(skin,current,rebased)&&rebased.body.v==current.v&&
          Near(rebased.skeletonRoot[12],4)&&Near(rebased.skeletonRoot[13],3.25f)&&Near(rebased.skeletonRoot[14],1)&&
          Near(rebased.skeletonRoot[2],-1)&&Near(rebased.skeletonRoot[5],2)&&Near(rebased.skeletonRoot[6],-.25f)&&
          rebased.joints[0].model==skin.joints[0].model&&rebased.captured==skin.captured&&skin.body.v[0]==0,
          "held skin follows a fresh translation and ninety-degree turn with its offset, scale and shear intact");
    current.v[0]=30;Check(!anim::HoldVisual(skin,current,rebased),"a teleport keeps the new root and declines the incompatible visual");
}
inline void Ownership(Place place){
    NavigationActor primary(0,11),replica(1,14);
    std::array<native::Handle,2> seats{primary.handle,replica.handle};
    const auto game=native::game;
    const bool previouslyAllowed=shared.actorAllowed.exchange(true);
    native::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    native::Write(replica.Address(),native::game+0x2cfc988);native::Write(replica.Address()+0x180,std::uint64_t{55});
    anim::Bind({primary.handle,replica.handle,place,7,55,100,Sample(0)});
    const auto lease=anim::publishedBinding.load();
    Check(anim::AttachmentRole(primary.Address(),*lease)==anim::SeatRole::Local&&
          anim::AttachmentRole(replica.Address(),*lease)==anim::SeatRole::Partner&&
          anim::AttachmentRole(replica.Address()+32,*lease)==anim::SeatRole::Other,"only the two native handle targets enter player attachment work");
    Check(!anim::VerifiedPartner(primary.handle,replica.handle,place,7,100),"binding alone cannot certify movement readiness");
    anim::publishedBinding.load()->verified=100;
    Check(anim::VerifiedPartner(primary.handle,replica.handle,place,7,120)&&
          !anim::VerifiedPartner(replica.handle,primary.handle,place,7,120)&&
          !anim::VerifiedPartner(primary.handle,replica.handle,place,7,451),"readback belongs to one recent pair and scene");
    native::Write(replica.Address()+0x5239,std::uint8_t{1});
    Check(!anim::VerifiedPartner(primary.handle,replica.handle,place,7,120),"an appearance swap invalidates an earlier root readback");
    native::Write(replica.Address()+0x5239,std::uint8_t{});
    Check(anim::OwnedEncounterPartner(replica.handle,replica.Address(),place.start)&&
          !anim::OwnedEncounterPartner(primary.handle,primary.Address(),place.start)&&
          !anim::OwnedEncounterPartner(replica.handle,replica.Address(),place.start+1),"a guest hit needs the exact host-owned partner and encounter");
    std::future<bool> combatRead;
    bool immediate{};
    {
        std::lock_guard nativeDraw(anim::renderLock);
        combatRead=std::async(std::launch::async,[&]{return anim::OwnedEncounterPartner(replica.handle,replica.Address(),place.start);});
        immediate=combatRead.wait_for(std::chrono::seconds(2))==std::future_status::ready;
    }
    Check(combatRead.get()&&immediate,"a synchronous combat observation can verify ownership while a retail draw is in progress");
    {
        std::unique_lock drawing(anim::renderLock);std::unique_lock capturing(anim::ownerLock);
        auto heartbeat=std::async(std::launch::async,[&]{
            anim::Bind({primary.handle,replica.handle,place,7,55,150,Sample(4)});
            return anim::VerifiedPartner(primary.handle,replica.handle,place,7,150);
        });
        const bool ready=heartbeat.wait_for(std::chrono::seconds(2))==std::future_status::ready;
        drawing.unlock();capturing.unlock();
        Check(heartbeat.get()&&ready&&anim::publishedBinding.load()->presenceFrames.load()->priorAt==100,
              "routine heartbeat and actual placement proof remain available throughout both native presentation operations");
    }
    shared.actorAllowed=false;
    Check(!anim::VerifiedPartner(primary.handle,replica.handle,place,7,120)&&
          !anim::OwnedEncounterPartner(replica.handle,replica.Address(),place.start),"leave revokes both placement and combat before actor retirement");
    shared.actorAllowed=true;
    std::array<std::uintptr_t,32> controller{};
    const auto address=reinterpret_cast<std::uintptr_t>(controller.data());
    native::Write(replica.Address()+0x50c0,address);native::Write(address,native::game+0x2ca41e8);
    native::Write(address+0xb0,replica.handle.slot);native::Write(address+0xb8,replica.handle.generation);
    std::uintptr_t found{};
    Check(anim::PartnerController(primary.Address(),replica.Address(),found)&&found==address,"only the owned replica controller can be stopped");
    native::Write(primary.Address()+0x50c0,address);
    Check(!anim::PartnerController(primary.Address(),replica.Address(),found),"the local player's controller is protected");
    native::Write(primary.Address()+0x50c0,std::uintptr_t{});
    native::Write(address+0xb8,replica.handle.generation+1);
    Check(!anim::PartnerController(primary.Address(),replica.Address(),found),"a recycled controller is protected");
    anim::Bind({});
    Check(!anim::OwnedEncounterPartner(replica.handle,replica.Address(),place.start),"retiring a binding revokes its proof before either retail seat disappears");
    anim::Bind({primary.handle,replica.handle,place,7,55,100,Sample(0)});anim::publishedBinding.load()->verified=100;
    ++seats[1].generation;
    Check(anim::AttachmentRole(replica.Address(),*lease)==anim::SeatRole::Partner&&
          !anim::VerifiedPartner(primary.handle,replica.handle,place,7,120),"a matching callback address cannot bypass a recycled native seat");
    anim::Bind({});native::game=game;shared.actorAllowed=previouslyAllowed;
}
}
static void MovementUnits(){
    const Place place{123,456,3};
    movement_fixture::Wire(place);
    movement_fixture::ClockAndMotion(place,1000,5000);
    movement_fixture::ClockAndMotion(place,9000,1000);
    movement_fixture::Discontinuities(place);
    movement_fixture::VisualStorage(place);
    movement_fixture::VerifiedPostWork(place);
    movement_fixture::RigWorkload(place);
    movement_fixture::AttachmentCompletion(place);
    movement_fixture::Ownership(place);
}
