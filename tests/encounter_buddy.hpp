#pragma once
#include "../src/encounter_buddy.hpp"
#include "encounter_scaling.hpp"
#include "../src/launch_snapshots.hpp"

namespace buddy_tests {
namespace buddy=standalone::encounter_buddy;
using buddy::Id;
using buddy::Sid;
using encounter_scaling_tests::ReadWord;

struct Module {
    std::vector<std::uint8_t> disk,live;
    explicit Module(const std::filesystem::path& path){
        std::ifstream in(path,std::ios::binary);
        Check(in.good(),"open retail buddy fixture");
        disk.assign(std::istreambuf_iterator<char>(in),{});
        live=disk;
        const auto size=static_cast<unsigned>(ReadWord(disk,8,4));
        const auto bitmap=ReadWord(disk,size,4);
        Check(size+4+bitmap<=disk.size(),"complete DC relocation table");
        for(unsigned off=0;off+8<=size;off+=8){
            if(off/64>=bitmap||!(disk[size+4+off/64]&(1u<<(off/8%8))))continue;
            const auto target=ReadWord(disk,off,8);
            Check(target<size,"relocation inside retail module");
            Write(off,Base()+target);
        }
    }
    Id Base()const{return reinterpret_cast<Id>(live.data());}
    void Write(unsigned off,Id value){std::memcpy(live.data()+off,&value,sizeof(value));}
    Id Export(Id name)const{
        for(unsigned i=0;i<ReadWord(live,20,4);++i)
            if(ReadWord(live,40+24*i,8)==name)return ReadWord(live,56+24*i,8);
        return 0;
    }
};

inline void Run(const std::filesystem::path& dir,const std::filesystem::path& output){
    Module manager(dir/"ss-buddy-manager.bin"),defense(dir/"ss-prep-defense-manager.bin");
    const auto initial=defense.live;
    auto lookup=[&](Id id){return id==buddy::Buddy?manager.Export(id):defense.Export(id);};
    unsigned writes{};
    auto exchange=[&](const buddy::vm::Slot& slot,bool restore){++writes;return buddy::vm::Exchange(slot,restore);};
    auto select=[&](Id node){return buddy::Select(node,lookup,exchange);};
    Check(!select(0)&&!select(Sid("t2r-hub-proto"))&&!select(Sid("campaign")),"unknown and non-encounter tasks keep stock");
    for(auto node:buddy::EncounterNodes)if(node!=buddy::Holdout){
        Check(select(node)&&!writes&&defense.live==initial,"ordinary encounter needs only the buddy manager");
    }
    const auto stockReady=manager.Base()+0x2c08;
    const auto ready=ReadWord(manager.live,0x2758,8);
    Check(ready!=stockReady,"ready event uses the installed action");
    std::filesystem::create_directories(output);
    // Use a real directory and repeated PID with different creation times.
    const auto history=output/std::to_string(GetTickCount64());
    Check(std::filesystem::create_directory(history),"fresh launch history fixture");
    namespace archive=standalone::snapshots;
    for(const std::string stem:{"NoReturnStandalone.status","NoReturnStandalone.movement"}){
        auto live=history/(stem+".json");
        std::ofstream(live)<<"{\"build\":\"legacy\"}";
        for(unsigned birth=1;birth<=12;++birth){
            auto target=archive::Rotate(history,stem,{123,birth});
            Check(target==live,"previous launch archived before the new write");
            std::ofstream(target)<<archive::Prefix({123,birth})<<"\"value\":"<<birth<<"}";
        }
        // Legacy birth is a real file time and the synthetic IDs are small; it is retained.
        unsigned count=0;
        for(const auto& file:std::filesystem::directory_iterator(history)){
            auto filename=file.path().filename().string();
            if(filename.starts_with(stem+".")&&file.path()!=live)++count;
        }
        Check(count==8&&archive::Identity(live).birth==12&&archive::Identity(archive::Named(history,stem,{123,11})).birth==11,
              "bounded history and correct launch owner for each snapshot");
        auto duplicate=archive::Named(history,stem,{123,12});std::ofstream(duplicate)<<"already archived";
        Check(archive::Rotate(history,stem,{321,13})==archive::Named(history,stem,{321,13})&&
              archive::Identity(live).birth==12,"collision preserves previous evidence and redirects new writes");
        const HANDLE reader=CreateFileW(live.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        Check(reader!=INVALID_HANDLE_VALUE,"hold previous snapshot open across launches");
        for(unsigned birth=14;birth<30;++birth){
            const auto target=archive::Rotate(history,stem,{321,birth});
            Check(target==archive::Named(history,stem,{321,birth}),"locked canonical redirects the new snapshot");
            std::ofstream(target)<<archive::Prefix({321,birth})<<"\"retained\":true}";
        }
        CloseHandle(reader);
        count=0;
        for(const auto& file:std::filesystem::directory_iterator(history))
            if(file.path().filename().string().starts_with(stem+"."))++count;
        Check(count==9&&archive::Identity(live).birth==12,"persistent sharing failure keeps a bounded history");
    }
    std::filesystem::remove_all(history);
    std::cout<<"PASS r315 bounded per-launch status and movement preserve PID reuse and archive collisions\n";
    auto saveReceiver=[&](unsigned slot,const char* name){
        const auto* fn=reinterpret_cast<const buddy::vm::Lambda*>(ReadWord(manager.live,slot,8));
        std::ofstream program(output/name,std::ios::binary);
        program.write(reinterpret_cast<const char*>(&fn->count),4);
        program.write(reinterpret_cast<const char*>(fn->code),static_cast<std::streamsize>((fn->size-12)*2));
        Check(program.good(),"export the exact installed receiver");
    };
    saveReceiver(buddy::ReadySite.slot,"ready.bin");
    saveReceiver(buddy::ZoneExit.slot,"zone-exit.bin");

    const Id original[]{buddy::Ready};
    for(bool suppress:{false,true}){
        unsigned broadcasts{};
        buddy::ForwardReady(original,suppress,[&](unsigned count,const Id* args){
            ++broadcasts;
            Check(args[0]==buddy::Ready&&count==(suppress?2u:1u),"one stock ready event");
            if(suppress){
                const auto& arg=*reinterpret_cast<const encounter_start::Box*>(args[1]);
                Check(arg.payload==buddy::NoBuddyArgument&&arg.tag==encounter_start::IntTag,"verified local event argument");
            }else Check(args==original,"stock fallback uses original argument storage");
        });
        Check(broadcasts==1,"ready delivered exactly once");
    }

    defense.Write(0x7868+40,defense.Base()+0x78f0);
    Check(!select(buddy::Holdout)&&!writes,"unreachable state bindings refuse Holdout");
    defense.Write(0x7868+40,ReadWord(initial,0x7868+40,8));
    manager.Write(0x1d78+8,1);
    Check(!select(buddy::Holdout)&&!writes,"foreign no-buddy destination retains stock");
    manager.Write(0x1d78+8,0);
    const auto zone=ReadWord(manager.live,buddy::ZoneExit.slot,8);
    manager.Write(buddy::ZoneExit.slot,stockReady);
    Check(!select(buddy::Holdout)&&!writes,"foreign zone event refuses suppression");
    manager.Write(buddy::ZoneExit.slot,zone);
    const auto& last=buddy::HoldoutActions[std::size(buddy::HoldoutActions)-2];
    defense.Write(last.code+8,ReadWord(initial,last.code+8,8)^1);
    Check(!select(buddy::Holdout)&&!writes,"changed unedited instruction refuses the entire Holdout");
    defense.Write(last.code+8,ReadWord(initial,last.code+8,8));
    defense.Write(last.slots[0],defense.Base()+buddy::HoldoutActions[0].header);
    Check(!select(buddy::Holdout)&&!writes,"foreign bound action refuses before the first edit");
    defense.Write(last.slots[0],defense.Base()+last.header);
    auto refuseHelper=[&](Id id){return id==Sid("defense-infected-target-default")?Id{}:lookup(id);};
    Check(!buddy::Select(buddy::Holdout,refuseHelper,exchange)&&!writes,"foreign registered helper refuses before edits");
    auto interrupted=[&](const buddy::vm::Slot& slot,bool restore){
        if(!restore&&++writes==5)return false;
        return buddy::vm::Exchange(slot,restore);
    };
    Check(!buddy::Select(buddy::Holdout,lookup,interrupted)&&defense.live==initial,"partial Holdout edit rolls back");
    writes=0;
    Check(select(buddy::Holdout)&&writes==buddy::Changes{}.slots.size(),"all Holdout edits committed");
    Check(select(buddy::Holdout)&&writes==buddy::Changes{}.slots.size(),"duplicate ready does not reapply edits");
    auto portable=defense.disk;
    auto expected=initial;
    for(const auto& action:buddy::HoldoutActions)for(const auto& edit:action.edits)if(edit.stock){
        const auto offset=action.code+8*edit.pc;
        Check(ReadWord(initial,offset,8)==edit.stock,"expected retail instruction");
        std::memcpy(expected.data()+offset,&edit.replacement,8);
        std::memcpy(portable.data()+offset,&edit.replacement,8);
    }
    Check(defense.live==expected,"only the verified instructions changed");
    std::ofstream out(output/"defense.bin",std::ios::binary);
    out.write(reinterpret_cast<const char*>(portable.data()),static_cast<std::streamsize>(portable.size()));
    Check(out.good(),"export the installed Holdout program");

    manager.Write(0x2758,manager.Base()+0x2948);
    Check(!select(buddy::Holdout)&&defense.live==initial,"unrecognized receiver restores stock Holdout");
    Check(!select(Sid("t2r-assault")),"foreign buddy receiver stays stock in other modes");
    manager.Write(0x2758,stockReady);
    Check(select(buddy::Holdout)&&defense.live==expected,"freshly reloaded receiver can activate again");
    Module nextBuddy(dir/"ss-buddy-manager.bin"),nextDefense(dir/"ss-prep-defense-manager.bin");
    auto reloaded=[&](Id id){return id==buddy::Buddy?nextBuddy.Export(id):nextDefense.Export(id);};
    Check(buddy::Select(buddy::Holdout,reloaded,exchange)&&ReadWord(nextBuddy.live,buddy::ReadySite.slot,8)==ready&&
          ReadWord(nextBuddy.live,buddy::ZoneExit.slot,8)==zone,"new module addresses bind to this encounter's receivers");
    // Exercise both orders in which the stock manager can load and broadcast.
    namespace spawn=buddy::vm::spawn_action;
    const auto* defenseSite=std::find_if(std::begin(spawn::sites),std::end(spawn::sites),
        [](const auto& s){return s.route.ownerId==buddy::Defense;});
    Check(defenseSite!=std::end(spawn::sites),"registered Holdout spawn route");
    const auto& site=*defenseSite;
    for(bool spawnFirst:{true,false}){
        Module sharedBuddy(dir/"ss-buddy-manager.bin"),sharedDefense(dir/"ss-prep-defense-manager.bin");
        auto definitions=[&](Id id){return id==buddy::Buddy?sharedBuddy.Export(id):sharedDefense.Export(id);};
        const auto schema=sharedDefense.Export(buddy::Defense);
        buddy::vm::Slot teleport{};
        Check(buddy::vm::scaling_vm::LocateRule(schema,site.route,teleport),"real shared-spawn action");
        auto noBuddy=[&]{return buddy::Select(buddy::Holdout,definitions,exchange);};
        if(!spawnFirst)Check(noBuddy(),"ready before shared teleport installation");
        Check(spawn::Ensure(schema,site),"install the shared-spawn action used by both seats");
        const Id replacement=ReadWord(sharedDefense.live,0xa320,8);
        Check(replacement!=teleport.original && noBuddy() && noBuddy(),"Holdout accepts exactly the registered shared teleport");
        Check(ReadWord(sharedDefense.live,0xa320,8)==replacement && ReadWord(sharedDefense.live,0x14378,8)==0,
              "shared teleport stays installed and the absent-ally wait is bypassed");
        sharedDefense.Write(0xa320,ready);
        Check(!noBuddy(),"another plugin-owned lambda in the teleport slot is foreign");
        sharedDefense.Write(0xa320,replacement);
        const Id unrelated=ReadWord(sharedDefense.live,0xa330,8);
        sharedDefense.Write(0xa330,replacement);
        Check(!noBuddy(),"a genuine shared teleport in another action slot is foreign");
        sharedDefense.Write(0xa330,unrelated);
        const Id first=ReadWord(sharedDefense.live,0x14598,8);
        sharedDefense.Write(0x14598,first^1);
        Check(!noBuddy(),"changed stock teleport hidden under a replacement refuses");
        sharedDefense.Write(0x14598,first);
        for(auto node:buddy::EncounterNodes)Check(buddy::Select(node,definitions,exchange),"all five modes select no-buddy after combined setup");
    }
    std::cout<<"PASS r301 all five buddy selections coexist with shared player spawn in either load order\n";
    std::cout<<"PASS r284 encounter buddy selection, verified Holdout transaction, fallback and reload\n";
}
}
