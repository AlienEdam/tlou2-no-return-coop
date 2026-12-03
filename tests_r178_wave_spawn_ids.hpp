#pragma once
namespace r178_tests {
inline void Run(){
    using namespace standalone::wave_spawns;
    Ledger ledger;
    const Scope room{57,58,1,1};
    ledger.Link(room,false);
    const LocalBody stock{6002,0x1000,9,32},repair{6736,0x2000,12,48};
    const Birth birth{r40_wave_tests::Runner,100,6002,1,3,{5,1,2},true};
    Check(ledger.RememberEarly(room,birth.spawner,stock,12,&birth.point),"stock wave returned its local body");
    Check(ledger.Receive({room,birth,1,false,true,false,r57_binding_tests::RunnerType},20),"host birth arrived");
    auto choice=ledger.Peek(room);
    ledger.NoteCandidate(room,choice,stock,21,"position unreadable");
    ledger.NoteCandidate(room,choice,repair,22,"different candidate");
    Check(ledger.FinishAndRecord(room,birth,repair,Ledger::Use::Backfill,[]{return true;},birth.spawner,true,&birth.point,{Match::Identity,1.62f}),"combat ledger registered its distinct repair body");
    const auto rows=ledger.ReportJson();
    for(const char* field:{"\"stockConstructorId\":6002","\"stockCandidateCheck\":\"position unreadable\"","\"stockCheckedAt\":21","\"guestId\":6736","\"combatRegistration\":\"registered repair\""})
        Check(rows.find(field)!=std::string::npos,"stock and combat registrations remain distinguishable");
    std::puts("PASS r178 stock wave candidate and combat registration retain both local script IDs");
}
}
