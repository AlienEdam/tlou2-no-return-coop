// Included inside human_fire_fixture. Use the real host roster, player
// validation, fiber scopes, contact walk and journal with fixture callees.
namespace anim=standalone::animation;
namespace en=standalone::enemies;
namespace fire=standalone::human_fire;
enum class During { Stable, Entry, Recheck, Finish, Republish };

struct PausedWriter {
    std::promise<void> started,release;
    std::future<bool> writer;
    void Start(){
        anim::PlayerIdentity players{};
        Check(anim::playerIdentity.Read(players)&&players.start,"pause a live publication");
        writer=std::async(std::launch::async,[this,players]{
            bool released{};
            anim::playerIdentity.StoreWith(players,[&]{
                started.set_value();
                // Only the writer has a timeout. A blocked reader must fail
                // the test even if it eventually returns after the timeout.
                released=release.get_future().wait_for(std::chrono::seconds(10))==std::future_status::ready;
            });
            return released;
        });
        started.get_future().get();
    }
    void Finish(){
        Check(anim::playerIdentity.stamp.load()&1,"fire returned while publication was still busy");
        release.set_value();
        Check(writer.get(),"fire did not wait for publisher timeout");
    }
};

struct HostWorld : World {
    const Ptr previousGame=mem::game,previousFamily=standalone::enemy_animation::game;
    const Id previousVersion=en::scopeVersion.load();
    const bool previousHost=fixture::g::activeHost.exchange(true),previousWorld=en::worldActive.exchange(true);
    const bool previousAllowed=native_join::shared.actorAllowed.exchange(true),previousPractice=native_join::practiceProfile.exchange(false);
    static constexpr unsigned RunId=2;
    const unsigned previousDown=standalone::coop_revive_target::active.exchange(0);
    const nr_enemy::Link previousLink=en::channel.Raw();
    const anim::LeasePtr previousLease=anim::publishedBinding.load();
    const GateFn previousGate=stockGate;
    const MotionFn previousMotion=stockMotion;
    std::array<Ptr,64> health{},controller{},manager{},args{};
    anim::LeasePtr lease;
    nr_enemy::View view{};
    standalone::runner_approach::HumanPoll sample{};
    static inline HostWorld* active{};
    During phase{};
    PausedWriter* pause{};
    unsigned decisions{},getters{};
    Ptr chosen{};
    HostWorld():World(0x4250bc0-0x2b7bbd0){
        active=this;mem::game=standalone::enemy_animation::game=base;
        en::scopeVersion=previousVersion+1;
        Store(base+0x41227b0,p1.Seat());Store(base+0x41227c0,p2.Seat());
        Store(p2.address,base+standalone::tw_player_locator::PlayerVtable);
        Store(p2.address+0x180,Id{47});Store(p2.address+0x3110,reinterpret_cast<Ptr>(controller.data()));
        controller[0]=base+0x2d1d550;
        Store(controller[0]+0x68,base+0xeaa720);Store(controller[0]+0x70,base+0xea9870);Store(controller[0]+0xa0,base+0xea9e80);
        Store(base+0x4250bb8,reinterpret_cast<Ptr>(manager.data()));manager[0x48/8]=42;
        Store(npc.address+0x610,reinterpret_cast<Ptr>(health.data()));
        health[0]=base+fixture::g::HealthVtable;health[0x40/8]=health[0x50/8]=70;
        Store(prefs,npc.Seat());
        Store(reinterpret_cast<Ptr>(args.data())+0x40,ev::Actor(who.enemy).handle);
        Store(reinterpret_cast<Ptr>(args.data())+0x50,p2.Target());
        anim::Binding b{};b.local=p1.Seat();b.partner=p2.Seat();b.place.start=RunId;b.ticket=9;b.look=45;b.displayedLook=47;
        lease=std::make_shared<const anim::Lease>(b);anim::PublishJobBinding(lease);
        host_hit_fixture::Roster scene;
        auto& book=en::book;
        book.Link(0,false);book.Configure(ej::Role::Host,true,ej::EnemyFollow::Off);
        book.HostAuthority(true);book.Link(RunId,true);book.EnterStandaloneEncounter();
        book.Spawned(81,19,npc.id,scene.now);
        ej::EnemyPage page{};page.role=ej::Role::Join;page.sender=82;page.receiver=41;
        page.seq=RunId;page.epoch=1;page.serial=1;page.count=1;page.total=1;
        page.entries[0]={81,19,73,0,ej::EnemyAlive};page.entries[0].health=70;
        book.Receive(page,scene.now);scene.now+=ej::EnemyPollMs+1;
        // Link resets encounters but leaves the last poll clock shared across
        // fixtures. Give this single simulated frame its own clock.
        const auto previousPoll=ej::CameraReadFixture::ExchangePollTime(book,0);
        book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        ej::CameraReadFixture::ExchangePollTime(book,previousPoll);
        view=book.Local(npc.id);
        Check(view.alive&&view.paired&&view.peerAlive,"fire fixture has a live peer");
        sample.subject={41,82,npc.id,73,RunId,view.key.encounter,view.key.book,view.key.occurrence,true,81};
        sample.generation=npc.gen;sample.state.target=2;sample.state.targetId=p2.id;
        Check(frames.Prepare(),"prepare fire fiber scope");
        stockGate=&GateStock;stockMotion=&MotionStock;
    }
    ~HostWorld(){
        stockGate=previousGate;stockMotion=previousMotion;frames.Close();
        ev::roster.Begin({});en::book.Link(0,false);en::channel.Reset();en::channel.LinkState(previousLink);
        mem::game=previousGame;standalone::enemy_animation::game=previousFamily;
        en::scopeVersion=previousVersion;fixture::g::activeHost=previousHost;en::worldActive=previousWorld;
        native_join::shared.actorAllowed=previousAllowed;native_join::practiceProfile=previousPractice;
        standalone::coop_revive_target::active=previousDown;anim::PublishJobBinding(previousLease);active=nullptr;
    }
    void Refresh(){
        const auto tick=GetTickCount64();
        nr_enemy::Link link{41,82,RunId,view.key.encounter,tick,true,true,true};
        en::channel.Reset();en::channel.LinkState(link);
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,false,41,82,1,RunId,link.encounter};
        offer.capabilities=nr_enemy::CapAuthority;Check(en::channel.Receive(offer,tick),"fire peer is fresh");
        const auto room=ev::Scope(link,en::scopeVersion.load());ev::roster.Begin(room);
        Check(ev::roster.Publish(3,room,{81,npc.id,73,view.key.book,view.key.occurrence},
            who.enemy,who.host,who.partner,tick,tick+ev::Lifetime),"fire roster contains both seats");
    }
    static Ptr __fastcall Getter(){
        auto& h=*active;++h.getters;
        if(h.phase==During::Recheck)h.pause->Start();
        if(h.phase==During::Republish){anim::PublishJobBinding({});anim::PublishJobBinding(h.lease);}
        SetLastError(413);return h.p1.address;
    }
    template<FireStage S> static unsigned Decide(Ptr actor,Byte mode){
        auto& h=*active;++h.decisions;
        auto* frame=Current(S);
        Check(actor==h.npc.address&&mode==17&&bool(frame)==(h.phase!=During::Entry),"stock receives the original arguments and scope");
        if(frame)frame->operand=h.phase==During::Finish?h.p1.address:h.p2.address;
        h.chosen=ReadContext<S>(&Getter);
        Check(GetLastError()==413,"player lookup keeps the stock last error");
        if(h.phase==During::Finish)h.pause->Start();
        SetLastError(719);return S==FireStage::Gate?7:1;
    }
    static unsigned __fastcall GateStock(Ptr actor,Byte mode){return Decide<FireStage::Gate>(actor,mode);}
    static Byte __fastcall MotionStock(Ptr actor,Byte mode){return Byte(Decide<FireStage::Motion>(actor,mode));}
    static void __fastcall SearchStock(void* raw){
        auto& h=*active;++h.decisions;
        Check(static_cast<SearchCall*>(raw)->appraiser==h.prefs,"stock appraiser preserved");
        SetLastError(719);
    }
    static Ptr __fastcall AttemptStock(Ptr actor,Ptr target,Ptr,Byte){
        auto& h=*active;++h.decisions;
        Check(actor==h.npc.address&&target==h.p2.address,"stock shot arguments preserved");
        SetLastError(719);return 0x1234;
    }
    static Id Counter(const char* name){
        std::ostringstream out;fire::journal.Write(out);
        const auto json=out.str();const std::string key=std::string("\"")+name+"\":";
        return std::stoull(json.substr(json.find(key)+key.size()));
    }
    void Exercise(FireStage stage,During when){
        PausedWriter publisher;pause=&publisher;phase=when;decisions=getters=0;chosen=0;
        const auto missed=Counter("missed"),total=Counter("total");
        Refresh();
        if(when==During::Entry)publisher.Start();
        SetLastError(719);
        const bool checks=stage==FireStage::Gate||stage==FireStage::Motion;
        if(checks){
            const auto result=stage==FireStage::Gate?Eligibility(npc.address,17):Motion(npc.address,17);
            Check(result==(stage==FireStage::Gate?7u:1u),"stock refusal and motion result unchanged");
        }else if(stage==FireStage::Search){
            SearchCall call{prefs};SearchContacts(call,&SearchStock);
        }else if(stage==FireStage::Attempt){
            Check(Attempt(&AttemptStock,npc.address,p2.address,0,0)==0x1234,"stock attempt result unchanged");
        }else if(stage==FireStage::Poll)Poll(npc.address,sample);
        else Weapon(npc.address,reinterpret_cast<Ptr>(args.data()),0);
        const auto last=GetLastError();
        if(publisher.writer.valid())publisher.Finish();
        Check(last==719&&!frames.Any(),"stock last error restored and no frame leaked");
        Check(decisions==unsigned(stage!=FireStage::Poll&&stage!=FireStage::Emit)&&getters==unsigned(checks),
            "each stock decision and player getter runs exactly once");
        Check(!checks||chosen==(when==During::Stable?p2.address:p1.address),"busy or changed publication retains stock");
        Check(Counter("missed")==missed+unsigned(when!=During::Stable)&&Counter("total")==total+unsigned(when==During::Stable),
            "one complete observation or one miss, never both");
    }
};

