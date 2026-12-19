#pragma once
namespace rescue_approach_tests {
inline void PlacedGap(){
    namespace bystander=standalone::bystander;
    using namespace standalone::grapple_rescue;
    const Attempt id{{{5454861603677196160ull,14514635994184636453ull,14514635994184636453ull,0},
                      HoldGenerations(84378,84378),Variant::Open,false},5};
    Message request{};
    request.id=id;request.hostDecision=true;request.received=444725109;request.sequence=296;
    request.step=Step::Request;request.decision=ClipDecision{AllFamilies};
    request.hostHold=RescuePress{{1080,29317},request.received,{},Assist::Admitted,{},true};
    ApproachGrant original{id,request.hostHold->hold,444726625,444726509};
    Message offer{};offer.sequence=94;offer.received=444725281;offer.step=Step::Offer;
    offer.id.grab=id.grab;offer.decision=ClipDecision{AllFamilies};
    bystander::Stage stage{};stage.action=1080;stage.stage=1203;stage.target=id.grab.target;
    stage.ticket.generation={84378,84378};stage.move=stage.enemyMove=5996787383996192422ull;
    const Pose helper{{33.6136f,2.38807f,-262.597f,1},{0,-.632207f,0,.774799f}};
    // The signed contact recorded XYZ. The nearby owner's enemy heading and
    // a successful floor projection are fixture inputs, not a native fit receipt.
    const Pose enemy{{32.2529f,2.35025f,-261.926f,1},{0,-.59494251f,0,.803768277f}};
    Check(original.WaitForGuestObservation(request,id.grab,444725171)&&
          original.WaitForGuestObservation(request,{},444725265),"read 296 waits under admission");
    request.sequence=302;request.received=444725296;
    request.hostHold=RescuePress{original.hold,request.received,helper,Assist::Placed,enemy,true};
    for(bool helperFirst:{false,true}){
        auto reservation=original;
        HelperChoice local{};OwnerChoice host{};
        Check(local.Reserve(id.grab,5,444725109,true,true),"L5 owns the press");
        local.Button(false);
        Check(!local.Reserve(id.grab,6,444725250,true,true)&&local.current==id,"L6 cannot reserve twice");
        unsigned searches{},floors{},starts{};
        const auto helperTick=[&]{
            Check(!local.TakeOrdinary(),"no ordinary swing from the reservation");
            if(host.result==Step::Started&&local.state==Step::Request)
                Check(local.Reply(id,host.result),"signed start consumes the reserved press");
        };
        const auto ownerTick=[&](Id now){
            if(host.result==Step::Started)return;
            if(!GuestHoldMatches(offer,stage,now)){
                Check(reservation.WaitForGuestObservation(request,id.grab,now)&&SamePlacedWitness(reservation,offer,&stage,now),
                      "read 302 has the original cast and episode");
                reservation.waitingSequence=request.sequence;
                return;
            }
            Check(reservation.PlacedCurrent(request,now)&&SamePlacedWitness(reservation,offer,&stage,now),"same signed guest hold");
            Check(RecheckContact(helper,enemy,[&](const Pose&){++floors;return true;})==Refusal::None,"fresh contact and floor");
            const auto result=host.Decide(id,id.grab,true,false,[&]{++searches;return true;});
            if(result==Step::Started)++starts;
        };
        const auto tick=[&](Id now){
            if(helperFirst)helperTick();
            ownerTick(now);
            if(!helperFirst)helperTick();
        };
        stage.ticket.playerWire=0;
        tick(444725328);
        Check(!host.last.press&&!floors&&!searches&&!starts&&local.deferred&&reservation.waitingSequence==302,"no decision in gap");
        stage.ticket.playerWire=140;
        tick(444725343);tick(444725343);
        Check(starts==1&&searches==1&&floors==1&&local.state==Step::Started&&reservation.through==original.through,
              "one evaluation after 15 ms, never two");
        std::cout<<"PASS r632 L5 296 302 stage 1203 "<<(helperFirst?"helper first":"owner first")
                 <<" L6 joined, 328 held, 343 one fresh fit and one simulated start\n";
    }
    auto reservation=original;reservation.waitingSequence=302;
    const auto at=Id{444725328};
    for(unsigned change=0;change<10;++change){
        auto r=request;
        switch(change){
            case 0:++r.id.grab.token;break;
            case 1:++r.id.press;break;
            case 2:++r.hostHold->hold.episode;break;
            case 3:++r.hostHold->hold.generation;break;
            case 4:++r.id.grab.target.occurrence;break;
            case 5:r.id.grab.victimHost=true;break;
            case 6:r.step=Step::Cancel;break;
            case 7:++r.sequence;break;
            case 8:r.decision->refusal=Refusal::HelperDown;break;
            default:r.decision.reset();break;
        }
        Check(!reservation.WaitForGuestObservation(r,{},at)&&!reservation.PlacedCurrent(r,at),"changed placed proof");
    }
    Check(!reservation.PlacedCurrent(request,reservation.admittedThrough+1),"placement cannot renew admission");
    reservation.through=at;
    Check(reservation.PlacedCurrent(request,at)&&!reservation.PlacedCurrent(request,at+1),"host expiry stays final");
    auto other=stage;++other.ticket.generation[1];
    Check(!SamePlacedWitness(reservation,offer,&other,at),"same enemy regrab");
    other=stage;++other.action;
    Check(!SamePlacedWitness(reservation,offer,&other,at),"same life different episode");
    auto end=offer;end.decision->families=0;
    Check(!SamePlacedWitness(reservation,end,&stage,at)&&!SamePlacedWitness(reservation,offer,&stage,offer.received+OfferLife+1),
          "end and expired offer are final");
    auto distantHelper=helper;distantHelper.position[0]+=1;
    auto turned=enemy;turned.rotation={0,.803768277f,0,.59494251f};
    const auto yes=[](const Pose&){return true;};
    Check(RecheckContact(distantHelper,enemy,yes)!=Refusal::None&&RecheckContact(helper,turned,yes)!=Refusal::None&&
          RecheckContact(helper,enemy,[](const Pose&){return false;})==Refusal::StockFit,"stale pose, facing and floor");
    Action busy{};busy.instance=1;
    Check(SprintOccupied(request,busy)&&SprintController(busy)&&SprintController(std::nullopt),"L7 occupied and missing controller");
    OwnerChoice canceled{};
    for(Id p:{3ull,4ull,5ull}){
        Attempt tap=id;tap.press=p;tap.grab.victimHost=true;tap.grab.token=2;
        Check(canceled.Decide(tap,tap.grab,true,true,[]{return true;})==Step::Ordinary,"P3-P5 cancellation is final");
    }
    auto later=id;later.press=8;++later.grab.token;
    Check(canceled.Decide(later,later.grab,true,false,[]{return true;})==Step::Started,"later press starts");
    canceled.Decide(id,id.grab,true,true,[]{return false;});
    Check(canceled.last==later&&canceled.result==Step::Started,"old cancel cannot undo later start");
    std::puts("PASS r632 placed rescue expires, refuses changed hold, regrab, missing fit, L7 busy and P3-P5 cancels");
}
}
