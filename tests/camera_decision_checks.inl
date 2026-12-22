// SPDX-License-Identifier: GPL-3.0-only
// Included in camera_history_tests. All actors, calls and clocks are fixtures.
namespace pd=standalone::player_dodge;
namespace rescue=standalone::grapple_rescue;
namespace clock_tests=finisher_clock_tests;
inline void OwnerBindings(){
    const auto stamp=imp::stamp;
    imp::stamp=[](imp::Row& r){r.frame=123;r.tick=10000;};
#ifdef NR_LIMB_READ_TEST
    static unsigned examined{},available{};
    examined=available=0;
    h::beforePublish=[](const Event& e){
        if(e.row.site!=Site::Binding||e.row.seat!=1)return;
        ++examined;
        // A second thread must be able to read the committed owner at the
        // instant of publication. A try-lock also terminates on regression.
        std::thread reader([&]{
            std::unique_lock guard(pd::ownerLock,std::try_to_lock);
            if(guard&&pd::owner.last.instance==e.row.cast.action&&pd::owner.last.generation==e.row.cast.generation&&
               pd::owner.move.serial==e.row.wire&&pd::owner.move.episode==e.row.episode)++available;
        });
        reader.join();
    };
#endif
    for(bool host:{false,true}){
        std::array<std::array<Id,5>,2> reference{};
        std::array<limb_read_tests::Pair,2> reads{};
        for(bool on:{false,true}){
            recorder_deadlines::LimbMode modeGuard(on);
            h::enabled=on;
            clock_tests::Fight fight(host,702);
            standalone::r97_melee::Messages tx(standalone::r97_melee::Stream::PlayerDodges);
            for(unsigned i=0;i<2;++i){
                const auto n=h::queue.head.load();
                reads[i].Begin(on);
                const auto a=fight.Stage(i,10000+i*20,tx);
                reads[i].End(limb_read_tests::Site::Producer);
                const auto& m=pd::owner.move;
                const std::array<Id,5> result{m.serial,m.episode,m.name,m.phase.index,a.generation};
                if(!on)reference[i]=result;
                else Check(result==reference[i],"same committed opening and transition");
                Check(h::queue.head==n+unsigned(on),"one camera row per committed binding when enabled");
                if(on){
                    const auto& row=h::queue.Get(n)->row;
                    Check(row.cast.action==a.instance&&row.cast.generation==a.generation&&row.wire==m.serial&&
                          row.episode==m.episode&&row.cast.move==m.name&&row.frame==123,"committed binding values");
                }
            }
        }
    }
    imp::stamp=stamp;
#ifdef NR_LIMB_READ_TEST
    h::beforePublish=nullptr;
    Check(examined==4&&available==examined,"competing owner reader at each binding publication");
    std::printf("PASS camera owner lock free at %u/%u publications, both openings and transitions, zero extra reads\n",available,examined);
#endif
}

