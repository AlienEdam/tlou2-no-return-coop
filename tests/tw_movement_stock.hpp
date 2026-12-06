#pragma once
// GPL-3.0, Twelve Weeks. Stock acceptance, fallback interpolation, and native call
// ordering below are extracted from winmm. Only the in-memory model and leaves
// used in this fixture are local. The separate C unit runs the original netsmooth.
#include "../tools/tw_movement_oracle.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tw_stock_reference {
using std::size_t;
struct PlayerNetState {
    float posX{},posY{},posZ{},rotX{},rotY{},rotZ{},rotW{};
    float animSpine[20]{};
    unsigned eventBytes{},weaponIk{};
};
struct NetPlayer {
    PlayerNetState stateOld{},stateNew{};
    bool hasState{},hasSequence{};
    uint32_t lastSequence{};
    float interpTimer{},interpDuration{.033f},lastPacketTime{};
    int netSlot{},npcSid{1};
    bool PushState(const PlayerNetState&,uint32_t,float);
    float InterpAlpha() const;
};
inline bool AllFinite(const float* p, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (!std::isfinite(p[i])) return false;
    return true;
}

inline bool IsUnitQuat(const float* q)
{
    if (!AllFinite(q, 4)) return false;
    const float len2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    return len2 > 0.81f && len2 < 1.21f;      // |q| in [0.9, 1.1]
}

float NetPlayer::InterpAlpha() const
{
    return (interpDuration > 0.0f)
        ? fminf(interpTimer / interpDuration, 1.0f)
        : 1.0f;
}

bool NetPlayer::PushState(const PlayerNetState& s, uint32_t sequence, float now)
{
    if (hasSequence) {
        int32_t delta = static_cast<int32_t>(sequence - lastSequence);
        if (delta <= 0) {
            if (delta > -1024)
                return false;
            lastSequence = sequence;
            stateOld = s;
            stateNew = s;
            stateNew.eventBytes = 0;
            interpTimer = 0.0f;
            lastPacketTime = now;
            hasState = true;
            return true;
        }
    }
    lastSequence = sequence;
    hasSequence = true;

    stateOld = stateNew;
    stateNew = s;
    stateNew.eventBytes = 0;

    interpTimer = 0.0f;
    if (lastPacketTime > 0.0f) {
        float measured = fminf(fmaxf(now - lastPacketTime, 0.008f), 0.2f);
        interpDuration = interpDuration * 0.8f + measured * 0.2f;
    }
    lastPacketTime = now;
    hasState = true;
    return true;
}

    static float Lerp(float a, float b, float t) { return a + (b - a) * t; }
struct Vector3 {float x,y,z;};
struct Quaternion {float x,y,z,w;};
struct Frame { Vector3 pos;Quaternion rot; };
struct Readback {
    double now{},sourceMs{};
    float oneWay{};
    float alpha{},animTarget{},ik{};
    float pos[3]{},rot[4]{},vec[20]{};
    bool placed{},buffered{},vectorsInterpolated{},targetValid{};
};
inline Readback view;
inline constexpr float kMaxExtrapolateAlpha=.7f;
namespace MEMORY {
inline Frame ALLOC_BOUND_FRAME(Vector3 position,Quaternion rotation){return {position,rotation};}
}
namespace LOCATOR {
inline void SET_OBJECT_LOCATOR(int,const Frame& fallback){
    view.pos[0]=fallback.pos.x;view.pos[1]=fallback.pos.y;view.pos[2]=fallback.pos.z;
    view.rot[0]=fallback.rot.x;view.rot[1]=fallback.rot.y;view.rot[2]=fallback.rot.z;view.rot[3]=fallback.rot.w;
    view.placed=true;
    view.buffered=tw_ref_draw(view.now,view.oneWay,view.alpha,view.pos,view.rot)!=0;
}
}
inline void NetApplyRemoteAnim(int,int,const float* raw){
    std::copy_n(raw,20,view.vec);
    view.vectorsInterpolated=tw_ref_vectors(view.now,view.vec)!=0;
}
inline void NetSetPuppetWeaponIk(int,float weight){view.ik=weight;}
inline bool Receive(NetPlayer& p,const PlayerNetState& sample,uint32_t seq,double now){
    if(!p.PushState(sample,seq,static_cast<float>(now*.001)))return false;
    tw_ref_state(seq,&p.stateNew.posX,&p.stateOld.posX,&p.stateNew.rotX,p.stateNew.animSpine,now);
    return true;
}
inline Readback ApplyRemote(NetPlayer& p,float dt,double now,float oneWay){
    view={};view.now=now;view.oneWay=oneWay;
    if(!p.hasState)return view;
    const auto& st=p.stateNew;
    const auto& prev=p.stateOld;
    // The intercepted locator calls InterpAlpha a second time after interpTimer += dt.
    view.alpha=p.interpDuration>0?std::min((p.interpTimer+dt)/p.interpDuration,1.0f):1.0f;
        // position / rotation interpolation
        p.interpTimer += dt;
        float a = p.InterpAlpha();

        auto posSane = [](const float* v) {
            return AllFinite(v, 3) &&
                v[0] > -1.0e6f && v[0] < 1.0e6f &&
                v[1] > -1.0e6f && v[1] < 1.0e6f &&
                v[2] > -1.0e6f && v[2] < 1.0e6f;
            };
        if (posSane(&st.posX) && IsUnitQuat(&st.rotX) &&
            posSane(&prev.posX) && IsUnitQuat(&prev.rotX)) {
            const float ax = fminf(a, kMaxExtrapolateAlpha);
            const float pos[3] = {
                Lerp(st.posX, st.posX + (st.posX - prev.posX), ax),
                Lerp(st.posY, st.posY + (st.posY - prev.posY), ax),
                Lerp(st.posZ, st.posZ + (st.posZ - prev.posZ), ax),
            };
            const float q[4] = { st.rotX, st.rotY, st.rotZ, st.rotW };

            LOCATOR::SET_OBJECT_LOCATOR(p.npcSid,
                MEMORY::ALLOC_BOUND_FRAME(Vector3{ pos[0], pos[1], pos[2] },
                    Quaternion{ q[0], q[1], q[2], q[3] }));
        }

        NetApplyRemoteAnim(p.netSlot, p.npcSid, st.animSpine);
        NetSetPuppetWeaponIk(p.netSlot, st.weaponIk * (1.0f / 255.0f));
    view.targetValid=tw_ref_clock(&view.sourceMs,&view.animTarget)!=0;
    return view;
}
}
