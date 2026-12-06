// Runs in the real capture/UDP/presenter fixture in tests_hideout_ground.cpp.
namespace r261_steps_tests {
template<class Payload> Datagram Signed(const Payload& payload){
    const auto tag=Signer().Mac(payload);Datagram b(payload.begin(),payload.end());
    b.insert(b.end(),tag.begin(),tag.end());return b;
}
// The paired r259 encounter's retained journal includes these owner-selected banks.
constexpr std::array<Contact,2> joel{{{Cue("sfx-abby-lift-bw-dirt-soft-damp"),Cue("l_toe")},
                                     {Cue("sfx-abby-lift-bw-stone-asphalt"),Cue("l_toe")}}};
constexpr std::array<Contact,2> ellie{{{Cue("sfx-ellie-lift-dirt-soft-damp"),Cue("r_toe")},
                                      {Cue("sfx-ellie-lift-stone-asphalt"),Cue("r_toe")}}};
void Direction(bool host){
    using namespace wood_ground;
    shots::channel.SetContext({},testTick);Reset(host);
    foot_emitter::surface=&Surface;foot_emitter::additive=&Additive;foot_emitter::ready.store(true);
    observer.clear();const auto& feet=host?joel:ellie;
    const auto captured=foot_emitter::encounterCaptured.load(),completed=foot_emitter::encounterCompleted.load();
    const auto oldHubCount=foot_emitter::completed.load();
    std::array<std::vector<Datagram>,2> attempts;
    for(unsigned i=0;i<feet.size();++i){
        if(i){
            auto peer=topology;peer.host=!peer.host;
            auto foreign=peer;++foreign.encounter;HubReceive(Signed(wire::Capability(foreign)));
            auto bad=Signed(wire::Capability(peer));bad.back()^=1;HubReceive(bad);
            HubReceive(Signed(wire::Capability(topology)));
            Must(!peerGroundMaterial,"forged, same-seat and previous-encounter capabilities are ignored");
            HubReceive(Signed(wire::Capability(peer)));Must(peerGroundMaterial,"opposite seat negotiated encounter material");
        }
        Must(NativeFoot(local,feet[i],levels[i])!=0,"source's retail foot process was preserved");
        for(unsigned n=0;n<5;++n){
            std::vector<Datagram> sent;HubSend(sent);
            for(auto& b:sent)if(b[3]!='C')attempts[i].push_back(std::move(b));
            Clock(testTick+55);
        }
        Clock(testTick+300);
    }
    Must(foot_emitter::encounterCaptured.load()-captured==2,"both original stock calls were captured in combat");
    Must(attempts[0].size()==6&&attempts[1].size()==3,"unnegotiated mixed peers retain retries; negotiated peers only receive the authored form");
    for(unsigned i=0;i<3;++i)Must(attempts[0][i][3]=='2'&&attempts[1][i][3]=='2',"authored form sent immediately and on both retries");
    for(unsigned i=3;i<6;++i){
        wire::Packet old{};Must(wire::Open(attempts[0][i],hubMac,old)&&old.age>=110&&old.event.cue==feet[0].cue&&old.event.joint==feet[0].joint,
            "stock legacy wire parser still receives the correct ground cue and joint");
    }
    Reset(!host);const auto start=testTick;
    for(unsigned i=0;i<feet.size();++i){
        Clock(start+500+i*700);wire::Packet p{};
        Must(wire::OpenMaterial(attempts[i][0],hubMac,p)&&wire::Accept(p,topology,testTick),"encounter and direction bind the material contact");
        auto invalid=attempts[i][0];invalid[wire::Payload+5]^=1;
        Must(!wire::OpenMaterial(invalid,hubMac,p),"authored controls are authenticated");
        wire::Packet forged=p;forged.event.mix.gain=std::numeric_limits<float>::infinity();
        Must(!wire::OpenMaterial(Signed(wire::EncodeMaterial(forged)),hubMac,forged),"signed nonfinite control rejected");
        auto nonGait=p;nonGait.event.joint=Cue("spined");
        Must(!wire::OpenMaterial(Signed(wire::EncodeMaterial(nonGait)),hubMac,nonGait),"unrelated attachment cannot invoke the foot helper");
        auto wrong=p;++wrong.link.encounter;const auto accepted=counts.received.load();
        HubReceive(Signed(wire::EncodeMaterial(wrong)));Must(counts.received.load()==accepted,"prior encounter remains out of scope");
        if(!i)HubReceive(attempts[i][3]); // An older companion was reordered before the detailed contact.
        const auto& delivered=attempts[i][i?1:0]; // Drop the first authored transmission on the other material.
        HubReceive(delivered);HubReceive(delivered);
        Clock(testTick+30);Draw();
        Must(observer.size()==i+1&&observer[i].cue==feet[i].cue&&observer[i].joint==feet[i].joint&&
             observer[i].actor==partner.Address()&&observer[i].values==levels[i]&&observer[i].generation,
             "exact source layer, six mixer values, joint and material received by the stock emitter on the displayed partner");
        Must(!NativeFoot(partner,feet[i],levels[i]),"a matching native material contact after the signed one cannot create a second sound");
        for(const auto& b:attempts[i])HubReceive(b);
        Clock(testTick+100);Draw();
        std::vector<Datagram> ack;HubSend(ack);
        if(!i)Must(std::any_of(ack.begin(),ack.end(),[](const auto& d){return d[3]=='C';}),"a stationary receiver advertises enhanced support");
    }
    Clock(testTick+900);Draw();
    Must(foot_emitter::encounterCompleted.load()-completed==2&&foot_emitter::completed.load()==oldHubCount&&
        observer.size()==2&&stockCalls==0&&relayCalls==2,"two contacts start exactly two remote processes and standing still adds none");
    foot_emitter::ready.store(false);foot_emitter::surface=nullptr;foot_emitter::additive=nullptr;
    shots::channel.SetContext({},testTick);Link({},testTick);
}
void FootOwnership(bool host){
    shots::channel.SetContext({},testTick);Reset(host);
    const auto foot=(host?joel:ellie)[0];
    const auto captured=counts.spatial.load();
    Must(NativeCue(other,foot.cue,foot.joint,&local)!=0,"a third actor owned by the local player keeps its own footstep");
    alignas(16) std::array<unsigned char,0x310> stale{};
    Put(stale.data(),0,base+0x2b0c8c8);Put(stale.data(),0x178,foot.cue);Put(stale.data(),0x2e8,foot.joint);Put(stale.data(),0x2f0,3u);
    BindDesc(stale.data(),0x2c8,other.bytes.data());BindDesc(stale.data(),0x2d8,local.bytes.data());
    Put(stale.data(),0x2d0,other.generation+1);
    Must(SpawnFromCaller(stale.data(),nullptr,foot_emitter::surfaceReturn)!=nullptr,"stale third-actor handle preserves stock audio");
    Must(counts.spatial.load()==captured,"neither third-actor step was attributed to the player owner");
    Clock(testTick+80);NativeCue(local,foot.cue,foot.joint);
    Clock(testTick+80);AttachedHook(foot.cue,nullptr,foot.joint,3,nullptr,local.bytes.data(),0);
    Must(counts.spatial.load()==captured+2,"real player and genuine owner-only native steps remain eligible");
    NativeCue(other,nr_contact_audio::Blade,0,&local);
    Must(std::any_of(heard.begin(),heard.end(),[&](const auto& heardEvent){
        return heardEvent.body==identity::BodyOf(other.Address())&&heardEvent.e.kind==Kind::Impact&&heardEvent.e.cue==nr_contact_audio::Blade;
    }),"a player-owned impact on the third actor still belongs to that combat victim");

    Reset(!host);
    Must(NativeCue(other,foot.cue,foot.joint,&partner)!=0,"observer plays the NPC before the player's signed contact");
    Take(Pack(++serial,foot.cue,0,foot.joint));Clock(testTick+30);Draw();
    Must(stockCalls==1&&relayCalls==1,"the nearby NPC cannot mask the player's matching signed step");
    const auto partnerGeneration=processes[(nextProcess-1)%processes.size()].generation;
    Must(NativeCue(other,foot.cue,foot.joint,&partner)!=partnerGeneration&&stockCalls==2,
         "a later NPC contact cannot take a process generation from the displayed partner");
    Must(NativeCue(partner,foot.cue,foot.joint)==partnerGeneration&&stockCalls==2,
         "the matching native partner footstep still deduplicates against its own signed audio");
    Link({},testTick);
}
void Run(){
    for(bool host:{true,false}){Direction(host);FootOwnership(host);}
    std::puts("PASS r261 encounter footsteps preserve owner material and spatial foot emitter once in both directions");
}
}
