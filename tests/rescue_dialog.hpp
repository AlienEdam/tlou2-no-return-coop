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
    using Step=g::Step;
    using Id=g::Id;
    Id now=GetTickCount64();
    for(bool victimHost:{false,true}){
        const auto packet=[&](Step step,Id seq,Id token,Id episode=211){
            g::Message m{};m.hostDecision=true;m.step=step;m.sequence=seq;
            m.id.grab={{18,35,71,2},token,g::Variant::Wall,victimHost};
            if(step==Step::Offer)m.hostHold=g::RescuePress{{episode,18}};
            else m.id.press=1;
            return m;
        };
        g::DialogHistory h;
        for(unsigned i=0;i<4;++i){
            constexpr float times[]{0,3.45f,11.5f,18.4f};
            now+=5000;
            require(h.Observe(8,true,times[i])&&h.Due(times[i],now)==i+1);
            require(h.Consume(i+1)&&!h.Consume(i+1)&&!h.Due(times[i],now));
            const auto event=i==0?s::Grabbed:i==2?s::Desperate:s::Help;
            require(h.Arguments(i+1,14)==std::array<Id,7>{event,14});
        }
        require(!h.Consume(5)&&!h.Observe(8,false,19));
        require(h.Observe(8,true,20)&&h.Due(20,now)==1);
        const std::array table{packet(Step::Started,11,1),packet(Step::Offer,10,1),
            packet(Step::Released,12,1),packet(Step::Offer,13,2)};
        for(bool absent:{false,true}){
            std::array order{0,1,2,3};
            unsigned count=0;
            do{
                if(absent&&order.back()!=1)continue;
                ++count;now+=5000;
                Id stop{};
                for(auto n:order){
                    if(absent&&n==1)continue;
                    s::ObserveRescue(8,table[n],"signed receive",++now);
                    if(n==0||n==2)stop=now;
                    require(s::quiet.Allowed(victimHost,now)==!stop);
                }
                for(Id i=0;i<60;++i)
                    s::ObserveRescue(8,packet(Step::Offer,14+i,2,212),"signed receive",now+i*50);
                require(!s::quiet.Allowed(victimHost,stop+2999)&&s::quiet.Allowed(victimHost,stop+3000));
                require(s::quiet.Allowed(!victimHost,stop));
            }while(std::next_permutation(order.begin(),order.end()));
            require(count==(absent?6u:24u));
        }
        for(bool hostDecision:{false,true})for(auto step:{Step::Started,Step::Phase,Step::Released,Step::Cancel}){
            now+=5000;
            auto m=packet(step,++now,2);m.hostDecision=hostDecision;
            s::ObserveRescue(8,m,"signed send",now);
            s::ObserveRescue(8,m,"signed send",now+2500);
            require(!s::quiet.Allowed(victimHost,now+2999)&&s::quiet.Allowed(victimHost,now+3000));
            now+=4000;
            s::ObserveRescue(8,m,"signed receive",now);
            s::ObserveRescue(8,m,"duplicate sequence",now+2500);
            require(!s::quiet.Allowed(victimHost,now+2999)&&s::quiet.Allowed(victimHost,now+3000));
        }
        // An earlier observation finishing late cannot shorten the newest stop.
        now+=5000;
        s::ObserveRescue(8,packet(Step::Started,15,2),"signed receive",now);
        s::ObserveRescue(8,table[2],"older sequence",now+500);
        s::quiet.Stop(victimHost,now+100);
        require(!s::quiet.Allowed(victimHost,now+3499)&&s::quiet.Allowed(victimHost,now+3500));
        s::quiet.until[victimHost]=0;
    }
    std::puts("PASS r605 four stock stages once per struggle and S9 same player after exit");
    std::puts("PASS r605 B6 all 24 orders and six missing first offers per seat, independent quiet deadlines");
    std::puts("PASS r605 both authorities, starts, phases, releases, cancellations and S8 reversed stops at 2999 and 3000 ms");
    std::puts("PASS r605 repeated sends and duplicate receipts do not extend the last rescue event");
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
    opt::rescueApproachAssist=false;
    {
        melee::Messages a{melee::Stream::PlayerDodges},b{melee::Stream::PlayerDodges};
        auto toHost=[&](g::Bytes v){return a.Receive(v,host,8,1000,verify);};
        b.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,8,1000,sign,toHost,true);
        auto toGuest=[&](g::Bytes v){return b.Receive(v,guest,8,1000,verify);};
        a.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,8,1000,sign,toGuest,true);
        for(auto* seat:{&a,&b})require(seat->SupportsSpeech(8)&&seat->SupportsRescue(8)&&
            !seat->SupportsHostRescue(8)&&!seat->SupportsRescueApproach(8));
    }
    std::puts("PASS r605 B11 both seats negotiate speech with host decision and approach assist off");
    opt::rescueHostDecides=oldHost;opt::rescueApproachAssist=oldAssist;
    std::puts("PASS r605 B3 identical signed guest offer with both, either or neither speech flag, no native fallback or unauthorized action");
}
}
