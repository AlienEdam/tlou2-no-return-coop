// Read the live performer roles for the shared signed-stage decision.
inline bool NativeReading(const Action& action,const Pair& p,const guest_combat::Actor& physical,melee_query::Reading& reading){
    if(!action.instance){reading={0,0,0,true};return true;}
    // The next two handles in the action are historical target slots. Only
    // the current attacker and defender can establish a live P1 performance.
    std::array<mem::Handle,2> roles{};
    if(!action.generation||!mem::Read(action.instance+0x1108,roles))return false;
    const auto id=[&](mem::Handle h)->Id{
        if(vr::NoActor(h))return 0;
        for(const auto& a:{p.attacker,p.defender,physical})if(vr::SameHandle(a.handle,h))return a.id;
        const auto other=guest_combat::Identify(mem::Resolve(h));
        return vr::SameHandle(other.handle,h)?other.id:0;
    };
    reading={action.name,id(roles[0]),id(roles[1]),true};
    reading.valid=(reading.attacker||vr::NoActor(roles[0]))&&(reading.defender||vr::NoActor(roles[1]));
    return reading.valid;
}
inline bool CompatibleReading(const melee_query::Reading& script,const melee_query::Reading& native){
    // Retail can clear a solo action's selected target before the controller is released.
    // An old target cannot make an idle controller eligible for a new start.
    return script.valid&&native.valid&&script.move==native.move&&
        (!script.attacker||!native.attacker||script.attacker==native.attacker)&&
        (!script.defender||!native.defender||script.defender==native.defender);
}
