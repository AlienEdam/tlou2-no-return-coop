#pragma once
#include "../src/melee_strike_guard.hpp"
#include <fstream>
namespace r268_tests {
// Execute the two archived damage arms up to the shared comparison. The registry
// and the missing heap levels are supplied separately, as they are in retail.
inline std::optional<unsigned> DamageRead(std::span<const std::uint64_t> code,unsigned start,
        std::uint64_t key,bool outer,bool melee,unsigned damage){
    using namespace standalone::melee_strike_guard;
    std::array<Id,64> regs{};
    const auto output=Byte(code[start],1),weapon=Byte(code[start+1],1);
    regs[weapon]=key;
    auto pc=start+3;
    for(unsigned steps=0;steps<36&&pc<code.size();++steps){
        const auto instruction=code[pc];
        const auto op=vm::OpOf(instruction),out=Byte(instruction,1),arg=Byte(instruction,2);
        if(pc==start+12){
            Check(op==14&&regs[arg]==(0x2000u+Byte(code[start+11],3)),"guarded stock damage load reached its component");
            return damage;
        }
        if(op==vm::IfNot){pc=regs[arg]?pc+1:vm::Dest(instruction);continue;}
        if(op==vm::Branch){pc=vm::Dest(instruction);continue;}
        if(op==vm::U16){
            if(out==weapon&&pc>start+13)return std::nullopt;
            regs[out]=arg;
        }else if(op==vm::Move)regs[out]=regs[arg];
        else if(op==vm::FastCall){Check(key&&regs[49]==key,"zero key must bypass registry");regs[output]=outer?0x1000:0;}
        else if(op==vm::AddImm)regs[out]=regs[arg]+Byte(instruction,3);
        else if(op==15){
            Check(regs[arg]==0x1030,"outer definition must exist before component read");regs[out]=melee?0x2000:0;
        }else Check(false,"unexpected archived damage instruction");
        ++pc;
    }
    Check(false,"damage path must terminate");return {};
}
inline void Run(){
    using namespace standalone;
    using namespace melee_strike_guard;
    const mem::Handle partner{0x20000,15268,0},recycled{0x20000,15269,0};
    unsigned instances{},cameraRequests{};bool issued{};
    for(unsigned frame=0;frame<16;++frame){
        if(ClaimStart(&issued))++instances;
        if(!r26_melee_camera::OwnedDirector(0x40000,0x30000,0x40000,partner,partner))++cameraRequests;
    }
    Check(instances==1&&!cameraRequests,"recorded sixteen-frame partner finisher");
    Check(!r26_melee_camera::OwnedDirector(0x30000,0x30000,0x40000,partner,partner)&&
          !r26_melee_camera::OwnedDirector(0x40000,0x30000,0x40000,partner,recycled),"physical and recycled camera controls");
    std::array<std::vector<unsigned char>,2> bodies{std::vector<unsigned char>(0x4900),std::vector<unsigned char>(0x4900)};
    std::array<std::array<Id,2>,2> slots{};
    std::array<mem::Handle,2> seatTable{};
    for(unsigned seat=0;seat<2;++seat){
        const unsigned generation=40+seat;
        const Id director=0x30000ull+seat*0x10000ull;
        std::memcpy(bodies[seat].data()+0x94,&generation,sizeof(generation));
        std::memcpy(bodies[seat].data()+0x4878,&director,sizeof(director));
        slots[seat][1]=reinterpret_cast<Id>(bodies[seat].data());
        seatTable[seat]={reinterpret_cast<Id>(slots[seat].data()),generation,0};
    }
    const auto previousImage=mem::game;
    mem::game=reinterpret_cast<Id>(seatTable.data())-0x41227b0;
    const auto belongs=[&](std::uintptr_t actor){return actor==slots[1][1];};
    Check(mem::Resolve(seatTable[1])==slots[1][1]&&
          std::string_view(CheckCopy(seatTable[1],slots[1][1]))=="copy melee inventory binding unavailable",
          "bound partner with no inventory refuses a strike before asking for a native start");
    Check(r26_melee_camera::PartnerDirector(0x40000,belongs)&&!r26_melee_camera::PartnerDirector(0x30000,belongs),
          "actual seat handles resolve separate partner and physical directors");
    Check(!r26_melee_camera::PartnerDirector(0x40000,[&](std::uintptr_t){++seatTable[1].generation;return true;}),
          "director ownership changed during live resolution");
    mem::game=previousImage;
    bool next{};Check(ClaimStart(&next)&&!ClaimStart(&next),"each signed stage has its own start");
    Check(Missing(0,0,0)&&Missing(1,0,0)&&Missing(1,2,0)&&!Missing(1,2,3),"missing weapon, outer and inner guard");
    enemy_animation::Map map{};
    map.scope=7;map.spawner=44;map.occurrence=2;map.id=59;map.peerId=61;map.actor=0x31000;
    map.handle=0x32000;map.generation=11;
    infected_melee_draw::SignedEntryBinding binding{};binding.scope=map.scope;
    auto& pair=binding.pair;pair.attacker.handle=partner;pair.defender.handle={map.handle,map.generation,0};
    pair.defender.id=map.id;pair.defenderBody=map.actor;pair.enemy.spawner=map.spawner;
    pair.enemy.occurrence=map.occurrence;pair.peer=map.peerId;
    Check(infected_melee_draw::CurrentSignedEntry(binding,map,partner),"first signed frame binds the live occurrence");
    ++map.occurrence;Check(!infected_melee_draw::CurrentSignedEntry(binding,map,partner),"other occurrence keeps ordinary motion");
    --map.occurrence;++map.generation;
    Check(!infected_melee_draw::CurrentSignedEntry(binding,map,partner),"recycled infected cannot take over action");
    --map.generation;Check(!infected_melee_draw::CurrentSignedEntry(binding,map,recycled),"recycled partner cannot take over action");
    infected_melee_draw::vr::Move signedMove{};signedMove.serial=11;signedMove.episode=11;
    for(unsigned seat:{0u,1u}){
        infected_melee_draw::BindSignedEntry(seat,map.scope,signedMove,pair,1200);
        auto older=signedMove;older.serial=10;
        infected_melee_draw::BindSignedEntry(seat,map.scope,older,pair,1100);
        const auto entry=infected_melee_draw::signedEntries[seat].load();
        Check(entry&&entry->wire==11&&entry->until==1200,"a delayed stage cannot reclaim either player's signed occurrence");
        auto end=signedMove;end.ended=true;end.serial=12;end.spawner=map.spawner;end.ordinal=map.occurrence;
        end.hostId=map.id;end.guestId=map.peerId;
        auto foreignEnd=end;++foreignEnd.guestId;
        infected_melee_draw::RetireSignedEntry(seat,map.scope,foreignEnd);
        Check(infected_melee_draw::CurrentSignedEntry(*infected_melee_draw::signedEntries[seat].load(),map,partner),
              "another peer cannot release the signed stage");
        infected_melee_draw::RetireSignedEntry(seat,map.scope,end);
        infected_melee_draw::BindSignedEntry(seat,map.scope,signedMove,pair,1300);
        const auto retired=infected_melee_draw::signedEntries[seat].load();
        Check(retired&&retired->wire==end.serial&&!infected_melee_draw::CurrentSignedEntry(*retired,map,partner),
              "a delayed start cannot revive a signed END");
        infected_melee_draw::signedEntries[seat].store({});
    }
    bystander::Roots local{};bystander::Pose owner{};owner.position[0]=2;owner.rotation={0,0,0,1};
    for(unsigned victim:{0u,1u}){
        const auto roots=bystander::SignedEntry(local,owner,true);
        const auto entrance=bystander::Begin(roots,local,victim,false);
        Check(entrance.Draw(1,local[1],0)==owner&&bystander::SignedEntry(local,owner,false)==local,"fresh signed entry in either role");
    }
    char file[4096]{};
    if(GetEnvironmentVariableA("NR_STRIKE_FIXTURE",file,sizeof(file))){
        std::ifstream f(file,std::ios::binary);
        const auto read=[&](std::uint64_t at,void* to,size_t bytes){
            f.seekg(static_cast<std::streamoff>(at));f.read(reinterpret_cast<char*>(to),static_cast<std::streamsize>(bytes));
            Check(static_cast<bool>(f),"archived VM image read");
        };
        vm::Lambda fn{};read(0x517b0,&fn,sizeof(fn));
        Check(fn.count==1327&&fn.name==assault_director::Sid("melee-event-run-func"),"archived shared eligibility identity");
        std::vector<Id> code(fn.count),pool((fn.size-12)/4-fn.count),patched;
        read(fn.code,code.data(),code.size()*8);read(fn.symbols,pool.data(),pool.size()*8);
        const unsigned start=0x2f8;
        Check(GuardComparison(code,pool,start,patched),"both archived weapon-damage paths recognized");
        for(unsigned at:{start,start+14}){
            const auto stub=vm::Dest(patched[at+3]),fail=vm::Dest(patched[stub]);
            Check(!DamageRead(patched,at,0,false,false,0)&&
                  !DamageRead(patched,at,1,false,false,0)&&!DamageRead(patched,at,1,true,false,0),
                  "archived zero key, missing definition and missing component skip the lethal comparison");
            const auto fists=assault_director::Sid("abby-unarmed"),blade=assault_director::Sid("machete");
            const auto bladeDamage=at==start?200u:150u;
            Check(DamageRead(patched,at,fists,true,true,100)==100u&&DamageRead(patched,at,blade,true,true,bladeDamage)==bladeDamage,
                  "stock fists and blade damage reach their original normal and upgraded loads");
            Check(vm::OpOf(patched[at+3])==vm::Branch&&vm::OpOf(patched[stub])==vm::IfNot&&
                  patched[stub+1]==code[at+3]&&vm::Dest(patched[stub+2])==at+4,"valid weapon continues on stock branch");
            for(unsigned g:{at+7,at+10})Check(vm::OpOf(patched[g])==vm::IfNot&&vm::Dest(patched[g])==fail,"null definition guarded");
            Check(patched[fail]==vm::Ins(vm::U16,13)&&vm::Dest(patched[fail+1])==0x324,"missing weapon yields false at comparison");
        }
        Check(patched[0x304]==code[0x304]&&patched[0x312]==code[0x312],"valid normal and upgraded damage stay authored");
        std::vector<Id> loaded=code;loaded.insert(loaded.end(),pool.begin(),pool.end());
        fn.code=reinterpret_cast<Id>(loaded.data());fn.symbols=fn.code+8ull*fn.count;
        const auto previousScript=stockScript;
        stockScript=[](Id* output,std::uintptr_t address,unsigned arguments,const Id*)->Id*{
            const auto& passed=*reinterpret_cast<const vm::Lambda*>(address);
            if(arguments==12){
                const std::span<const Id> actual(reinterpret_cast<const Id*>(passed.code),passed.count);
                Check(passed.count>1327&&!DamageRead(actual,0x306,0,false,false,0)&&
                      DamageRead(actual,0x306,assault_director::Sid("abby-unarmed"),true,true,100)==100u,
                      "shared event wrapper hands the stock VM a safe crash path and valid fists path");
            }
            *output=passed.count;return output;
        };
        Id result{};std::array<Id,12> args{};
        Check(Eligible(&result,reinterpret_cast<Id>(&fn),12,args.data())==&result&&result>fn.count,
              "real shared event signature uses the guarded program");
        Check(Eligible(&result,reinterpret_cast<Id>(&fn),11,args.data())==&result&&result==fn.count,
              "other event signatures keep the original program");
        stockScript=previousScript;
        code[start+11]=vm::Ins(vm::AddImm,12,12,0x90);
        std::vector<Id> other;Check(!GuardComparison(code,pool,start,other)&&other.empty(),"unrelated predicate preserved");
    }
    std::cout<<"PASS r268 signed action entry, melee weapon eligibility, single native start and animated camera ownership\n";
}
}
