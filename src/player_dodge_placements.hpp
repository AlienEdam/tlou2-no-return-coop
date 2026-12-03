#pragma once
#include "tw_player_dodge_root.hpp"
#include <array>
#include <cmath>
#include <string>

namespace standalone::player_dodge_placements {
using Id=std::uint64_t;
using Point=std::array<float,3>;
struct Row {
    Id session{},scope{},episode{},opening{},lastMove{},firstMs{},lastMs{},frames{};
    Id animatedPairFrames{},actionHandleFrames{},independentSoloFrames{},ownerWorldFrames{};
    Point first{},last{};
    double peakSquared{};
};
struct History {std::array<Row,16> rows{};unsigned next{},count{};};
inline SRWLOCK lock=SRWLOCK_INIT;
inline History history;
inline std::atomic<Id> admitted{},ownerWorld{};

// Measured unparented native BoundFrame, after the SET passed readback. The
// status serializer copies under a separate lock; the render thread never waits.
inline void Note(Id session,const tw_player_dodge_root::Episode& move,Id now,const native_join::Body& actual){
    const bool witnessed=r97_melee::EnemyDirectedDodge(move.move);
    const bool locatorOnly=move.participants==tw_player_dodge_root::Participants::OwnerWorld;
    if(!witnessed&&!locatorOnly)return;
    if(witnessed)++admitted;
    if(locatorOnly)++ownerWorld;
    if(!TryAcquireSRWLockExclusive(&lock))return;
    constexpr unsigned capacity=static_cast<unsigned>(history.rows.size());
    auto* row=&history.rows[(history.next+capacity-1)%capacity];
    const Point point{actual.v[0],actual.v[1],actual.v[2]};
    if(!history.count||row->session!=session||row->scope!=move.scope||row->episode!=move.number){
        row=&history.rows[history.next];
        history.next=(history.next+1)%capacity;history.count=std::min(capacity,history.count+1);
        *row={};row->session=session;row->scope=move.scope;row->episode=move.number;
        row->opening=witnessed?move.move:r97_melee::PlayerDodgeRoot;
        row->firstMs=now;row->first=point;
    }
    row->lastMove=move.move;row->lastMs=now;row->last=point;++row->frames;
    if(move.participants==tw_player_dodge_root::Participants::ActionHandles)++row->actionHandleFrames;
    if(move.participants==tw_player_dodge_root::Participants::BothRows)++row->animatedPairFrames;
    if(move.participants==tw_player_dodge_root::Participants::IndependentSolo)++row->independentSoloFrames;
    if(locatorOnly)++row->ownerWorldFrames;
    const double dx=double(point[0])-row->first[0],dz=double(point[2])-row->first[2];
    row->peakSquared=std::max(row->peakSquared,dx*dx+dz*dz);
    ReleaseSRWLockExclusive(&lock);
}
inline std::string Status(){
    AcquireSRWLockShared(&lock);
    const auto snapshot=history;
    ReleaseSRWLockShared(&lock);
    std::string result=",\"witnessedDodgeLocatorFrames\":"+std::to_string(admitted.load())+
        ",\"ownerWorldDodgeLocatorFrames\":"+std::to_string(ownerWorld.load())+",\"witnessedDodgePlacements\":[";
    const auto point=[](const Point& p){return "["+std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2])+"]";};
    for(unsigned i=0;i<snapshot.count;++i){
        const auto& r=snapshot.rows[(snapshot.next+snapshot.rows.size()-snapshot.count+i)%snapshot.rows.size()];
        if(i)result+=',';
        result+="{\"session\":"+std::to_string(r.session)+",\"scope\":"+std::to_string(r.scope)+",\"episode\":"+std::to_string(r.episode)+
                ",\"opening\":\""+std::to_string(r.opening)+"\",\"lastMove\":\""+std::to_string(r.lastMove)+"\",\"firstTick\":"+std::to_string(r.firstMs)+
                ",\"lastTick\":"+std::to_string(r.lastMs)+",\"frames\":"+std::to_string(r.frames)+",\"first\":"+point(r.first)+
                ",\"last\":"+point(r.last)+",\"peakHorizontalMetres\":"+std::to_string(std::sqrt(r.peakSquared))+
                ",\"actionHandleFrames\":"+std::to_string(r.actionHandleFrames)+",\"animatedPairFrames\":"+std::to_string(r.animatedPairFrames)+
                ",\"independentSoloFrames\":"+std::to_string(r.independentSoloFrames)+",\"ownerWorldFrames\":"+std::to_string(r.ownerWorldFrames)+"}";
    }
    return result+"]";
}
}
