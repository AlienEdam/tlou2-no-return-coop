// SPDX-License-Identifier: GPL-3.0-only
// The ordinary VM owns the probes. No placement, rotation or AI command is
// issued here. A missing previous-frame ticket cannot certify another path.
namespace finish=::standalone::rendered_native::runner_finish_draw;
struct StandingScene {
    using Pose=bystander::Pose;
    using Game=encounter_spawn::Game;
    using Point=encounter_spawn::Point;
    using Paths=std::array<std::array<Pose,5>,2>;
    struct Segment {
        Game::RescuePath path{};
        encounter_spawn::physics::CastTicket ground{};
    };
    std::array<std::array<Segment,4>,2> tests{};
    Request asked{};
    std::array<Id,2> lives{};
    Paths measured{};
    finish::Watch watching{};
    Id since{};
    static Id LayerId(const Request& r,unsigned role,Id actor,Id body){
        return ScanRole(r,role,actor,body,5,nullptr,true).value_or(tracks::Cursor{}).instance;
    }
    static auto Read(const Actor& actor,Id body,bool player,const char*& failed){
        return tracks::Current(actor,body,player,nullptr,&failed);
    }
    static bool Rig(Id body,Id clip,float seconds,const Request& r,unsigned role,Id actor){
        const auto c=coop_revive_play::performers::LookupResident(body,clip);
        const bool duration=bystander::Duration(c.seconds);
        const bool ok=duration&&std::abs(c.seconds-seconds)<.06f;
        history_log::Keep(history_log::Bite,"resident",
            "scope binding episode hit local move enemy role actor bodyTag clip artTag found rig hierarchy frames fpsBits scriptBits residentBits nameMatch hierarchyMatch accepted",
            {r.scope,r.binding,r.cue.episode,r.bite.hit,r.local,r.cue.move.action,r.cue.move.ownerEnemy,role,actor,
             obs::Tag(body),clip,obs::Tag(c.art),c.found,c.bodyHierarchy,c.clipHierarchy,c.frames,c.fps,seconds,c.seconds,
             c.found==clip,c.bodyHierarchy&&c.bodyHierarchy==c.clipHierarchy,ok},
            *c.why?c.why:!duration?"duration out of range":!ok?"duration mismatch":"");
        return ok;
    }
    static Point Floor(const Pose& p){return {p.position[0],p.position[1],p.position[2]};}
    FitResult Clearance(void* context,const Request& r,const std::array<Id,2>& bodies,const Paths& paths){
        namespace physics=encounter_spawn::physics;
        const Game game{context};
        if(!encounter_spawn::available||!context){ObserveRole(r,2,"scene unavailable",unsigned(FitResult::Refuse));return FitResult::Refuse;}
        const bool prepared=r.local&&!asked.bite.at&&asked.scope==r.scope&&asked.binding==r.binding&&
            asked.cast==r.cast&&asked.cue.move==r.cue.move;
        if(!r.bite.at||(!prepared&&!asked.Same(r))||lives!=bodies){
            asked={};tests={};
            for(unsigned i=0;i<2;++i){
                Id actor{};
                if(!mem::Read(bodies[i]+0xc0,actor)||!actor){ObserveRole(r,i,"actor absent",unsigned(FitResult::Refuse));return FitResult::Refuse;}
                for(unsigned j=0;j<4;++j){
                    auto& step=tests[i][j];
                    const auto a=Floor(paths[i][j]),b=Floor(paths[i][j+1]);
                    Point floor{};
                    if(!game.Project(encounter_spawn::Boss,b,floor)||!encounter_spawn::Near(b,floor,.12f,.16f)||
                       !game.ProbeRescue(a,b,step.path,actor)||
                       !game.CastGround({b.x,b.y+.45f,b.z},{b.x,b.y-.45f,b.z},actor,step.ground))
                        {ObserveRole(r,i,"ground probe",unsigned(FitResult::Refuse));return FitResult::Refuse;}
                }
            }
            asked=r;lives=bodies;measured=paths;
            {ObserveRole(r,2,"survey started",unsigned(FitResult::Wait));return FitResult::Wait;}
        }
        for(unsigned i=0;i<2;++i){
            for(unsigned j=0;j<5;++j)
                if(!pair_alignment::SamePlayerPose(measured[i][j],paths[i][j],.08f*.08f,.9961947f))
                    {ObserveRole(r,i,"pose drift",unsigned(FitResult::Refuse));return FitResult::Refuse;}
            for(auto& step:tests[i]){
                const auto result=game.PollRescue(step.path);
                if(result==encounter_spawn::Clearance::Pending){ObserveRole(r,i,"path pending",unsigned(FitResult::Wait));return FitResult::Wait;}
                float fraction{};Id entity{};
                if(result!=encounter_spawn::Clearance::Clear||
                   game.GroundHit(step.ground,fraction,entity)!=physics::PhysicsPhase::Previous||
                   std::abs((fraction-.5f)*.9f)>.16f){ObserveRole(r,i,"footing",unsigned(FitResult::Refuse));return FitResult::Refuse;}
            }
        }
        {ObserveRole(r,2,"clear",unsigned(FitResult::Clear));return FitResult::Clear;}
    }
    void Watch(const Request& r,const std::array<Actor,2>& actors,const std::array<Id,2>& bodies,Id until){
        since=rendered_native::RenderFrame();
        const auto& npc=actors[1];Id control{},rig{};
        if(!mem::Read(bodies[1]+0x1b8,control)||!control||!mem::Read(bodies[1]+0x1c0,rig)||!rig)return;
        finish::Watch w{r.scope,r.cue.episode,0,r.binding,0,standingClips[1],bodies[1],npc.id,
            npc.handle.slot,control,rig,npc.handle.generation,{},r.local,true};
        if(finish::ObserveBite(w,until))watching=w;
    }
    void Close(){
        if(watching.scope)finish::EndBite(watching);
        *this={};
    }
    bool Visible(unsigned i,const Request& r,const Instance& token)const{
        if(i){
            const auto proof=finish::biteDraw.load();
            return watching.scope&&proof.watch==watching&&proof.frame>since&&watching.actor==token.body;
        }
        const auto seat=r.local?0u:1u;
        const auto seen=rescue_trace::visibleLayer[seat].load();
        const auto& life=seen.life;
        return seen.frame>since&&life.episode==r.cue.episode&&life.scope==r.scope&&life.body==token.body&&
            life.actor==token.actor&&life.slot==token.slot&&life.generation==token.generation&&
            seen.layer.clip==standingClips[0]&&std::abs(seen.layer.phase-token.phase)<.10f;
    }
};
