#pragma once
#include "supply_inventory.hpp"
#include "../src/practice_room.hpp"

namespace throwable_pickup_tests {
namespace trace=standalone::inventory_trace;
namespace practice=standalone::practice;
using Id=trace::Id;
using supply_inventory_tests::Need;

inline void ArchivedClaims(){
    namespace f=world_resource_tests;
    namespace w=standalone::world_resources;
    w::Ledger guest,host;
    guest.Link(f::room,f::peers,false,true,true);
    host.Link(f::room,f::peers,true,true,true);
    const auto signer=f::Signer();
    const auto brick=[](Id level,Id spawner,std::array<unsigned,3> position){
        const std::array<float,3> point{std::bit_cast<float>(position[0]),std::bit_cast<float>(position[1]),
                                       std::bit_cast<float>(position[2])};
        return w::Key{w::MakeAnchor(w::Kind::Pickup,level,spawner,trace::Brick,point),1};
    };
    const auto hostBrick=brick(17232480508160145156ULL,11272765211841290420ULL,{3285065915u,3244124442u,3255193376u});
    const auto guestBrick=brick(7763399972778484093ULL,9558543994283888559ULL,{3284855112u,3244511231u,3237142795u});
    Need(host.Begin(hostBrick).action==w::Decision::Collect&&host.Finish(hostBrick,0,true),
         "the archived host occurrence completes immediately");
    f::Exchange(guest,host,signer);
    f::Exchange(guest,host,signer);
    Need(guest.Done(hostBrick)&&!guest.Done(guestBrick),"host retirement does not retire the guest's separate brick");
    const auto claim=guest.Begin(guestBrick);
    Need(claim.action==w::Decision::Wait&&claim.ticket==1,"the guest's archived press waits for ticket one");
    f::Exchange(guest,host,signer);
    const auto grant=guest.PopGrant();
    Need(grant&&grant->key==guestBrick&&grant->number==claim.ticket&&guest.Finish(guestBrick,claim.ticket,true),
         "stock retirement completes that same guest ticket");
    f::Exchange(guest,host,signer);
    f::Exchange(guest,host,signer);
    Need(guest.Done(guestBrick)&&host.Done(guestBrick)&&!guest.PopGrant(),"both seats settle both bricks exactly once");
}

inline void ArchiveRetention(){
    static_assert(trace::Brick==encounter_start::Sid("brick"));
    static_assert(trace::Bottle==encounter_start::Sid("bottle"));
    trace::Owner guest{};
    guest.valid=true;
    guest.handKnown=true;
    guest.place={16991610659374492645ULL,5158006546005453868ULL,3};
    guest.generation=208064;
    guest.bottle=1;
    guest.materialized[1]=true;
    trace::RecordOwner(1121122578,guest,true);

    trace::Resource brick{};
    brick.place={14347050803845561752ULL,9576481519029782268ULL,1};
    brick.body=11272768510376175053ULL;
    brick.generation=58656;
    brick.item=trace::Brick;
    brick.spawner=9558543994283888559ULL;
    brick.occurrence=1;
    brick.amount=1;
    brick.action=trace::Action::Pickup;
    brick.result=standalone::world_resources::Decision::Wait;
    brick.ticket=1;
    trace::RecordResource(1119622765,brick);
    brick.action=trace::Action::StockPickup;
    brick.result=1;
    trace::RecordResource(1119624437,brick);

    trace::Resource ammo=brick;
    ammo.item=1;
    for(unsigned i=0;i<189;++i){
        guest.hand=i%2?0:6758344061047049178ULL;
        trace::RecordOwner(1121122579+i,guest,true);
        trace::RecordResource(1119624438+i,ammo);
    }
    std::ostringstream stock,actions,all,physical;
    trace::throwableStock.Write(stock,[](auto& out,const auto& row){trace::WriteQuantities(out,row);});
    trace::throwableActions.Write(actions,trace::WriteResource);
    trace::actions.Write(all,trace::WriteResource);
    trace::owners.Write(physical,[](auto&,const auto&){});
    Need(stock.str().find("\"ms\":1121122578")!=std::string::npos&&
         stock.str().find("\"brick\":0,\"bottle\":1,\"stockThrowableFull\":1,\"brickLive\":0,\"bottleLive\":1")!=std::string::npos&&
         physical.str().find("\"ms\":1121122578")==std::string::npos,
         "the guest's live bottle survives eviction by unrelated changes of hand");
    Need(actions.str().find("\"ms\":1119622765")!=std::string::npos&&actions.str().find("\"ms\":1119624437")!=std::string::npos&&
         actions.str().find("\"item\":\"1\"")==std::string::npos&&all.str().find("\"ms\":1119622765")==std::string::npos,
         "the guest ticket and stock retirement survive unrelated pickup traffic");
    // Synthetic control after the captured run. The live bottle can subsequently leave inventory.
    guest.generation=307681;
    guest.bottle=0;
    guest.materialized[1]=false;
    guest.writer="fixture-stock-change";
    trace::RecordOwner(1121366047,guest,true);
    std::ostringstream after;
    trace::throwableStock.Write(after,[](auto& out,const auto& row){out<<",\"writer\":\""<<row.writer<<'"';trace::WriteQuantities(out,row);});
    Need(after.str().find("\"writer\":\"fixture-stock-change\",\"brick\":0,\"bottle\":0,\"stockThrowableFull\":0")!=std::string::npos,
         "a later physical empty slot has its own generation and writer");
}

inline unsigned stockCalls{};
inline Id stockAnswer{};
inline bool stockOk{};
inline bool Stock(void*,const Id*,unsigned,Id* result,void*,Id){
    ++stockCalls;
    *result=stockAnswer;
    SetLastError(511);
    return stockOk;
}
inline std::string Queries(){
    std::ostringstream out;
    trace::queries.Write(out,trace::WriteResource);
    return out.str();
}
inline void StockQuery(){
    const auto savedImage=practice::image;
    const auto savedStock=practice::dispatchStock;
    alignas(16) std::array<Id,4> descriptor{};
    practice::image=reinterpret_cast<Id>(descriptor.data())-standalone::retail::inventory_diagnostic::PickupFullBinding;
    practice::dispatchStock=&Stock;
    stockCalls=0;
    const auto query=[&](Id item,Id answer,bool ok,void* object,void* context,Id caller){
        stockAnswer=answer;stockOk=ok;
        const auto called=stockCalls;
        // A VM may return its boolean in the argument slot.
        const bool returned=practice::Dispatch(object,&item,1,&item,context,caller);
        Need(returned==ok&&item==answer&&GetLastError()==511&&stockCalls==called+1,
             "stock is called once and owns the boolean, error and return value");
    };
    query(trace::Brick,0,true,descriptor.data(),descriptor.data(),0x14b741d);
    Need(Queries().find("\"item\":\"17952312515857951898\"")!=std::string::npos,"canonical stock call preserves the brick input");
    const auto beforeBottle=Queries();
    query(trace::Bottle,1,true,descriptor.data(),&descriptor[2],0x1234);
    const auto afterBottle=Queries();
    Need(afterBottle!=beforeBottle&&afterBottle.find("\"item\":\"16220499410559332265\"")!=std::string::npos,
         "the registered bottle binding also records a different caller and context");
    query(trace::Brick,1,false,descriptor.data(),descriptor.data(),0x14b741d);
    query(trace::Brick,1,true,&descriptor[2],descriptor.data(),0x14b741d);
    query(1,1,true,descriptor.data(),descriptor.data(),0x14b741d);
    query(trace::Brick,2,true,descriptor.data(),descriptor.data(),0x14b741d);
    Need(Queries()==afterBottle,"failed calls, unrelated objects and items, and non-booleans produce no stock answer");
    practice::dispatchStock=savedStock;
    practice::image=savedImage;
}
inline void Run(){
    ArchivedClaims();
    ArchiveRetention();
    StockQuery();
    std::puts("PASS r511 throwable pickup decisions, physical quantities and stock query arguments stay attributable");
}
}
