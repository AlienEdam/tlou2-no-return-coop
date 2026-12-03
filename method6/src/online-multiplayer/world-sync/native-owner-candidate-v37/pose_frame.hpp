#pragma once
#include <atomic>
#include "../../action-follow/owner_channel.hpp"
#include "../../action-follow/owner_ground.hpp"
#include "motion_state.hpp"
#include "player_reload.hpp"
#include <cstring>
#include <algorithm>
#include <cmath>
#include <limits>

namespace nr::fullpose {
constexpr unsigned MaxBones=512;
using Mask=std::array<std::uint64_t,MaxBones/64>;
using Matrix=std::array<float,16>;
inline constexpr Matrix IdentityMatrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
struct Rig {
    std::uint64_t look{},binding{};
    std::uint32_t skeleton{};
    std::uint16_t core{},count{};
    Digest topology{};
    bool operator==(const Rig&)const=default;
};
struct LocalBone {
    std::array<float,4> scale{1,1,1,0},rotation{0,0,0,1},position{0,0,0,1};
};
constexpr unsigned MaxProps=8;
#pragma warning(push)
#pragma warning(disable:4324)
struct Prop {std::uint64_t id{};Pose relative{};};
#pragma warning(pop)
static_assert(sizeof(LocalBone)==48);
// r57 Twelve Weeks aim spine (net-replication PlayerNetState.animSpine, anim-hooks.cpp hk_PostAnim): local rotations of joints
// 1-5 (spinea..neck), written onto the copy after PostAnimBlending.
inline constexpr unsigned SpineFirst=1,SpineJoints=5;
using Spine=std::array<std::array<float,4>,SpineJoints>;
#pragma warning(push)
#pragma warning(disable:4324)
struct Snapshot {
    owner::Sample header{};
    Rig rig{};
    Mask active{},modelActive{};
    Matrix skeletonRoot=IdentityMatrix;
    std::array<LocalBone,MaxBones> local{};
    // Final resolved bone transforms relative to this SAME snapshot's body.
    // This preserves post-IK offsets and avoids blending limbs along world arcs.
    std::array<Pose,MaxBones> relative{};
    std::array<Matrix,MaxBones> model{};
    std::uint16_t propCount{};
    std::array<Prop,MaxProps> props{};
    // Method6 r1: owner motion-match input values for this same sample.
    motion::State motion{};
    // r2: bones, masks and props omitted; the receiver animates natively.
    bool stateOnly{},replayRoot{},requireSolved{},hubMotion{};std::uint32_t replayAction{};
    // r57 Twelve Weeks state frame (their PlayerNetState beside the AnimCmd list): a replay-root frame (root, props, reload)
    // that may carry action 0, plus the owner's spine rotations and weapon-IK grip fade. No bones, masks or motion.
    bool twState{},spineValid{},gripValid{};Spine spine{};float grip{};
    std::uint32_t playerTable{};
    reload::Action reloadAction{};
    Clock receivedAt{}; // This receiver's clock at admission. Never serialized.
};
#pragma warning(pop)
inline bool Active(const Mask& mask,unsigned i){return i<MaxBones&&((mask[i/64]>>(i%64))&1)!=0;}
inline void Activate(Mask& mask,unsigned i){mask[i/64]|=std::uint64_t{1}<<(i%64);}
inline bool Unit(const std::array<float,4>& q){
    float n{};for(float v:q){if(!std::isfinite(v))return false;n+=v*v;}return n>.98f&&n<1.02f;
}
inline bool ValidTwState(const struct Snapshot& f);
inline bool ValidRig(const Rig& r){return r.look&&r.binding&&r.skeleton&&r.core&&r.core<=r.count&&r.count<=MaxBones
    &&std::any_of(r.topology.begin(),r.topology.end(),[](auto x){return x!=0;});}
inline bool ValidBone(const LocalBone& b){
    if(!Unit(b.rotation))return false;
    for(unsigned j=0;j<3;++j)if(!std::isfinite(b.scale[j])||std::fabs(b.scale[j])>16
        ||!std::isfinite(b.position[j])||std::fabs(b.position[j])>32)return false;
    return true;
}
inline bool ValidMatrix(const Matrix& m,float limit=32){
    for(unsigned j=0;j<16;++j)if(!std::isfinite(m[j])||std::fabs(m[j])>limit)return false;
    return std::fabs(m[3])+std::fabs(m[7])+std::fabs(m[11])<.001f&&std::fabs(m[15]-1)<.001f;
}
inline bool ValidStateOnly(const Snapshot& f){
    return ValidRig(f.rig)&&nr::Valid(f.header.body)&&Unit(f.header.body.rotation)&&(f.motion.flags&motion::Present)&&motion::Valid(f.motion);
}
inline bool ValidProps(const Snapshot& f){
    if(f.propCount>MaxProps)return false;
    for(unsigned i=0;i<f.propCount;++i){const auto& p=f.props[i];
        if(!p.id||!Unit(p.relative.rotation))return false;
        for(unsigned j=0;j<3;++j)if(!std::isfinite(p.relative.position[j])||std::fabs(p.relative.position[j])>32)return false;
        for(unsigned j=0;j<i;++j)if(f.props[j].id==p.id)return false;
    }
    return true;
}
inline bool ValidData(const Snapshot& f){
    if(!reload::Valid(f.reloadAction)||(f.reloadAction.id&&(!f.playerTable||f.stateOnly||(f.motion.flags&motion::Present))))return false;
    if(f.replayRoot)return !f.hubMotion&&(f.replayAction||f.twState)&&!f.requireSolved&&!f.stateOnly&&!f.motion.flags&&ValidRig(f.rig)&&nr::Valid(f.header.body)&&Unit(f.header.body.rotation)&&ValidProps(f)&&ValidTwState(f);
    if(f.twState||f.spineValid||f.gripValid)return false;
    if(f.hubMotion)return f.stateOnly&&!f.requireSolved&&ValidStateOnly(f)&&ValidProps(f);
    if(f.stateOnly)return ValidStateOnly(f);
    if(!ValidRig(f.rig)||!nr::Valid(f.header.body)||!Unit(f.header.body.rotation)||!ValidMatrix(f.skeletonRoot,1000000))return false;
    if(!ValidProps(f)||!motion::Valid(f.motion))return false;
    for(unsigned i=0;i<MaxBones;++i){
        if(i<f.rig.core&&(!Active(f.active,i)||!Active(f.modelActive,i)||!ValidBone(f.local[i])))return false;
        if(Active(f.modelActive,i)&&(i>=f.rig.count||!ValidMatrix(f.model[i])))return false;
        if(!Active(f.active,i))continue;
        if(i>=f.rig.count||!Unit(f.relative[i].rotation))return false;
        for(unsigned j=0;j<3;++j)if(!std::isfinite(f.relative[i].position[j])||std::fabs(f.relative[i].position[j])>32)return false;
    }
    return true;
}
inline bool Valid(const Snapshot& f){return owner::Valid(f.header)&&ValidData(f);}
inline bool ValidTwState(const Snapshot& f){
    if(!f.twState)return !f.spineValid&&!f.gripValid;
    if(f.spineValid)for(const auto& q:f.spine)if(!Unit(q))return false;
    return !f.gripValid||(std::isfinite(f.grip)&&f.grip>=0.0f&&f.grip<=1.0f);
}
// Shortest-path normalized lerp between two unit quaternions (r57 spine between two state frames).
inline std::array<float,4> Nlerp(const std::array<float,4>& a,const std::array<float,4>& b,float t){
    const float d=a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];const float s=d<0?-1.0f:1.0f;std::array<float,4> q{};float n{};
    for(unsigned i=0;i<4;++i){q[i]=std::lerp(a[i],s*b[i],t);n+=q[i]*q[i];}
    n=std::sqrt(n);if(!(n>1e-6f))return b;for(float& v:q)v/=n;return q;
}
inline std::array<float,4> Rotate(const std::array<float,4>& q,const std::array<float,4>& v){
    const std::array<float,4> p{v[0],v[1],v[2],0},inv{-q[0],-q[1],-q[2],q[3]};
    auto r=owner::Multiply(owner::Multiply(q,p),inv);r[3]=1;return r;
}
inline Pose Relative(const Pose& body,const Pose& world){
    const std::array<float,4> inverse{-body.rotation[0],-body.rotation[1],-body.rotation[2],body.rotation[3]};
    auto d=world.position;for(unsigned j=0;j<3;++j)d[j]-=body.position[j];
    return {Rotate(inverse,d),owner::Multiply(inverse,world.rotation)};
}
inline Pose World(const Pose& body,const Pose& relative){
    auto p=Rotate(body.rotation,relative.position);for(unsigned j=0;j<3;++j)p[j]+=body.position[j];
    return {p,owner::Multiply(body.rotation,relative.rotation)};
}
inline Matrix MatrixFrom(const Pose& p,const std::array<float,3>& scale={1,1,1}){
    Matrix m=IdentityMatrix;
    for(unsigned j=0;j<3;++j){std::array<float,4> axis{};axis[j]=1;const auto v=Rotate(p.rotation,axis);
        for(unsigned k=0;k<3;++k)m[j*4+k]=v[k]*scale[j];}
    for(unsigned j=0;j<3;++j)m[12+j]=p.position[j];return m;
}
inline bool Decompose(const Matrix& m,Pose& p,std::array<float,3>& scale){
    if(!ValidMatrix(m,1000000))return false;
    auto a=m;
    for(unsigned j=0;j<3;++j){
        scale[j]=std::sqrt(m[j*4]*m[j*4]+m[j*4+1]*m[j*4+1]+m[j*4+2]*m[j*4+2]);
        if(scale[j]<.0001f||scale[j]>32)return false;
        for(unsigned k=0;k<3;++k)a[j*4+k]/=scale[j];
    }
    // Fast SRT decomposition; the affine path below handles shear/reflection.
    for(unsigned j=0;j<3;++j)for(unsigned k=j+1;k<3;++k)
        if(std::fabs(a[j*4]*a[k*4]+a[j*4+1]*a[k*4+1]+a[j*4+2]*a[k*4+2])>.002f)return false;
    const float determinant=a[0]*(a[5]*a[10]-a[6]*a[9])-a[4]*(a[1]*a[10]-a[2]*a[9])+a[8]*(a[1]*a[6]-a[2]*a[5]);
    if(determinant<.99f)return false;
    auto& q=p.rotation;const float trace=a[0]+a[5]+a[10];
    if(trace>0){const float s=std::sqrt(trace+1)*2;q={(a[6]-a[9])/s,(a[8]-a[2])/s,(a[1]-a[4])/s,.25f*s};}
    else if(a[0]>a[5]&&a[0]>a[10]){const float s=std::sqrt(1+a[0]-a[5]-a[10])*2;q={.25f*s,(a[4]+a[1])/s,(a[8]+a[2])/s,(a[6]-a[9])/s};}
    else if(a[5]>a[10]){const float s=std::sqrt(1+a[5]-a[0]-a[10])*2;q={(a[4]+a[1])/s,.25f*s,(a[9]+a[6])/s,(a[8]-a[2])/s};}
    else {const float s=std::sqrt(1+a[10]-a[0]-a[5])*2;q={(a[8]+a[2])/s,(a[9]+a[6])/s,.25f*s,(a[1]-a[4])/s};}
    p.position={m[12],m[13],m[14],1};return Unit(q);
}
struct Affine {
    Pose rigid{};
    // QR decomposition: a proper rotation times an upper triangular matrix.
    // Signed Z scale carries reflection; XY/XZ/YZ carry hierarchy shear.
    std::array<float,6> upper{}; // XX, YY, ZZ, XY, XZ, YZ
};
inline bool DecomposeAffine(const Matrix& m,Affine& out){
    if(!ValidMatrix(m,1000000))return false;
    using Axis=std::array<double,3>;
    const auto dot=[](const Axis& a,const Axis& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    const Axis a{m[0],m[1],m[2]},b{m[4],m[5],m[6]},c{m[8],m[9],m[10]};
    const double xx=std::sqrt(dot(a,a));if(xx<.000001)return false;
    Axis x=a;for(auto& v:x)v/=xx;
    const double xy=dot(x,b);Axis y=b;for(unsigned j=0;j<3;++j)y[j]-=x[j]*xy;
    const double yy=std::sqrt(dot(y,y));if(yy<.000001)return false;
    for(auto& v:y)v/=yy;
    const Axis z{x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]};
    const double xz=dot(x,c),yz=dot(y,c),zz=dot(z,c);
    Matrix rotation=IdentityMatrix;
    for(unsigned j=0;j<3;++j){rotation[j]=static_cast<float>(x[j]);rotation[4+j]=static_cast<float>(y[j]);
        rotation[8+j]=static_cast<float>(z[j]);rotation[12+j]=m[12+j];}
    std::array<float,3> unused{};if(!Decompose(rotation,out.rigid,unused))return false;
    out.upper={static_cast<float>(xx),static_cast<float>(yy),static_cast<float>(zz),
        static_cast<float>(xy),static_cast<float>(xz),static_cast<float>(yz)};return true;
}
inline Matrix MatrixFromAffine(const Affine& a){
    const auto r=MatrixFrom(a.rigid);auto m=r;const auto& u=a.upper;
    for(unsigned j=0;j<3;++j){m[j]=r[j]*u[0];m[4+j]=r[j]*u[3]+r[4+j]*u[1];
        m[8+j]=r[j]*u[4]+r[4+j]*u[5]+r[8+j]*u[2];}
    return m;
}
inline bool BlendMatrix(const Matrix& a,const Matrix& b,float t,Matrix& out){
    if(!std::isfinite(t)||t<0||t>1||!ValidMatrix(a,1000000)||!ValidMatrix(b,1000000))return false;
    if(a==b||t==0){out=a;return true;}if(t==1){out=b;return true;}
    Pose x,y;std::array<float,3> sx{},sy{};
    if(Decompose(a,x,sx)&&Decompose(b,y,sy)){
        for(unsigned j=0;j<3;++j)sx[j]=std::lerp(sx[j],sy[j],t);
        out=MatrixFrom(owner::BlendPose(x,y,t),sx);return true;
    }
    Affine ax,ay;
    if(DecomposeAffine(a,ax)&&DecomposeAffine(b,ay)){
        ax.rigid=owner::BlendPose(ax.rigid,ay.rigid,t);
        for(unsigned j=0;j<6;++j)ax.upper[j]=std::lerp(ax.upper[j],ay.upper[j],t);
        out=MatrixFromAffine(ax);if(ValidMatrix(out,1000000))return true;
    }
    // Degenerate bone transforms have no unique rotation. Interpolate only
    // that matrix, preserving affine structure and exact endpoints. Never hold
    // the entire moving character because one extra bone collapses an axis.
    for(unsigned j=0;j<16;++j)out[j]=std::lerp(a[j],b[j],t);
    return true;
}
inline bool SameSession(const Snapshot& a,const Snapshot& b){return a.header.boot==b.header.boot
    &&a.header.epoch==b.header.epoch&&a.header.echoBoot==b.header.echoBoot&&a.header.ackEpoch==b.header.ackEpoch
    &&a.header.scene==b.header.scene;}
