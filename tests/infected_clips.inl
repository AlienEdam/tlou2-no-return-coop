namespace r79_infected_clips {
bool boundaryDeath{};
using namespace r58_twin_native;
constexpr auto Shared=0xa9992f00e840c7aeull;
constexpr auto Stalker=0x650faa14b25dec0full;
struct Assets {
    const char* expected;
    int state{},wantResult{1};
    unsigned checks{},wants{};
    int LoadedNamed(const char* name){Require(std::string_view(name)==expected,"queried a different package");++checks;return state;}
    int WantNamed(const char* name){Require(std::string_view(name)==expected,"requested a different package");++wants;return wantResult;}
};
void Controls(){
    nr_infected_clips::Banks bank;
    Assets assets{"anim-stalker"};
    const auto name=nr_clip_miss::PackageName(nr_clip_miss::PackageOf(Stalker,OtherSkin,true));
    Require(std::string_view(name)==assets.expected,"stalker namespace in the archive");
    Require(nr_clip_miss::PackageOf(Stalker,LocalSkin,true)==nr_clip_miss::NoPackage,"cross-namespace lookup");
    bank.Missing(LocalSkin,Stalker,name,true,900);bank.Poll(true,900,assets);
    Require(!assets.checks,"unrelated namespace requested a package");
    bank.Missing(OtherSkin,Stalker,name,false,1000);
    bank.Poll(false,1000,assets);bank.Poll(true,3001,assets);
    Require(!assets.checks,"inactive or expired demand acquired an asset");
    assets.state=-1;bank.Missing(OtherSkin,Stalker,name,false,3100);bank.Poll(true,3100,assets);
    bank.Poll(true,3101,assets);
    Require(assets.checks==1&&!assets.wants,"unready system issued a want or polled each frame");
    assets.state=1;bank.Poll(true,4100,assets);
    bank.Missing(OtherSkin,Stalker,name,true,4101);bank.Resolved(LocalSkin,Stalker);
    Require(!assets.wants&&bank.Json().find("\"seenResidentWithoutWant\":true")!=std::string::npos,"resident package requested again");
    assets.state=0;assets.wantResult=0;bank.Poll(true,5100,assets);
    bank.Missing(OtherSkin,Stalker,name,false,6101);bank.Poll(true,6101,assets);
    Require(assets.wants==1&&bank.Json().find("\"unknownPackage\":true")!=std::string::npos,"unknown package requested repeatedly");
    assets.wantResult=1;bank.Missing(OtherSkin,Stalker,name,false,36000);bank.Poll(true,36000,assets);
    Require(assets.wants==2&&bank.Json().find("\"wantHeld\":true")!=std::string::npos,"later available definition was never retried");
}
using LinkFixture=void(*)(std::uintptr_t,unsigned,void*,float(*)(void*,bool),standalone::infected_matcher::Clip);
void One(std::uint32_t source,std::uint64_t name,const char* package,bool checkMatcher=false,LinkFixture link=nullptr){
    const auto clear=[](){cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());};
    const auto draw=[&](const auto& lookup){
        std::array<std::uint32_t,128> words{};Job job{Address(words),static_cast<unsigned>(words.size())};auto skel=Address(actor.skel);
        Require(nr_census::BuildJob(Address(actor.control),Address(skel),Address(job),lookup)&&job.cursor==10,"incomplete infected drawing job");
        return nr_replay::F(words[7]);
    };
    Begin(true,58866);SetRig(source,source,false);Set(actor.clip,nr_census::ClipNameId,name);phase=9.f;
    draw([](std::uint32_t,std::uint64_t){return std::uintptr_t{};});
    cmd::Record packet;Require(cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),packet),"host animation was not published");
    clear();Begin(false,58866);SetRig(source,source,false);
    mapped.key.scope+=source==LocalSkin?1:2;
    mapped.room={71,72,1,1,1};cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
    packet.captureUs=FirstUs;const auto now=nr_replay::NowUs();
    for(unsigned i=0;i<3;++i){
        root::Pose pose{};pose.position[0]=2.f+i;
        const auto ago=(3-i)*Step;
        Require(root::Push(mapped.key,i+1,FirstUs+i*Step,pose,Count()-ago/1000,now-ago),"missing owner clock");
    }
    Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==cmd::Arrival::Stored,"source packet did not reach guest body");
    cmd::Refresh(mapped.key.scope,Count());
    r23_native_face_fixture::Clip clip;clip.SetTo(name,source,7,64);
    int lookupMode{};
    const auto lookup=[&](std::uint32_t skin,std::uint64_t id){
        Require(skin==source&&id==name,"changed original clip identity");
        return lookupMode?clip.Ptr():std::uintptr_t{};
    };
    Require(draw(lookup)==41.f,"original game should draw while the exact clip is absent");
    Assets assets{package};const auto at=Count();
    nr_infected_clips::banks.Poll(false,at,assets);Require(!assets.checks,"host or practice requested a bank");
    nr_infected_clips::banks.Poll(true,at,assets);nr_infected_clips::banks.Poll(true,at+1,assets);
    Require(assets.wants==1,"repeated missing clips must produce a single want");
    assets.state=1;nr_infected_clips::banks.Poll(true,at+1000,assets);
    lookupMode=1;Set(clip.item,nr_replay::ClipData,std::uintptr_t{});
    Require(draw(lookup)==41.f,"a resident clip without readable animation data cannot draw");
    clip.SetTo(name,source,18,64);
    Require(draw(lookup)==9.f,"a resident clip on another authored hierarchy draws the original host phase");
    clip.SetTo(name,source,7,64);
    Require(draw(lookup)==9.f,"guest did not replay the host phase when the exact clip became available");
    if(checkMatcher){
        namespace m=standalone::infected_matcher;
        static m::Reason gate{};
        static constexpr std::uint64_t run=0xc9c7cf8a46fffda6ULL,idle=0x4002634fa408aa22ULL;
        struct Fixture {
            std::array<unsigned char,32*32> registry{};
            std::array<unsigned char,64> track{},tracks{},instances{};
            std::array<std::array<unsigned char,0xa0>,31> auxiliaryLayers{};
            std::array<unsigned char,0x700> base{};
            std::array<std::array<unsigned char,0x200>,4> states{};
            std::array<unsigned char,0x100> bank{};
            std::array<unsigned char,32> players{};
            std::array<std::array<unsigned char,0x260>,4> samplers{};
            std::array<unsigned char,0xd40> owner{};
            std::array<unsigned char,0x80> clockSlot{};
            std::array<unsigned char,0x200> clockObject{};
            r23_native_face_fixture::Clip local;
            void FillRegistry(LocalRig& rig){
                Set(rig.control,0x20,32u);
                for(unsigned i=1;i<=auxiliaryLayers.size();++i){
                    auto& auxiliary=auxiliaryLayers[i-1];Set(auxiliary,8,1u);
                    Set(registry,32*i,0x81b46a69304ee2c9ULL);Set(registry,32*i+8,Address(auxiliary));
                    Set(registry,32*i+0x14,std::uint8_t{1});
                }
            }
            void Direct(float sourceFrame){
                Set(samplers[0],0,m::samplerMethods.motionTable);Set(samplers[0],0xa0,std::uintptr_t{1});
                Set(samplers[0],0x50,Address(owner));Set(owner,0xb58,1u);Set(owner,0xb48,local.Ptr());
                Set(samplers[0],0x248,std::uint8_t{1});Set(samplers[0],0x58,Address(clockObject));
                Set(samplers[0],0x60,Address(clockSlot));Set(samplers[0],0x68,std::uintptr_t{1});
                Set(samplers[0],0x78,19u);Set(clockSlot,0x58,19u);Set(clockObject,0x1c0,sourceFrame);
            }
            void Bind(unsigned count,std::uint64_t sid,LocalRig& rig=actor){
                Set(rig.control,0x20,1u);Set(rig.control,0x28,Address(registry));
                Set(registry,0,0x9a7ce19baa54c278ULL);Set(registry,8,Address(base));Set(registry,0x14,std::uint8_t{1});
                Set(base,8,2u);Set(base,0x20,0x9a7ce19baa54c278ULL);Set(base,0x638,Address(tracks));Set(base,0x640,1u);
                Set(tracks,0,Address(track));Set(track,0,Address(instances));Set(track,0x12,static_cast<std::uint16_t>(count));
                local.SetTo(sid,LocalSkin,7,64);
                Set(local.data,8,128u);Set(local.data,0xc,std::uint16_t{1});Set(local.data,0x14,0x30u);
                Set(bank,0xc8,Address(players));Set(bank,0xd0,std::uintptr_t{8});Set(bank,0xdc,count);
                for(unsigned i=0;i<count;++i){
                    Set(players,8*i,Address(samplers[i]));Set(samplers[i],0,m::samplerMethods.plainTable);
                    Set(samplers[i],0x68,local.Ptr());Set(samplers[i],0x78,(41.f-i)/63.f);Set(samplers[i],0x84,std::uint8_t{});
                    Set(states[i],0x130,Address(bank));Set(states[i],0x138,static_cast<std::int32_t>(i));Set(states[i],0x1d0,-1);
                    Set(instances,i*8,Address(states[i]));Set(states[i],0x108,sid);
                    Set(states[i],0x1e4,-1.f);Set(states[i],0x1e8,std::int32_t{-1});
                    Set(states[i],0x128,(41.f-i)/63.f);Set(states[i],0x18c,i+1==count?1.f:.75f);
                }
            }
        } f;
        std::array<unsigned char,0xe0> plainTable{},motionTable{},referenceTable{};
        const auto priorSamplers=m::samplerMethods;
        m::samplerMethods={Address(plainTable),0x12345678,Address(motionTable),0x23456789};
        Set(plainTable,0x70,m::samplerMethods.plainLeaf);Set(motionTable,0x70,m::samplerMethods.motionLeaf);
        const auto oldRegistry=actor.control;
        const auto oldProbe=m::probe;const auto oldMode=m::enabled.exchange(true);
        const auto savedOwner=nr_replay::nativeInfectedJob.load();
        const auto death=nr_census::standaloneEnemyFrame.load();
        static bool own{},dead{},checkPhase{},takeOwner{},takeStun{};
        takeOwner=false;
        static std::uint64_t drawFrame{};static bool timingUnknown{};static m::Phases checkedPhases{};
        drawFrame=7;checkedPhases={};checkPhase=false;
        static std::array<unsigned,5> events{};
        own=dead=false;events={};
        nr_census::standaloneEnemyFrame=+[](unsigned,std::uintptr_t,std::uint64_t,std::uint64_t,nr_census::EnemyJob event){
            ++events[static_cast<unsigned>(event)];return dead;
        };
        m::probe=+[](std::uintptr_t,m::Draw& d,const m::Clip* stock){
            d.reason=gate;d.timingUnknown=timingUnknown;d.frame=drawFrame;d.gait=m::Gait::Travel;d.matched=true;d.moving=true;
            if(gate!=m::Reason::Admitted)return false;
            if(stock&&takeOwner)own=true;
            if(stock&&takeStun)
                standalone::thrown_stun::guest.Observe(0,{mapped.key.scope,Address(actor.actor),mapped.id,mapped.generation},drawFrame);
            if(stock&&!(checkPhase?checkedPhases.Accept(d,*stock):m::Usable(d,*stock,{},false))){d.reason=m::Reason::Output;return false;}
            return true;
        };
        nr_replay::nativeInfectedJob=+[](unsigned,std::uintptr_t,std::uint64_t){return own;};
        const auto builder=nr_census::original;
        static std::uintptr_t retained{},retainedWriter{};static unsigned registrations{};
        registrations=0;retained=retainedWriter=0;
        nr_census::original=+[](std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list){
            auto& job=*reinterpret_cast<Job*>(list);
            const auto entry=job.cursor;
            Job native{job.buffer+4ull*entry,job.reserved-entry};
            NativeJob(ac,ctx,Address(native));job.cursor+=native.cursor;
            retained=job.buffer+4ull*(entry+1);retainedWriter=list;++registrations;
            return retained;
        };
        bool missingHost=false;
        const auto resolve=[&](unsigned skin,std::uint64_t sid){
            if(sid==name)return missingHost?std::uintptr_t{}:lookup(skin,sid);
            return (sid==run||sid==idle)&&skin==source?f.local.Ptr():std::uintptr_t{};
        };
        struct Buffer {
            std::array<unsigned,96> words{};
            Job job{Address(words),92,3};
            Buffer(){words.fill(0xabadcafe);}
        };
        const auto submit=[&](Buffer& b,bool expectHost){
            const auto entry=b.job.cursor,before=registrations;auto skel=Address(actor.skel);
            bool peer=false;
            const auto result=nr_census::BuildJob(Address(actor.control),Address(skel),Address(b.job),resolve,false,&peer);
            const bool headerMatches=result==Address(b.words)+4ull*(entry+1);
            if(!headerMatches||peer!=expectHost){
                std::cerr<<"Draw mismatch at submission "<<before<<", expected host "<<expectHost
                         <<", returned host "<<peer<<", header matched "<<headerMatches<<'\n';
                m::WriteJournal(std::cerr);
                std::cerr<<'\n';
            }
            Require(headerMatches&&peer==expectHost,"returned header and actual drawing owner");
            Require(b.words[entry-1]==0xabadcafe&&b.words[b.job.cursor]==0xabadcafe&&registrations<=before+1,
                    "one writer, no writes outside the selected program");
            return nr_replay::F(b.words[entry+7]);
        };
        if(link){
            // Start with the ordinary host stream established above. The signed-handback controls below retire it.
            // These SIDs were resolved in the paired LAN retry. Only the
            // runtime motion player's current direct sample can supply the new proof.
            constexpr m::Id loop=0xc775de875ef3d358ULL,facial=0x65c6854938e14065ULL,cover=0x2f6dd562def33658ULL;
            Require(m::Classify(loop)==m::Gait::Unknown,"the archived runner loop is absent from the catalogue");
            LocalRig hostRig{};Fixture hostTrack;
            auto hostCtx=Address(actor.skel);
            const auto fromStock=[&](m::Id sid,bool direct,bool modifier=false){
                hostTrack.Bind(1,sid,hostRig);
                if(direct)hostTrack.Direct(41.f);
                std::array<unsigned,12> words{0x20003,1,0x60007,source,static_cast<unsigned>(hostTrack.local.Ptr()),
                    static_cast<unsigned>(hostTrack.local.Ptr()>>32),0,std::bit_cast<unsigned>(41.f),0x20004,0};
                if(modifier){words[8]=0x2001c;words[9]=0;words[10]=0x20004;words[11]=0;}
                const unsigned size=modifier?12u:10u;Job job{Address(words),size,size};unsigned end{};
                return nr_census::MatcherOutput(Address(job),0,end,Address(hostRig.control),Address(hostCtx));
            };
            const auto selected=fromStock(loop,true);
            Require(selected.sid==loop&&selected.proof==m::BuildProof::Selected,"archived runner loop selected by the actual motion player and returned job");
            Require(fromStock(loop,true,true).proof==m::BuildProof::DifferentProgram,"a modified foreground cannot certify the full native job");
            for(const auto sid:{loop,facial,cover}){
                const auto other=fromStock(sid,false);
                Require(other.sid==sid&&other.proof==m::BuildProof::Unlisted,"plain animation with the same name cannot certify a motion selection");
            }
            const auto known=fromStock(run,false);
            f.Bind(1,run);
            auto linkedDraw=[&](bool hostReplay){
                Buffer buffer;
                if(!boundaryDeath){
                    unsigned life{};
                    std::memcpy(&life,actor.actor.data()+0x94,sizeof(life));
                    if(life==mapped.generation)return submit(buffer,hostReplay);
                    const auto replayLife=[&](unsigned next,unsigned short occurrence){
                        mapped.generation=next;mapped.key.occurrence=occurrence;
                        packet.ordinal=occurrence;++packet.sequence;
                        Set(actor.actor,0x94,next);
                        cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());
                        cmd::Refresh(mapped.key.scope,Count());
                        if(next==life){
                            const auto localUs=nr_replay::NowUs();
                            for(unsigned i=0;i<3;++i){
                                root::Pose pose{};pose.position[0]=2.f+i;
                                const auto age=(3-i)*Step;
                                Require(root::Push(mapped.key,i+1,FirstUs+i*Step,pose,Count()-age/1000,localUs-age),
                                        "replacement has its own clock");
                            }
                        }
                        Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==cmd::Arrival::Stored,
                                next==life?"replacement receives its own replay":"restored draw receives next replay");
                        cmd::Refresh(mapped.key.scope,Count());
                    };
                    // An authenticated stream cannot change generation on the same
                    // occurrence. Bind a fresh occurrence with its own root clock.
                    const auto prior=mapped.generation;
                    const auto oldOccurrence=mapped.key.occurrence;
                    const auto fresh=static_cast<unsigned short>(oldOccurrence+registrations);
                    replayLife(life,fresh);
                    const auto answer=submit(buffer,hostReplay);
                    replayLife(prior,oldOccurrence);
                    return answer;
                }
                events={};dead=true;
                const auto before=registrations;
                const auto result=submit(buffer,false);
                dead=false;
                Require(registrations==before+1&&events[static_cast<unsigned>(nr_census::EnemyJob::Native)]==1,
                        "one stock death draw with the old binding still visible");
                return result;
            };
            link(Address(actor.actor),source,&linkedDraw,+[](void* context,bool hostReplay){
                return (*static_cast<decltype(linkedDraw)*>(context))(hostReplay);
            },known);
            f.Bind(1,loop);f.Direct(41.f);
            link(Address(actor.actor),source,&linkedDraw,+[](void* context,bool hostReplay){
                return (*static_cast<decltype(linkedDraw)*>(context))(hostReplay);
            },selected);
            Require(registrations==4,"exactly four boundary stock jobs");registrations=0;events={};
        }
        Buffer nativeFallback;
        gate=m::Reason::NoProducer;missingHost=true;
        Require(submit(nativeFallback,false)==41.f&&registrations==1,"real stock fallback returned and registered once");
        const auto kept=nativeFallback.words;const auto answer=retained,writer=retainedWriter;
        missingHost=false;
        Buffer noFeed;Require(submit(noFeed,true)==9.f&&registrations==1,"missing feed drew host immediately");
        f.Bind(1,idle);gate=m::Reason::Admitted;
        Buffer rejected;Require(submit(rejected,true)==9.f&&registrations==1,"refused native input never invoked generic builder");
        f.Bind(1,run);
        Set(f.samplers[0],0,Address(referenceTable));
        Buffer referenceOnly;Require(submit(referenceOnly,true)==9.f,"runner state naming a clip with an empty emitter replays the host");
        Set(f.samplers[0],0,m::samplerMethods.plainTable);Set(f.samplers[0],0x68,std::uintptr_t{});
        Buffer missingLeaf;Require(submit(missingLeaf,true)==9.f,"unbound real clip cannot pass on instance metadata");
        f.Bind(1,run);
        Set(f.local.data,0x38,std::uint8_t{1});Set(f.samplers[0],0x78,40.1f/63.f);
        Buffer quantized;Require(submit(quantized,false)==41.f,"retail quantized leaf rounds upward at the foreground sample");
        Set(f.local.data,0x38,std::uint8_t{});
        f.Direct(36.25f);
        Buffer directMotion;Require(submit(directMotion,false)==36.25f,"direct motion leaf takes the bound cache's absolute frame");
        const auto boundForStop=[&](bool bindingOnly){
            m::BoundSample sample{};
            return m::ReadBoundSample(Address(f.states[0]),sample,[&](auto field,auto& value){
                return field!=Address(f.clockObject)+0x1c0&&nr_player_assets::Read(field,value);},bindingOnly);};
        Require(!boundForStop(false)&&boundForStop(true),"only cleanup can use an independent clock");
        Set(f.clockSlot,0x58,20u);Buffer expiredClock;
        Require(!boundForStop(true),"cleanup cannot use a replaced motion cache");
        Require(submit(expiredClock,true)==9.f,"stale native frame object cannot authorize a draw");
        f.Bind(1,run);
        Set(f.states[0],0x1e8,2);Buffer sharedClock;Require(submit(sharedClock,true)==9.f,"shared-time state uses the host scope");
        Set(f.states[0],0x1e8,-1);Set(f.states[0],0x1e4,.4f);
        Buffer overrideClock;Require(submit(overrideClock,true)==9.f,"active phase override cannot certify a plain clip");
        Set(f.states[0],0x1e4,-1.f);
        const auto savedDormant=m::dormantLayer;
        static unsigned eligibleReads{};static std::array<unsigned char,0x260>* changingSampler{};
        eligibleReads=0;changingSampler=&f.samplers[0];
        m::dormantLayer=+[](std::uintptr_t layer,unsigned kind){
            if(changingSampler&&++eligibleReads==2){Set(*changingSampler,0x78,.5f);changingSampler=nullptr;}
            unsigned active{};return kind==1&&nr_replay::ReadD(layer+0x58,active)&&!active;
        };
        std::array<unsigned char,0xa0> auxiliary{};
        Set(auxiliary,8,1u);Set(f.registry,32,0x81b46a69304ee2c9ULL);
        Set(f.registry,40,Address(auxiliary));Set(f.registry,0x34,std::uint8_t{1});Set(actor.control,0x20,2u);
        Buffer changed;
        Require(submit(changed,true)==9.f&&registrations==1,"changing resolved phase uses same-draw replay");
        changingSampler=nullptr;Set(f.samplers[0],0x78,41.f/63.f);
        Set(auxiliary,0x58,1u);Buffer activeHands;Require(submit(activeHands,true)==9.f,"contributing auxiliary pose keeps host program");
        Set(auxiliary,0x58,0u);
        const auto binding=nr_replay::permission[0].binding.load(),stream=nr_replay::streamRevision[0].load(),drawAt=Count();
        nr_infected_pose::Observe(0,{Address(actor.actor),binding,drawAt,{source,7,18,name},false,stream});
        auto& display=nr_replay::permission[0].display;
        display={Address(actor.actor),binding,stream,drawAt,FirstUs,1.f,false,0,false,8};
        events={};
        auto& observed=nr_infected_pose::entries[0];const auto localBefore=observed.localDraws.load();
        AcquireSRWLockShared(&observed.lock);
        Buffer matched;const auto matchedPhase=submit(matched,false);
        ReleaseSRWLockShared(&observed.lock);
        Require(observed.localDraws.load()==localBefore+1&&!nr_replay::Drawing(0,Count()),"contended observer and recent-host guard retired");
        Require(std::abs(matchedPhase-41.f)<.001f&&registrations==1,"genuine resolved guest runner phase");
        nr_infected_pose::Issue issue{};
        Require(!display.actor&&!nr_infected_pose::Read(0,Address(actor.actor),binding,false,stream,Count(),issue),
                "native draw retires earlier host display and hierarchy issue");
        Require(events[static_cast<unsigned>(nr_census::EnemyJob::Before)]==1&&
                events[static_cast<unsigned>(nr_census::EnemyJob::NativeFallback)]==1&&
                !events[static_cast<unsigned>(nr_census::EnemyJob::Replayed)]&&!events[static_cast<unsigned>(nr_census::EnemyJob::Native)],
                "living matcher emits one native fallback event without a host or death result");
        checkPhase=true;Buffer first;submit(first,false);
        ++drawFrame;Buffer held;Require(submit(held,true)==9.f,"same resolved phase on consecutive renders falls back on this draw");
        Set(f.samplers[0],0x78,42.f/63.f);Buffer advanced;Require(std::abs(submit(advanced,false)-42.f)<.001f,"advancing current phase resumes matcher");
        checkPhase=false;
        f.Bind(4,run);Buffer blended;submit(blended,false);
        Require(blended.job.cursor==3+46&&blended.words[4]==2&&registrations==1,"complete four-state native blend");
        Buffer shortBuffer;shortBuffer.job.reserved=shortBuffer.job.cursor+10;
        Require(submit(shortBuffer,true)==9.f&&registrations==1,"candidate cannot consume the space for this draw's host fallback");
        Set(f.base,0x688,std::uintptr_t{1});Buffer complex;
        Require(submit(complex,true)==9.f&&registrations==1,"opaque local layer uses normal host renderer");
        Set(f.base,0x688,std::uintptr_t{});
        Require(nativeFallback.words==kept&&retained==answer&&retainedWriter==writer,"retained stock return, writer and bytes survived subsequent draws");
        gate=m::Reason::Stance;Buffer posture;Require(submit(posture,true)==9.f,"posture refusal retains host replay");
        gate=m::Reason::Protected;Buffer unchanged,uncertain,protectedJob;
        Require(submit(unchanged,true)==9.f,"an unmoved stream keeps its original host fallback");
        const auto tag=nr_replay::relocatedStream[0].exchange(stream);timingUnknown=true;
        Require(submit(uncertain,true)==9.f,"an unreadable controller does not establish ownership");timingUnknown=false;
        Require(submit(protectedJob,false)==41.f&&registrations==2,"protected carried job draws native once");nr_replay::relocatedStream[0]=tag;
        gate=m::Reason::Admitted;
        dead=true;events={};Buffer deathJob;submit(deathJob,false);dead=false;
        Require(registrations==3&&events[static_cast<unsigned>(nr_census::EnemyJob::Native)]==1,"death-owned job runs stock once");
        if(GetEnvironmentVariableW(L"NR_MATCHER_BENCH",nullptr,0)){
            // Separate command buffers, state registries and clip assets for every member of a ten-enemy burst.
            std::array<LocalRig,10> rigs;
            std::array<Fixture,10> fixtures;
            std::array<std::array<unsigned,128>,10> storage{};
            std::array<std::uintptr_t,10> skeletons{};
            for(unsigned i=0;i<rigs.size();++i){
                Set(rigs[i].skel,0x34,source);skeletons[i]=Address(rigs[i].skel);
                fixtures[i].Bind(4,run,rigs[i]);fixtures[i].FillRegistry(rigs[i]);
            }
            LARGE_INTEGER frequency{},start{},end{};QueryPerformanceFrequency(&frequency);
            std::uint64_t sum{};
            const auto sample=[&](unsigned route,unsigned copies){
                constexpr unsigned repeats=240;
                QueryPerformanceCounter(&start);
                for(unsigned n=0;n<repeats;++n)for(unsigned i=0;i<copies;++i){
                    Job work{Address(storage[i]),128};
                    const auto accept=[&](m::Clip c,unsigned){return route==1&&c.gait==m::Gait::Travel;};
                    if(route==1||route==2)sum+=!!nr_census::MatcherJob(Address(rigs[i].control),Address(skeletons[i]),Address(work),0,accept);
                    // All rows share this in-cache synthetic host command emission when the candidate declines.
                    if(!work.cursor){
                        const unsigned hostWords[]={0x20003,1,0x60007,source,0,0,0,nr_replay::U(9.f),0x20004,0};
                        std::memcpy(storage[i].data(),hostWords,sizeof(hostWords));work.cursor=10;}
                    sum+=storage[i][work.cursor-2];_ReadWriteBarrier();
                }
                QueryPerformanceCounter(&end);
                return 1e6*static_cast<double>(end.QuadPart-start.QuadPart)/(frequency.QuadPart*repeats);
            };
            std::array<std::array<std::array<double,41>,2>,3> times{};
            for(unsigned warm=0;warm<3;++warm)for(unsigned r=0;r<3;++r)sample(r,10);
            for(unsigned round=0;round<41;++round)for(unsigned j=0;j<3;++j){
                const auto r=(round+j)%3;
                times[r][0][round]=sample(r,1);times[r][1][round]=sample(r,10);
            }
            for(unsigned r=0;r<3;++r)for(unsigned size=0;size<2;++size){
                auto t=times[r][size];std::sort(t.begin(),t.end());
                std::printf("BENCH candidate %u %u %.4f %.4f %.4f\n",r,size?10:1,t[20],t[38],t[40]);
            }
            // Full hook, replay machinery and registered copy. Refresh its valid lease outside the timed region.
            std::array<std::array<double,41>,4> full{};
            dead=false;own=false;events={};
            for(unsigned round=0;round<41;++round)for(unsigned j=0;j<4;++j){
                const auto r=(round+j)%4;
                gate=r==3?m::Reason::NoProducer:m::Reason::Admitted;m::enabled=r!=0;
                f.Bind(4,r==2?idle:run);f.FillRegistry(actor);
                const auto benchNow=Count(),recvUs=nr_replay::NowUs();
                cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,benchNow);
                cmd::Refresh(mapped.key.scope,benchNow);
                ++packet.sequence;
                packet.captureUs=FirstUs+3*Step+static_cast<std::uint32_t>(recvUs-now);
                root::Pose moving{};moving.position[0]=4.f;
                Require(root::Push(mapped.key,packet.sequence+3,packet.captureUs,moving,benchNow,recvUs),
                        "timed root sample");
                Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},benchNow)==cmd::Arrival::Stored,
                        "timed host command available");
                cmd::Refresh(mapped.key.scope,benchNow);
                auto skel=Address(actor.skel);constexpr unsigned repeats=96;
                QueryPerformanceCounter(&start);
                for(unsigned n=0;n<repeats;++n){
                    Job work{Address(storage[0]),128};bool peer=false;
                    sum+=!!nr_census::BuildJob(Address(actor.control),Address(skel),Address(work),resolve,false,&peer);
                    if(peer!=(r!=1)||work.cursor!=(r==1?46u:10u)){
                        std::fprintf(stderr,"timing route %u batch %u draw %u host %u words %u stock calls %u\n",
                                     r,round,n,static_cast<unsigned>(peer),work.cursor,registrations);
                        Require(false,"timed hook changed route");
                    }
                }
                QueryPerformanceCounter(&end);
                full[r][round]=1e6*static_cast<double>(end.QuadPart-start.QuadPart)/(frequency.QuadPart*repeats);
                if(j==3&&round%8==7){
                    // The normal telemetry reader drains this bounded ring. Keep its work outside the sample.
                    m::enabled=true;std::ostringstream journal;m::WriteJournal(journal);
                    Require(journal.str().find("\"infectedMatcherJournalDrops\":0")!=std::string::npos,
                            "timing fixture drained its journal before wrap");
                }
            }
            for(unsigned r=0;r<4;++r){
                auto t=full[r];std::sort(t.begin(),t.end());
                std::printf("BENCH hook %u 1 %.4f %.4f %.4f\n",r,t[20],t[38],t[40]);
            }
            Require(sum!=0,"benchmark output consumed");m::enabled=true;gate=m::Reason::Admitted;f.Bind(4,run);
        }
        takeOwner=true;Buffer lateOwner;submit(lateOwner,false);takeOwner=false;
        Require(registrations==4&&own,"late signed owner preempts a prepared candidate and host replay");
        own=false;Buffer handback;submit(handback,false);
        Require(registrations==5,"one protected stock frame on release of native owner");
        const auto savedThrown=nr_replay::nativeThrownJob.exchange(&cmd::OwnsThrownStunJob);
        const auto savedFrame=standalone::ordinary_transition::frameClock.exchange(+[](){return drawFrame;});
        drawFrame=4100;
        takeStun=true;Buffer stunStart;submit(stunStart,false);takeStun=false;
        Require(registrations==6,"a signed thrown stun preempts a prepared matcher draw");
        ++drawFrame;Buffer stunHold;submit(stunHold,false);
        Require(registrations==7,"the same stun owns the adjacent frame");
        auto wrongLife=standalone::thrown_stun::Life{mapped.key.scope,Address(actor.actor),mapped.id,mapped.generation};
        ++wrongLife.generation;
        Require(!standalone::thrown_stun::guest.Holds(wrongLife,drawFrame),"another generation cannot claim the stun");
        ++drawFrame;Buffer stunRelease;submit(stunRelease,false);
        Require(registrations==8,"the expired stun yields after one stock handback");
        standalone::ordinary_transition::frameClock.store(savedFrame);
        nr_replay::nativeThrownJob=savedThrown;
        std::puts("PASS signed thrown stun preempts hybrid submission and releases on the bound life");
        m::enabled=false;nr_census::original=builder;
        nr_census::standaloneEnemyFrame=death;nr_replay::nativeInfectedJob=savedOwner;
        m::probe=oldProbe;m::enabled=oldMode;m::dormantLayer=savedDormant;m::samplerMethods=priorSamplers;actor.control=oldRegistry;
    }
    clear();
}
}

void TestInfectedMatcherDraw(r79_infected_clips::LinkFixture link){
    using namespace r79_infected_clips;
    One(LocalSkin,Shared,"anim-runr-stlkr-shared",true,link);
}

void TestInfectedClipBanks(){
    using namespace r79_infected_clips;
    Controls();
    One(LocalSkin,Shared,"anim-runr-stlkr-shared");
    One(OtherSkin,Stalker,"anim-stalker");
    const auto detail=nr_infected_clips::banks.Json();
    const auto twice=[&](const char* key){const auto first=detail.find(key);return first!=std::string::npos&&detail.find(key,first+1)!=std::string::npos;};
    Require(twice("\"distinctResolvedWhileResident\":1")&&twice("\"rejectedCandidates\":1"),"missing per-bank readback");
}
