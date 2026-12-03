namespace wood_ground {
struct Settings {
    unsigned route,flags,scaled;float amount,gain,pitch,scale,weight,water;
    bool operator==(const Settings&)const=default;
};
struct Observed {Settings values;Id cue,joint;Ptr actor;unsigned generation;};
std::vector<Observed> observer;
bool faultAfterStart{};
constexpr std::array<Contact,4> ellieWood{{
    {Cue("sfx-ellie-heel-wood-plywood"),Cue("l_heel")},
    {Cue("sfx-ellie-toe-bw-wood-plywood"),Cue("r_ball")},
    {Cue("sfx-ellie-lift-bw-wood-plywood"),Cue("l_toe")},
    {Cue("sfx-ellie-scuff-wood-plywood"),Cue("l_ball")}}};
constexpr std::array<Contact,4> abbyWood{{
    {Cue("sfx-abby-heel-wood-plywood"),Cue("r_heel")},{Cue("sfx-abby-toe-wood-plywood"),Cue("l_ball")},
    {Cue("sfx-abby-lift-wood-plywood"),Cue("r_toe")},{Cue("sfx-abby-scuff-wood-plywood"),Cue("r_ball")}}};
constexpr std::array<Settings,4> levels{{
    {1,0,0,1.f,.6f,1.2f,.8f,.5f,0.f},{2,4,1,.28f,.75f,1.1f,.6f,.4f,.1f},
    {2,0,0,.42f,std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),1.f,0.f,0.f},{1,20,0,.87f,.3f,.8f,1.f,.1f,0.f}}};