inline Id frameWords[10]{},managerAddress{};
inline unsigned frameCalls{};
inline Id FrameClock(){
    ++frameCalls;
    Id manager{},frame{};
    return cam::mem::Read(reinterpret_cast<Id>(&managerAddress),manager)&&manager&&
           cam::mem::Read(manager+0x48,frame)?frame:0;
}
inline void Rescue(fc::native::State& s){
    namespace g=rescue;
    constexpr Id scope=705,now=10000;
    const auto oldClock=standalone::ordinary_transition::frameClock.exchange(&FrameClock);
    const auto oldScope=std::exchange(g::runtimeScope,scope);
    const auto oldPresentation=g::showing;
    const auto oldReceipt=g::observerSync.load();
    g::Cast c;c.body={s.host.address,s.partner.address,s.npc.address};
    for(unsigned i=0;i<3;++i)c.actor[i]=standalone::guest_combat::Identify(c.body[i]);
    const g::Attempt id{{{18,35,c.actor[2].id,2},6,g::Variant::Open,true},31};
    const auto& move=id.grab.Stock();
    g::RescueDraws draws{};
    for(unsigned i=0;i<3;++i)draws[i]={move.clips[i],.2f,{}};
    nr_enemy::Link host{11,22,3,4,now,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    g::Channel sender;
    sender.Publish(scope,now,id,g::Step::Phase,draws);
    sender.SendFrames(host,scope,now,[&](g::Bytes bytes){return signer.Mac(bytes);},[&](g::Bytes bytes){
        Check(g::channel.Receive(bytes,guest,scope,now,[&](g::Bytes raw,g::Bytes tag){
            const auto mac=signer.Mac(raw);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        }),"guest received signed phase");
    });
    const auto m=g::channel.Reply(scope,id);
    Check(m.sequence&&m.step==g::Step::Phase,"active rescue phase");
    g::showing={id,c,move.clips,move.clips,now,m.sequence};
    const auto receipt=std::make_shared<const g::NativeSync>(g::NativeSync{scope,now+350,id,c,m.family});
    g::observerSync.store(receipt);
    managerAddress=reinterpret_cast<Id>(frameWords);
    for(auto frame:{123u,0u})for(unsigned mode=0;mode<3;++mode){
        frameWords[9]=frame;
        std::array<Id,6> reference{};
        limb_read_tests::Pair reads;
        for(bool on:{false,true}){
            recorder_deadlines::LimbMode modeGuard(on);
            h::enabled=on;frameCalls=0;
            const auto n=h::queue.head.load();
            auto& pause=g::observerPause;
            pause.Reset();pause.Sample(receipt,now,now+350,true,false,false);
            Id submitted{};
            reads.Begin(on);
            const auto* reason=g::camera::Frame(g::showing,m,false,now,
                [](Id,Id){return std::optional<float>{.2f};},
                [=]()->const char*{return mode==2?"cast changed after health check":nullptr;},
                [&](Id actor){submitted=actor;return mode==0;});
            g::RecordGuestCamera(guest,now,g::showing,m,reason);
            // No live controller in the fixture. The signed observer must
            // reach its last cast check and retire the earlier pause.
            g::CheckLocalPlayback({},guest,now+1);
            reads.End(limb_read_tests::Site::Journal);
            const std::array<Id,6> result{submitted,pause.through.load(),pause.lastIntro,Id(pause.retired),
                                          Id(bool(pause.published.load())),Id(pause.paired.load())};
            Check(frameCalls==1&&pause.retired&&!pause.published.load()&&
                  submitted==(mode==2?0:c.actor[2].id),"single journal frame through final playback check");
            Check(h::queue.head==n+unsigned(on),"rescue row count");
            if(!on)reference=result;
            else{
                const auto& row=h::queue.Get(n)->row;
                Check(row.frame==frame&&row.result==(mode==0)&&row.skipped==(mode==2)&&row.wire==m.sequence&&
                      std::memcmp(reference.data(),result.data(),sizeof result)==0,"rescue decision and playback bytes");
            }
        }
    }
    g::observerPause.Reset();g::observerSync.store(oldReceipt);g::showing=oldPresentation;g::runtimeScope=oldScope;
    standalone::ordinary_transition::frameClock=oldClock;
#ifdef NR_LIMB_READ_TEST
    const auto totals=limb_read_tests::coverage[unsigned(limb_read_tests::Site::Journal)];
    Check(totals.windows==6&&totals.reads>12,"rescue read coverage");
    std::printf("PASS camera rescue submitted, failed, refused through playback, %u windows, %u reads, zero extra, 288 identical bytes\n",
        totals.windows,totals.reads);
#endif
}

inline std::array<Event,4> selectionRows{};
inline void* __fastcall SelectStock(void*,const char*,unsigned,const char*,const void*,const void*,const void*){
    SetLastError(291);return reinterpret_cast<void*>(55);
}
inline void Selections(fc::native::State& s){
    namespace vc=standalone::victim_camera;
    const auto oldTap=std::exchange(vc::tap,&vc::Tap);
    const auto oldJournal=vc::journal.enabled;
    const auto old=std::exchange(cam::nativeSet,&SelectStock);
    Check(cam::remoteUpdates.Prepare(),"wrapper camera fiber");
    for(unsigned site=0;site<6;++site){
        // Repeat physical set and reset with the journal disabled. History
        // must then leave the selector unknown, even with a valid descriptor.
        vc::journal.enabled=site<4;
        const unsigned wrapper=site%4;
        const auto choice=cam::mem::game+(wrapper==1?0x358cda0:cam::MeleeSelector);
        const auto caller=reinterpret_cast<const char*>(cam::mem::game+77);
        auto* screen=reinterpret_cast<void*>(88);
        limb_read_tests::Pair tape;
        for(bool on:{false,true}){
            recorder_deadlines::LimbMode modeGuard(on);
            h::enabled=on;
            const auto n=h::queue.head.load();
            void* result{};
            SetLastError(163);tape.Begin(on);
            if(wrapper<2){
                cam::Request request{s.host.address,{}};
                struct Call {unsigned site;void* screen;const char* caller;const Id* choice;void* result{};};
                Call call{wrapper,screen,caller,&choice};
                cam::remoteUpdates.Within(&request,[](void* data){
                    auto& v=*static_cast<Call*>(data);
                    v.result=(v.site?cam::Select<true>:cam::Select<false>)(v.screen,"test",14,v.caller,v.choice,nullptr,nullptr);
                },&call);
                result=call.result;
            }else if(wrapper==2)result=cam::SelectDirect(screen,"test",14,caller,&choice,nullptr,nullptr,s.host.address,0);
            else result=(on?h::Setter:SelectStock)(screen,"test",14,caller,&choice,nullptr,nullptr);
            const auto error=GetLastError();
            tape.End(limb_read_tests::Site::Selector);
            Check(reinterpret_cast<Id>(result)==55&&error==291&&h::queue.head==n+unsigned(on),"camera wrapper return and error");
            if(on){
                const auto& event=*h::queue.Get(n);
                if(wrapper<2)Check(event.row.selector==(vc::journal.enabled?choice-cam::mem::game:0),
                                   "physical history reuses only a verified journal selector");
                if(site<4)selectionRows[site]=event;
            }
        }
    }
    cam::remoteUpdates.Close();cam::nativeSet=old;
    vc::tap=oldTap;vc::journal.enabled=oldJournal;
#ifdef NR_LIMB_READ_TEST
    const auto totals=limb_read_tests::coverage[unsigned(limb_read_tests::Site::Selector)];
    Check(totals.windows==6&&totals.reads>0,"selection read coverage");
    std::printf("PASS camera selector reuse, physical journal on and off, %u windows, %u reads, zero extra\n",
        totals.windows,totals.reads);
#endif
    std::puts("PASS camera set, reset, direct and general setter returned the same controller and last error");
}
