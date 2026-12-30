// The real submitter, hook, sender and receiver with wheel lines.
struct Heard {Ptr component{};Id event{},take{};int priority{};std::uint8_t mode{};bool granted{};};
std::vector<Heard> heardLines;
bool __fastcall LineVoice(void* c,const void* ptr){
    const auto& r=*static_cast<const ping_voice::Request*>(ptr);
    heardLines.push_back({Ptr(c),r.event,r.stream,r.priority,r.mode,mark_speaker::NrMarkedEllieRequest(Ptr(c),Ptr(ptr))});
    return r.priority==0; // Stock says yes only to a replay that asks for an answer.
}
#define NEED(x) do{if(!(x)){std::cerr<<"voice wheel line "<<__LINE__<<": " #x "\n";return 1;}}while(0)
int WheelLines(){
    const auto now=GetTickCount64();presentationNow=now;
    base=Ptr(&depth)-ping_voice::MarkQueueCountRva;depth=0;voice=&LineVoice;installed=true;active=true;optionalVoiceOutput=true;
    voiceTable.Put(0xf8,base+nr_feedback::routes::VoiceSubmit.rva);component.Put(0,voiceTable.at);actorTable.Put(0x648,Ptr(&GetterTest));
    for(auto* actor:{&mine,&remote}){actor->Put(0,actorTable.at);actor->Put(0x48,ping_voice::Sid("player"));}
    const auto owner=[&](Fake& who,Id speaker){component.Put(0x50,who.who.entry);component.Put(0x58,who.who.generation);component.Put(0x660,speaker);};
    const auto reset=[&](bool host){
        ClearBodyEvents();session.hub={};window={};heardLines.clear();lastSerial=0;
        session.link={111,333,1,1,now,true,true,true};session.link.host=host;session.mine=mine.who;session.peer=remote.who;
        session.version=1;session.boundAt=now-10;session.bodyAt=now;
    };
    const auto queued=[&]{unsigned n{};for(const auto& o:outgoing)n+=o.serial!=0;return n;};
    using S=ping_voice::Submission;
    for(bool host:{true,false})for(const auto& line:voice_lines::Lines){
        // Said here.
        reset(host);owner(mine,voice_lines::Speakers[line.character]);
        NEED(SpeakLine(mine.at,line,now)==S::Submitted&&heardLines.size()==1);
        const auto& own=heardLines[0];
        NEED(own.event==line.event&&own.take==line.take&&own.mode==2&&own.priority==-1&&queued()==1);
        std::vector<std::vector<std::uint8_t>> packets;
        const Sign sign=[](Span){return Mac{};};const Tx tx=[&](Span b){packets.emplace_back(b.begin(),b.end());return true;};
        for(Id at:{now,now+60,now+120,now+180})Send(at,sign,tx);
        std::erase_if(packets,[](const auto& b){return b[3]!='1';});
        NEED(packets.size()==3&&!queued());
        // Heard on the partner's PC, once, from the partner's character.
        reset(!host);owner(remote,voice_lines::Speakers[line.character]);
        for(const auto& b:packets)NEED(Receive(b,now,[](Span,Span){return true;}));
        Present(&target,now+47,&EnemyTest);Present(&target,now+94,&EnemyTest);
        NEED(heardLines.size()==1&&heardLines[0].event==line.event&&heardLines[0].take==line.take&&heardLines[0].mode==2);
        NEED(!incoming[0].version&&!queued());
    }
    // The same in the hideout, through its own check of the scene and both bodies.
    const auto hideoutRoom=[&](bool host){
        reset(host);auto& h=session.hub;h.context.link=session.link;h.context.scene=native_join::Scene::Hub;
        h.context.place={0x39ac2,0x125bb,0};h.context.rules=172;h.context.localLook=host?8:9;h.context.remoteLook=host?9:8;
        h.context.peerIncarnation=host?22:21;h.incarnation=host?21:22;h.bodies={mine.who,remote.who};h.bodyAt=now;
    };
    const auto clock=[&](Id t){session.link.at=session.bodyAt=session.hub.context.link.at=session.hub.bodyAt=presentationNow=t;};
    for(bool host:{true,false})for(const auto& line:voice_lines::Lines){
        hideoutRoom(host);owner(mine,voice_lines::Speakers[line.character]);NEED(!session.Ready(now)&&session.AudioReady(now));
        NEED(SpeakLine(mine.at,line,now)==S::Submitted&&heardLines.size()==1&&queued()==1);
        std::vector<std::vector<std::uint8_t>> packets;
        for(Id t:{now,now+60,now+120}){
            clock(t);Send(t,[](Span){return Mac{};},[&](Span b){if(b[3]=='1')packets.emplace_back(b.begin(),b.end());return true;});
        }
        NEED(packets.size()==3);
        hideoutRoom(!host);owner(remote,voice_lines::Speakers[line.character]);
        for(Id step=0;step<3;++step){
            const Id t=now+60*step+20;clock(t);NEED(Receive(packets[step],t,[](Span,Span){return true;}));
            clock(t+30);const auto room=session.hub;PresentHideout(&target,t+30,room);
        }
        NEED(heardLines.size()==1&&heardLines[0].event==line.event&&heardLines[0].take==line.take&&!HideoutPending());
    }
    presentationNow=now;
    const auto& joel=*voice_lines::First(3,0);const auto& ellie=*voice_lines::First(0,0);
    reset(true);owner(mine,voice_lines::Speakers[4]);NEED(SpeakLine(mine.at,joel,now)==S::Character&&heardLines.empty()&&!queued());
    owner(mine,voice_lines::Speakers[3]);depth=96;NEED(SpeakLine(mine.at,joel,now)==S::Queue&&heardLines.empty()&&!queued());depth=0;
    mine.Put(0x48,ping_voice::Sid("NetCharacter"));NEED(SpeakLine(mine.at,joel,now)==S::ProcessType&&heardLines.empty());mine.Put(0x48,ping_voice::Sid("player"));
    owner(remote,voice_lines::Speakers[3]);NEED(SpeakLine(mine.at,joel,now)==S::Component&&heardLines.empty());
    NEED(SpeakLine(0,joel,now)==S::AudioOwner);
    // Alone: heard here, nothing to send.
    session.link.connected=false;session.link.at=1;owner(mine,voice_lines::Speakers[3]);
    NEED(SpeakLine(mine.at,joel,now)==S::Submitted&&heardLines.size()==1&&!queued());
    // Ellie's component can have no name. Only the exact line gets the exception, only on her own component.
    reset(true);owner(mine,0);mark_speaker::installed=false;NEED(SpeakLine(mine.at,ellie,now)==S::Character&&heardLines.empty());
    mark_speaker::installed=true;NEED(SpeakLine(mine.at,ellie,now)==S::Submitted&&heardLines.size()==1&&heardLines[0].granted&&queued()==1);
    NEED(SpeakLine(mine.at,joel,now)==S::Character);
    ping_voice::Request other{ellie.event,voice_lines::First(0,1)->take};
    NEED(!mark_speaker::NrMarkedEllieRequest(component.at,Ptr(&other)));
    mark_speaker::installed=false;
    // The separate Emote Wheel calls the stock method itself. The hook shares it once.
    const auto outside=[&](Id event,Id take){ping_voice::Request r{event,take};r.mode=2;return VoiceHook(reinterpret_cast<void*>(component.at),&r);};
    reset(false);owner(mine,voice_lines::Speakers[3]);outside(joel.event,joel.take);
    NEED(heardLines.size()==1&&queued()==1&&outgoing[0].e.cue==joel.event&&outgoing[0].e.joint==joel.take);
    reset(false);const auto extra=ping_voice::Sid("ell-gam-joe-school-fight-corridor-sp-002");outside(0x3d0b059d647f11d3ULL,extra);
    NEED(heardLines.size()==1&&heardLines[0].take==extra&&queued()==1&&outgoing[0].e.joint==voice_lines::First(0,3)->take);
    reset(false);outside(joel.event,0);NEED(heardLines.size()==1&&!queued()); // The game's own random take.
    owner(remote,voice_lines::Speakers[3]);outside(joel.event,joel.take);NEED(heardLines.size()==2&&!queued());
    // A partner copy that is gone or has another voice stays silent and the message ends.
    reset(true);owner(remote,voice_lines::Speakers[4]);NEED(In({Kind::Line,voice_lines::Mode,joel.event,joel.take},now,now,9));
    for(Id at=now+47;at<now+700;at+=47){session.bodyAt=at;session.link.at=at;Present(&target,at,&EnemyTest);}
    NEED(heardLines.empty()&&!incoming[0].version);
    std::puts("PASS r836 every wheel line said once here and once by the partner's character, in the hideout and in encounters, on both seats, with refusals");
    return 0;
}
#undef NEED
