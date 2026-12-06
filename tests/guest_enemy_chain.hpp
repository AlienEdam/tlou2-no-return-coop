#pragma once
#include "../src/guest_enemy_chain.hpp"
namespace r66_enemy_phase {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Action;
using vr::Id;
using vr::Move;
using vr::PhaseArrival;
inline constexpr std::array<Id,4> Names{0x47e83685417cb440,0x69544574eecbac3f,0x1bd2bef566933d9d,0xd6c1766b77db7d59};
inline Move First(){
    Move m{};m.spawner=87;m.ordinal=3;m.hostId=58917;m.guestId=54767;m.npcAttacks=true;m.name=Names[0];return m;
}
inline Action Chosen(std::size_t i,bool host){
    return {320+2*i+static_cast<unsigned>(host),Names.at(i),{host?0x1500000000ULL:0x1700000000ULL,static_cast<std::uint32_t>(i),12}};
}
inline Move Follow(const Move& last,unsigned stage){
    Move m{};const auto prior=Chosen(stage-1,true),next=Chosen(stage,true);
    Check(vr::AdvanceOwner(last,prior,next.lineage,next,m),"P1's native selection advances the same runner action");
    return m;
}
inline void Units(){
    auto first=First();first.episode=4;first.serial=4;
    auto second=Follow(first,1),third=Follow(second,2);second.serial=5;third.serial=6;
    const auto root=Chosen(0,false),swing=Chosen(1,false);
    vr::Pair pair{};pair.attacker.handle={421,7,0};pair.defender.handle={780,4,0};pair.attacker.id=54767;pair.defender.id=11;
    pair.attackerBody=3104;pair.defenderBody=6016;
    vr::GuestEnemyChain chain;chain.Open(2,pair,first,root);
    Check(chain.scope==2&&chain.Receive(2,pair,third,root)==PhaseArrival::Outside,"a phase cannot skip its signed predecessor");
    auto unrelated=second;++unrelated.episode;
    Check(chain.Receive(2,pair,unrelated,root)==PhaseArrival::Outside,"unrelated network episode refused");
    auto changed=pair;++changed.attacker.handle.generation;
    Check(!chain.Permits(2,changed,swing.name,root,swing.lineage)&&!chain.Permits(3,pair,swing.name,root,swing.lineage)&&
          !chain.Permits(2,pair,0x12345,root,swing.lineage),"generation, physical scope and authored NPC attack verified");
    Action own={55,Names[2],{0x1800000000,0,1}},partner={56,Names[0],root.lineage};
    Check(vr::SeparatePhysicalAction({},root,partner)&&vr::SeparatePhysicalAction(own,root,partner)&&
          !vr::SeparatePhysicalAction(partner,root,partner)&&!vr::SeparatePhysicalAction(root,root,{}),
          "keep P2's own grab while an unrelated local fight can continue");
    auto bad=swing;++bad.lineage.context;
    Check(!chain.Permits(2,pair,bad.name,root,bad.lineage)&&!chain.Observe(2,first.episode,pair,root,swing.lineage,{}),"unselected, refused and unrelated native phases never become receipts");
    Check(chain.Receive(2,pair,second,root)==PhaseArrival::LetChain,"a signed windup can finish on its existing local action");
    Check(chain.Observe(2,first.episode,pair,root,swing.lineage,swing),"the receiving game supplies its own accepted continuation");
    unsigned receipts{};chain.Confirm([&](const Move& m,Action a){Check(m.name==a.name,"paired phase identity");++receipts;});
    Check(receipts==1&&chain.Receive(2,pair,second,swing)==PhaseArrival::Repeated&&
          !chain.Observe(2,first.episode,pair,root,swing.lineage,swing),"duplicate observations cannot run or count another strike");
    const auto next=Chosen(2,false);auto alternative=next;alternative.name=Names[3];
    Check(chain.Observe(2,first.episode,pair,swing,alternative.lineage,alternative)&&
          chain.Receive(2,pair,third,alternative)==PhaseArrival::Different,"a genuinely different stock choice is reported separately");
    chain.Confirm([&](const Move&,Action){++receipts;});
    Check(receipts==1,"divergent outcomes never count as a confirmed identical phase");
    chain.Close();Check(!chain.Permits(2,pair,swing.name,root,swing.lineage),"a retired opener cannot admit local starts");
    auto taunt=first;taunt.name=ml::RunnerTaunts.front();chain.Open(2,pair,taunt,{203,taunt.name,root.lineage});
    Check(!chain.scope,"single-shot taunts retain normal receiver behavior");
    vr::HostRoot old{};unsigned starts{};
    auto noEnd=[](Action){return vr::EndResult::Ended;};
    old.Apply(2,first,pair,[&]{++starts;return vr::Submission{root,false};},[&]{return std::optional(root);},noEnd);
    old.Apply(2,second,pair,[&]{++starts;return vr::Submission{swing,false};},[&]{return std::optional(root);},noEnd);
    old.Apply(2,third,pair,[&]{++starts;return vr::Submission{next,false};},[&]{return std::optional(next);},noEnd);
    Check(starts==2&&old.stage==1,"the earlier receiver forces the early phase and cannot acknowledge a later phase already playing");
    std::cout<<"PASS r66 guest-native continuation ownership, arrival orders and superseded actors\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view profile){
    const bool protect=profile=="local-grab";
    const bool extra=profile=="local-ahead"||profile=="replaced"||profile=="counter-at-end";
    Check(protect||profile=="recorded"||extra,"known remote runner case");
    WSADATA w{};Check(!WSAStartup(MAKEWORD(2,2),&w),"guest continuation WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin());};
    ml::Messages channel(true);vr::History history;vr::GuestEnemyChain chain;vr::HostRoot mirror;vr::Pair pair{};
    Move owner=First();Action current{};unsigned packets{},forced{},natural{},left{},already{},matched{},kept{},ended{},protectedStarts{};
    bool dropped=false;Id done{};const auto begin=GetTickCount64();
    while(GetTickCount64()-begin<6000){
        const auto now=GetTickCount64();auto link=r42_root_tests::Link(!guest,now);std::array<std::uint8_t,256> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes))Check(peer.Same(from)&&channel.Receive(std::span(bytes).first(n),link,7,now,verify),"authenticated runner phase");
        if(!guest&&packets<5&&now-begin>250+packets*65){
            if(!packets)owner.episode=channel.Publish(7,now,owner);
            else{
                if(packets==4)owner.ended=true;else owner=Follow(owner,packets);
                Check(channel.Publish(7,now,owner)==owner.episode,"host transmits the actual native decision");
            }
            Check(owner.episode,"live source episode");history.Note(owner,owner.ended?"host-owner-ended":packets?"host-owner-phase":"host-owner-started",link);++packets;
        }
        Move received{};
        while(channel.Take(7,now,received)){
            Check(guest&&received.hostId==58917&&received.guestId==54767,"the two processes identify the same runner");
            auto noExtra=[]()->vr::Submission{throw std::runtime_error("unexpected extra stock request");};
            auto read=[&]{return std::optional(current);};
            auto cancel=[&](Action a){
                Check(current.Matches(a),"only the running stock action can end");
                const standalone::melee_query::Reading defender{a.name,profile=="counter-at-end"?9001u:54767u,443,true};
                return vr::EndForPair(defender,54767,443,[&]{++ended;return true;});
            };
            auto emit=[&](const char* name){chain.Confirm([&](const Move& m,Action a){Check(m.name==a.name,"same local choice");history.Note(m,name,link);++matched;});};
            if(!packets){
                current=Chosen(0,false);
                mirror.Apply(7,received,pair,[&]{++forced;return vr::Submission{current,false};},read,cancel);
                chain.Open(7,pair,received,current);history.Note(received,"guest-copy-started",link);
            }else if(!received.ended){
                const auto desired=Chosen(packets,false);
                const auto localChoice=[&]{
                    const auto previous=current;
                    if(protect&&packets==2){
                        Check(!vr::SeparatePhysicalAction(previous,previous,{}),"P2 now owns a competing physical grab");
                        ++protectedStarts;return;
                    }
                    Check(chain.Permits(7,pair,desired.name,previous,desired.lineage),"game-selected continuation of the exact local root");
                    current=desired;Check(chain.Observe(7,received.episode,pair,previous,desired.lineage,current),"native accepted the chosen phase");++natural;
                    emit("guest-copy-chained");
                };
                if(packets==1){
                    Check(chain.Receive(7,pair,received,current)==PhaseArrival::LetChain,"host phase reaches P2 before the game selects it");
                    ++left;history.Note(received,"guest-copy-left-to-chain",link);localChoice();
                }else if(!protect){
                    localChoice();Check(chain.Receive(7,pair,received,current)==PhaseArrival::AlreadyPlaying,"P2's game is already playing the exact peer phase");
                    ++already;emit("guest-copy-already-playing");
                }else if(packets==2){
                    localChoice();current={901,Names[3],{7000,0,19}};
                    Check(chain.Receive(7,pair,received,current)==PhaseArrival::Outside,"a newer physical pair owns this actor");
                    mirror.Apply(7,received,pair,noExtra,read,cancel);
                }
                chain.UpdateMirror(7,mirror);
            }else{
                chain.UpdateMirror(7,mirror);
                if(extra){
                    Action next=current;next.instance+=101;next.name=Names[1];++next.lineage.step;
                    Check(chain.Observe(7,received.episode,pair,current,next.lineage,next),"guest accepted a further native swing on the exact runner");
                    current=next;++natural;
                    auto stale=received;stale.name=Names[1];stale.phase={Names[0],Names[0],1};
                    Check(!chain.TakeEnd(7,pair,stale,mirror).instance&&chain.scope==7,"stale terminal cannot retire a more recent phase");
                    if(profile=="replaced")++current.instance; // Same move and lineage, different running action.
                }
                const auto later=chain.TakeEnd(7,pair,received,mirror);
                Check(bool(later.instance)==extra,"only a locally observed follow-up supplies an action");
                const auto result=mirror.Apply(7,received,pair,noExtra,read,cancel,later);
                const bool preserve=protect||profile=="replaced"||profile=="counter-at-end";
                const auto expected=preserve?vr::EndResult::NewerKept:extra?vr::EndResult::LaterEnded:vr::EndResult::Ended;
                Check(result==expected,"the terminal ends its own combo and preserves another player's action");
                if(preserve)++kept;
                if(result==vr::EndResult::LaterEnded){
                    history.Note(received,"guest-copy-ended",link,0,"ended a later local phase of the same enemy attack",later.name);
                }else history.Note(received,preserve?"guest-copy-newer-kept":"guest-copy-ended",link);
                Check(mirror.Apply(7,received,pair,noExtra,read,cancel,later)==vr::EndResult::Unrelated,"a duplicate end cannot abort twice");
            }
            ++packets;
        }
        auto tx=[&](auto b){if(guest&&!dropped&&b.size()==72){dropped=true;return true;}
            Check(udp.Send(peer,b)&&udp.Send(peer,b),"duplicate runner messages");return true;};
        channel.Send(link,7,now,sign,tx);
        if(packets==5&&(guest||channel.wireAcknowledged==5)){
            if(!done)done=now;
            if(now-done>225){
                std::cout<<"{\"hostId\":58917,\"guestId\":54767,\"initialRequests\":"<<forced<<",\"localContinuations\":"<<natural
                         <<",\"waited\":"<<left<<",\"alreadyPlaying\":"<<already<<",\"matched\":"<<matched<<",\"protected\":"<<protectedStarts
                         <<",\"ended\":"<<ended<<",\"newerKept\":"<<kept<<",\"history\":"<<history.Json()<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("runner phase endpoints failed to converge");
}
}
