#pragma once
#include "limb_read_probe.hpp"

// Included in the native job fixture so both families submit to the same compiled builder.
namespace combined_replay_tests {
using namespace human_stock_fixture;
constexpr Id First=1000000, Last=1064000, Sid=13545460667930156734ULL;
inline Id requested{},observed{};
inline bool rootProjected{};
inline std::int64_t OrdinaryTime(Id,Id){return Last;}
inline Id MatchedTime(std::uintptr_t,Id,unsigned,bool& projected){projected=rootProjected;return requested;}
inline Id sourceObserved{},renderFrame{};
inline ar::HoldEvidence lastHold{};
inline void Observe(unsigned,std::uintptr_t,Id,unsigned,std::int64_t time,bool,std::int64_t source,ar::HoldEvidence evidence,const std::uint32_t*,unsigned){
    observed=time;sourceObserved=source;lastHold=evidence;
}

template<auto Clock=ar::NowUs>
inline void StoreClip(World& w,bool human,unsigned seq,Id time,float phase,Id sid,bool extraSlot=false,ar::Decoded* decoded=nullptr){
    const unsigned source=human?w.pair.source:w.pair.body.skeleton;
    std::vector<unsigned> words{0x20003,1,0x60007,source,static_cast<unsigned>(sid),static_cast<unsigned>(sid>>32),
                           0,ar::U(phase),0x20004,0};
    if(extraSlot){
        words[1]=2;
        words.insert(words.begin()+2,{nr_census::MakeCmd(nr_census::OpEmpty,2),1u});
    }
    const auto count=static_cast<unsigned>(words.size());
    ar::Table table{};std::vector<std::uint8_t> packet;
    Require(ar::BuildTable(words.data(),count,table)&&ar::Encode(words.data(),count,table,true,packet,true),"encode combined pose");
    ar::human::Wrap(packet,w.pair.body);
    Require(ar::Store<Clock>(slot,5,0,seq,time,packet.data(),packet.size(),human?w.epoch:0,0,nullptr,0,decoded),"receive combined pose");
}


struct SparseTape {
    std::istream& input;
    std::ostream& output;
    unsigned depth{};
    bool phases{};
};

// Drive the ordinary native command builder with two owner samples. The second
// graph clears a scratch slot, so the command-by-command lerp cannot substitute
// for a blend of the two evaluated poses.
template<class Replay>
void SparseBracket(World& w, nr_pose_snap::Node& node, Job& job, Replay replay, SparseTape& tape){
    Id span{};
    Require(static_cast<bool>(tape.input>>span) && span && span<=400000,"read sparse command interval");
    constexpr Id lower=Last+500000;
    StoreClip(w,false,4,lower,19.f,Sid);
    const auto offset=static_cast<std::int64_t>(lower)-static_cast<std::int64_t>(ar::NowUs());
    const nr_enemy::segmented::RootClock clock{lower,static_cast<std::int64_t>(lower+span),offset,7,OrdinaryTime};
    ar::Permit(slot,Address(w.actor.actor),offset,false,Count(),0,clock,w.epoch);
    bool received=false;
    Id frame{},elapsed{},target{};
    unsigned available{};
    while(tape.input>>frame>>elapsed>>target>>available){
        if(available && !received){
            StoreClip(w,false,5,lower+span,29.f,Sid,true);
            received=true;
        }
        requested=lower+target;
        renderFrame=frame;
        if(node.locomotion.frame)node.locomotion.us=ar::NowUs()-elapsed;
        job.cursor=0;
        const auto blends=nr_pose_snap::stats[1].blends.load();
        Require(replay()!=0,"submit sparse ordinary job");
        tape.output<<frame<<' '<<static_cast<std::int64_t>(observed-lower)<<' '
                   <<static_cast<std::int64_t>(sourceObserved-lower)<<' '
                   <<(nr_pose_snap::stats[1].blends.load()-blends)<<'\n';
    }
    Require(tape.input.eof() && tape.output.good() && received,"complete sparse ordinary job replay");
}

// Interpret the emitted fixture clip, empty and blend instructions. The clip's
// measured output is its phase, so the final slot measures the pose independently
// of the playback timestamp reported by the builder.
inline float EvaluatedPhase(const Job& job,float& newerWeight){
    const auto* words=reinterpret_cast<const unsigned*>(job.buffer);
    std::array<float,ar::MaxPoseSlots> poses{};
    newerWeight=0;
    for(unsigned i=0;i<job.cursor;){
        const auto* cmd=words+i;
        const unsigned size=ar::CmdSize(cmd[0]);
        Require(size&&size<=job.cursor-i,"complete pose phase fixture command");
        switch(ar::CmdOp(cmd[0])){
        case nr_census::OpClip: poses.at(cmd[4])=ar::F(cmd[5]);break;
        case nr_census::OpEmpty: poses.at(cmd[1])=0;break;
        case nr_census::OpBlend:
            newerWeight=1.f-ar::F(cmd[5]);
            poses.at(cmd[3])=std::lerp(poses.at(cmd[1]),poses.at(cmd[2]),ar::F(cmd[5]));break;
        case nr_census::OpHeader:case nr_census::OpTerm:break;
        default:Require(false,"unexpected fixture pose instruction");
        }
        i+=size;
    }
    return poses[0];
}

template<class Replay>
void PhaseTape(World& w,Job& job,Replay replay,SparseTape& tape){
    const auto oldNode=nr_pose_snap::nodes[slot].exchange(nullptr);
    unsigned index{},span{},offsetUs{};
    bool checkedCapacity=false;
    while(tape.input>>index>>span>>offsetUs){
        Require(span&&offsetUs<=span,"target inside signed bracket");
        ar::ClearHistory(slot,false);
        constexpr Id lower=2000000;
        StoreClip(w,false,1,lower,2.f,Sid);
        StoreClip(w,false,2,lower+span,12.f,Sid,true);
        requested=lower+offsetUs;
        const auto offset=static_cast<std::int64_t>(requested)-static_cast<std::int64_t>(ar::NowUs());
        const nr_enemy::segmented::RootClock clock{lower,static_cast<std::int64_t>(lower+span),offset,7,OrdinaryTime};
        ar::Permit(slot,Address(w.actor.actor),offset,false,Count(),0,clock,w.epoch);
        if(!checkedCapacity && offsetUs && offsetUs<span){
            const auto capacity=job.reserved;
            job.reserved=10;job.cursor=0;
            Require(replay()!=0&&job.cursor==10&&sourceObserved==lower,"small job keeps the verified lower endpoint");
            job.reserved=capacity;checkedCapacity=true;
        }
        job.cursor=0;sourceObserved=observed=0;
        Require(replay()!=0,"submit archived target with different endpoint graphs");
        float weight{};
        const float phase=EvaluatedPhase(job,weight);
        tape.output<<index<<' '<<span<<' '<<offsetUs<<' '<<sourceObserved-lower<<' '<<weight<<' '<<phase<<'\n';
    }
    Require(tape.input.eof()&&tape.output.good(),"complete recorded pose phase tape");
    nr_pose_snap::nodes[slot]=oldNode;
}

template<class Replay>
void ReplayHistory(World& w,nr_pose_snap::Node& node,Job& job,Replay replay,SparseTape& tape){
    auto& queue=ar::rx[slot];
    const auto storage=queue.e;
    Require(tape.depth==ar::Ring||tape.depth==ar::InfectedRing,"supported recorded queue depth");
    queue.e=storage.first(tape.depth);
    char op{};unsigned event{};
    while(tape.input>>op){
        if(op=='C'){
            tape.input>>event;
            ar::ClearHistory(slot,false);
            node.key[0]={};node.key[1]={};node.locomotion={};node.gap={};
        }else if(op=='S'){
            // Reconstruct the last drawn clip and the selected lower command.
            // The tape supplies capture and receive age independently of frame time.
            Id previous{},lower{},target{},age{};int skew{};
            tape.input>>event>>renderFrame>>previous>>lower>>target>>age>>skew;
            ar::ClearHistory(slot,false);
            node.key[0]={};node.key[1]={};node.locomotion={};node.gap={};
            const auto prime=[&](Id matched,Id wall){
                requested=matched;
                const auto offset=static_cast<std::int64_t>(wall)-static_cast<std::int64_t>(ar::NowUs());
                nr_enemy::segmented::RootClock clock{1,static_cast<std::int64_t>(matched),offset,7,OrdinaryTime};
                ar::Permit(slot,Address(w.actor.actor),offset,false,Count(),0,clock,w.epoch);
                job.cursor=0;lastHold={};observed=sourceObserved=0;
                return replay()!=0;
            };
            StoreClip(w,false,1,previous,2.f,Sid);
            Require(prime(previous,previous)&&observed==previous,"seed last displayed endpoint");
            ar::Invalidate(queue.e[(queue.next-1)%queue.e.size()]);
            StoreClip(w,false,2,lower,2.125f,Sid);
            auto& entry=queue.e[(queue.next-1)%queue.e.size()];
            entry.receivedUs=ar::NowUs()-age;
            ++renderFrame;
            const bool ok=prime(target,lower+skew);
            const auto selectedClock=observed;
            const auto selectedReason=lastHold.reason;
            if(ok&&observed>previous&&observed<lower){
                // Inspect the submitted slot-zero clip phase before the next bracket consumes the endpoint.
                const auto* words=reinterpret_cast<const unsigned*>(job.buffer);
                const float expected=2.f+0.125f*float(observed-previous)/float(lower-previous);
                Require(job.cursor>=10&&std::abs(ar::F(words[7])-expected)<0.00001f,
                        "the submitted phase agrees with the intermediate clock");
                ++renderFrame;
                Require(prime(target,lower+skew)&&observed==selectedClock,"a repeated stale draw holds its actual phase");
                ++renderFrame;
                Require(prime(lower,lower)&&observed==lower,"the returning ordinary job consumes the signed endpoint");
            }
            tape.output<<event<<' '<<ok<<' '<<selectedClock<<' '<<unsigned(selectedReason)<<'\n';
        }else if(op=='P'){
            unsigned seq{};Id time{};tape.input>>seq>>time;
            StoreClip(w,false,seq,time,float(time%500000)/25000.f,Sid);
        }else if(op=='D'){
            Id elapsed{};tape.input>>renderFrame>>elapsed>>requested;
            const auto offset=static_cast<std::int64_t>(requested)-static_cast<std::int64_t>(ar::NowUs());
            const nr_enemy::segmented::RootClock clock{1,static_cast<std::int64_t>(requested),offset,7,OrdinaryTime};
            ar::Permit(slot,Address(w.actor.actor),offset,false,Count(),0,clock,w.epoch);
            if(node.locomotion.frame)node.locomotion.us=ar::NowUs()-elapsed;
            job.cursor=0;lastHold={};sourceObserved=0;observed=0;
            const auto blends=nr_pose_snap::stats[1].blends.load();
            const bool ok=replay()!=0;
            tape.output<<event<<' '<<renderFrame<<' '<<ok<<' '<<sourceObserved<<' '<<observed<<' '
                       <<unsigned(lastHold.reason)<<' '<<lastHold.before<<' '<<lastHold.after<<' '
                       <<(nr_pose_snap::stats[1].blends.load()-blends)<<'\n';
        }else Require(false,"unknown command history input");
        Require(bool(tape.input),"complete command history record");
    }
    queue.e=storage;
    Require(tape.input.eof()&&tape.output.good(),"complete command history replay");
}

inline Id fixtureTime{};
inline Id ReadTime(){return fixtureTime;}
inline Id hookAsset{},hookClip{};
inline unsigned drawClocks{};
inline thread_local limb_read_tests::Pair* drawReads{};
inline Id DrawTime(){
    if(drawReads)drawReads->End(limb_read_tests::Site::Replay);
    ++drawClocks;return fixtureTime++;
}
inline Id LookupHook(unsigned,Id sid){return sid==hookClip?hookAsset:Id{};}
inline Id __fastcall UnexpectedStock(Id,Id,Id){return 0;}
inline Id finalAge{},revealUntil{};
inline unsigned stockCalls{};
inline Id SubmissionTime(){
    if(++drawClocks==1)return fixtureTime+249999;
    if(drawReads)drawReads->End(limb_read_tests::Site::Builder);
    // In the third run, the watch becomes visible only at the final check.
    // A job prepared earlier would incorrectly label a peer draw as stock.
    if(revealUntil)standalone::limb_record::until=revealUntil;
    return fixtureTime+finalAge;
}
inline Id __fastcall StockAfterMove(Id,Id,Id list){
    ++stockCalls;
    auto& job=*reinterpret_cast<Job*>(list);
    Require(!job.cursor&&job.reserved==10,"expired submission left stock an empty list");
    const std::array<unsigned,10> stock{0x20003,1,0x60007,0,unsigned(hookAsset),unsigned(hookAsset>>32),
                                        0,ar::U(9.f),0x20004,0};
    std::memcpy(reinterpret_cast<void*>(job.buffer),stock.data(),sizeof(stock));
    job.cursor=10;return job.buffer+4;
}
inline void MovedWindow(World& w,std::array<Id,2>& handle){
    namespace lr=standalone::limb_record;
    const auto actor=Address(w.actor.actor),control=Address(w.actor.control);
    auto previous=w.actor.actor;
    std::array<unsigned char,96> previousControl{};
    Set(previous,0x1b8,Address(previousControl));
    const auto registered=Address(previous);
    auto& receiver=ar::twinReceivers[slot];
    receiver.handle=Address(handle);ar::ordinaryTwinActors[slot]=registered;
    nr_census::original=StockAfterMove;
    auto skel=Address(w.actor.skel);
    for(Id age:{250000,250001}){
        std::array<unsigned,10> baseline{};
        limb_read_tests::Pair reads;
        for(unsigned mode:{0,1,2}){
            limb_read_tests::CombatMode combatMode(mode!=0);
            lr::enabled=mode!=0;
            handle[1]=registered;
            ar::ClearHistory(slot,false);fixtureTime=3000000;
            StoreClip<ReadTime>(w,false,1,First,2.f,hookClip);
            const auto at=Count();requested=First;
            const auto offset=std::int64_t(First)-std::int64_t(fixtureTime+249999);
            ar::Permit(slot,registered,offset,false,at,0,{1,First,offset,7,OrdinaryTime},w.epoch);
            nr_census::Note(slot,0,registered,5,0,false,at);
            handle[1]=actor;
            Require(nr_census::MovedReceiver(slot,control,at).body==actor,"live handle moved before roster refresh");
            Id ref{};
            if(mode){
                ref=lr::Start({{lr::ident::BodyOf(actor),0,5,8888,identity,1,2,0,1,false},0,0,71,0,91,92,-1,true},actor,0);
                Require(ref&&lr::Find(0,control).ref==ref,"moved receiver has a live watch");
            }
            revealUntil=mode==2?lr::until.exchange(0):0;
            const auto prior=lr::frames.total.load();
            std::array<unsigned,10> words{};Job job{Address(words),10};
            drawClocks=stockCalls=0;observed=0;finalAge=age;
            drawReads=&reads;reads.Begin(mode!=0);
            const auto built=nr_census::Hook<LookupHook,SubmissionTime>(control,Address(skel),Address(job));
            drawReads=nullptr;
            const bool peer=age==250000;
            Require(drawClocks==2&&stockCalls==unsigned(!peer)&&built==job.buffer+4&&job.cursor==10&&
                    observed==(peer?First:0)&&ar::F(words[7])==(peer?2.f:9.f),"final receipt age alone controls moved submission");
            const auto total=lr::frames.total.load();
            lr::Row row{};
            Require(total==prior+(mode?(peer?1:2):0)&&(!mode||(
                lr::frames.cells[total%lr::frames.cells.size()].Load(row,total)&&row.ref==ref&&
                row.stage==(peer?lr::Stage::PeerDraw:lr::Stage::StockDraw)&&
                (peer?row.sequence==1:row.reason==unsigned(standalone::continuity::Revoked)))),
                "watch starts after the submission decision and records the actual draw");
            if(!mode)baseline=words;
            else Require(!std::memcmp(words.data(),baseline.data(),sizeof(words)),"identical moved draw bytes");
            std::cout<<"moved age "<<age<<" mode "<<mode<<" clocks "<<drawClocks<<" stock "<<stockCalls
                     <<" phase "<<ar::F(words[7])<<" bytes "<<sizeof(words)<<'\n';
        }
    }
    revealUntil=0;receiver.handle=0;ar::ordinaryTwinActors[slot]=actor;
    std::puts("PASS r709 relocated production hook submits at 250000 us and calls stock at 250001 us, 40 bytes equal");
}


inline void ReceiveWindow(World& w){
    namespace lr=standalone::limb_record;
    constexpr Id clip=0x0005f22a65cb0a3f,arrival=2000000;
    w.asset.SetTo(clip,w.pair.body.skeleton,w.pair.body.hierarchy,65535);
    hookAsset=w.asset.Ptr();hookClip=clip;
    const auto oldArmed=nr_census::armed.exchange(true);
    const auto original=std::exchange(nr_census::original,&UnexpectedStock);
    const auto actor=Address(w.actor.actor),control=Address(w.actor.control);
    std::array<Id,2> handle{0,actor};Set(w.actor.actor,0x80,Address(handle));
    const auto priorUntil=lr::until.load();
    auto skel=Address(w.actor.skel);
    const bool wasEnabled=lr::enabled.load();
    for(Id age:{1,249999,250000,250001}){
        std::array<unsigned,10> baseline{};
        limb_read_tests::Pair reads;
        for(bool record:{false,true}){
            limb_read_tests::CombatMode combatMode(record);
            lr::enabled=record;
            Id ref{};
            if(record){
                lr::Shot shot{{lr::ident::BodyOf(actor),0,5,8888,identity,1,2,0,1,false},0,0,71,0,91,92,-1,true};
                ref=lr::Start(shot,actor,0);
                Require(ref&&lr::Find(0,control).ref==ref,"live watch on matched animation control");
            }
            ar::ClearHistory(slot,false);
            std::array<unsigned,10> words{};Job job{Address(words),10};
            const auto draw=[&](Id target,Id wall){
                requested=target;
                const auto offset=std::int64_t(wall)-std::int64_t(fixtureTime);
                const nr_enemy::segmented::RootClock clock{1,std::int64_t(target),offset,7,OrdinaryTime};
                ar::Permit(slot,Address(w.actor.actor),offset,false,Count(),0,clock,w.epoch);
                job.cursor=0;observed=0;lastHold={};words.fill(0);
                nr_census::Note(slot,0,actor,5,0,false,Count());
                const auto prior=lr::frames.total.load();
                drawClocks=0;
                if(target!=First){drawReads=&reads;reads.Begin(record);}
                const auto built=nr_census::Hook<LookupHook,DrawTime>(control,Address(skel),Address(job));
                drawReads=nullptr;
                lr::Row row{};
                const bool logged=lr::frames.total==prior+1&&lr::frames.cells[(prior+1)%lr::frames.cells.size()].Load(row,prior+1)&&
                    row.ref==ref&&row.stage==lr::Stage::PeerDraw;
                const bool correct=built&&job.cursor==10&&drawClocks==1&&(record?logged:lr::frames.total==prior);
                if(!correct)std::cerr<<"draw result "<<bool(built)<<" cursor "<<job.cursor<<" clocks "<<drawClocks
                    <<" log count "<<lr::frames.total-prior<<" stage "<<unsigned(row.stage)<<" ref "<<row.ref<<" expected "<<ref<<'\n';
                return correct;
            };
            fixtureTime=arrival-32000;
            StoreClip<ReadTime>(w,false,1,First,2.f,clip);
            Require(draw(First,First)&&observed==First,"seed prior displayed pose");
            auto& q=ar::rx[slot];ar::Invalidate(q.e[(q.next-1)%q.e.size()]);
            fixtureTime=arrival;
            ar::Decoded decoded;
            StoreClip<ReadTime>(w,false,2,1032000,2.125f,clip,false,&decoded);
            const auto& entry=q.e[(q.next-1)%q.e.size()];
            Require(entry.receivedUs==arrival&&entry.arrivalUs==arrival&&entry.sequence==2&&
                    entry.gen.load()&&!(entry.gen.load()&1),"receipt published before package inspection");
            bool ok=false;
            const auto concurrent=[&]{
                fixtureTime+=age;
                std::thread worker([&]{ok=draw(1048000,1452000);});
                worker.join();
            };
            if(record){
                const auto clips=decoded.Inspect([&](const char* name){concurrent();return lr::Loaded(name);});
                Require(clips.count==1&&clips.clips[0].id==clip&&clips.clips[0].package!=UINT_MAX,"package lookup ran");
            }else concurrent();
            const bool stale=age>250000;
            Require(ok&&observed==(stale?First:1016000)&&ar::F(words[7])==(stale?2.f:2.0625f)&&
                    lastHold.reason==(stale?ar::HoldReason::Stale:ar::HoldReason::None),"late lower list boundary");
            if(!record)baseline=words;
            else Require(!std::memcmp(words.data(),baseline.data(),sizeof(words)),"identical native draw bytes during package lookup");
            std::cout<<"receive age "<<age<<" recorder "<<record<<" selected "<<observed<<" phase "<<ar::F(words[7])<<'\n';
        }
    }
    MovedWindow(w,handle);
    lr::enabled=wasEnabled;lr::until=priorUntil;nr_census::slots[slot].ac=0;nr_census::slots[slot].at=0;
    nr_census::armed=oldArmed;nr_census::original=original;
    std::cout<<"PASS r709 watched production hook advances at 250000 us and holds at 250001 us, 40 bytes equal per pair\n";
    std::cout<<"PASS r709 receive clock and concurrent package draw at the 250 ms cutoff, 40 bytes equal per case\n";
}

inline void Family(bool human,bool matched,bool stock,Id selected,bool partial,SparseTape* tape=nullptr,bool window=false){
    World w;current=&w;
    w.SetPair({1961772386,3528818225,{647418036,3088296612,181}});
    w.SetClip(Sid);
    if(!human)w.asset.SetTo(Sid,w.pair.body.skeleton,w.pair.body.hierarchy,65535);
    const Id epoch=human?w.epoch:0;
    ar::ClearHistory(slot,human);
    auto& bound=ar::twinReceivers[slot];
    bound.gate=nullptr;bound.handle=0;bound.id=identity;bound.generation=generation;bound.look=look;
    bound.binding=w.epoch;bound.input=ar::RigInput::Ready;
    ar::humanEpochs[slot]=epoch;ar::captureBindings[slot]=w.epoch;ar::ordinaryTwinActors[slot]=Address(w.actor.actor);
    const auto oldEngine=nr_player_assets::engine;nr_player_assets::engine.lookup=r23_native_face_fixture::TableLookup;
    const auto oldImage=hc::retargetImage.exchange(Address(w.enabled)-standalone::retail::human_clip::RetargetEnabled);
    const auto oldClock=standalone::host_timing::readClock.exchange(matched?MatchedTime:nullptr);
    const auto oldDraw=ar::ordinaryDraw.exchange(Observe);
    requested=selected;observed=0;
    StoreClip(w,human,1,First,2.f,Sid);
    StoreClip(w,human,2,Last,12.f,partial?Sid+1:Sid);
    const auto offset=static_cast<std::int64_t>(Last)-static_cast<std::int64_t>(ar::NowUs());
    const nr_enemy::segmented::RootClock clock{First,Last,offset,7,OrdinaryTime};
    ar::Permit(slot,Address(w.actor.actor),offset,human,Count(),epoch,clock,w.epoch);
    std::array<unsigned,128> words{};Job job{Address(words),128};auto skel=Address(w.actor.skel);
    const auto lookup=[&](unsigned,Id sid){return sid==Sid?w.asset.Ptr():Id{};};
    const auto replay=[&]{
        return ar::TryReplay(slot,Address(skel),Address(job),Count(),epoch,0,lookup,true,nullptr,{Row,Source});
    };
    const auto accepted=replay()!=0;
    Require(accepted==(!human||stock),"family-specific lookup decision in the combined job");
    const auto output=accepted?ar::F(words[7]):0.f;
    const auto expected=human&&!standalone::host_timing::humanAllStates.load()?Last:partial?First:selected;
    const float phase=2.f+10.f*static_cast<float>(expected-First)/static_cast<float>(Last-First);
    if(accepted){
        Id operand{};std::memcpy(&operand,words.data()+4,sizeof operand);
        Require(job.cursor==10&&operand==w.asset.Ptr()&&std::abs(output-phase)<.001f,"submitted asset and phase agree with the family clock");
        if(!human||standalone::host_timing::humanAllStates.load()){
            Require(observed==expected,"ordinary draw reports the endpoint that actually resolved");
            if(matched&&!human){
                if(!partial){
                    namespace snap=nr_pose_snap;
                    namespace frames=standalone::ordinary_transition;
                    snap::Node node{};
                    node.actor=Address(w.actor.actor);node.skeleton=skel;
                    node.hierarchy=Address(w.actor.hier);node.generation=w.epoch;
                    const auto oldNode=snap::nodes[slot].exchange(&node);
                    const bool oldEnabled=snap::enabled.exchange(true);
                    const auto oldFrame=frames::frameClock.exchange(+[]()->Id{return renderFrame;});
                    requested=Last;renderFrame=100;job.cursor=0;
                    Require(replay() && observed==Last && job.cursor==10,"seed ordinary running job");
                    ++renderFrame;job.cursor=0;node.locomotion.us=ar::NowUs()-16000;
                    Require(replay() && node.locomotion.saved && job.cursor==14,"capture the real repeated output");
                    const Id returning=Last+100000;
                    StoreClip(w,false,3,returning,19.f,Sid);
                    requested=returning;++renderFrame;job.cursor=0;node.locomotion.us=ar::NowUs()-16000;
                    Require(replay() && observed>Last && observed<returning && sourceObserved==returning &&
                            job.cursor==24 && words[1]==2 && words[8]==nr_census::MakeCmd(0x21,4) &&
                            ar::permission[slot].display.time==returning,
                            "submit eased ordinary pose and preserve the authenticated source receipt");
                    if(!tape){
                        node.locomotion={};
                        rootProjected=true;
                        requested=returning+20000;
                        ++renderFrame;job.cursor=0;
                        Require(replay() && sourceObserved==requested &&
                                std::abs(ar::F(words[7])-20.4f)<.001f,
                                "projected ordinary root evaluates the running clip at its shared time");
                        auto& queue=ar::rx[slot];
                        auto& latest=queue.e[(queue.next-1)%queue.e.size()];
                        const auto rx=latest.receivedUs;
                        latest.receivedUs=ar::NowUs()-250001;
                        ++renderFrame;job.cursor=0;
                        Require(replay() && lastHold.reason==ar::HoldReason::Stale &&
                                std::abs(ar::F(words[7])-20.4f)<.001f,
                                "stale commands hold the projected clip without rewinding its phase");
                        latest.receivedUs=rx;
                        rootProjected=false;
                        node.locomotion={};
                        ++renderFrame;job.cursor=0;
                        Require(replay() && sourceObserved==returning && ar::F(words[7])==19.f,
                                "ordinary endpoint without root continuation keeps the authenticated phase");
                    }
                    if(tape&&tape->phases)PhaseTape(w,job,replay,*tape);
                    else if(tape&&tape->depth)ReplayHistory(w,node,job,replay,*tape);
                    else if(tape)SparseBracket(w,node,job,replay,*tape);
                    frames::frameClock=oldFrame;snap::enabled=oldEnabled;snap::nodes[slot]=oldNode;
                    if(tape){
                        ar::ClearHistory(slot,false);
                        StoreClip(w,false,1,First,2.f,Sid);
                        StoreClip(w,false,2,Last,12.f,Sid);
                        ar::Permit(slot,Address(w.actor.actor),offset,false,Count(),epoch,clock,w.epoch);
                    }
                    requested=selected;job.cursor=0;
                    Require(replay() && observed==expected,"reset the baseline job before permit loss");
                }
                requested=First-1;job.cursor=0;
                Require(replay() && lastHold.reason==ar::HoldReason::NoEarlier &&
                        lastHold.target==requested && !lastHold.before && lastHold.after==1,
                        "early matched target records the first usable later command");
                requested=selected;job.cursor=0;
                Require(replay() && lastHold.reason==ar::HoldReason::None,"fresh job clears hold reason");
                ar::permission[slot].until=0;job.cursor=0;observed=0;
                Require(replay()&&observed==expected && lastHold.reason==ar::HoldReason::Permit &&
                        !lastHold.target && !lastHold.after,"expired permit holds before bracket selection");
            }
        }
    }else Require(!job.cursor,"strict miss keeps the original job buffer");
    std::cout<<"combined replay "<<(matched?"matched":"newest")<<' '<<(stock?"stock":"strict")<<' '
             <<(human?"human":"infected")<<" partial "<<partial<<" words "<<job.cursor<<" phase "<<output
             <<" capture "<<observed<<'\n';
    if(window)ReceiveWindow(w);
    ar::Deny(slot);ar::ClearHistory(slot,human);ar::ordinaryTwinActors[slot]=0;ar::humanEpochs[slot]=0;
    ar::captureBindings[slot]=0;bound.binding=0;ar::ordinaryDraw=oldDraw;standalone::host_timing::readClock=oldClock;
    hc::retargetImage=oldImage;nr_player_assets::engine=oldEngine;current=nullptr;
}
}
void TestLimbReceiveWindow(){
    using namespace combined_replay_tests;
    const bool enabled=ar::on.exchange(true);
    Family(false,true,false,(First+Last)/2,false,nullptr,true);
    ar::on=enabled;
}
void TestMovedInfectedPublisher(){
    namespace cmd=standalone::r97_commands;
    using namespace combined_replay_tests;
    std::array<std::uintptr_t,2> handle{};
    std::array<std::array<std::byte,0x200>,2> bodies{};
    std::uintptr_t controls[2]{};
    cmd::Actor a{};
    a.key={810,55,0};a.id=101;a.look=111;a.generation=7;a.peerId=202;
    a.room={1,2,3,4,5};a.ordinaryTwin=true;a.nativeHandle=Address(handle);
    const auto armed=nr_census::armed.exchange(true),enabled=ar::on.exchange(true);
    const auto every=ar::enemySendEveryList.exchange(true);
    for(unsigned i=0;i<2;++i){
        const auto put=[&](unsigned off,const auto& value){std::memcpy(bodies[i].data()+off,&value,sizeof(value));};
        put(0x80,a.nativeHandle);put(0x94,a.generation);put(0xc0,a.id);put(0x180,a.look);
        put(0x1b8,reinterpret_cast<std::uintptr_t>(&controls[i]));
    }
    const auto post=[&](unsigned t){cmd::SetActors(std::span(&a,1),true,810,t);cmd::Refresh(810,t);};
    handle[1]=a.actor=Address(bodies[0]);post(1000);
    const auto index=nr_census::Match(reinterpret_cast<std::uintptr_t>(&controls[0]),1000);
    Require(index>=0,"initial infected control enrolled");
    const auto token=ar::captureBindings[index].load();
    const auto publish=[&](unsigned us){
        const unsigned words[]={0x20003,1,0x60007,647418036,41,0,0,ar::U(1.f),0x20004,0};
        ar::CaptureJob capture(index);
        ar::Publish(index,words,10,us,{0,{647418036,3088296612,181}});
    };
    cmd::Record first{},second{};publish(1000000);
    Require(cmd::Take(index,810,1000000,first)&&first.payload.size()>1,"first translated list sent");
    handle[1]=Address(bodies[1]);
    const auto ac=reinterpret_cast<std::uintptr_t>(&controls[1]);
    Require(nr_census::MovedPublisher(ac,1015)==index&&
            !nr_census::PublisherBody(index,reinterpret_cast<std::uintptr_t>(&controls[0]),token),
            "new control matched before roster poll and old one rejected");
    publish(1016000);
    cmd::Refresh(810,1016);
    a.actor=handle[1];post(1017);
    Require(ar::captureBindings[index]==token&&cmd::Take(index,810,1017000,second)&&
            second.payload.size()>1&&second.sequence>first.sequence&&second.captureUs==1016000,
            "queued publication and encoder survive both relocation refreshes");
    Require(cmd::SenderBinding(index,810,{1,2,3,4},{})==token&&
            !cmd::SenderBinding(index,810,{1,3,3,4},{}),"ordinary publisher retains its scoped delivery lease");
    cmd::Record next{};
    cmd::RefreshSendTable(index);
    publish(1020000);
    Require(cmd::Take(index,810,1020000,next)&&next.captureUs==1020000,"next source is captured during socket recovery");
    ar::ClearHistory(index,false);
    Require(ar::Store(index,a.key.spawner,0,next.sequence,1020000,next.payload.data(),next.payload.size()),
            "the next publication decodes without a prior receiver dictionary");
    ar::ClearHistory(index,false);
    ++a.generation;std::memcpy(bodies[1].data()+0x94,&a.generation,sizeof(a.generation));
    Require(!nr_census::PublisherBody(index,ac,token),"recycled generation rejected before refresh");
    post(1030);
    Require(ar::captureBindings[index]!=token&&!cmd::Take(index,810,1030000,second),"replacement drops old bank");
    cmd::SetActors({},true,810,1040);cmd::Refresh(810,1040);
    nr_census::armed=armed;ar::on=enabled;ar::enemySendEveryList=every;
    std::cout<<"PASS relocated infected publication, early control lookup and recycled handle rejection\n";
}
void ReplaySparseInfected(const char* input,const char* output,unsigned depth,bool phases){
    using namespace combined_replay_tests;
    std::ifstream in(input);
    std::ofstream out(output);
    Require(in.good() && out.good(),"open sparse bracket tape");
    SparseTape tape{in,out,depth,phases};
    const bool enabled=ar::on.exchange(true);
    Family(false,true,false,(First+Last)/2,false,&tape);
    ar::on=enabled;
}
void CombinedReplayJobs(bool matched,bool stock,std::uint64_t capture){
    using namespace combined_replay_tests;
    const bool enabled=ar::on.exchange(true),humans=ar::humans.exchange(true);
    Family(false,matched,stock,capture,false);
    const bool all=standalone::host_timing::humanAllStates.load();
    Family(true,matched||all,stock||all,all?First:capture,false);
    if(all)Family(true,true,true,(First+Last)/2,true);
    if(matched)Family(false,true,stock,(First+Last)/2,true);
    ar::on=enabled;ar::humans=humans;
}

