#pragma once
#include "../src/bystander_clips.hpp"
#include "../src/lib/run-join/encounter-start/pins.hpp"

// Compile the native start and its binding checks against offline engine calls.
// The rejected row, seats, actor generations, reference solve and dispatch are real.
namespace saved_action_tests {
namespace g=standalone::grapple_rescue;
namespace successors=g::successors;
namespace bystander=standalone::bystander;
namespace pair_alignment=standalone::pair_alignment;
using g::Id, g::Cast, g::Pose, g::NativeSync, g::Action, g::Struggle, g::Move, g::observerSync;
using g::SavedPlayerReference, g::IssueSavedPlayerAction;

enum class Change { None, Binding, Position, SecondQuery };
struct Sample {
    const Cast& cast;
    const Move& move;
    bool local;
    Change change;
    Pose body,offset;
    unsigned reads{},queries{},calls{};
    bool scoped{};
};
inline Sample* sample{};
inline Id runtimeScope{};
namespace pd {
inline std::optional<Action> StageController(const g::Actor&,Id){return Action{};}
inline bool ReadPlacementBody(Id body,Pose& pose){
    auto& s=*sample;
    Check(body==s.cast.body[1],"read the saved body on its assigned seat");
    pose=s.body;
    if(++s.reads==2&&s.change==Change::Position)pose.position[0]+=.05f;
    return true;
}
}
struct Script {
    void* context{};
    float Seconds(Id actor,Id clip)const{
        return actor==sample->cast.actor[1].id&&clip==sample->move.clips[1]?1.f:0.f;
    }
    std::optional<float> CurrentPhase(Id,Id)const{return {};}
    bool Aligned(Id actor,Id clip,const Pose& reference,float phase,Pose& out)const{
        auto& s=*sample;
        Check(Seconds(actor,clip)&&phase==0.f,"align the saved track at its first sample");
        if(++s.queries==2){
            if(s.change==Change::SecondQuery)return false;
            if(s.change==Change::Binding)
                r21_enemy_evaluation_fixture::Store(s.cast.body[1]+0x94,s.cast.actor[1].handle.generation+1);
        }
        out=bystander::Compose(reference,s.offset);
        return true;
    }
};
namespace tw_player_inputs::detail {
inline bool IsLocalContext(Id body){return body==sample->cast.body[1]&&(sample->local||sample->scoped);}
}
namespace equipment {
struct Context {};
inline void InScope(Context&,Id body,auto invoke){
    Check(!sample->local&&body==sample->cast.body[1],"scope the remote saved player");
    sample->scoped=true;invoke();sample->scoped=false;
}
}
namespace enemies {
struct Game {
    void* context;
    bool Faulted()const{return false;}
    Id Call(const encounter_start_pin::Target& target,size_t count,const Id* args)const{
        auto& s=*sample;
        ++s.calls;
        const auto* script=successors::victimScript.Current();
        Check(std::string_view(target.name)=="start-melee-action"&&count==8&&script&&script->arguments==args&&
              script->localVictim==s.local&&args[0]==s.cast.actor[1].id&&args[1]==s.cast.actor[2].id&&
              args[2]==s.move.victim&&args[3],"submit the saved player, grabber, authored move and locator");
        // The submitted locator lives on the start function's stack. Read it here.
        bystander::clips::BoundFrame frame{};
        Check(g::mem::Read(args[3],frame)&&!frame.binding&&
              pair_alignment::SamePlayerPose(bystander::Compose(frame.local,s.offset),s.body),
              "fourth argument restores the saved position and heading at phase zero");
        return 1;
    }
};
inline struct Book {bool TrialView(Id,Id)const{return true;}} book;
}
inline bool SameRescueLife(bool current,const nr_enemy::Link&,const g::Target&){return current;}
inline Cast ResolveCast(void*,const nr_enemy::Link&,const g::Target&,bool){return sample->cast;}
namespace r97_melee {inline bool SameRoute(const nr_enemy::Link&,Id,Id){return true;}}
namespace turn {inline void Capture(const Cast&,const g::Attempt&,bool,bool,const char*,Id=0){}}

#include <saved_action_start.inl>

inline void Run(const successors::VictimRetry& retry,const Move& move){
    const auto& owner=retry.owner;
    const auto& cast=owner->cast;
    const bool local=!owner->reverse;
    runtimeScope=owner->scope;
    const auto pose=[](float x,float y,float z,float yaw){
        const float half=yaw*std::numbers::pi_v<float>/360.f;
        return Pose{{x,y,z,1},{0,std::sin(half),0,std::cos(half)}};
    };
    for(auto change:{Change::None,Change::Binding,Change::Position,Change::SecondQuery}){
        Sample s{cast,move,local,change,pose(-414,14.7f,-155,local?132.f:351.f),pose(.24f,.12f,-.68f,179.f)};
        sample=&s;
        bool issued=false;
        nr_enemy::Link link{};link.host=true;
        saved_action_tests::StartVictimSolo({},link,owner,local,true,owner->struggle,move,0,owner->through,issued,&retry);
        sample=nullptr;
        if(change==Change::Binding){
            Check(!cast.Bound(local),"saved life changed after the first body read");
            r21_enemy_evaluation_fixture::Store(cast.body[1]+0x94,cast.actor[1].handle.generation);
        }
        const bool success=change==Change::None;
        Check(s.queries==2&&s.reads==((success||change==Change::Position)?2u:1u)&&
              s.calls==(success?1u:0u)&&issued==success&&retry.CurrentSource(),
              "only a stable binding, stationary body and two successful alignments may issue a start");
    }
}
}
