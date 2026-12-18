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
    using Stream=s::HostCues<g::Message>;
    using Step=g::Step;
    using Id=g::Id;
    for(bool victimHost:{false,true}){
        const Id a=g::HoldGenerations(7,9),b=g::HoldGenerations(8,10),c=g::HoldGenerations(9,11);
        const auto packet=[&](Step step,Id seq,Id token,Id episode=211){
            g::Message m{};m.hostDecision=true;m.step=step;m.sequence=seq;
            m.id.grab={{18,35,71,2},token,g::Variant::Wall,victimHost};
            if(step==Step::Offer)m.hostHold=g::RescuePress{{episode,18}};
            else m.id.press=1;
            return m;
        };
        const std::array table{packet(Step::Started,11,a),packet(Step::Offer,10,a),
            packet(Step::Released,12,a),packet(Step::Offer,13,b)};
        auto read=[&](Stream& stream,Id now,Id& stop){
            g::Message copy{};
            std::array<Id,2> stops{};
            require(stream.Read(8,stops,&copy,now,g::OfferLife));
            stop=stops[victimHost];
            require(!stops[!victimHost]);
            return copy;
        };
        for(bool physical:{true,false}){
            Stream stream;
            g::PhysicalDialog local;
            g::PartnerDialog partner;
            auto& lines=physical?local.lines:partner.lines;
            Id stop{};
            for(unsigned i=0;i<4;++i){
                constexpr float times[]{0,3.45f,11.5f,18.4f};
                const Id now=1000+Id(times[i]*1000);
                if(!physical)stream.Observe(8,packet(Step::Offer,10+i,i?b:a),now,0,!victimHost);
                const auto offer=read(stream,now,stop);
                if(physical)require(local.Observe(8,73,i?8:7,211,1,stop,false,times[i]));
                else require(partner.Bind(8,offer,now,times[i],false,stop));
                require(lines.Players({13,14,15},{16,17,18})&&!lines.Players({13,14,15},{16,90,18}));
                require(lines.Due(times[i],now)==i+1&&lines.Consume(i+1)&&!lines.Consume(i+1)&&!lines.Due(times[i],now));
                const auto event=i==0?s::Grabbed:i==2?s::Desperate:s::Help;
                require(lines.Arguments(i+1)==std::array<Id,7>{event,14});
            }
            require(!lines.Consume(5)&&!read(stream,20000,stop).sequence);
        }
        for(bool accepted:{false,true}){
            g::PhysicalDialog local;
            require(local.Observe(8,73,7,211,1,0,false,0)&&local.lines.Due(0,1000)==1&&local.lines.Consume(1));
            require(!local.Observe(8,accepted?73:0,7,211,1,0,accepted,3.4f));
            require(!local.Observe(8,73,7,211,1,0,false,3.5f));
            require(!local.Observe(8,73,8,211,2,0,false,19)&&!local.lines.Due(19,20000));
            require(local.Observe(8,73,9,212,3,0,false,20)&&local.lines.Due(20,21000)==1);
            require(!local.Observe(8,73,9,212,3,15,false,21));
            require(local.Observe(9,73,9,212,3,0,false,0));
        }
        for(bool absent:{false,true}){
            std::array order{0,1,2,3};
            unsigned cases=0;
            do{
                if(absent&&order.back()!=1)continue;
                ++cases;
                Stream local,remote;
                g::PhysicalDialog h;
                Id now=1000,stop{};
                require(h.Observe(8,73,7,211,1,0,false,0)&&h.lines.Due(0,now)==1&&h.lines.Consume(1));
                auto send=[&](const g::Message& m){
                    local.Observe(8,m,now,0,victimHost);
                    remote.Observe(8,m,now,0,!victimHost);
                    require(!read(local,now,stop).sequence);
                    if(stop){
                        require(!h.Observe(8,73,8,211,2,stop,false,4));
                        require(!read(remote,now,stop).sequence);
                    }
                };
                for(auto n:order)if(!absent||n!=1){++now;send(table[n]);}
                for(Id seq=14;seq<=50;++seq){now+=100;send(packet(Step::Offer,seq,b));}
                require(stop==12&&!h.lines.Due(20,now));
                require(h.Observe(8,73,9,212,3,stop,false,5)&&h.lines.Due(5,now)==1);
                remote.Observe(8,packet(Step::Offer,51,c,212),now,0,!victimHost);
                require(read(remote,now,stop).sequence==51);
            }while(std::next_permutation(order.begin(),order.end()));
            require(cases==(absent?6u:24u));
        }
        for(unsigned order=0;order<6;++order)for(bool busy:{false,true}){
            Stream local,remote;
            Id stop{};
            g::PhysicalDialog h;
            auto send=[&](g::Message m,Id now,bool blocked=false){
                for(auto* stream:{&local,&remote}){
                    if(blocked)stream->writing.test_and_set();
                    stream->Observe(8,m,now,0,stream==&local?victimHost:!victimHost);
                    if(blocked)stream->writing.clear();
                }
            };
            send(table[1],1000);
            require(!read(local,1000,stop).sequence&&read(remote,1000,stop).sequence==10);
            require(h.Observe(8,73,7,211,1,stop,false,0)&&h.lines.Due(0,1000)==1&&h.lines.Consume(1));
            if(order<4){
                if(order==0)send(packet(Step::Offer,13,77,77),1480);
                if(order==2)send(table[3],1480,busy);
                send(table[0],1490,order!=2&&busy);
                send(packet(Step::Released,order==3?13:12,a),1500,order!=2&&busy);
                if(order==1)send(packet(Step::Offer,13,77,77),1510);
                if(order==3)send(packet(Step::Offer,12,b),1510,busy);
                require(!read(remote,1511,stop).sequence);
                for(Id i=0;i<60;++i)send(packet(Step::Offer,14+i,777,777),1530+i*50);
            }else{
                auto start=packet(Step::Started,15,b);start.id.press=2;
                send(order==4?start:table[2],1100,busy);
                send(order==4?table[2]:start,1110,busy);
                send(packet(Step::Phase,16,b),1200,busy);
            }
            for(Id token:{a,b}){
                const Id seq=token==a?74:75;
                send(packet(Step::Offer,seq,token),4530);
                require(!read(remote,4530,stop).sequence&&!read(local,4530,stop).sequence&&stop);
                require(!h.Observe(8,73,8,211,2,stop,false,3.53f)&&!h.lines.Due(19,20000));
            }
            send(packet(Step::Offer,76,c,210),5010);
            require(!read(remote,5010,stop).sequence);
            send(packet(Step::Offer,77,c,212),5050);
            require(read(remote,5050,stop).sequence==77&&!read(local,5050,stop).sequence);
            require(!h.Observe(8,73,8,211,2,stop,false,4.05f));
            require(h.Observe(8,73,9,212,3,stop,false,4.05f)&&h.lines.Due(4.05f,5050)==1);
            send(table[2],5051,true);
            require(read(remote,5051,stop).sequence==77);
            send(packet(Step::Offer,78,b,211),5100);
            require(!read(remote,5100,stop).sequence);
        }
        for(auto step:{Step::Started,Step::Phase,Step::Released}){
            Stream stream;
            Id stop{};
            stream.writing.test_and_set();
            stream.Observe(8,packet(step,11,a),1000,0,!victimHost);
            stream.writing.clear();
            stream.Observe(8,packet(Step::Offer,12,500,500),1001,0,!victimHost);
            require(!read(stream,1001,stop).sequence&&stop==11);
            stream.Observe(8,table[3],1002,0,!victimHost);
            require(!read(stream,1002,stop).sequence);
            stream.Observe(8,packet(Step::Offer,14,c,212),1003,0,!victimHost);
            require(read(stream,1003,stop).sequence==14);
            std::array<Id,2> stops{};
            require(stream.Read(9,stops)&&!stops[victimHost]);
        }
    }
    std::puts("PASS r605 physical struggle without offers and signed partner copy, four stages once on each seat");
    std::puts("PASS r605 exit and host acceptance retire the struggle through a loop rebuild, new local action speaks");
    std::puts("PASS r605 B6 all 24 orders and six missing first offers per seat, no help after stop");
    std::puts("PASS r605 B7 both fallback orders, B8 busy before start, B9 lower offer after release and S8 both stop orders");
    std::puts("PASS r605 copy requires a strictly newer owner episode after a stop, fallback and stale episodes refused");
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