inline bool Blend(const Snapshot& a,const Snapshot& b,float t,Snapshot& out){
    if(a.replayRoot||b.replayRoot){
        out=a;out.header.body=owner::BlendPose(a.header.body,b.header.body,t);
        if(a.twState&&b.twState){ // r57: spine and grip between the two state frames
            if(a.spineValid&&b.spineValid)for(unsigned j=0;j<SpineJoints;++j)out.spine[j]=Nlerp(a.spine[j],b.spine[j],t);
            else if(b.spineValid&&t>=0.5f){out.spine=b.spine;out.spineValid=true;}
            if(a.gripValid&&b.gripValid)out.grip=std::lerp(a.grip,b.grip,t);
            else if(b.gripValid&&t>=0.5f){out.grip=b.grip;out.gripValid=true;}
        }
        if(a.replayRoot&&b.replayRoot&&a.replayAction==b.replayAction&&a.playerTable==b.playerTable&&a.reloadAction.id==b.reloadAction.id&&a.reloadAction.weapon==b.reloadAction.weapon){
            reload::Blend(a.reloadAction,b.reloadAction,t,out.reloadAction);
            for(unsigned i=0;i<a.propCount;++i)for(unsigned j=0;j<b.propCount;++j)if(a.props[i].id==b.props[j].id)
                out.props[i].relative=owner::BlendPose(a.props[i].relative,b.props[j].relative,t);
        }
        return true;
    }
    if(a.hubMotion!=b.hubMotion||(a.hubMotion&&a.replayAction!=b.replayAction)||a.stateOnly!=b.stateOnly||a.playerTable!=b.playerTable||a.reloadAction.id!=b.reloadAction.id
        ||a.reloadAction.weapon!=b.reloadAction.weapon){out=a;return false;}
    out=a;out.header.body=owner::BlendPose(a.header.body,b.header.body,t);
    reload::Blend(a.reloadAction,b.reloadAction,t,out.reloadAction);
    if(a.stateOnly){
        if(a.hubMotion){
            for(unsigned i=0;i<a.propCount;++i)for(unsigned j=0;j<b.propCount;++j)if(a.props[i].id==b.props[j].id)
                out.props[i].relative=owner::BlendPose(a.props[i].relative,b.props[j].relative,t);
        }
        const auto& from=a.motion;
        const auto& to=b.motion;
        // Changes of motion set, context, or facing validity belong to the owner sample boundary.
        if(from.flags!=to.flags || from.motionSet!=to.motionSet || from.context!=to.context)
            return true;
        float alignment=0.0f;
        for(unsigned axis=0;axis<3;++axis)
            alignment+=from.desired[axis]*to.desired[axis];
        if(alignment<0.0f)return true; // Preserve a discrete reversal instead of inventing an idle pose.
        if(t>0)out.receivedAt=(std::max)(a.receivedAt,b.receivedAt);
        for(unsigned axis=0;axis<3;++axis)
            out.motion.desired[axis]=std::lerp(from.desired[axis],to.desired[axis],t);
        out.motion.speedScale=std::lerp(from.speedScale,to.speedScale,t);
        // The fourth lane, facing, camera, and keys retain the earlier sample's values.
        // State-only packets contain no skeletal or attachment payload to blend.
        return true;
    }
    if(t>0&&a.reloadAction.id)out.receivedAt=(std::max)(a.receivedAt,b.receivedAt);
    if(!BlendMatrix(a.skeletonRoot,b.skeletonRoot,t,out.skeletonRoot)){out=a;return false;}
    for(unsigned i=0;i<a.rig.count;++i)if(Active(a.modelActive,i)&&Active(b.modelActive,i))
        if(!BlendMatrix(a.model[i],b.model[i],t,out.model[i])){out=a;return false;}
    for(unsigned i=0;i<a.rig.core;++i){
        for(unsigned j=0;j<3;++j){
            out.local[i].scale[j]+=(b.local[i].scale[j]-a.local[i].scale[j])*t;
            out.local[i].position[j]+=(b.local[i].position[j]-a.local[i].position[j])*t;
        }
        out.local[i].rotation=owner::BlendRotation(a.local[i].rotation,b.local[i].rotation,t);
    }
    for(unsigned i=0;i<a.rig.count;++i)if(Active(a.active,i)&&Active(b.active,i))
        out.relative[i]=owner::BlendPose(a.relative[i],b.relative[i],t);
    for(unsigned i=0;i<a.propCount;++i)for(unsigned j=0;j<b.propCount;++j)if(a.props[i].id==b.props[j].id)
        out.props[i].relative=owner::BlendPose(a.props[i].relative,b.props[j].relative,t);
    // Extra bones appear/disappear only at frame boundaries; never invent a
    // transform from an inactive/uninitialized buffer.
    return true;
}
// dev31: the playback delay adapts to the connection. dev30 played every frame 67 ms behind the fastest frame of
// the whole session, so any frame more than 34 ms later than that one left nothing to blend toward: the pose
// held, then jumped (42% of game frames in the dev12 test). Now the delay is taken over the last two seconds:
// the fastest frame there, plus how late nine in ten of the others came, plus one frame interval and a margin,
// kept between 50 and 250 ms. Frames over 200 ms late are a stall, not jitter, and don't raise it. The delay
// moves by at most 5% of the time passing, so playback runs slightly slow or fast instead of jumping.
// r66: with PoseEveryFrame the sender's interval, not 33 ms, sets the playback delay (Twelve Weeks: 25 ms behind the newest).
inline std::atomic<bool> receiveEveryFrame{};
inline constexpr Clock EveryFrameMinBufferMs=25;
class Timeline {
    std::array<Snapshot,8> frames_{};std::size_t count_{};
    Clock frameMs_{};
    struct Arrival {Clock at{};std::int64_t latency{};};
    std::array<Arrival,64> arrivals_{};std::size_t arrivalCount_{},arrivalNext_{};
    std::int64_t windowMin_{},desiredLag_{};double lag_{};bool lagSet_{};
    Clock lastTarget_{},lastEvaluated_{};
    std::uint64_t highSequence_{};
    unsigned buffer_{},desiredBuffer_{};
    // Receiver time minus capture time per frame: the two PCs' clocks differ by a constant the minimum removes.
    void Plan(Clock now){
        std::int64_t fastest=(std::numeric_limits<std::int64_t>::max)();
        const auto inWindow=[&](const Arrival& a){return a.at<=now&&now-a.at<=WindowMs;};
        for(std::size_t i=0;i<arrivalCount_;++i)if(inWindow(arrivals_[i]))fastest=(std::min)(fastest,arrivals_[i].latency);
        std::array<std::int64_t,64> late{};std::size_t n{};
        for(std::size_t i=0;i<arrivalCount_;++i)if(inWindow(arrivals_[i])){
            const auto l=arrivals_[i].latency-fastest;if(l<=static_cast<std::int64_t>(StallMs))late[n++]=l;
        }
        std::int64_t p90{};
        if(n){const auto k=(std::min)(n-1,n*9/10);std::nth_element(late.begin(),late.begin()+k,late.begin()+n);p90=late[k];}
        const bool every=receiveEveryFrame.load(std::memory_order_relaxed);
        std::int64_t frame=FrameMs;
        if(every&&count_>=2){ // median sender interval over the kept frames (the newest one is not kept yet)
            std::array<std::int64_t,8> d{};std::size_t m{};
            for(std::size_t i=0;i+1<count_;++i)d[m++]=static_cast<std::int64_t>(frames_[i+1].header.captured)-static_cast<std::int64_t>(frames_[i].header.captured);
            std::nth_element(d.begin(),d.begin()+m/2,d.begin()+m);frame=std::clamp<std::int64_t>(d[m/2],8,FrameMs);
        }
        frameMs_=static_cast<Clock>(frame);
        // The 8 kept frames cover 8 intervals: at per-frame rates (~11-16 ms) a delay above 6 of them would play from before
        // the oldest kept frame, so it is capped there (r65's 30 Hz frames covered 267 ms, more than MaxBufferMs).
        const std::int64_t ceiling=every?(std::max)(static_cast<std::int64_t>(EveryFrameMinBufferMs),(std::min)(static_cast<std::int64_t>(MaxBufferMs),frame*6)):MaxBufferMs;
        const auto buffer=std::clamp<std::int64_t>(p90+frame+MarginMs,every?static_cast<std::int64_t>(EveryFrameMinBufferMs):MinBufferMs,ceiling);
        windowMin_=fastest;desiredLag_=fastest+buffer;desiredBuffer_=static_cast<unsigned>(buffer);
        if(!lagSet_){lag_=static_cast<double>(desiredLag_);lagSet_=true;}
    }
public:
    static constexpr Clock MinBufferMs=50,MaxBufferMs=250,FrameMs=33,MarginMs=8,WindowMs=2000,StallMs=200,MaxGapMs=150;
    static constexpr double SlewPerMs=.05;
    std::uint64_t accepted{},rejected{},discontinuities{};
    void Reset(){count_=0;arrivalCount_=arrivalNext_=0;windowMin_=desiredLag_=0;lag_=0;lagSet_=false;lastTarget_=lastEvaluated_=0;highSequence_=0;buffer_=desiredBuffer_=0;}
    unsigned BufferMs()const{return buffer_;}
    unsigned FrameIntervalMs()const{return static_cast<unsigned>(frameMs_);} // r66: the interval the buffer was sized for        // the delay as last evaluated, above the fastest recent frame
    unsigned DesiredBufferMs()const{return desiredBuffer_;}
    bool Push(const Snapshot& f,Clock now){
        if(!Valid(f)||now>(1ull<<53)||(count_&&!SameSession(frames_[count_-1],f))){++rejected;return false;}
        // Complete frames are latest-wins. Reordered fragments are assembled,
        // but a completed older frame must never rewind a stopped character.
        if(count_&&(f.header.sequence<=highSequence_||f.header.captured<=frames_[count_-1].header.captured)){
            ++rejected;return false;
        }
        arrivals_[arrivalNext_]={now,static_cast<std::int64_t>(now)-static_cast<std::int64_t>(f.header.captured)};
        arrivalNext_=(arrivalNext_+1)%arrivals_.size();arrivalCount_=(std::min)(arrivalCount_+1,arrivals_.size());
        Plan(now);
        highSequence_=f.header.sequence;
        if(count_==frames_.size()){std::move(frames_.begin()+1,frames_.end(),frames_.begin());--count_;}
        frames_[count_++]=f;++accepted;return true;
    }
private:
    struct Bracket {std::size_t index{};float fraction{};bool cut{};Clock target{};double lag{};};
    bool Locate(Clock now,Bracket& view)const{
        if(!count_||now>(1ull<<53))return false;
        view.lag=lag_;
        if(lastEvaluated_&&now>lastEvaluated_){
            const double step=SlewPerMs*static_cast<double>(now-lastEvaluated_);
            view.lag+=std::clamp(static_cast<double>(desiredLag_)-lag_,-step,step);
        }
        const auto mapped=static_cast<std::int64_t>(now)-static_cast<std::int64_t>(std::llround(view.lag));
        if(mapped<0||static_cast<Clock>(mapped)<frames_[0].header.captured)return false;
        view.target=(std::max)(lastTarget_,static_cast<Clock>(mapped));
        while(view.index+1<count_&&frames_[view.index+1].header.captured<=view.target)++view.index;
        const auto& a=frames_[view.index];view.cut=view.index+1==count_;
        if(!view.cut){
            const auto& b=frames_[view.index+1];
            view.cut=a.rig!=b.rig||b.header.captured-a.header.captured>MaxGapMs||Distance2(a.header.body,b.header.body)>64
                ||(!(a.replayRoot||b.replayRoot)&&(a.stateOnly!=b.stateOnly||a.playerTable!=b.playerTable||a.reloadAction.id!=b.reloadAction.id||a.reloadAction.weapon!=b.reloadAction.weapon));
            if(!view.cut)view.fraction=static_cast<float>(view.target-a.header.captured)/static_cast<float>(b.header.captured-a.header.captured);
        }
        return true;
    }
public:
    bool Evaluate(Clock now,Snapshot& out,bool& held){
        Bracket view{};const bool located=Locate(now,view);
        if(!count_||now>(1ull<<53))return false;
        lag_=view.lag;lastEvaluated_=(std::max)(lastEvaluated_,now);
        buffer_=static_cast<unsigned>((std::max)(0.0,lag_-static_cast<double>(windowMin_)));
        if(!located)return false;
        lastTarget_=view.target;const auto& a=frames_[view.index];held=view.cut;
        if(held)out=a;else held=!Blend(a,frames_[view.index+1],view.fraction,out);
        return true;
    }
    // Animation and IK callbacks sample the same sender time without advancing the body clock or copying bone arrays.
    Clock PlayerTime(Clock now,std::uint64_t epoch,const SceneIdentity& scene,bool visualGap=false)const{
        Bracket view{};if(!Locate(now,view))return 0;
        const auto& a=frames_[view.index];if(a.header.ackEpoch!=epoch||a.header.scene!=scene||!reload::Fresh(now,a.receivedAt))return 0;
        // A second, read-only clock is available only at the tail of this replica's buffer.
        // A scene cut, teleport or a future incompatible frame still uses its authoritative boundary.
        if(visualGap)return view.index+1==count_?(std::min)(view.target,a.header.captured+Clock{100}):0;
        return view.cut?a.header.captured:view.target;
    }
    bool ReloadAt(Clock now,std::uint64_t epoch,const SceneIdentity& scene,const Rig& rig,std::uint32_t table,
            const reload::Action& expected,reload::Action& out)const{
        Bracket view{};if(!Locate(now,view))return false;
        const auto& a=frames_[view.index];
        if(!expected.id||a.header.ackEpoch!=epoch||a.header.scene!=scene||a.rig!=rig||a.playerTable!=table
            ||a.reloadAction.id!=expected.id||a.reloadAction.weapon!=expected.weapon)return false;
        Clock arrival=a.receivedAt;out=a.reloadAction;
        if(!view.cut&&view.fraction>0){const auto& b=frames_[view.index+1];
            if(a.replayAction==b.replayAction&&a.playerTable==b.playerTable&&a.reloadAction.id==b.reloadAction.id&&a.reloadAction.weapon==b.reloadAction.weapon){
                reload::Blend(a.reloadAction,b.reloadAction,view.fraction,out);arrival=(std::max)(arrival,b.receivedAt);}}
        return reload::Fresh(now,arrival);
    }
};
}
