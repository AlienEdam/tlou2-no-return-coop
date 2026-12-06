#pragma once
#include "../src/practice_room.hpp"
#include <tuple>

namespace practice_fixture {
inline std::uintptr_t frame{},seen{};inline unsigned calls{},traces{};
inline bool __fastcall Has(unsigned slot){return slot==6;}
inline void __fastcall Get(unsigned slot,std::uintptr_t* out){if(slot==6)*out=frame;}
inline bool __fastcall Stock(void*,const std::uint64_t*,unsigned,std::uint64_t* result,void*){++calls;*result=776;return true;}
inline bool Task(void*){return standalone::practice::room.Enter(101,standalone::practice::RoomTask);}
inline void Trace(std::uintptr_t rva){seen=rva;++traces;}
}
inline void RunnerPracticeUnits(){
    namespace room=standalone::practice;namespace pf=practice_fixture;
    world_import::Target board;board.settings.runTemplate=5;board.count=2;
    auto& first=board.encounters[0];first.present=world_import::Required;std::copy(room::GasFields.begin(),room::GasFields.end(),first.values.begin());
    first.values[0]=909;first.modifierCount=1;first.modifiers[0]=231;board.encounters[1]=first;
    board.encounters[1].present|=1u<<world_import::Buddy;board.encounters[1].values[world_import::Buddy]=77;
    Check(room::GasBoard(board)&&room::Gas(first)&&first.values[3]==3583425208u&&first.values[7]==1839294067u&&first.values[4]==2&&
          board.encounters[1].values[0]==909&&board.encounters[1].modifierCount==1&&!board.encounters[1].values[world_import::Buddy],
          "fresh practice imports the recorded gas station assault and removes only stock buddies on other nodes");
    auto wrong=first;wrong.values[7]++;Check(!room::Gas(wrong),"a different seed on the same location cannot arm practice");
    room::SetEnabled(false);room::room.Bind(101);Check(!room::room.token&&!room::room.Enter(101,room::RoomTask),"ordinary profiles leave native board and wave decisions alone");
    room::SetEnabled(true);room::room.Bind(101);const auto token=room::room.token.load();
    Check(!room::room.Enter(99,room::RoomTask)&&!room::room.Enter(101,444),"the practice room requires this live local structure and exact task");
    const auto oldNative=native::game;constexpr std::uintptr_t image=0x140000000ULL;native::game=image;
    NavigationActor npc(0,17),other(1,22);alignas(16)std::array<std::uint8_t,0x90> hp{},otherHp{};
    const auto component=reinterpret_cast<std::uintptr_t>(hp.data()),otherComponent=reinterpret_cast<std::uintptr_t>(otherHp.data());
    for(const auto& args:std::array<std::tuple<std::uintptr_t,std::uintptr_t,std::uint64_t>,2>{{{npc.Address(),component,123},{other.Address(),otherComponent,456}}}){
        const auto [actor,health,id]=args;native::Write(actor,image+0x2b9e658);native::Write(actor+0xc0,id);native::Write(actor+0x610,health);
        native::Write(health,image+standalone::guest_combat::HealthVtable);native::Write(health+0x40,38);native::Write(health+0x4c,100);
    }
    const auto priorOriginal=room::original;const auto priorHas=room::hasTls;const auto priorGet=room::getTls;
    const auto priorCheck=room::matchesRoom;const auto priorTrace=room::onVmFunction;const auto priorImage=room::image;const auto priorSize=room::imageSize;
    room::original=pf::Stock;room::hasTls=pf::Has;room::getTls=pf::Get;room::matchesRoom=pf::Task;room::onVmFunction=pf::Trace;
    room::image=image;room::imageSize=0x2000000;
    std::array<std::uint64_t,16> lambda{},code{},vmFrame{};std::array<std::uint64_t,3> names{room::Sid("get-symbol"),room::Sid("wave-npcs-ptr"),room::Sid("self")};
    std::array<std::uint64_t,2> fn{1,image+0x333},args{names[1],names[2]};std::uint64_t out{};
    pf::frame=reinterpret_cast<std::uintptr_t>(vmFrame.data());vmFrame[0]=6;vmFrame[1]=reinterpret_cast<std::uintptr_t>(lambda.data());
    lambda[0]=reinterpret_cast<std::uintptr_t>(code.data());lambda[1]=reinterpret_cast<std::uintptr_t>(names.data());
    lambda[2]=room::Sid("function");lambda[5]=0xdeadbeef1337f00dULL;native::Write(vmFrame[1]+0x34,std::uint32_t{0x263});code[5]=0x200001c;
    const auto run=[&](std::uintptr_t caller){return room::Dispatch(fn.data(),args.data(),2,&out,fn.data(),caller);};
    Check(run(88)&&out==776&&!room::ActiveRoom(),"a different VM callsite performs its original work");
    code[5]=1;Check(run(0x14b741d)&&out==776&&!room::room.issued,"same arguments at an unverified stock opcode cannot take over the wave");code[5]=0x200001c;
    Check(run(0x14b741d)&&out==reinterpret_cast<std::uint64_t>(&room::oneSlot)&&room::oneSlot->count==1&&room::oneSlot->rows[0].schema==room::Schema,
          "first verified wave returns one stock runner with stable coroutine storage");
    Check(run(0x14b741d)&&out==reinterpret_cast<std::uint64_t>(&room::emptySlot)&&!room::emptySlot->count&&pf::seen==0x333&&pf::traces==2,
          "next exact wave is empty and every active native adapter dispatch is traced by image-relative target");
    fn[1]=image+room::imageSize;Check(run(77)&&out==776&&!pf::seen&&pf::traces==3,"an out-of-module dispatch is counted separately inside the room");
    room::room.Remember(444,npc.Address(),123,image);Check(!room::RunnerId(),"foreign spawner cannot receive immortality");
    native::Write(npc.Address()+0x610,std::uintptr_t{});npc.slot[1]=0;
    room::room.Remember(room::Runner,npc.Address(),123,image);room::room.Remember(room::Runner,other.Address(),456,image);
    Check(room::room.HasSpawn()&&!room::RunnerId(),"one verified spawn reserves its own process while the handle directory is still publishing");
    npc.slot[1]=npc.Address();room::room.Retry(image);
    Check(room::RunnerId()==123&&room::Exact(123)&&!room::RunnerComponent(component),"script death is blocked for the same native actor before health initializes");
    native::Write(npc.Address()+0x610,component);
    Check(room::RunnerId()==123&&room::Damage(component,12)==12&&room::Damage(component,15000)==37&&room::Health(component,0)==1&&
          room::Damage(otherComponent,15000)==15000&&room::Health(otherComponent,0)==0&&room::Exact(123,component),
          "only the verified native runner keeps one HP while ordinary hits and every other NPC retain their values");
    const auto overlap=[&](bool setterFirst){
        std::promise<float> reserving;auto ready=reserving.get_future();
        std::promise<void> resume;auto resumeCall=resume.get_future();
        auto worker=std::async(std::launch::async,[&]{
            room::ClampLog firstWrite;
            const auto result=setterFirst?float(room::Health(component,1,&firstWrite)):room::Damage(component,25,&firstWrite);
            reserving.set_value(result);resumeCall.wait();
        });
        const auto reserved=ready.get();float next{};int floor{};
        {room::ClampLog secondWrite;next=room::Damage(component,39,&secondWrite);floor=room::Health(component,0);}
        resume.set_value();worker.get();
        return setterFirst?reserved==1&&next==0&&floor==38:reserved==25&&next==12&&floor==26;
    };
    Check(overlap(false)&&overlap(true)&&room::Damage(component,15000)==37,
          "simultaneous native debits or an in-flight absolute setter cannot jointly spend the runner's final HP");
    {room::ClampLog debit,setter;
     const auto hit=room::Damage(component,30,&debit);const auto set=room::Health(component,8,&setter);
     Check(hit==30&&set==8&&!setter.reserved&&room::Damage(component,99)==7,
           "stock debit can use its own nested absolute setter without taking health headroom twice");}
    native::Write(npc.Address()+0x610,otherComponent);Check(!room::Exact(123,component)&&room::Damage(component,15000)==15000&&
          room::Damage(otherComponent,15000)==37&&room::Health(otherComponent,0)==1,"only the current replacement health component inherits the exact runner's clamp");
    native::Write(npc.Address()+0x610,component);native::Write(npc.Address()+0x94,npc.handle.generation+1);
    Check(!room::Exact(123,component)&&room::Health(component,0)==0,"recycled actor generation cannot inherit a practice clamp");
    room::room.Bind(303);Check(!room::ActiveRoom()&&!room::RunnerId()&&!room::room.Wave(token),"a departed practice epoch cannot alter a later encounter");
    room::SetEnabled(false);room::original=priorOriginal;room::hasTls=priorHas;room::getTls=priorGet;room::matchesRoom=priorCheck;room::onVmFunction=priorTrace;
    room::image=priorImage;room::imageSize=priorSize;native::game=oldNative;
}
