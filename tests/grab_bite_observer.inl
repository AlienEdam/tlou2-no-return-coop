// SPDX-License-Identifier: GPL-3.0-only
namespace ordinary {
using namespace standalone::bystander;
namespace by=owner::grab_replay::by;
struct Display {
    mutable unsigned plays{},places{};
    float Seconds(Id,Id)const{return duration;}
    bool Aligned(Id,Id,Pose,float,Pose&)const{return true;}
    std::optional<float> CurrentPhase(Id,Id)const{return {};}
    bool PlayLayer(Id,Id,const Pose*,float,float,auto current)const{++plays;return current();}
    bool Place(Id,const Pose&)const{++places;return true;}
};
void RunCase(std::string_view mode){
    const bool twice=mode.ends_with("twice"),expire=mode.starts_with("ordinary-timeout");
    const auto start=clockMs;
    const auto& local=owner::room.link;
    const auto& remote=helper::room.link;
    auto& sender=FromOwner(local.host);
    Channel receiver(local.host);
    const auto verify=[](Bytes b,Bytes tag){
        const auto mac=Sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    const auto send=[&]{
        const Id at=clockMs+1;
        sender.SendFrames(local,1,at,Sign,[&](Bytes b){
            Check(receiver.Receive(b,remote,1,at,verify,true,true,true,true,true,true),"ordinary receive");
        },true,true,true,true,true,true);
        unsigned acks{};
        receiver.SendFrames(remote,1,at,Sign,[&](Bytes b){
            ++acks;Check(sender.Receive(b,local,1,at,verify,true,true,true,true,true,true),"ordinary receipt");
        },true,true,true,true,true,true);
        Check(acks==1,"one cumulative receipt");
    };
    const auto take=[&](Id sequence,bool end){
        const auto row=receiver.Pop(1);
        if(row&&row->frame.sequence!=sequence)
            std::cerr<<"expected "<<sequence<<", received "<<(row->frame.released?"END ":"")<<row->frame.sequence<<"\n";
        Check(row&&row->frame.sequence==sequence&&row->frame.released==end&&UsesReference(row->frame),
              "unexpected ordinary sequence or release");
        return *row;
    };
    const auto failure=fault;
    by::sourceSequence=40;
    by::PublishOrdinary(start+15);Step(15);send();
    take(41,false);take(42,true);
    Check(!receiver.Pop(1)&&!by::source.last.sequence&&refusals==1,"first attempt must release 41");
    if(twice){
        Step(16);
        Check(refusals==2&&!by::source.last.sequence,"second failed scan before reopening");
    }
    const auto lookups=owner::grab_replay::lookups;
    by::PublishOrdinary(clockMs+16);Step(16);send();
    const auto row=take(43,false);
    Check(!receiver.Pop(1)&&by::source.last.sequence==43,"fresh start withdrawn");
    Check(!helper::coop_revive_target::frame.mask,"observer patient filter active");
    ReferenceLayers layers{};
    Display display{};
    Check(!layers.Draw(display,row.frame.move,{32,45},*row.frame.referencePhases,
                       row.queueMs*.001f,[]{return true;})&&layers.placedMask==3&&display.plays==2&&display.places==2,
          "observer could not draw both roles of 43");
    fault={};
    by::PublishOrdinary(clockMs+16);Step(16);send();
    Check(take(44,false).frame.move.action==43&&!receiver.Pop(1),"ordinary update replaced");
    if(mode.starts_with("ordinary-switch")){
        Run(unsigned(start+191-clockMs));
        Check(owner::grab_replay::driver.play.issued[0].retryable&&by::source.last.sequence==44,
              "A was not pending before the switch");
        // B owns the victim action even when its first pose cannot be sent.
        const bool missed=mode.ends_with("missing-pose");
        owner::released=!missed&&!mode.ends_with("stale");
        owner::switched=true;
        if(missed)owner::holdFault="missing-pose";
        gr::Cast currentPair{};
        Check(owner::grab_replay::Capture(1,local.host,player.handle.slot,player.id,player.handle.generation,currentPair)&&
              currentPair.move.ownerEnemy==owner::second.id&&currentPair.move.clips[0]==333,
              "victim and B did not confirm each other");
        const auto checkRescue=[&]{
            const auto view=patient.Inspect(clockMs);
            Check(!owner::plays&&!helper::plays&&owner::grab_replay::lookups==lookups&&
                  !owner::grab_replay::driver.play.request.cue.episode,"A retried after the switch");
            Check(view.patientOffer&&owner::coop_revive_play::offer&&
                  view.bleedRemainingMs==rv::InitialBleedMs-(clockMs-start),"A changed rescue");
        };
        const Id opening=missed?47:46;
        for(Id seq=46;seq<=48;++seq){
            by::PublishOrdinary(clockMs+16);Step(16);send();
            if(seq==46)Check(take(45,true).frame.move.action==43,"A release");
            if(missed&&seq==46){
                Check(clockMs-start==207&&by::sourceSequence==46&&!by::source.last.sequence&&
                      !receiver.Pop(1),"missing first pose published");
                checkRescue();
                owner::holdFault={};
                continue;
            }
            const auto frame=take(seq,false).frame;
            Check(frame.move.action==opening&&frame.move.target.spawner==8&&frame.move.clips[0]==333&&
                  by::source.last.sequence==seq&&by::source.actors.defender==owner::second&&
                  !receiver.Pop(1),"B start or update lost");
            checkRescue();
        }
        owner::switched=false;
        owner::released=true;
        by::EndSource(owner::grab_replay::api.script,1,clockMs+16);
        Step(16);send();
        const auto end=take(49,true).frame;
        Check(end.move.action==opening&&end.move.target.spawner==8&&!receiver.Pop(1)&&!by::source.last.sequence&&
              clockMs-start==255&&clockMs-start<gr::AcquireMs,"B release lost");
        checkRescue();
        owner::released=false;
        Run(unsigned(start+gr::AcquireMs-clockMs));checkRescue();
        Rescue(1);
        Check(!owner::plays&&!helper::plays&&!peer.Inspect(clockMs).remoteDown&&!stockDeadNow&&
              !owner::hp::terminalCalls&&!votes,"switch restore");
        std::cout<<(missed?"PASS B15 ":"PASS B14 ")<<(local.host?"host":"guest")<<" "<<failure<<" "<<mode
                 <<", A END 45, "<<(missed?"B missed 46 start 47 update 48":"B start 46 updates 47 48")
                 <<" END 49, rescue unchanged, one revive, zero kills\n";
        return;
    }
    if(expire)Run(unsigned(start+gr::AcquireMs-clockMs));
    Check(owner::grab_replay::lookups==lookups&&refusals==(twice?2u:1u)&&!owner::plays&&!helper::plays&&
          by::source.last.sequence==44&&patient.Inspect(clockMs).patientOffer,"retry ran over ordinary source");
    by::EndSource(owner::grab_replay::api.script,1,clockMs);
    send();take(45,true);Check(!receiver.Pop(1)&&!by::source.last.sequence,"ordinary release");
    Step(16);
    if(expire){
        Check(!owner::plays&&!helper::plays&&!owner::grab_replay::driver.play.request.cue.episode,"late replay");
    }else{
        constexpr std::array<unsigned,2> once{1,1};
        Check(owner::starts==once&&helper::starts==once,"no recovery after release");
        Run(unsigned(start+3000-clockMs));
    }
    const auto v=patient.Inspect(clockMs);
    Check(v.patientOffer&&v.bleedRemainingMs==rv::InitialBleedMs-(clockMs-start)+(expire?0:3000),"rescue deadline");
    Rescue(1);
    Check(!peer.Inspect(clockMs).remoteDown&&!stockDeadNow&&!owner::hp::terminalCalls&&!votes,"ordinary restore");
    std::cout<<"PASS ordinary bite "<<(local.host?"host":"guest")<<" "<<refusals
             <<" failed "<<failure<<" attempt(s), 41 END 42, drew 43, update 44, END 45, "<<(expire?"timeout":"recovery")
             <<", one revive, zero kills\n";
}
}