inline void PublicationTests(){
    auto h=std::make_unique<HostWorld>();
    for(auto stage:{FireStage::Search,FireStage::Motion,FireStage::Gate,FireStage::Attempt,FireStage::Emit,FireStage::Poll}){
        h->Exercise(stage,During::Stable);
        h->Exercise(stage,During::Entry);
        if(stage==FireStage::Motion||stage==FireStage::Gate){
            h->Exercise(stage,During::Recheck);h->Exercise(stage,During::Finish);
            h->Exercise(stage,During::Republish);h->Exercise(stage,During::Stable);
        }
    }
    h->Refresh();
    const auto accepted=[&]{fire::Frame f{};return Begin(f,h->npc.address,FireStage::Gate);};
    Check(accepted(),"displayed appearance can differ from the requested appearance");
    Store(h->p2.address+0x180,Id{45});Check(!accepted(),"reject requested outfit when display differs");
    Store(h->p2.address+0x180,Id{47});Store(h->p2.address+0x5230,Id{1});Check(!accepted(),"pending appearance");
    Store(h->p2.address+0x5230,Id{});Store(h->p2.address+0x5239,Byte{1});Check(!accepted(),"changing appearance");
    Store(h->p2.address+0x5239,Byte{});Store(h->base+0x41227c0,h->p2.Target());Check(!accepted(),"different seat alias");
    Store(h->base+0x41227c0,h->p2.Seat());Store(h->p2.address+0x94,h->p2.gen+1);Check(!accepted(),"generation changed");
    Store(h->p2.address+0x94,h->p2.gen);Check(accepted(),"fresh live identity restored");
    anim::PublishJobBinding({});Check(!accepted(),"withdrawal revokes the snapshot");
    std::cout<<"PASS r812 fire publisher paused at six entries, both P2 rechecks and both completions, one stock decision and one miss, same-seat replacement and appearance guards\n";
}
