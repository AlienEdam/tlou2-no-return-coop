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
    rescue_trace::Bite patient{};
    unsigned patientSeat{};
    Id since{};
    static Id LayerId(const Request& r,unsigned role,Id actor,Id body){
        return ScanRole(r,role,actor,body,5,nullptr,true).value_or(tracks::Cursor{}).instance;
    }
    static auto Read(const Actor& actor,Id body,bool player,const char*& failed){
        return tracks::Current(actor,body,player,nullptr,&failed);
    }
    std::array<paired_down::RoleAsset,2> assets{};
    static standing::Resolution Resolve(const Request& r,unsigned role,Id actor,Id body,Id clip,bool hold){
        using namespace coop_revive_play::performers;
        const auto result=standing::Resolve(clip,[&](Id name){return LookupResident(body,name);},
            [&](const ClipCheck& c,unsigned& source,unsigned& target){
                return standing::Map(body,c,source,target,human_clip::retargetImage.load(),
                    tracks::memoryRead,human_clip::StockTables{});
            });
        const auto& c=result.first;
        history_log::Keep(history_log::Bite,"role resolution",
            "scope binding observed episode hit enemy role actor bodyTag struggle requested found artTag dataTag rig hierarchy source target self repeated mapping frames fpsBits secondsBits",
            {r.scope,r.binding,r.received,r.cue.episode,r.bite.hit,r.cue.move.ownerEnemy,role,actor,obs::Tag(body),
             hold,clip,c.found,obs::Tag(c.art),obs::Tag(c.data),c.bodyHierarchy,c.clipHierarchy,result.source,result.target,
             result.self,result.repeated,result.map,c.frames,c.fps,result.seconds},result.why);
        return result;
    }
    using Targets=std::array<standing::Resolution,2>;
    bool Rig(Id body,Id clip,float seconds,const Request& r,unsigned role,Id actor,const Targets* targets){
        const auto result=targets?(*targets)[role]:Resolve(r,role,actor,body,clip,false);
        const auto& c=result.first;
        const bool duration=bystander::Duration(result.seconds);
        const auto fit=result.Bound();
        const bool ok=duration&&std::abs(result.seconds-seconds)<.06f&&fit&&fit.requested==clip;
        assets[role]=ok?fit:paired_down::RoleAsset{};
        history_log::Keep(history_log::Bite,"resident",
            "scope binding episode hit local move enemy role actor bodyTag clip artTag found rig hierarchy frames fpsBits scriptBits residentBits nameMatch hierarchyMatch accepted observed",
            {r.scope,r.binding,r.cue.episode,r.bite.hit,r.local,r.cue.move.action,r.cue.move.ownerEnemy,role,actor,
             obs::Tag(body),clip,obs::Tag(c.art),c.found,c.bodyHierarchy,c.clipHierarchy,c.frames,c.fps,seconds,result.seconds,
             c.found==clip,c.bodyHierarchy&&c.bodyHierarchy==c.clipHierarchy,ok,r.received},
            *result.why?result.why:!duration?"duration out of range":!ok?"duration mismatch":"");
        return ok;
    }
    // The live struggle uses the registered role tracks, not the future
    // finisher's clips. The victim is slot 1 in the stock action.
    template<class Fit,class Current>
    bool Prepare(const Request& r,const std::array<Actor,2>& actors,const std::array<Id,2>& bodies,
                 Fit fit,Current current)const{
        const auto read=[&]{
            standing::Grip grip{};
            for(unsigned i=0;i<2;++i){
                const char* why{};
                const auto action=Read(actors[i],bodies[i],i==0,why);
                if(action){
                    grip.actions[i]=*action;
                    if(!vr::RoleClip(action->definition,1-i,grip.clips[i]))why="struggle role clip missing";
                }
                const auto& a=grip.actions[i];
                history_log::Keep(history_log::Bite,"struggle action",
                    "scope binding observed role actor bodyTag actionTag allocation move lineage step context clip",
                    {r.scope,r.binding,r.received,i,actors[i].id,obs::Tag(bodies[i]),obs::Tag(a.instance),a.generation,
                     a.name,obs::Tag(a.lineage.id),a.lineage.step,a.lineage.context,grip.clips[i]},why?why:"");
            }
            return grip;
        };
        Targets targets{};
        std::array<tracks::Cursor,2> first{};
        const auto layer=[&](unsigned i,Id clip){
            const bool again=first[i].instance!=0;
            // Measure both future assets even if a live cursor is missing.
            if(!again)targets[i]=Resolve(r,i,actors[i].id,bodies[i],r.cue.move.clips[i],false);
            const auto resolved=Resolve(r,i,actors[i].id,bodies[i],clip,true);
            auto hold=r;hold.cue.move=r.cast.move;hold.cue.move.clips[i]=clip;
            bool complete{};
            const auto cursor=ScanRole(hold,i,actors[i].id,bodies[i],again?7:6,&complete,false,resolved.Bound());
            if(!complete||!cursor||!resolved.Bound()||cursor->seconds!=resolved.seconds)return false;
            if(again)return first[i]==*cursor;
            first[i]=*cursor;
            return true;
        };
        const auto why=standing::Prepare(r.cast,read,layer,[&]{return fit(targets);},current);
        history_log::Keep(history_log::Bite,"struggle preparation",
            "scope binding observed player enemy hold accepted",
            {r.scope,r.binding,r.received,actors[0].id,actors[1].id,r.cast.move.action,!why},why?why:"");
        return !why;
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
        const auto& victim=actors[0];
        patient={{bodies[0],victim.handle.slot,victim.id,r.cue.episode,r.scope,victim.handle.generation},assets[0],until};
        patientSeat=r.local?0u:1u;
        rescue_trace::bite[patientSeat].store(patient);
        const auto& npc=actors[1];Id control{},rig{};
        if(!mem::Read(bodies[1]+0x1b8,control)||!control||!mem::Read(bodies[1]+0x1c0,rig)||!rig)return;
        finish::Watch w{r.scope,r.cue.episode,0,r.binding,0,assets[1].name,bodies[1],npc.id,
            npc.handle.slot,control,rig,npc.handle.generation,{},r.local,true};
        w.fit=assets[1];
        if(finish::ObserveBite(w,until))watching=w;
    }
    void Close(){
        if(patient.life.body){
            auto& slot=rescue_trace::bite[patientSeat];
            auto active=slot.load();
            if(active==patient)slot.compare_exchange_strong(active,{});
        }
        if(watching.scope)finish::EndBite(watching);
        *this={};
    }
    bool Visible(unsigned i,const Request& r,const Instance& token)const{
        if(i){
            const auto proof=finish::biteDraw.load();
            return watching.scope&&proof.watch==watching&&proof.frame>since&&watching.actor==token.body&&
                watching.entity==token.actor&&watching.handle==token.slot&&watching.generation==token.generation&&
                watching.fit==token.asset;
        }
        const auto seat=r.local?0u:1u;
        const auto seen=rescue_trace::visibleLayer[seat].load();
        return rescue_trace::Visible(seen,{token.body,token.slot,token.actor,r.cue.episode,r.scope,token.generation},
                                     since,token.asset,token.phase);
    }
};
