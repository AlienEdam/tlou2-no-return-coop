#pragma once

namespace r48_wound_tests {
using namespace r41_wound_tests;
constexpr unsigned slot=3;
constexpr std::uint64_t weapon=0x226cdcf298320a8cULL;
inline h::Event Lethal(){
    h::Event e{room,1,Target(slot),70,h::Cause::MeasuredBullet};
    e.health={70,0};
    e.hostContact={weapon,900};
    return e;
}
inline void Recycle(Fixture& f){
    auto& body=*f.bodies[slot];
    native::Write(body.Address()+0x94,body.handle.generation+1);
}
inline void Units(){
    using R=h::Result;
    auto guest=std::make_unique<Fixture>(false);
    auto& f=*guest;
    f.Set(slot,70);
    const auto event=Lethal();
    auto& row=f.rows[slot];
    h::Progress receipt{};
    Check(f.Accept(event,receipt)==R::Retry&&receipt.wound.before==70,"host shot observed on the intended guest body");
    Recycle(f);
    Check(f.Accept(event,receipt)==R::Retry&&receipt.wound.rosterOnly,"recycled bound actor enters read-only roster confirmation");
    f.rows[slot-1].peerKilled=f.rows[slot-1].killed=true;
    Check(f.Accept(event,receipt)==R::Retry&&!receipt.issued,"both deaths on another occurrence cannot confirm this enemy");
    row.peerKilled=true;
    Check(f.Accept(event,receipt)==R::Retry,"host death alone waits for the guest on a retired binding");
    row.peerKilled=false;row.killed=true;
    Check(f.Accept(event,receipt)==R::Retry,"guest death alone cannot acknowledge the retired host wound");
    row.peerKilled=true;
    auto wrong=event;
    ++wrong.target.hostId;
    Check(f.Accept(wrong,receipt)==R::Refused,"replacement host ID cannot acknowledge a pending receipt");
    ++row.key.book;
    Check(f.Accept(event,receipt)==R::Refused,"new roster generation cannot inherit the same IDs");
    --row.key.book;
    row.friendly=true;
    Check(f.Accept(event,receipt)==R::Refused,"a friendly roster entry cannot confirm the prior enemy");
    row.friendly=false;
    wrong=event;++wrong.scope.encounter;
    Check(f.Accept(wrong,receipt)==R::Retry,"prior encounter cannot use current proofs");
    Check(f.Accept(event,receipt)==R::Applied&&receipt.wound.before==70&&receipt.wound.after==0&&
          receipt.wound.state==h::WoundState::DeathObserved&&f.writes==0,"exact two-sided deaths settle one retired host hit");
    native::Write(f.bodies[slot]->Address()+0x94,f.bodies[slot]->handle.generation);
    Check(f.Value(slot)==70,"the replacement body took no damage");

    row.peerKilled=false;row.killed=false;
    h::Progress component{};
    Check(f.Accept(event,component)==R::Retry&&component.victim,"component identity captured");
    alignas(16) auto replacement=f.health[slot];
    native::Write(f.bodies[slot]->Address()+0x610,reinterpret_cast<std::uintptr_t>(replacement.data()));
    Check(f.Accept(event,component)==R::Retry&&component.wound.rosterOnly,"component change uses only the bound roster");
    Check(component.wound.retirementReason&&std::string_view(component.wound.retirementReason)==
          "same handle and generation changed health component","same-actor component retirement retains its actual reason");
    native::Write(f.bodies[slot]->Address()+0x610,f.Hp(slot));
    row.killed=row.peerKilled=true;
    Check(f.Accept(event,component)==R::Applied&&component.wound.rosterOnly&&!f.writes,"restored pointer cannot reopen the native path");

    using namespace standalone::wave_spawns;
    Ledger ledger; Scope s{61,62,7,1};ledger.Link(s,false);
    for(unsigned i=0;i<4;++i){
        const Birth birth{r40_wave_tests::Runner,901+i,201+i,static_cast<std::uint16_t>(i+1),static_cast<std::uint16_t>(i),Point{1,2,3},true};
        const LocalBody body{701+i,1001+i,34+i,301+i};
        Check(ledger.Receive({s,birth,birth.slot,false,true},100+i),"receive signed birth");
        if(i<3)Check(ledger.Finish(s,birth,body,Ledger::Use::Backfill,0,true,&birth.point),"observe a real backfilled body");
        Check(ledger.Terminal(s,birth)&&!ledger.Finish(s,birth,body,Ledger::Use::Terminal),"terminal call cannot submit a new body");
        Check(ledger.Finish(s,birth,{},Ledger::Use::Terminal)&&!ledger.Peek(s),"release handle and consume terminal slot");
    }
    ledger.Link({},false);
    const auto report=ledger.ReportJson();
    for(auto id:{701,702,703,0})Check(report.find("\"guestId\":"+std::to_string(id)+",")!=std::string::npos,"only actually constructed guest IDs survive retirement");
    auto next=s;++next.encounter;ledger.Link(next,false);
    auto birth=r40_wave_tests::Record(0);birth.scope=next;
    Check(ledger.Receive(birth,401)&&ledger.ReportJson().find("\"guestId\":701,")==std::string::npos,"repeated slot in a new encounter cannot inherit the retired ID");
    std::cout<<"PASS r48 retired host wounds and durable guest spawn identities\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view scenario){
    const bool localFirst=scenario=="local-first", changed=scenario=="new-roster";
    Check(localFirst||changed||scenario=="host-first","known retired-wound scenario");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"retired host wound WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Fixture>(!guest);auto& channel=f->channel;
    f->Set(slot,70);
    const auto e=Lethal();const auto start=GetTickCount64();
    if(!guest)Check(channel.QueueHostWound(room,e.target,e.cause,e.health,e.hostContact,start)==1,"queue the original host hit once");
    h::Time first{},finished{};bool recycled=false,dropped=false;
    while(GetTickCount64()-start<5500){
        const auto now=GetTickCount64();channel.Link(room,!guest,now);
        std::array<std::uint8_t,512> bytes{};sockaddr_in from{};
        for(int count=udp.Receive(from,bytes);count>=0;count=udp.Receive(from,bytes))
            Check(peer.Same(from)&&channel.Receive(h::Bytes(bytes).first(static_cast<unsigned>(count)),now),"authenticated wound traffic");
        if(guest)channel.Drain(now,[&](const h::Event& hit,h::Progress& p){
            Check(hit==e,"same signed shot across the two fixture processes");
            auto& row=f->rows[slot];
            if(first){
                if(!recycled){Recycle(*f);recycled=true;}
                f->rows[slot-1].killed=f->rows[slot-1].peerKilled=true;
                if(now-first>=94){if(localFirst)row.killed=true;else row.peerKilled=true;}
                if(now-first>=297){
                    row.killed=row.peerKilled=true;
                    if(changed)++row.key.book;
                }
            }
            const auto result=f->Accept(hit,p);
            if(!first){Check(p.wound.observed&&p.wound.before==70,"read original guest HP before retirement");first=now;}
            if(now-first<297)Check(result==h::Result::Retry,"late proof pending despite duplicate requests and another enemy's death");
            return result;
        });
        channel.Flush(now,[&](h::Bytes packet){
            if(guest&&!dropped){dropped=true;return;}
            Check(udp.Send(peer,packet),"send receipt or hit request");
            if(!guest)Check(udp.Send(peer,packet),"duplicate host hit request");
        });
        const bool complete=guest?(changed?channel.refused==1:channel.applied==1):channel.acknowledged==1;
        if(complete){
            if(!finished)finished=now;
            if(!guest||now-finished>420){
                Check(channel.refused==(changed?1u:0u)&&!channel.expired&&!f->writes,"one terminal result, zero guest damage applications");
                if(guest)Check(dropped&&recycled&&channel.duplicates>1,"duplicate requests recover a lost first response");
                std::cout<<channel.ReceiptsJson(h::Cause::MeasuredBullet)<<"\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("Retired host wound did not finish: "+channel.ReceiptsJson(h::Cause::MeasuredBullet));
}
}
