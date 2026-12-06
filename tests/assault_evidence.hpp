#pragma once
#include "../src/dodge_challenge_journal.hpp"
namespace r183_tests {
namespace hits=standalone::hits;
struct RefusedTarget {
    hits::Observation Inspect(const hits::Event&,const hits::Progress&){return {hits::Health::Refused,{},0,0,0,0,{},"fixture roster changed"};}
    bool Confirm(const hits::Event&,const hits::Observation&){return false;}
    bool Issue(const hits::Event&,const hits::Observation&,unsigned){return false;}
};
inline void Run(){
    namespace pd=standalone::player_dodge;
    const char* reason=nullptr;
    pd::PlayerIdentityBinding({},3,{},0,0,&reason);
    Check(reason&&std::string_view(reason)=="invalid player seat","failed player binding reports its original predicate");
    hits::HostResolver resolver;hits::Progress progress{};RefusedTarget target;
    hits::Event event{{1,2,1,1},1,{37,0,10,11},70.f,hits::Cause::MeasuredMelee};
    event.health={70.f,0.f};
    Check(resolver.Step(event,progress,target)==hits::Result::Refused&&!progress.issued&&progress.firstRefusal&&
          std::string_view(progress.firstRefusal)=="fixture roster changed","lethal measured hit retains pre-dispatch first refusal");
    const auto prompt=standalone::stunned_runner_prompt::PresenterJson();
    Check(prompt.find("physical requester")!=std::string::npos&&prompt.find("verified partner requester")!=std::string::npos&&
          prompt.find("\"ownerId\"")!=std::string::npos&&prompt.find("\"targetId\"")!=std::string::npos,
          "both r177 real presenter fixture paths identify the requester and target");
    namespace dc=standalone::dodge_challenge;
    dc::Journal credits;dc::Change row{};row.scope=3;row.seat=2;row.before=0;row.after=1;row.observedBefore=true;
    row.event=nr_runner::Sid("player-dodge-end");row.subject=nr_runner::Sid("player");
    alignas(16) std::array<std::byte,0xb0> object{},definition{};std::array<int,2> values{3,4};
    row.object=reinterpret_cast<dc::Id>(object.data());
    const auto schema=reinterpret_cast<dc::Id>(definition.data());
    const auto put=[](auto at,auto value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof(value));};
    put(schema,dc::Counter);put(schema+0x10,dc::Id{0xf9e1c08f4291a8dfULL});put(schema+0x18,std::int16_t{4});
    put(row.object+0xa0,reinterpret_cast<dc::Id>(values.data()));
    dc::Before(row,dc::Counter,row.object,schema,[](auto at,auto& v){return native_join::native::Read(at,v);});
    Check(row.observedBefore&&row.before==4,"credit samples the pre-write typed field from the original property lookup");
    row.before=0;
    credits.Applied(row,false);Check(credits.Json()=="[]","declined counter write produces no credit");
    credits.Applied(row,true);row.before=1;credits.Applied(row,true);
    const auto recorded=credits.Json();
    Check(recorded.find("\"localSeat\":2")!=std::string::npos&&recorded.find("\"credited\":true")!=std::string::npos&&
          recorded.find("},{")==std::string::npos,"one successful increment, no capped duplicate");
    std::puts("PASS r183 journals exact binding, measured refusal, prompt requester and native dodge credit");
}
}
