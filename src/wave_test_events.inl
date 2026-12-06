// Called synchronously by the pinned roster VM. An open ticket remains tied
// to this director generation until the bounded, non-yielding append loop ends.
bool WaveTestEvent(std::uint64_t* out,std::span<const std::uint64_t> args,void* context){
    namespace wt=wave_test;
    const auto cmd=args[0];
    if(!((args.size()==2&&(cmd==wt::Open||cmd==wt::Next||cmd==wt::Finished))||(args.size()==3&&cmd==wt::BeforeSpawn)||
         (args.size()==4&&(cmd==wt::Collect||cmd==wt::Admit))))return false;
    *out=0;
    const auto link=enemies::channel.Raw();
    const auto scope=enemies::DirectorScope(link);
    const auto state=assault_director::director.Current(scope);
    if(!state||state->ordinal!=1)return true;
    const auto generation=assault_director::director.Token(scope);
    const bool fresh=link.Fresh(GetTickCount64());
    if(cmd==wt::BeforeSpawn){
        {
            std::lock_guard guard(wt::mutex);const auto& s=wt::selection;
            if(!fresh||!generation||s.scope!=scope||s.ticket!=generation||!s.finished||s.schemaArray!=args[1])return true;
        }
        if(state->phase>=assault_director::Phase::Recovery||(!link.host&&!enemies::waveMembers.TestRecipeCount(*state,args[2])))return true;
        enemies::Game game{context};
        *out=enemies::TestConstructorAllowed(game,scope,args[2],true)&&assault_director::director.Token(scope)==generation;
        return true;
    }
    const bool capable=r97_melee::playerDodges.SupportsEncounterRoster(enemies::scopeVersion.load());
    auto proof=wave_roster::Proof::Unchecked;
    unsigned signedCount=wave_spawns::Capacity;
    if(cmd==wt::Admit&&fresh){
        if(!link.host)signedCount=enemies::waveMembers.TestRecipeCount(*state,args[3]);
        if(signedCount){enemies::Game game{context};proof=enemies::RosterResidency(game,wt::Type(args[2]),args[3]);}
    }
    std::lock_guard guard(wt::mutex);
    if(!link.host){
        wt::Begin(scope,state->test);
        if(!wt::selection.ticket&&wt::selection.effective==wt::Counts{}&&state->test!=wt::Counts{})
            wt::selection.effective=state->test;
    }
    auto& s=wt::selection;
    if(s.scope!=scope||s.effective==wt::Counts{})return true;
    if(cmd==wt::Open){
        // One is a closed ticket. A stale or duplicate selected call builds
        // zero rows, including if it re-enters while another plan is active.
        *out=1;
        if(fresh&&wt::ready&&generation>1&&args[1]&&!s.ticket){
            s.ticket=generation;s.schemaArray=args[1];s.donors=capable;*out=generation;
        }
        return true;
    }
    if(!fresh||!s.ticket||generation!=s.ticket||args[1]!=s.ticket||s.finished)return true;
    if(cmd==wt::Collect){
        try{s.plan.Collect(args[2],args[3],s.effective,s.donors,[](auto address,auto& v){return nj::native::Read(address,v);});}
        catch(...){s.plan.rows.clear();s.plan.incomplete=true;}
    }else if(cmd==wt::Next){
        static thread_local wave_roster::VmMember copy;
        *out=s.NextRow(copy);
    }else if(cmd==wt::Admit){
        *out=s.AdmitRow(args[2],args[3],proof,signedCount);
        if(*out){
            constexpr std::array types{wt::Sid("infected-runner"),wt::Sid("infected-stalker"),wt::Sid("infected-clicker"),
                                       wt::Sid("infected-shambler"),wt::Sid("infected-bloater")};
            infected_archetype::registry.Observe(enemies::scopeVersion.load(),args[3],types[wt::Type(args[2])]);
        }
    }else{s.finished=true;s.pending=0;}
    return true;
}
