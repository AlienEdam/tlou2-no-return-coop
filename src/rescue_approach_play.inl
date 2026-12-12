// Included in grapple_rescue, on the physical helper's idle script callback.
struct ApproachMovement {
    Attempt id{};
    Cast cast{};
    Family family{};
    Pose origin{},target{},last{};
    encounter_spawn::Game::RescuePath path{};
    Id started{},lastFrame{};
};
inline ApproachMovement approachMove;

inline encounter_spawn::Point ApproachPoint(const Pose& pose){
    return {pose.position[0],pose.position[1],pose.position[2]};
}

inline void AdvanceApproach(const Script& api,const Message& request,const Message& offer,Id now){
    auto& move=approachMove;
    const auto cancel=[&](const char* reason){
        journal.Note("rescue approach stopped",runtimeScope,request.id,0,{}, {},nullptr,reason);
        channel.Publish(runtimeScope,now,request.id,Step::Cancel,{},false,Family::Knife,
                        ClipDecision{0,Refusal::Expired},{},{},true);
        move={};
    };
    const auto candidate=offered.load();
    if(!offer.Fresh(now,OfferLife)||!offer.hostHold||offer.hostHold->hold!=request.hostHold->hold||
       offer.id.grab!=request.id.grab||!candidate||candidate->grab!=request.id.grab||
       !candidate->assist||!candidate->cast.Bound(false)||!request.Fresh(now,1400)){
        cancel("offer expired or grab changed");return;
    }
    const auto& c=candidate->cast;
    const auto seats=coop_revive::channel.Inspect(now);
    if(seats.terminal||seats.localDown||seats.remoteDown||HelperRefusal(c)){
        cancel("rescuer unavailable");return;
    }
    Pose helper{},enemy{};
    if(!pd::ReadPlacementBody(c.body[0],helper)||!bn::Displayed(c.actor[2],c.body[2],enemy)){
        cancel("rescuer or grabber placement unavailable");return;
    }
    encounter_spawn::Game game(api.context);
    if(move.id!=request.id){
        move={};move.id=request.id;move.cast=c;move.origin=move.last=helper;
        if(!InBand(ApproachBand(helper,enemy))){cancel("rescuer left approach band");return;}
        if(!candidate->decision||!candidate->decision->families){
            cancel("stock rescue role clips unavailable");return;
        }
        // The held variant is part of the signed offer. Sample the two role
        // locators in the same stock save at its first synchronized frame.
        std::optional<Pose> authored;
        for(auto family:{Family::Knife,Family::Blade,Family::Fists}){
            if(!(candidate->decision->families&FamilyBit(family)))continue;
            move.family=family;
            const auto& stock=request.id.grab.Stock(family);
            Pose infectedOffset{},helperOffset{};
            if(api.Aligned(c.actor[2].id,stock.clips[2],{},0,infectedOffset)&&
               api.Aligned(c.actor[0].id,stock.clips[0],{},0,helperOffset))
                authored=ContactPose(enemy,infectedOffset,helperOffset);
            break;
        }
        move.target=authored.value_or(ConeContact(helper,enemy));
        encounter_spawn::Point floor{};
        const auto desired=ApproachPoint(move.target);
        if(!encounter_spawn::available||!game.Project(encounter_spawn::Boss,desired,floor)||
           !encounter_spawn::Near(desired,floor,.12f,.18f)){
            cancel("contact point off navmesh or ground");return;
        }
        move.target.position={floor.x,floor.y,floor.z,1.f};
        RescueDraws poses{};poses[0].world=move.target;poses[1].world=helper;poses[2].world=enemy;
        journal.Note("rescue approach target",runtimeScope,request.id,MoveIndex(request.id.grab.variant,move.family),
                     c.Ids(),c.Gens(),&poses,authored?"stock pair alignment":"stock contact cone");
        if(StockPressReach(move.target,enemy)!=Reach::Contact){cancel("projected contact outside stock cone");return;}
        if(!game.ProbeRescue(ApproachPoint(helper),floor,move.path)){cancel("placement probe unavailable");return;}
        return;
    }
    const bool stillBound=c==move.cast&&StockPressReach(move.target,enemy)==Reach::Contact&&
        pair_alignment::SamePlayerPose(move.last,helper,.15f*.15f,.98f);
    if(!stillBound){
        cancel("grab or rescuer moved away from the checked path");return;
    }
    const auto clearance=game.PollRescue(move.path);
    switch(MovementGate(stillBound,clearance==encounter_spawn::Clearance::Pending,clearance==encounter_spawn::Clearance::Clear)){
        case MoveGate::Wait:return;
        case MoveGate::Stop:cancel("contact or approach path blocked");return;
        case MoveGate::Advance:break;
    }
    if(!move.started)move.started=move.lastFrame=now;
    if(now-move.lastFrame>80){cancel("approach frame gap");return;}
    move.lastFrame=now;
    const auto next=ApproachPose(move.origin,move.target,now-move.started);
    Pose readback{};
    if(!api.Place(c.actor[0].id,next)||!pd::ReadPlacementBody(c.body[0],readback)||
       !pair_alignment::SamePlayerPose(next,readback,.03f*.03f,.999f)){
        cancel("rescuer placement readback failed");return;
    }
    move.last=readback;
    if(now-move.started<250){
        if(!game.ProbeRescue(ApproachPoint(readback),ApproachPoint(move.target),move.path))
            cancel("placement probe unavailable during approach");
        return;
    }
    if(StockPressReach(readback,enemy)!=Reach::Contact){cancel("contact lost before save");return;}
    localContact={request.id,readback};
    auto placed=*request.hostHold;placed.helper=readback;placed.tick=now;placed.assist=Assist::Placed;placed.grabber=enemy;
    channel.Publish(runtimeScope,now,request.id,Step::Request,{},false,Family::Knife,
                    ClipDecision{FamilyBit(move.family)},{},placed,true);
    journal.Note("rescuer reached signed contact pose",runtimeScope,request.id,now-move.started,
                 c.Ids(),c.Gens(),nullptr,nullptr,nullptr,RangeSample{readback,enemy,{},{},true});
    move={};
}
