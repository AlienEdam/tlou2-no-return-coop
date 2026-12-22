// Included in grapple_rescue, on the physical helper's idle script callback.
struct ApproachMovement {
    Attempt id{};
    Cast cast{};
    Family family{};
    Pose origin{},target{},last{};
    encounter_spawn::Game::RescuePath path{};
    Id started{},lastFrame{},nextFloorCheck{};
    bool checkedAuthoredPath{}, replanned{}, awaitingContact{}, awaitingIdleHelper{};
};
inline ApproachMovement approachMove;
struct Cancellation {
    Id at{},scope{},grab{},press{},action{};
    const char* why{};
    Cast previous{},current{};
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"scope\":"<<scope<<",\"grab\":"<<grab<<",\"press\":"<<press
         <<",\"action\":"<<action<<",\"reason\":\""<<why<<"\",\"roles\":[";
        constexpr const char* names[]{"helper","victim","grabber"};
        for(unsigned i=0;i<3;++i){
            if(i)o<<',';
            o<<"{\"role\":\""<<names[i]<<"\",\"old\":["<<previous.actor[i].id<<','<<previous.actor[i].handle.generation
             <<','<<previous.body[i]<<"],\"new\":["<<current.actor[i].id<<','<<current.actor[i].handle.generation
             <<','<<current.body[i]<<"],\"changed\":"<<(previous.actor[i]!=current.actor[i]||previous.body[i]!=current.body[i])<<'}';
        }
        o<<"]}";
    }
};
inline evidence::History<Cancellation,64> cancellations;
inline void Canceled(const Attempt& id,Id now,const char* why,Id action,const Cast& current){
    cancellations.Add({now,runtimeScope,id.grab.token,id.press,action,why,
        approachMove.id==id?approachMove.cast:Cast{},current});
}

inline encounter_spawn::Point ApproachPoint(const Pose& pose){
    return {pose.position[0],pose.position[1],pose.position[2]};
}

// A signed cancel replaces the request on its monotonic channel. Keep the
// input reserved until the host acknowledges it, including through button-up.
inline bool CancelBusySprint(Channel& wire,Id scope,Id now,const Message& request,const std::optional<Action>& action){
    if(!SprintOccupied(request,action))return false;
    wire.Publish(scope,now,request.id,Step::Cancel,{},false,Family::Knife,
                 ClipDecision{0,Refusal::Expired},{},{},true);
    journal.Note("sprint rescue canceled by helper action",scope,request.id,action->name,
                 {},{},nullptr,Name(Refusal::Occupied),nullptr,{},true);
    return true;
}

