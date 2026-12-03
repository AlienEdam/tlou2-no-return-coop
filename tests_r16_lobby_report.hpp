#pragma once
#include "src/r16_lobby_report.hpp"

static void R16LobbyReportUnits() {
    native_join::Flow flow;
    flow.EnterAddress(true);const auto old=flow.Attempt();
    Check(flow.AddressConfirmed(old,0).probe,"initial join submits its host address");
    flow.Available(old,true,true);flow.CharacterConfirmed(1);flow.Connected(old,2);flow.Rules(old,true,true,3);
    Check(!flow.LoadingGuest(old)&&flow.StartRun()&&flow.LoadingGuest(old),"guest board belongs to the load following stock confirmation");
    flow.Cancel();
    Check(!flow.LoadingGuest(old)&&!flow.LoadingGuest(flow.Attempt()),"cancel closes board writes before the network loop releases its objects");
    flow.EnterAddress(true);const auto next=flow.Attempt();
    Check(flow.AddressConfirmed(next,4).probe,"retry submits its host address");
    flow.Available(next,true,true);flow.CharacterConfirmed(5);flow.Connected(next,6);flow.Rules(next,true,true,7);
    Check(flow.StartRun()&&flow.LoadingGuest(next)&&!flow.LoadingGuest(old),"retry can only commit its own board");
    lobby_report::LastComparison report;
    const auto status=[&]{std::ostringstream out;report.Write(out);return out.str();};
    Check(status()=="{\"guestComparisons\":0}","empty comparison distinguishable from a real Very Light preset");
    world_import::Settings local{0,17,6,31,{0,1,2,3,4}};
    const auto host=world_import::Effective(0,18,31,0,{});
    report.Note(7,local,host,{world_import::BoardResult::Refused,world_import::BoardReason::Settings});
    auto json=status();
    Check(json.find("\"attempt\":7")!=std::string::npos&&json.find("\"preset\":0")!=std::string::npos
        &&json.find("\"mismatches\":[\"seed\",\"preset\",\"enemies\",\"allies\",\"resources\",\"stealth\"]")!=std::string::npos
        &&json.find("\"boardImport\":3,\"boardReason\":3")!=std::string::npos,"closed lobby receipt identifies actual differences by name");
    report.Note(9,host,host,{world_import::BoardResult::AlreadyMatched,world_import::BoardReason::None});
    json=status();
    Check(json.find("\"guestComparisons\":2,\"attempt\":9")!=std::string::npos
        &&json.find("\"mismatches\":[]")!=std::string::npos,"successful retry replaces prior failure details");
}
