#pragma once

// Included in the native job fixture so both families submit to the same compiled builder.
namespace combined_replay_tests {
using namespace human_stock_fixture;
constexpr Id First=1000000, Last=1064000, Sid=13545460667930156734ULL;
inline Id requested{},observed{};
inline std::int64_t OrdinaryTime(Id,Id){return Last;}
inline Id MatchedTime(std::uintptr_t,Id,unsigned){return requested;}
inline Id sourceObserved{},renderFrame{};
inline ar::HoldEvidence lastHold{};
inline void Observe(unsigned,std::uintptr_t,Id,unsigned,std::int64_t time,bool,std::int64_t source,ar::HoldEvidence evidence){
    observed=time;sourceObserved=source;lastHold=evidence;
}

inline void StoreClip(World& w,bool human,unsigned seq,Id time,float phase,Id sid,bool extraSlot=false){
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
    Require(ar::Store(slot,5,0,seq,time,packet.data(),packet.size(),human?w.epoch:0),"receive combined pose");
}


struct SparseTape {
    std::istream& input;
    std::ostream& output;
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

inline void Family(bool human,bool matched,bool stock,Id selected,bool partial,SparseTape* tape=nullptr){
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
                    if(tape)SparseBracket(w,node,job,replay,*tape);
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
    ar::Deny(slot);ar::ClearHistory(slot,human);ar::ordinaryTwinActors[slot]=0;ar::humanEpochs[slot]=0;
    ar::captureBindings[slot]=0;bound.binding=0;ar::ordinaryDraw=oldDraw;standalone::host_timing::readClock=oldClock;
    hc::retargetImage=oldImage;nr_player_assets::engine=oldEngine;current=nullptr;
}
}
void ReplaySparseInfected(const char* input,const char* output){
    using namespace combined_replay_tests;
    std::ifstream in(input);
    std::ofstream out(output);
    Require(in.good() && out.good(),"open sparse bracket tape");
    SparseTape tape{in,out};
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