inline void UpdateApproach(ApproachMovement& move,const Script& api,const Message& request,const Message& offer,Id now,GrantRecord& record){
    const auto candidate=offered.load();
    const auto cancel=[&](const char* reason,Id action=0){
        record.gate=reason;
        Canceled(request.id,now,reason,action,candidate?candidate->cast:Cast{});
        journal.Note("rescue approach stopped",runtimeScope,request.id,action,{}, {},nullptr,reason,nullptr,{},request.hostHold->sprint);
        channel.Publish(runtimeScope,now,request.id,Step::Cancel,{},false,Family::Knife,
                        ClipDecision{0,Refusal::Expired},{},{},true);
        move={};
    };
    if(!offer.Fresh(now,OfferLife)||!offer.hostHold||offer.hostHold->hold!=request.hostHold->hold||
       offer.id.grab!=request.id.grab||!candidate||candidate->grab!=request.id.grab||
       !candidate->assist||!candidate->cast.Bound(false)){
        cancel("offer expired or grab changed");return;
    }
    if(!request.Fresh(now,1400)){
        if(move.id==request.id && move.awaitingIdleHelper)cancel("helper stayed occupied until deadline");
        else if(move.id==request.id && move.awaitingContact)cancel("no measured contact before deadline");
        else if(move.id==request.id && move.nextFloorCheck)cancel("no verified rescue floor before deadline");
        else cancel("rescue approach expired");
        return;
    }
    const auto& c=candidate->cast;
    if(request.hostHold->sprint){
        bool same{};
        {std::lock_guard lock(inputLock);same=choice.current==request.id&&reservedCast==c&&!InterruptedSprint(runtimeScope,request.id);}
        if(!same){cancel("sprint rescue cast changed");return;}
    }
    const auto seats=coop_revive::channel.Inspect(now);
    if(seats.terminal||seats.localDown||seats.remoteDown){cancel("rescue seat down or terminal");return;}
    if(move.id==request.id && c!=move.cast){cancel("rescue actor binding changed on the checked path");return;}
    Id helperAction{};
    if(request.hostHold->sprint){
        const auto action=pd::StageController(c.actor[0],c.body[0]);
        if(CancelBusySprint(channel,runtimeScope,now,request,action)){record.gate="sprint interrupted";move={};return;}
        if(!action){cancel(Name(Refusal::Controller));return;}
    }else if(const auto reason=HelperRefusal(c,nullptr,&helperAction)){
        if(ReasonCode(reason)!=Refusal::Occupied){cancel(reason,helperAction);return;}
        record.gate="awaiting idle helper";
        if(move.id!=request.id||!move.awaitingIdleHelper){
            move={};move.id=request.id;move.cast=c;move.awaitingIdleHelper=true;
            journal.Note("rescue awaiting idle helper",runtimeScope,request.id,helperAction,c.Ids(),c.Gens(),nullptr,reason);
        }
        return;
    }
    // Re-evaluate contact and clearance from the physical helper's current pose.
    if(move.awaitingIdleHelper)move={};
    Pose helper{},enemy{};
    if(!pd::ReadPlacementBody(c.body[0],helper)||!bn::Displayed(c.actor[2],c.body[2],enemy)){
        if(request.hostHold->sprint){record.gate="waiting for sprint pose";return;}
        cancel("rescuer or grabber placement unavailable");return;
    }
    const auto submitContact=[&](const Pose& contact,unsigned families,Id elapsed,const char* event){
        if(request.hostHold->sprint&&ApproachBand(contact,enemy)!=Reach::Contact){
            cancel("rescuer left approach band");return;
        }
        if(request.hostHold->sprint){
            std::lock_guard guard(inputLock);
            if(inputScope!=runtimeScope||choice.current!=request.id||InterruptedSprint(runtimeScope,request.id))return;
        }
        ChangeRescue(now,{localContact.id.grab,request.id.grab},[&]{
            localContact={request.id,contact,request.hostHold->sprint,c,request.received+1400};
        });
        record.gate=event;
        auto placed=*request.hostHold;
        placed.helper=contact;placed.tick=now;placed.assist=Assist::Placed;placed.grabber=enemy;
        channel.Publish(runtimeScope,now,request.id,Step::Request,{},false,Family::Knife,
                        ClipDecision{families},{},placed,true);
        journal.Note(event,runtimeScope,request.id,elapsed,c.Ids(),c.Gens(),nullptr,nullptr,nullptr,
                     RangeSample{contact,enemy,{},{},true},request.hostHold->sprint);
        move={};
    };
    encounter_spawn::Game game(api.context);
    const char* floorRefusal=nullptr;
    RescueDraws projectionPoses{};
    bool measuredFloor=false;
    const auto project=[&](const Pose& target,encounter_spawn::Point& floor){
        measuredFloor=false;
        const auto desired=ApproachPoint(target);
        if(!encounter_spawn::available)floorRefusal="rescue projection unavailable";
        else if(!game.Project(encounter_spawn::Boss,desired,floor))floorRefusal="stock floor projection returned no point";
        else if(!encounter_spawn::Near(desired,floor,.12f,.18f)){
            Pose nav=target;nav.position={floor.x,floor.y,floor.z,1.f};
            projectionPoses[0].world=target;projectionPoses[1].world=nav;projectionPoses[2].world=helper;
            measuredFloor=true;
            floorRefusal="projected floor outside contact tolerance";
        }
        else return true;
        return false;
    };
    if(request.hostHold->sprint){
        const auto band=ApproachBand(helper,enemy);
        if(!InBand(band)){cancel("rescuer left approach band");return;}
        if(band==Reach::Contact&&candidate->decision&&candidate->decision->families){
            submitContact(helper,candidate->decision->families,0,"sprinting rescuer reached stock contact");
            return;
        }
    }
    const bool continuing=move.id==request.id;
    const bool waitingFloor=continuing && move.nextFloorCheck;
    const bool targetFits=!continuing || StockPressReach(move.target,enemy)==Reach::Contact;
    const bool helperFits=!continuing || pair_alignment::SamePlayerPose(move.last,helper,.15f*.15f,.98f);
    if(continuing&&!waitingFloor&&!move.awaitingContact&&move.replanned&&(!targetFits||!helperFits)){
        // Discard the twice-invalidated clearance. The original press can still
        // use ordinary input movement into stock contact before its deadline.
        move.awaitingContact=true;
        journal.Note("rescue awaiting natural contact after path drift",runtimeScope,request.id);
    }
    if(waitingFloor||move.awaitingContact){
        const auto band=ApproachBand(helper,enemy);
        if(!InBand(band)){cancel("rescuer left approach band");return;}
        if(!candidate->decision || !candidate->decision->families){cancel("stock rescue role clips unavailable");return;}
        if(band==Reach::Contact){
            submitContact(helper,candidate->decision->families,0,move.awaitingContact?
                          "rescuer reached stock contact while awaiting natural contact":"rescuer reached stock contact while awaiting floor");
            return;
        }
        if(move.awaitingContact||now<move.nextFloorCheck){
            record.gate=move.awaitingContact?"awaiting natural contact":"waiting for floor retry";return;
        }
    }
    if(!continuing || waitingFloor || !targetFits || !helperFits){
        if(continuing && !waitingFloor){
            journal.Note("rescue path rechecked",runtimeScope,request.id,0,c.Ids(),c.Gens(),nullptr,
                         targetFits?"helper left checked pose":"grabber left checked contact");
        }
        const bool replanned=waitingFloor?move.replanned:continuing;
        move={};move.id=request.id;move.cast=c;move.origin=move.last=helper;move.replanned=replanned;
        const auto band=ApproachBand(helper,enemy);
        if(!InBand(band)){cancel("rescuer left approach band");return;}
        if(!candidate->decision||!candidate->decision->families){
            cancel("stock rescue role clips unavailable");return;
        }
        if(band==Reach::Contact){
            submitContact(helper,candidate->decision->families,0,"rescuer already at stock contact");
            return;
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
        bool projected=project(move.target,floor);
        if(!projected&&authored){
            authored.reset();
            move.target=ConeContact(helper,enemy);
            projected=project(move.target,floor);
        }
        if(!projected){
            if(!waitingFloor)journal.Note("rescue awaiting verified floor",runtimeScope,request.id,0,c.Ids(),c.Gens(),measuredFloor?&projectionPoses:nullptr,floorRefusal);
            // The hold and press still own their original deadline. A helper
            // walking into stock contact needs no generated path or placement.
            record.gate=floorRefusal;
            move.nextFloorCheck=now+120;
            return;
        }
        move.target.position={floor.x,floor.y,floor.z,1.f};
        move.checkedAuthoredPath=authored.has_value();
        RescueDraws poses{};poses[0].world=move.target;poses[1].world=helper;poses[2].world=enemy;
        journal.Note("rescue approach target",runtimeScope,request.id,MoveIndex(request.id.grab.variant,move.family),
                     c.Ids(),c.Gens(),&poses,authored?"stock pair alignment":"stock contact cone");
        if(StockPressReach(move.target,enemy)!=Reach::Contact){cancel("projected contact outside stock cone");return;}
        record.gate="checking path";
        if(!game.ProbeRescue(ApproachPoint(helper),floor,move.path)){cancel("placement probe unavailable");return;}
        return;
    }
    const auto clearance=game.PollRescue(move.path);
    switch(MovementGate(true,clearance==encounter_spawn::Clearance::Pending,clearance==encounter_spawn::Clearance::Clear)){
        case MoveGate::Wait:record.gate="path check pending";return;
        case MoveGate::Stop:cancel("rescue cast no longer bound");return;
        case MoveGate::Obstructed:{
            if(move.path.refusal)journal.Note("rescue path declined",runtimeScope,request.id,0,{}, {},nullptr,move.path.refusal);
            if(move.checkedAuthoredPath&&!move.started){
                move.checkedAuthoredPath=false;
                auto alternate=ConeContact(helper,enemy);
                encounter_spawn::Point floor{};
                if(project(alternate,floor)){
                    alternate.position={floor.x,floor.y,floor.z,1.f};
                    if(StockPressReach(alternate,enemy)==Reach::Contact&&
                       encounter_spawn::Flat(ApproachPoint(move.target),floor)>.01f*.01f&&
                       game.ProbeRescue(ApproachPoint(helper),floor,move.path)){
                        move.origin=move.last=helper;move.target=alternate;
                        record.gate="checking alternate path";
                        journal.Note("rescue checking alternate contact path",runtimeScope,request.id);
                        return;
                    }
                }
            }
            // A blocked probe forbids assisted motion. The same live grant
            // can still use the helper's own measured contact until expiry.
            move.awaitingContact=true;
            record.gate="path blocked";
            journal.Note("rescue awaiting natural contact after blocked path",runtimeScope,request.id);
            return;
        }
        case MoveGate::Advance:break;
    }
    if(!move.started)move.started=move.lastFrame=now;
    if(now-move.lastFrame>80){cancel("approach frame gap");return;}
    move.lastFrame=now;
    float weight{};
    const auto next=ApproachPose(move.origin,move.target,now-move.started,&weight);
    Pose readback{};
    if(request.hostHold->sprint&&InterruptedSprint(runtimeScope,request.id))return;
    alignlog::Operation op("approach",c.body[0]);
    op.Pose("asked",next);op.Pose("issued",next);
    const bool advanced=api.Place(c.actor[0].id,next);
    op.Emit("finished",{},advanced);
    const bool measured=advanced&&pd::ReadPlacementBody(c.body[0],readback);
    history_log::Keep(history_log::Rescue,"approach weights","scope grab press now rotationBits translationBits placed measured",
        {runtimeScope,request.id.grab.token,request.id.press,now,weight,weight,advanced,measured});
    if(measured)op.Pose("readback",readback);
    if(!measured||
       !pair_alignment::SamePlayerPose(next,readback,.03f*.03f,.999f)){
        cancel("rescuer placement readback failed");return;
    }
    record.gate="approaching";
    move.last=readback;
    if(now-move.started<250){
        if(!game.ProbeRescue(ApproachPoint(readback),ApproachPoint(move.target),move.path))
            cancel("placement probe unavailable during approach");
        return;
    }
    if(StockPressReach(readback,enemy)!=Reach::Contact){cancel("contact lost before save");return;}
    submitContact(readback,FamilyBit(move.family),now-move.started,"rescuer reached signed contact pose");
}
inline void AdvanceApproach(const Script& api,const Message& request,const Message& offer,Id now,Id permissionSequence){
    GrantRecord record(runtimeScope,request,true);
    record.currentToken=offer.id.grab.token;record.offerSequence=offer.sequence;
    record.permissionSequence=permissionSequence;record.admittedThrough=request.received+1400;
    if(offer.hostHold){
        record.current=offer.hostHold->hold.episode;record.currentGeneration=offer.hostHold->hold.generation;
    }
    ChangeRescue(now,{approachMove.id.grab,request.id.grab},[&]{
        UpdateApproach(approachMove,api,request,offer,now,record);
    });
    record.Save(now,record.gate?record.gate:"input changed during approach");
}


inline void PublishSprintRefresh(Channel& wire,Id scope,LocalContactStart& contact,const Message& request,
                                 RescuePress placed,Id now){
    if(InterruptedSprint(scope,request.id))return;
    const auto band=ApproachBand(placed.helper,placed.grabber);
    if(!InBand(band)){
        wire.Publish(scope,now,request.id,Step::Cancel,{},false,Family::Knife,
                        ClipDecision{0,Refusal::Expired},{},{},true);
        journal.Note("sprint rescue left approach band",scope,request.id,0,contact.cast.Ids(),contact.cast.Gens(),nullptr,
                     "contact refresh outside approach band",nullptr,RangeSample{placed.helper,placed.grabber,{},{},true},true);
        ChangeRescue(now,{contact.id.grab},[&]{contact={};});return;
    }
    if(band!=Reach::Contact)return;
    placed.tick=now;
    contact.updates[contact.count++]=placed.helper;
    wire.Publish(scope,now,request.id,Step::Request,{},false,Family::Knife,
                    request.decision,{},placed,true);
}

// Once the first contact is signed, only observe ordinary TW motion. Never
// restart the approach, extend its clock or create another reservation.
inline void RefreshSprintContact(const Message& request,const Message& offer,Id now){
    const auto candidate=offered.load();
    if(!candidate||!candidate->assist||candidate->grab!=request.id.grab||
       !localContact.CanRefresh(request,offer,candidate->cast,now))return;
    const auto& c=candidate->cast;
    const auto seats=coop_revive::channel.Inspect(now);
    if(seats.terminal||seats.localDown||seats.remoteDown||!c.Bound(false))return;
    auto placed=*request.hostHold;
    if(!pd::ReadPlacementBody(c.body[0],placed.helper)||!bn::Displayed(c.actor[2],c.body[2],placed.grabber))return;
    PublishSprintRefresh(channel,runtimeScope,localContact,request,placed,now);
}
