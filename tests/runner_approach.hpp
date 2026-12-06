#pragma once
#include "../src/runner_approach.hpp"

namespace r91_approach_tests {
namespace approach=standalone::runner_approach;
namespace swings=standalone::runner_swing;

inline nr_enemy::View Runner(){
    nr_enemy::View v{};
    v.key={2,3,7,swings::Spawner,403934,0};v.peerId=495221;
    v.paired=v.alive=v.peerAlive=true;
    return v;
}
inline nr_enemy::Link Link(bool host){return {11,22,2,3,8000,true,host,true};}

inline std::string Fixture(bool host){
    auto view=Runner();
    if(!host){std::swap(view.key.id,view.peerId);view.key.book=19;}
    const auto subject=*approach::Identify(Link(host),view,8000);
    approach::Journal journal;
    const auto swing=swings::RunnerSwings[1].running;
    if(host){
        // Distances from the saved Subway reference, with independent fixture clocks.
        journal.Sample(subject,8010,8020,3.2f,18.9f,1,3,0,false,false);
        journal.Sample(subject,8030,8060,2.f,19.f,1,1,0,false,false);
        journal.PhysicalRequest(subject,8050,8055,swing,false);
        journal.PhysicalRequest(subject,8110,8120,swing,true);
        journal.Sample(subject,8300,8320,10.f,3.3f,2,2,swing,true,false);
        journal.Sample(subject,8500,8515,8.5f,4.f,2,2,swing,true,false);
        journal.Sample(subject,8700,8715,1.5f,25.f,-1,-1,0,false,true);
        // A reused peer pair with a new local book must never satisfy an older sample.
        auto different=subject;++different.book;
        journal.Sample(different,8080,8090,.5f,.5f,1,3,0,true,false);
    }else{
        journal.PhysicalRequest(subject,710050,710060,swing,true);
    }
    return journal.Json();
}

inline void Units(){
    const auto v=Runner();
    auto link=Link(true);
    const auto subject=approach::Identify(link,v,8010);
    Check(subject&&subject->host&&subject->hostId==v.key.id&&subject->guestId==v.peerId,"runner scope follows physical roles");
    auto same=v;same.peerId=same.key.id;
    Check(approach::Identify(link,same,8010).has_value(),"equal numerical IDs on independent PCs are valid");
    Check(!approach::Identify(link,v,9000),"stale link");
    ++link.encounter;
    Check(!approach::Identify(link,v,8010),"other encounter");
    for(auto flag:{&nr_enemy::View::friendly,&nr_enemy::View::killed,&nr_enemy::View::peerKilled}){
        auto bad=v;bad.*flag=true;
        Check(!approach::Identify(Link(true),bad,8000),"dead or friendly runner");
    }
    for(auto flag:{&nr_enemy::View::paired,&nr_enemy::View::alive,&nr_enemy::View::peerAlive}){
        auto bad=v;bad.*flag=false;
        Check(!approach::Identify(Link(true),bad,8000),"both live mapped actors required");
    }
    auto wrong=v;++wrong.key.spawner;
    Check(!approach::Identify(Link(true),wrong,8000),"other enemy family excluded");
    auto zero=v;zero.peerId=0;
    Check(!approach::Identify(Link(true),zero,8000),"peer identity required");
    approach::Journal journal;
    journal.Sample(*subject,10,9,2,1,1,3,0,false,false);
    journal.Sample(*subject,9,10,-1,1,1,3,0,false,false);
    auto guest=*subject;guest.host=false;
    journal.Sample(guest,9,10,1,1,1,3,0,false,false);
    journal.PhysicalRequest(*subject,9,10,0,false);
    journal.PhysicalRequest(*subject,9,10,swings::RunnerSwings[1].strike,true);
    Check(journal.Json().find("\"sampleCount\":0,\"attemptCount\":0")!=std::string::npos,"invalid ranges, guest samples and non-openings excluded");
    for(unsigned i=1;i<=390;++i)journal.Sample(*subject,i,i,3.2f,18.9f,1,3,0,false,false);
    for(unsigned i=1;i<=133;++i)journal.PhysicalRequest(*subject,i,i,swings::RunnerSwings[1].running,i%2!=0);
    const auto wrapped=journal.Json();
    Check(wrapped.find("\"sampleCount\":390,\"attemptCount\":133")!=std::string::npos &&
          wrapped.find("\"samples\":[[0,7,7,3200,18900,1,3")!=std::string::npos &&
          wrapped.find("\"attempts\":[[0,6,6,")!=std::string::npos,"both bounded journals retain chronological tails");
    Check(Fixture(true).find("\"sampleCount\":6,\"attemptCount\":2")!=std::string::npos &&
          Fixture(false).find("\"sampleCount\":0,\"attemptCount\":1")!=std::string::npos,"host and guest report separate physical requests");
    std::cout<<"PASS r91 runner target, distance and physical swing requests on independent clocks\n";
}
}