void TestHumanReceiverMove(const std::filesystem::path& input,const std::filesystem::path& output){
    using namespace combined_replay_tests;
    World world;
    current=&world;
    world.SetPair({42,7,{42,7,64}});
    world.SetClip(Sid);
    const auto oldArmed=nr_census::armed.exchange(true);
    const auto oldOn=ar::on.exchange(true),oldHumans=ar::humans.exchange(true);
    const auto oldAll=standalone::host_timing::humanAllStates.load();
    const auto oldOwner=ar::nativeInfectedJob.load();
    namespace motion=standalone::host_motion;
    static motion::Owner owner{};
    static motion::Time age{};
    static bool terminal{};
    const auto stock=hc::stockMode.exchange(true);
    const auto oldEngine=nr_player_assets::engine;
    nr_player_assets::engine.lookup=r23_native_face_fixture::TableLookup;
    const auto original=nr_census::original;
    static unsigned calls{},late{};late=0;
    static Id expected[3]{};
    static standalone::continuity::Decision atStock{};
    nr_census::original=+[](std::uintptr_t a,std::uintptr_t b,std::uintptr_t c)->std::uintptr_t{
        ++calls;
        Require(a==expected[0]&&b==expected[1]&&c==expected[2],"same builder arguments");
        if(auto* d=standalone::human_layers::DecisionForJob()){
            atStock=*d;
            const std::uint8_t marker=ar::human::Native;
            if(ar::Store(slot,5,0,UINT32_C(10000000),ar::NowUs(),&marker,1,current->epoch)){
                Require((standalone::continuity::resets[slot].load()&15)==standalone::continuity::NativeMarker,
                        "accepted late marker records a real reset");
                ++late;
            }
        }
        SetLastError(2345);return 37;
    };
    std::array<std::uintptr_t,2> handle{};
    auto oldBody=world.actor.actor;
    std::array<unsigned char,96> oldControl{};
    Set(oldBody,0x80,Address(handle));
    Set(world.actor.actor,0x80,Address(handle));
    std::ifstream tape(input);
    std::ofstream result(output);
    unsigned index{},seq{},mode{};
    while(tape>>index>>seq>>mode){
        // Mode zero is an unmoved peer. The other jobs enter before the roster refresh.
        auto& bound=ar::twinReceivers[slot];
        const bool handoff=mode>=9;
        const auto registered=mode&&!handoff?Address(oldBody):Address(world.actor.actor);
        standalone::host_timing::humanAllStates=handoff;
        owner=mode==10?motion::Owner::Signed:mode==11?motion::Owner::Dead:
              mode==14?motion::Owner::Unknown:motion::Owner::Ordinary;
        terminal=mode==13;age=0;
        if(handoff){
            Require(bool(tape>>age),"read the human root sample age");
            ar::nativeInfectedJob=+[](unsigned,std::uintptr_t,Id){
                motion::Source source{};source.received=1000000;source.age=age;
                return !motion::HumanHandoffPose(owner,true,terminal,&source,1000000);
            };
        }else ar::nativeInfectedJob=oldOwner;
        const auto control=Address(world.actor.control);
        Set(oldBody,nr_census::AnimControlOffset,mode==2?control:Address(oldControl));
        Set(world.actor.actor,0x94,generation);
        Set(world.actor.actor,0x180,look);
        handle[1]=Address(world.actor.actor);
        world.Queue(Sid,7.f);
        ar::ClearHistory(slot,true);
        StoreClip(world,true,seq,ar::NowUs()-1000,7.f,Sid);
        const auto at=Count();
        bound.handle=Address(handle);bound.input=ar::RigInput::Ready;
        ar::ordinaryTwinActors[slot]=registered;
        ar::Permit(slot,registered,0,true,at,world.epoch,{},world.epoch);
        nr_census::Note(slot,0,registered,5,0,true,at,world.epoch,generation);
        if(mode==3)Set(world.actor.actor,0x94,generation+1);
        if(mode==4)Set(world.actor.actor,0x180,look+1);
        if(mode==5)ar::ordinaryTwinActors[slot]=0;
        if(mode==6)ar::humanEpochs[slot]=world.epoch+1;
        if(mode==7)ar::permission[slot].until=0;
        std::array<unsigned,64> words{};
        Job job{Address(words),static_cast<unsigned>(words.size())};
        auto skel=Address(world.actor.skel);
        standalone::human_layers::Trace trace{};
        trace.actor=Address(world.actor.actor);
        auto* prior=standalone::human_layers::tracing.Set(&trace);
        bool peer=false;
        const auto lookup=[&](unsigned source,Id sid){
            if(mode==8)handle[1]=Address(oldBody);
            if(mode==15)owner=motion::Owner::Signed;
            return source==42&&sid==Sid?world.asset.Ptr():Id{};
        };
        calls=0;expected[0]=control;expected[1]=Address(skel);expected[2]=Address(job);
        const auto returned=nr_census::BuildJob(control,Address(skel),Address(job),lookup,false,&peer);
        const auto lastError=GetLastError();
        Require(calls==unsigned(!peer)&&(peer||(returned==37&&lastError==2345)),"stock once, exact result and error");
        if(!peer&&standalone::continuity::enabled){
            const auto& d=trace.result.decision;
            Require(d.reset==atStock.reset&&d.check==atStock.check&&d.check!=standalone::continuity::Unknown,
                    "stock reason fixed before late publication");
        }
        standalone::human_layers::tracing.Set(prior);
        if(peer){
            Id asset{};std::memcpy(&asset,words.data()+4,sizeof asset);
            Require(job.cursor==10&&asset==world.asset.Ptr()&&ar::F(words[7])==7.f&&trace.result.sequence==seq,
                    "relocated human must submit the verified asset, phase and signed sequence");
        }else Require(!job.cursor,"refused human job leaves the stock buffer intact");
        result<<index<<' '<<mode<<' '<<peer<<' '<<trace.result.sequence<<'\n';
        ar::Deny(slot);
    }
    if(late)std::cout<<"PASS r647 late native markers after decision "<<late<<'\n';
    Require(tape.eof()&&result.good(),"complete human relocation controls");
    ar::ClearHistory(slot,true);ar::ordinaryTwinActors[slot]=0;ar::captureBindings[slot]=0;ar::humanEpochs[slot]=0;
    ar::twinReceivers[slot].binding=0;ar::twinReceivers[slot].handle=0;
    nr_census::slots[slot].ac=0;nr_census::slots[slot].at=0;
    nr_census::original=original;nr_census::armed=oldArmed;ar::on=oldOn;ar::humans=oldHumans;
    standalone::host_timing::humanAllStates=oldAll;ar::nativeInfectedJob=oldOwner;
    hc::stockMode=stock;nr_player_assets::engine=oldEngine;current=nullptr;
}
