#pragma once
#include "../src/rescue_dialog.hpp"

namespace rescue_dialog_tests {
namespace g=standalone::grapple_rescue;
namespace s=standalone::speech;
inline void Run(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("rescue dialogue invariant");};
    nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer auth{ej::Digest{}};
    auto sign=[&](g::Bytes b){return auth.Mac(b);};
    auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    for(bool victimHost:{false,true}){
        g::Grab grab{{18,35,71,2},0,g::Variant::Wall,victimHost};
        g::HoldLifetime life;
        std::array<g::Actor,3> actors{{{{100,16},13},{{200,17},14},{{300,18},15}}};
        standalone::victim_roots::Action action{400,73,{},7};
        g::Message m{};m.step=g::Step::Offer;m.hostDecision=true;m.decision=g::ClipDecision{1};
        m.hostHold=g::RescuePress{{211,18}};
        m.id.grab=life.Bind(grab,actors,action,211,true);
        for(bool afterHelp:{false,true}){
            g::DialogHistory h;
            s::HostCues<g::Message> stream;
            auto send=[&](g::Id time,float clock){
                ++m.sequence;stream.Observe(8,m,time,0);
                const auto copy=stream.Read(8,time,g::OfferLife);
                require(h.Bind(8,copy,time,clock)&&h.Players({13,14,15},{16,17,18}));
                return h.Due(clock,time);
            };
            require(send(1000,0)==1&&h.Consume(1)&&!h.Consume(1));
            require(h.Arguments(1)==std::array<g::Id,7>{s::Grabbed,14});
            if(afterHelp)require(send(4450,3.45f)==2&&h.Consume(2));
            // Exactly the lifetime reset performed on a missing definition.
            life.End();
            require(!life.grab);
            m.id.grab=life.Bind(grab,actors,action,211,true);
            require(m.id.grab.token>h.current.token);
            require(send(4500,3.5f)==(afterHelp?0u:2u));
            if(!afterHelp)require(h.Consume(2));
            const auto witnessed=m.id.grab;
            require(!stream.Read(8,4681,g::OfferLife).sequence);
            m.id.grab.token=77;m.hostHold->hold.episode=77;
            require(!send(4690,3.69f));
            m.id.grab=witnessed;m.hostHold->hold.episode=211;
            require(!send(4700,3.7f));
            ++action.generation;action.instance+=16;
            m.id.grab.token=g::HoldGenerations(action.generation,9);
            require(send(12500,11.5f)==3&&h.Consume(3)&&h.Arguments(3)[0]==s::Desperate);
            require(send(19400,18.4f)==4&&h.Consume(4)&&h.Arguments(4)==h.Arguments(2));
            require(!h.Players({13,14,15},{16,90,18})&&!h.Consume(5));
            life.End();m.id.grab=life.Bind(grab,actors,action,212,true);m.hostHold->hold.episode=212;
            require(send(20000,19)==1&&h.Consume(1));
            require(!stream.Read(9,20000,g::OfferLife).sequence);
            m.hostHold->hold.episode=211;
        }
        // An active but unreadable saved track, a down and an ordinary exit
        // all expose the same release to the listener. None carries success.
        for(auto step:{g::Step::Started,g::Step::Phase,g::Step::Released}){
            s::HostCues<g::Message> stream;
            stream.Observe(8,m,1000,0);
            auto stop=m;stop.id.press=1;stop.step=step;stop.hostHold.reset();stop.decision.reset();++stop.sequence;
            stream.Observe(8,stop,1050,0);
            stream.Observe(8,m,1060,0);
            require(!stream.Read(8,1070,g::OfferLife).sequence);
            g::DialogHistory h;require(!h.Bind(8,stop,1070,0)&&!h.Consume(5));
            auto next=m;next.sequence+=2;next.id.grab.victimHost=!victimHost;
            stream.Observe(8,next,1080,0);stream.Observe(8,stop,1090,0);
            require(stream.Read(8,1090,g::OfferLife).id==next.id);
            stream.writing.test_and_set();
            stop.sequence=++next.sequence;stop.id.grab=next.id.grab;stream.Observe(8,stop,1100,0);
            stream.writing.clear();
            require(!stream.Read(8,1100,g::OfferLife).sequence);
            ++next.id.grab.token;++next.sequence;
            stream.Observe(8,next,1105,0);
            require(!stream.Read(8,1105,g::OfferLife).sequence);
            ++next.id.grab.token;++next.sequence;++next.hostHold->hold.episode;
            stream.Observe(8,next,1110,0);
            require(!stream.Read(8,1110,g::OfferLife).sequence);
            ++next.id.grab.token;++next.sequence;++next.hostHold->hold.episode;
            stream.Observe(8,next,4100,0);
            require(stream.Read(8,4100,g::OfferLife).id==next.id);
        }
    }
    std::puts("PASS r605 B1 lifetime reset, expired witness, fallback, rebuild before and after help, both seats and new episode");
    std::puts("PASS r605 B2 signed start, phase and release never prove success, next grab survives delayed release");
    {
        g::Grab a{{18,35,71,2},g::HoldGenerations(7,9),g::Variant::Wall,false};
        auto b=a;b.token=g::HoldGenerations(8,10);
        auto fallback=a;fallback.token=77;
        auto wrongVariant=b;wrongVariant.variant=g::Variant::Open;
        s::RecentLines lines;
        g::DialogHistory h;
        g::Message offer{};offer.step=g::Step::Offer;offer.hostDecision=true;
        auto listen=[&](g::Grab sent,g::Grab local,g::Id episode,g::Id now,float time){
            offer.id.grab=sent;offer.received=now;offer.hostHold=g::RescuePress{{episode,18}};
            if(!local||sent!=local)return false;
            require(h.Bind(8,offer,now,time)&&h.Players({13,14,15},{16,17,18}));
            const auto due=h.Due(time,now);
            return h.Consume(due)&&lines.Note(14,h.Arguments(due)[0],now,true);
        };
        require(listen(a,a,45,1000,0));
        require(!listen(fallback,a,77,4450,3.45f)&&h.current==a);
        require(listen(a,a,45,4460,3.46f)&&h.used==6);
        require(lines.Note(14,s::Grabbed,5500));
        require(!listen(a,b,45,5510,4)&&!listen(wrongVariant,b,1780,5520,4));
        require(h.current==a&&h.used==6);
        require(!listen(b,b,1780,5530,4)&&h.used==2);
        require(listen(b,b,1780,9030,7.5f)&&h.used==6);
        std::puts("PASS r605 B4 guest fallback waits for equality, late A leaves stock B intact, signed B skips opening and permits help");
        h={};lines.Reset();
        require(lines.Note(14,s::Grabbed,1000));
        s::HostCues<g::Message> delayed;
        offer.id.grab=a;offer.sequence=1;delayed.Observe(8,offer,1000,0);
        require(!delayed.Read(8,3050,g::OfferLife).sequence);
        offer.id.grab=b;++offer.sequence;delayed.Observe(8,offer,3050,0);
        require(!listen(delayed.Read(8,3050,g::OfferLife).id.grab,b,1780,3050,2.05f)&&h.used==2);
        require(!listen(b,b,1780,5050,4.05f)&&listen(b,b,1780,6550,5.55f));
        require(listen(b,b,1780,15000,14)&&listen(b,b,1780,21000,21));
        require(!listen(b,b,1780,26000,26));
        std::puts("PASS r605 S2 stock before local binding, generations 7/9 to 8/10 during 2050 ms negotiation, no replay after expiry");
    }
    for(bool hostVictim:{false,true})for(bool reordered:{false,true}){
        g::Grab a{{18,35,71,2},41,g::Variant::Wall,hostVictim};
        auto b=a;b.token=42;
        g::Message m{};m.step=g::Step::Offer;m.hostDecision=true;m.id.grab=a;
        m.hostHold=g::RescuePress{{211,18}};m.sequence=1;m.received=1000;
        s::HostCues<g::Message> stream;
        stream.Observe(8,m,1000,0);
        g::DialogHistory h;
        require(h.Bind(8,m,1000,0)&&h.Due(0,1000)==1&&h.Consume(1));
        g::OwnerChoice decision;
        const g::Attempt save{a,1};
        require(decision.Decide(save,a,true,false,[]{return true;})==g::Step::Started);
        auto stop=m;stop.id=save;stop.step=g::Step::Started;stop.hostHold.reset();stop.sequence=2;
        if(!reordered)stream.Observe(8,stop,4400,0);
        m.sequence=3;m.id.grab=b;m.received=4470;
        stream.Observe(8,m,4470,0);
        if(reordered)stream.Observe(8,stop,4471,0);
        require(!stream.Read(8,4472,g::OfferLife).sequence);
        require(h.Bind(8,m,4470,3.47f)&&h.Due(3.47f,4470)==2);
        auto released=h;
        auto other=a;other.victimHost=!hostVictim;
        require(!h.Accepted(other,{})&&h.Accepted(a,decision)&&!h.Due(3.47f,4470));
        require(decision.Release()&&released.Accepted({},decision)&&!released.Due(19.f,20000));
        ++m.sequence;++m.id.grab.token;++m.hostHold->hold.episode;m.received=9000;
        stream.Observe(8,m,9000,0);stream.Observe(8,stop,9001,0);
        require(stream.Read(8,9002,g::OfferLife).id==m.id);
        require(h.Bind(8,m,9002,8)&&!h.Accepted({},decision)&&h.Due(8,9002)==1);
    }
    std::puts("PASS r605 S5 host acceptance at 3.40 s blocks rebuilt 41 to 42 at 3.47 s, both seats, reordered start, release and new episode");
    {
        using Stream=s::HostCues<g::Message>;
        auto packet=[](g::Step step,g::Id seq,g::Id token,g::Id episode=211){
            g::Message m{};m.hostDecision=true;m.step=step;m.sequence=seq;
            m.id.grab={{18,35,71,2},token,g::Variant::Wall,false};
            if(step==g::Step::Offer)m.hostHold=g::RescuePress{{episode,18}};
            else m.id.press=1;
            return m;
        };
        const std::array table{packet(g::Step::Started,11,41),packet(g::Step::Offer,10,41),
            packet(g::Step::Released,12,41),packet(g::Step::Offer,13,42)};
        auto readable=[](Stream& stream,g::Id now){return stream.Read(8,now,g::OfferLife).sequence;};
        for(bool absent:{false,true}){
            std::array order{0,1,2,3};
            unsigned cases=0;
            do{
                if(absent&&order.back()!=1)continue;
                ++cases;
                Stream stream;
                g::Id now=1000;
                bool stopped=false;
                for(auto n:order){
                    if(absent&&n==1)continue;
                    stream.Observe(8,table[n],++now,0);
                    stopped|=n==0||n==2;
                    if(stopped)require(!readable(stream,now));
                }
                // Keep B fresh past the quiet deadline and first help.
                g::Id seq=13;
                for(unsigned ms=0;ms<=3600;ms+=100){
                    stream.Observe(8,packet(g::Step::Offer,++seq,42),now+ms,0);
                    require(!readable(stream,now+ms));
                }
                const auto c=packet(g::Step::Offer,++seq,43,212);
                stream.Observe(8,c,now+3700,0);
                stream.Observe(8,table[1],now+3701,0);
                stream.Observe(8,table[3],now+3702,0);
                g::DialogHistory h;
                const auto fresh=stream.Read(8,now+3702,g::OfferLife);
                require(fresh.sequence==seq&&h.Bind(8,fresh,now+3702,0)&&h.Due(0,now+3702)==1&&h.Consume(1));
                require(!h.Due(0,now+3702)&&!h.Consume(1));
            }while(std::next_permutation(order.begin(),order.end()));
            require(cases==(absent?6u:24u));
        }
        std::puts("PASS r605 B6 all 24 orders and six without A offer, renewed B silent through 3.6 s, new C opens once");
        auto opens=[](Stream& stream,g::DialogHistory& history,g::Id now,float clock){
            const auto fresh=stream.Read(8,now,g::OfferLife);
            return history.Bind(8,fresh,now,clock)&&history.Due(clock,now)==1&&history.Consume(1);
        };
        for(bool fallbackFirst:{false,true})for(bool busy:{false,true}){
            Stream stream;
            g::DialogHistory history;
            stream.Observe(8,table[1],1000,0);
            require(opens(stream,history,1000,0));
            const auto fallback=packet(g::Step::Offer,13,42,42);
            if(fallbackFirst)stream.Observe(8,fallback,1480,0);
            if(busy)stream.writing.test_and_set();
            stream.Observe(8,table[0],1490,0);
            stream.Observe(8,table[2],1500,0);
            if(busy)stream.writing.clear();
            if(!fallbackFirst)stream.Observe(8,fallback,1510,0);
            for(g::Id i=0;i<60;++i){
                const auto now=1530+50*i;
                stream.Observe(8,packet(g::Step::Offer,14+i,42,42),now,0);
                require(!readable(stream,now));
            }
            // The physical victim stayed on A. Help would now be due.
            auto control=history;
            require(control.Due(3.53f,4530)==2);
            stream.Observe(8,packet(g::Step::Offer,74,41),4530,0);
            require(!readable(stream,4530));
            stream.Observe(8,packet(g::Step::Offer,75,43,212),4580,0);
            require(opens(stream,history,4580,3.58f)&&!opens(stream,history,4580,3.58f));
        }
        std::puts("PASS r605 B7 return to A at 4530 ms stays silent in both fallback orders, immediate and busy stops, new C opens once");
        for(bool busy:{false,true})for(bool early:{false,true}){
            Stream stream;
            g::DialogHistory history;
            stream.Observe(8,table[2],1000,0);
            if(early){
                if(busy)stream.writing.test_and_set();
                stream.Observe(8,packet(g::Step::Offer,13,43,212),3999,0);
                if(busy)stream.writing.clear();
            }
            stream.Observe(8,packet(g::Step::Offer,14,43,212),4049,0);
            require(readable(stream,4049)==(early?0u:14u));
            require(opens(stream,history,4049,0)==!early);
        }
        std::puts("PASS r605 S7 C at 3999 ms mutes publication 14 at 4049 ms even when busy, C first seen at 4049 ms opens");
        for(g::Id token:{43,44}){
            Stream stream;
            stream.Observe(8,table[2],1000,0);
            stream.writing.test_and_set();
            stream.Observe(8,packet(g::Step::Offer,13,43,212),3999,0);
            stream.Observe(8,packet(g::Step::Offer,14,token,213),4049,0);
            stream.writing.clear();
            require(!readable(stream,4049)); // A deferred offer cannot authorize a line.
            stream.Observe(8,packet(g::Step::Offer,15,43,212),4099,0);
            require(!readable(stream,4099));
            stream.Observe(8,packet(g::Step::Offer,16,44,213),4149,0);
            require(readable(stream,4149)==16);
        }
        std::puts("PASS r605 S7 two busy offers preserve the first receipt across a renewal or a different token without granting speech");
        for(bool phase:{false,true}){
            Stream stream;
            stream.writing.test_and_set();
            stream.Observe(8,table[2],1000,0);
            stream.Observe(8,packet(g::Step::Started,15,42),1100,0);
            if(phase)stream.Observe(8,packet(g::Step::Phase,16,42),1200,0);
            stream.writing.clear();
            stream.Observe(8,packet(g::Step::Offer,17,41),4300,0);
            require(!readable(stream,4300));
            stream.Observe(8,packet(g::Step::Offer,18,42),4350,0);
            require(!readable(stream,4350));
            stream.Observe(8,packet(g::Step::Offer,19,43,212),4400,0);
            require(readable(stream,4400)==19);
        }
        std::puts("PASS r605 merged deferred stops keep both named tokens through a further phase for B and permit C");
        for(bool busy:{false,true})for(bool genuine:{false,true}){
            Stream stream;
            auto stop=[&](const g::Message& m,g::Id now){
                if(busy)stream.writing.test_and_set();
                stream.Observe(8,m,now,0);
                if(busy)stream.writing.clear();
            };
            stream.Observe(8,table[2],1000,0);
            stream.Observe(8,table[3],3999,0);
            require(!readable(stream,3999)&&!readable(stream,4000));
            stream.Observe(8,packet(g::Step::Offer,14,43,212),4000,0);
            require(readable(stream,4000)==14);
            if(genuine)stop(packet(g::Step::Released,16,43),4010);
            stop(table[2],4011); // An old repeat must not replace a pending genuine stop.
            require(readable(stream,4012)==(genuine?0u:14u));
            stream.Observe(8,packet(g::Step::Offer,15,43,212),4020,0);
            require(readable(stream,4020)==(genuine?0u:15u));
            stream.Observe(8,packet(g::Step::Offer,17,43,212),7500,0);
            require(readable(stream,7500)==(genuine?0u:17u));
            stream.Observe(8,packet(g::Step::Offer,18,44,213),7501,0);
            require(readable(stream,7501)==18);
        }
        std::puts("PASS r605 S6 immediate and busy release 12 preserve C, genuine stop wins over repeat, fresh grab after expiry");
        for(auto step:{g::Step::Started,g::Step::Released}){
            Stream stream;
            stream.writing.test_and_set();
            stream.Observe(8,packet(step,11,41),1000,0);
            stream.writing.clear();
            stream.Observe(8,table[1],3890,0);
            require(!readable(stream,3890));
            stream.Observe(8,table[3],3900,0);
            require(!readable(stream,3900));
            stream.Observe(8,packet(g::Step::Offer,14,43,212),4000,0);
            require(readable(stream,4000)==14);
            stream.writing.test_and_set();
            stream.Observe(8,packet(step,15,43),4010,0);
            stream.writing.clear();
            stream.Observe(9,table[1],4020,0);
            require(stream.Read(9,4020,g::OfferLife).sequence==10);
        }
        std::puts("PASS r605 deferred start or release uses observation time, rejects closed offers and stays in its encounter");
    }
    namespace melee=standalone::r97_melee;
    namespace opt=standalone::playback_options;
    const bool oldHost=opt::rescueHostDecides.exchange(false),oldAssist=opt::rescueApproachAssist.exchange(true);
    std::vector<std::uint8_t> expected;
    for(unsigned loss=0;loss<4;++loss){
        melee::Messages a{melee::Stream::PlayerDodges},b{melee::Stream::PlayerDodges};
        auto toHost=[&](g::Bytes bytes){return ((loss&1)&&bytes[6]==0xeb)||a.Receive(bytes,host,8,1000,verify);};
        auto toGuest=[&](g::Bytes bytes){return ((loss&2)&&bytes[6]==0xeb)||b.Receive(bytes,guest,8,1000,verify);};
        b.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,8,1000,sign,toHost,true);
        a.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,8,1000,sign,toGuest,true);
        require(a.SupportsSpeech(8)==!(loss&1)&&b.SupportsSpeech(8)==!(loss&2));
        require(a.SupportsHostRescue(8)&&b.SupportsHostRescue(8)&&a.SupportsGuestHold(8)&&b.SupportsGuestHold(8));
        g::Channel tx,rx;
        g::Grab witness{{18,35,71,2},g::HoldGenerations(7,9),g::Variant::Wall,false};
        tx.Publish(8,1000,{witness,0},g::Step::Offer,{},false,g::Family::Knife,g::ClipDecision{1},{},{},false,true);
        std::vector<std::uint8_t> packet;
        tx.SendFrames(guest,8,1000,sign,[&](g::Bytes bytes){packet.assign(bytes.begin(),bytes.end());});
        if(!loss)expected=packet;
        require(packet==expected&&packet.size()==g::HeaderBytes+g::DecisionBytes+g::MacBytes);
        auto receive=[&]{return rx.Receive(packet,host,8,1010,verify,true,true,nullptr,false,true,true);};
        packet.back()^=1;require(!receive());packet.back()^=1;
        require(receive()&&receive());
        standalone::bystander::Stage stage{};
        stage.action=211;stage.move=stage.enemyMove=73;stage.ticket.playerWire=22;
        stage.ticket.generation={7,9};stage.target=witness.target;
        const auto accepted=rx.Latest(8,0);
        require(accepted.sequence==1&&g::GuestHoldMatches(accepted,stage,1011)&&!rx.Reply(8).sequence);
        ++stage.ticket.generation[0];require(!g::GuestHoldMatches(accepted,stage,1011));
    }
    opt::rescueHostDecides=oldHost;opt::rescueApproachAssist=oldAssist;
    std::puts("PASS r605 B3 identical signed guest offer with both, either or neither speech flag, no native fallback or unauthorized action");
}
}
