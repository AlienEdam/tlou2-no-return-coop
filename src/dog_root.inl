// Included in host_root. Only the validated animation submission may move a dog.
// A script fallback and an animation submission cannot reserve the same frame.
inline bool DogPresented(const Map& m){
    nr_enemy::View v{};
    if(!Enabled()||!book.TryLocal(m.id,v)||!dog::Match(v,m))return false;
    const auto b=bodies[v.slot].load();
    if(!Matches(b,v)||Inspect(b,m,GetTickCount64())!=Owner::Ordinary)return false;
    auto& s=slots[v.slot];std::lock_guard lock(s.mutex);
    return s.body==b&&s.motionEpoch==channel.MotionEpoch()&&s.canine.Owns(OrdinaryFrame());
}
inline bool DogOwns(const nr_enemy::Binding& binding){
    nr_enemy::View v{};
    if(!Enabled()||!book.TryLocal(binding.id,v)||!dog::Recipe(v.key.spawner))return false;
    return DogPresented(enemy_animation::Mapping(binding,v.key,scopeVersion.load(),v.peerId));
}
inline bool DogFallback(const nr_enemy::Binding& binding){
    nr_enemy::View v{};
    if(!Enabled()||!book.TryLocal(binding.id,v)||!dog::Recipe(v.key.spawner)||v.slot>=slots.size())return true;
    auto& s=slots[v.slot];std::lock_guard lock(s.mutex);
    if(!s.body.dog||!Matches(s.body,v)||s.body.generation!=binding.generation)return true;
    const auto frame=OrdinaryFrame();
    if(frame&&(s.canine.claimed==frame||s.canine.Owns(frame)))return false;
    s.canine.fallbackFrame=frame;
    return true;
}
inline unsigned DogClock(dog::Token token,Time actor,Time frame){
    if(!token||token.slot>=slots.size()||!frame||frame!=OrdinaryFrame()||!Enabled())return 0;
    const auto b=bodies[token.slot].load();
    if(b.dog!=token)return 0;
    const auto m=Resolve(b);
    if(!m||m->actor!=actor)return 0;
    bool ordinary{},terminal{};
    const auto owner=Inspect(b,*m,GetTickCount64(),&ordinary,&terminal);
    const auto us=enemy_animation::Micros();
    auto& s=slots[b.slot];std::unique_lock lock(s.mutex,std::try_to_lock);
    if(!lock||s.body!=b||s.motionEpoch!=channel.MotionEpoch())return 0;
    const auto* last=s.stream.Latest();
    if(owner!=Owner::Ordinary||!ordinary||terminal||(last&&Age(*last,us)>FreshUs)){
        s.canine.Relinquish(us);s.stream.Reset(s.lastSequence);s.render={};return 0;
    }
    if(!last||s.canine.fallbackFrame==frame||!s.sourceGeneration||!s.sourceSkeleton)return 0;
    return s.canine.Owns(frame)&&!s.canine.rootOnly?s.canine.capture:last->captured;
}
inline bool PlaceDogRoot(dog::Token token,Time actor,unsigned capture,Time arrived,Time frame,bool rootOnly){
    if(!token||token.slot>=slots.size()||!frame||frame!=OrdinaryFrame())return false;
    const auto b=bodies[token.slot].load();
    if(b.dog!=token||!Enabled())return false;
    const auto m=Resolve(b);
    if(!m||m->actor!=actor)return false;
    auto& s=slots[b.slot];
    const auto inspect=[&]{
        bool ordinary{},terminal{};
        const auto owner=Inspect(b,*m,GetTickCount64(),&ordinary,&terminal);
        const auto us=enemy_animation::Micros();
        std::unique_lock lock(s.mutex,std::try_to_lock);
        if(!lock||s.body!=b||s.motionEpoch!=channel.MotionEpoch()||frame!=OrdinaryFrame())return Choice{};
        return Select(s,frame,owner,ordinary,us,us,terminal,nullptr,capture,arrived);
    };
    const auto choice=inspect();
    if(!choice.Ready())return false;
    {
        std::unique_lock lock(s.mutex,std::try_to_lock);
        if(!lock||s.body!=b||s.canine.fallbackFrame==frame||s.canine.claimed==frame)return false;
        if(s.canine.Owns(frame)&&(rootOnly||!s.canine.rootOnly))return s.canine.capture==capture;
        s.canine.claimed=frame;
    }
    const auto current=[&]{
        const auto live=inspect();
        return live.Ready()&&live.upper.sequence==choice.upper.sequence&&live.lowerSequence==choice.lowerSequence&&
            live.pose==choice.pose&&root_write::Current(root_write::Writer::EnemyWorld,
            native_join::native::Resolve({m->handle,m->generation,0})==actor,actor);
    };
    const RootPose pose{{choice.pose.position[0],choice.pose.position[1],choice.pose.position[2],1.f},choice.pose.rotation};
    auto write=[&](const RootPose& target,const auto& check){return SetFrameLocator(*m,target,check);};
    const bool written=ordinary_transition::SubmitHostRoot(*m,frame,pose,current,write);
    std::lock_guard lock(s.mutex);
    if(s.body==b&&s.canine.claimed==frame){
        s.canine.claimed=0;
        if(written){
            s.canine.submitted=frame;s.canine.capture=capture;s.canine.rootOnly=rootOnly;
            s.render.frame=frame;s.render.owner=Owner::Ordinary;s.render.choice=choice;s.ordinaryTiming=true;
            s.chosenSource=choice.upper;s.writtenFrame=frame;s.lastSubmitted=choice.pose;s.lastSubmittedCapture=capture;
            s.lastSite=Site::Presenter;s.receiverSkeleton=s.sourceSkeleton;s.guestLook=m->look;++s.written;
        }
    }
    if(written&&!rootOnly)++dog::roots;
    return written;
}
inline bool PlaceDog(dog::Token token,Time actor,unsigned capture,Time arrived,Time frame){
    return PlaceDogRoot(token,actor,capture,arrived,frame,false);
}
// An unusable clip must not hand the body to local navigation for a frame.
// Place the newest host position first. A playable clip still replaces it.
inline bool DogFollow(const Body& b,const Map& m,Time frame){
    if(!b.dog||!frame||b.slot>=slots.size())return false;
    const auto stamp=DogClock(b.dog,m.actor,frame);
    if(!stamp)return false;
    Time arrived{};
    {
        auto& s=slots[b.slot];std::unique_lock lock(s.mutex,std::try_to_lock);
        if(!lock||s.body!=b||s.canine.Owns(frame))return false;
        const auto* last=s.stream.Latest();
        if(!last||last->captured!=stamp)return false;
        arrived=last->received;
    }
    return PlaceDogRoot(b.dog,m.actor,stamp,arrived,frame,true);
}