#ifdef NR_WOOD_GROUND_R108
struct Inputs {Id joint{},alternate{};std::array<float,5> values{};};
#else
using Inputs=foot_emitter::Inputs;
#endif
void* Engine(unsigned route,void* out,Id cue,float amount,void* actor,const Inputs* in,unsigned flags,std::uint8_t scaled){
    alignas(16) std::array<std::uint8_t,0x310> desc{};Put(desc.data(),0,base+0x2b0c8c8);Put(desc.data(),0x178,cue);
    Put(desc.data(),0x2c0,flags);Put(desc.data(),0x2e8,in->joint);Put(desc.data(),0x2f0,3u);BindDesc(desc.data(),0x2c8,actor);
    auto result=SpawnFromCaller(desc.data(),nullptr,route==1?0x1c307b7:0x1c2fe72);
    unsigned generation{};Ptr entry{};
    if(result){
        identity::Read(reinterpret_cast<Ptr>(result)+0x94,generation);identity::Read(reinterpret_cast<Ptr>(result)+0x80,entry);
        if(replaying&&faultAfterStart){faultAfterStart=false;RaiseException(0xe0427401,0,0,nullptr);}
        const auto& v=in->values;
        if(replaying)observer.push_back({{route,flags,scaled,amount,v[0],v[1],v[2],v[3],v[4]},cue,in->joint,reinterpret_cast<Ptr>(actor),generation});
    }
    Put(out,0,entry);Put(out,8,generation);return out;
}
#ifndef NR_WOOD_GROUND_R108
void* __fastcall Surface(void* out,Id cue,float v,void* actor,const void*,const Inputs* c,unsigned flags){
    return Engine(1,out,cue,v,actor,c,flags,0);
}
void* __fastcall Additive(void* out,Id cue,float v,void* actor,const void*,const Inputs* c,unsigned flags,std::uint8_t scaled){
    return Engine(2,out,cue,v,actor,c,flags,scaled);
}
#endif
unsigned NativeFoot(Native& actor,Contact foot,const Settings& m){
    Inputs in{foot.joint,0,{m.gain,m.pitch,m.scale,m.weight,m.water}};alignas(16) std::array<std::uint8_t,16> out{};
    const auto scaled=static_cast<std::uint8_t>(m.scaled);
#ifdef NR_WOOD_GROUND_R108
    Engine(m.route,out.data(),foot.cue,m.amount,actor.bytes.data(),&in,m.flags,scaled);
#else
    if(m.route==1)foot_emitter::SurfaceHook(out.data(),foot.cue,m.amount,actor.bytes.data(),nullptr,&in,m.flags);
    else foot_emitter::AdditiveHook(out.data(),foot.cue,m.amount,actor.bytes.data(),nullptr,&in,m.flags,scaled);
#endif
    unsigned gen{};std::memcpy(&gen,out.data()+8,4);return gen;
}
void Run(bool host){
    observer.clear();const auto& plywood=host?ellieWood:abbyWood;
#ifndef NR_WOOD_GROUND_R108
    foot_emitter::surface=&Surface;foot_emitter::additive=&Additive;foot_emitter::ready.store(true);
    const auto captured=foot_emitter::captured.load(),complete=foot_emitter::completed.load();
#endif
    const auto sourceInc=EnterHub(host,1,false),targetInc=sourceInc+1;theatre.peerIncarnation=targetInc;HubClock(testTick+1);
    const auto start=testTick;std::array<std::vector<Datagram>,4> sent;
    for(unsigned i=0;i<plywood.size();++i){
        HubClock(start+i*500);
#ifndef NR_WOOD_GROUND_R108
        if(i==1){
            const auto scope=shots::channel.HideoutGround(testTick);
            const auto cap=hideout::Capability(!scope.context.link.host);const auto tag=Signer().Mac(hideout::Authenticate(cap,scope,false));
            Datagram bytes(cap.begin(),cap.end());bytes.insert(bytes.end(),tag.begin(),tag.end());
            auto invalid=bytes;invalid.back()^=1;HubReceive(invalid);Must(!peerGroundMaterial,"invalid capability cannot change the peer's delivery mode");
            HubReceive(bytes);Must(peerGroundMaterial,"the paired remote material capability was accepted");
        }
#endif
        Must(NativeFoot(local,plywood[i],levels[i])!=0,"owner's stock material process is preserved");
        for(unsigned retry=0;retry<5;++retry){
            std::vector<Datagram> batch;HubSend(batch);
            for(auto& b:batch)if(b[3]!='C')sent[i].push_back(std::move(b));
            HubClock(testTick+55);
        }
    }
    EnterHub(!host,sourceInc,false,targetInc);const auto at=testTick;
    for(unsigned i=0;i<plywood.size();++i){
        HubClock(at+i*500);
#ifdef NR_WOOD_GROUND_R108
        Must(sent[i].size()==3&&sent[i][0][3]=='1',"published packets carry only source cue and foot joint");
#else
        Must(sent[i].size()==(i?3:6)&&sent[i][0][3]=='2'&&sent[i][1][3]=='2'&&sent[i][2][3]=='2',
             "after negotiation, every original and retry uses only the authored form");
        if(i==0){
            const auto scope=shots::channel.HideoutGround(testTick);wire::Packet compat{};
            for(unsigned n=3;n<6;++n)Must(sent[i][n][3]=='1'&&hideout::Open(sent[i][n],scope,testTick,hubMac,compat)&&
                compat.age>=110&&compat.event.cue==plywood[i].cue,"an r108 peer still gets three original-schema attempts after discovery");
        }
        const auto& material=sent[i][0];const auto scope=shots::channel.HideoutGround(testTick);wire::Packet p{};
        Must(hideout::Open(material,scope,testTick,hubMac,p)&&p.event.cue==plywood[i].cue&&p.event.joint==plywood[i].joint,"authenticated emitter record opens in its original scope");
        auto tampered=material;tampered[40]^=1;Must(!hideout::Open(tampered,scope,testTick,hubMac,p),"changing an authored control rejects its signature");
        auto stale=scope;++stale.context.peerIncarnation;Must(!hideout::Open(material,stale,testTick,hubMac,p),"different actor incarnation cannot adopt source controls");
#endif
        if(i==1){
            // The first enhanced datagram was lost, and a full presenter tick passes.
            // A back-to-back NHG1 companion would have started generic audio here.
            HubClock(testTick+40);HubDraw();
            Must(static_cast<unsigned>(stockCalls+relayCalls)==i,"loss of the first authored datagram preserves the slot through a presentation tick");
        }else HubReceive(sent[i][0]);
        HubReceive(sent[i][1]);HubReceive(sent[i][1]);if(i==1)processState=1;
        HubClock(testTick+30);HubDraw();
        for(const auto& packet:sent[i])HubReceive(packet);
#ifndef NR_WOOD_GROUND_R108
        const auto& seen=observer.at(i);
        Must(seen.values==levels[i]&&seen.cue==plywood[i].cue&&seen.joint==plywood[i].joint&&seen.actor==partner.Address()&&seen.generation,
             "retail material entry receives the original flags, selectors and all six authored scalars on the displayed actor/foot");
        if(i==1)Must(!NativeFoot(partner,plywood[i],levels[i]),"the later additive native material does not start or retune another process during banking");
#endif
        if(i==1){processes[(nextProcess-1)%processes.size()].State(99);processState=99;}
        HubClock(testTick+90);HubDraw();
    }
    HubClock(testTick+800);HubDraw();
    Must(stockCalls==0&&relayCalls==4,"four independent source contacts have four processes after delayed retries and rest");
#ifdef NR_WOOD_GROUND_R108
    Must(observer.empty(),"published ready processes omit every retail gait mixer call");
#else
    Must(observer.size()==4&&foot_emitter::captured.load()-captured==4&&foot_emitter::completed.load()-complete==4,
         "all four retail emitter calls completed once, including slow-bank recovery");
    auto extended=ground_mix::Mix{ground_mix::Emitter::Surface,20,0,1.f,8.5f,6.f,1.f,.5f,120.f};
    Must(ground_mix::Valid(extended),"finite native material values survive beyond arbitrary gain, pitch or water ceilings");
    extended.flags=2;Must(!ground_mix::Valid(extended),"unproved descriptor flag is refused");
    extended.flags=0;extended.gain=std::numeric_limits<float>::infinity();Must(!ground_mix::Valid(extended),"nonfinite mixer input is refused");
    const auto scope=shots::channel.HideoutGround(testTick);wire::Packet finalStep{};finalStep.serial=++serial+20000;
    finalStep.event={Kind::Spatial,3,plywood[0].cue,plywood[0].joint};
    finalStep.event.mix={ground_mix::Emitter::Surface,0,0,1.f,.6f,1.2f,.8f,.5f,0.f};
    const auto data=hideout::EncodeMaterial(finalStep,!scope.context.link.host);const auto tag=Signer().Mac(hideout::Authenticate(data,scope,false));
    Datagram finalWire(data.begin(),data.end());finalWire.insert(finalWire.end(),tag.begin(),tag.end());
    processState=1;faultAfterStart=true;HubReceive(finalWire);HubClock(testTick+30);HubDraw();HubReceive(finalWire);
    Must(!faultAfterStart&&relayCalls==5&&observer.size()==4,"a fault after an authentic process starts retains its generation through a pending bank");
    processes[(nextProcess-1)%processes.size()].State(99);HubClock(testTick+66);HubDraw();HubReceive(finalWire);
    HubClock(testTick+300);HubDraw();
    Must(relayCalls==5&&foot_emitter::completed.load()-complete==4&&!HideoutPending(),"failed post-start control completion is never counted as success and never starts another sound");
    foot_emitter::ready.store(false);foot_emitter::surface=nullptr;foot_emitter::additive=nullptr;
#endif
    std::printf("wood material %s owner=4 ready=4 authored-emitter=%zu\n",host?"P1-to-P2":"P2-to-P1",observer.size());
    shots::channel.SetContext({},testTick);Link({},testTick);
}
}
