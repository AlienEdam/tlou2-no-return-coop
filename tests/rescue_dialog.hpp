#pragma once
#include "../src/rescue_dialog.hpp"

namespace rescue_dialog_tests {
namespace g=standalone::grapple_rescue;
namespace s=standalone::speech;
inline void Run(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("rescue dialogue invariant");};
    for(bool victimHost:{false,true}){
        g::Grab grab{{18,35,71,2},6,g::Variant::Open,victimHost};
        const std::array<g::Id,3> names{13,14,15};
        const std::array<unsigned,3> gens{16,17,18};
        g::DialogHistory history;
        auto* h=history.Bind(grab,names,gens);
        require(h&&h->Due(0)==1&&h->Consume({grab,0},1)&&!h->Consume({grab,0},1));
        require(h->Arguments(1)==std::array<g::Id,7>{s::Grabbed,14});
        for(unsigned i=0;i<25;++i)require(history.Bind(grab,names,gens)==h&&!h->Due(3.44f));
        require(h->Due(3.45f)==2&&h->Consume({grab,0},2)&&h->Arguments(2)[0]==s::Help);
        require(!h->Due(11.49f)&&h->Due(11.5f)==3&&h->Consume({grab,0},3)&&h->Arguments(3)[0]==s::Desperate);
        require(!h->Due(18.39f)&&h->Due(18.4f)==4&&h->Consume({grab,0},4)&&h->Arguments(4)==h->Arguments(2));
        require(!h->Consume({grab,0},5)&&!h->Consume({grab,1},2)&&!h->Due(40));
        require(!history.Bind(grab,names,{16,77,18})&&!history.Bind(grab,names,{0,17,18}));
        require(h->Consume({grab,2},5)&&!h->Consume({grab,2},5)&&!h->Consume({grab,3},5));
        require(h->Arguments(5)==std::array<g::Id,7>{s::Save,13,14}&&h->winner==2);
        const auto old=grab;++grab.token;
        require(history.Bind(grab,names,gens)&&!history.Bind(old,names,gens));
        nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
        nr_enemy::Signer auth{ej::Digest{}};
        auto sign=[&](g::Bytes b){return auth.Mac(b);};
        auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
        namespace melee=standalone::r97_melee;
        namespace opt=standalone::playback_options;
        const bool oldHost=opt::rescueHostDecides.exchange(false),oldAssist=opt::rescueApproachAssist.exchange(true);
        melee::Messages a{melee::Stream::PlayerDodges},b{melee::Stream::PlayerDodges};
        auto discard=[](g::Bytes){return true;};
        auto advertise=[&](g::Bytes bytes){return b.Receive(bytes,guest,8,1000,verify);};
        b.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,8,1000,sign,discard,true);
        require(!b.SupportsSpeech(8));
        a.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,8,1000,sign,advertise,true);
        require(b.SupportsSpeech(8)&&b.SupportsHostRescue(8)&&!b.SupportsSpeech(9));
        opt::rescueHostDecides=oldHost;opt::rescueApproachAssist=oldAssist;
        // Guest action generations change independently of the signed hold.
        // Exercise the physical history and its receiving copy on both sides
        // of first help, then start another hold with the very same actors.
        for(bool afterHelp:{false,true}){
            g::DialogHistory physical,copy;
            g::Grab action=grab;action.variant=g::Variant::Wall;
            action.token=g::HoldGenerations(7,9);
            for(auto* side:{&physical,&copy}){
                const auto first=action;
                auto* life=side->Bind(first,names,gens,41);
                const auto stable=life->identity;
                require(life->Due(0)==1&&life->Consume({stable,0},1));
                if(afterHelp)require(life->Due(3.45f)==2&&life->Consume({stable,0},2));
                auto replacement=first;replacement.token=g::HoldGenerations(8,9);
                require(side->Bind(replacement,names,gens,41)==life&&life->began==0);
                require(!life->Consume({stable,0},1)&&!life->Due(3.4f));
                require(life->Due(3.45f)==(afterHelp?0u:2u));
                if(!afterHelp)require(life->Consume({stable,0},2));
                require(!life->Due(7)&&life->Due(11.5f)==3);
                require(!life->Consume({first,1},5));
                require(side->Bind(replacement,names,gens,42)->Due(13)==1&&life->began==13);
            }
        }
        g::DialogHistory delayed;
        auto* d=delayed.Bind(grab,names,gens);
        require(d->Retry(1,100)&&d->Retry(1,101)&&d->Consume({grab,0},1)&&!d->Eligible({grab,0},1));
        require(d->Retry(2,200)&&d->Retry(2,699)&&!d->Retry(2,701)&&!d->Consume({grab,0},2));
        require(d->Consume({grab,0},4)&&d->Consume({grab,0},3)&&!d->Consume({grab,0},4));
        struct Health {
            bool armed=true,detached{},terminal{},localDown{},remoteDown{},restorePending{};
            g::Id binding=9,localEpisode{},remoteEpisode{},standingEcho=100;
            struct {unsigned cause{};} deathVerdict{};
        };
        for(int injury=0;injury<5;++injury){
            Health v;g::SaveProof proof;proof.Observe(v);
            if(injury==1)(victimHost?v.localDown:v.remoteDown)=true;
            if(injury==2)v.terminal=true;
            if(injury==3)v.deathVerdict.cause=1;
            if(injury==4)++(victimHost?v.localEpisode:v.remoteEpisode);
            proof.Observe(v);
            v=Health{};
            if(!victimHost&&!injury)require(proof.Check(v,false,100)==g::LineResult::Retry);
            v.standingEcho=101;
            require(proof.Check(v,victimHost,100)==(injury?g::LineResult::Retired:g::LineResult::Consumed));
        }
        for(unsigned stage:{1u,2u,3u,4u,5u}){
            const auto slot=g::VoiceSlot(grab,stage);
            const bool fromHost=stage==5||victimHost;
            const auto& from=fromHost?host:guest;const auto& to=fromHost?guest:host;
            g::Channel tx,rx;
            std::vector<std::uint8_t> packet;
            auto send=[&](g::Bytes b){packet.assign(b.begin(),b.end());};
            auto receive=[&](bool peer){return rx.Receive(packet,to,8,1070,verify,true,true,nullptr,false,true,true,peer);};
            const g::Attempt id{grab,stage==5?2ull:0ull};
            tx.Speak(8,1000,id,stage);
            tx.SendFrames(from,8,1000,sign,send);require(packet.empty());
            tx.SendFrames(from,8,1000,sign,send,true);require(!packet.empty()&&!receive(false));
            packet.back()^=1;require(!receive(true));packet.back()^=1;
            require(receive(true)&&rx.Heard(8)[slot].stage==stage&&rx.Heard(8)[slot].message.id==id);
            tx.SendFrames(from,8,1060,sign,send,true);
            require(receive(true)&&rx.Heard(8)[slot].message.age==0&&!rx.Reply(8).sequence&&!rx.Latest(8,0).sequence);
            require(!rx.Heard(8)[slot].message.Fresh(1571,500)&&!rx.Heard(9)[slot].stage);
        }
        {
            g::Channel tx,rx;
            auto prior=grab,next=grab;prior.victimHost=false;next.victimHost=true;
            tx.Speak(8,1000,{prior,2},5);tx.Speak(8,1001,{next,0},1);
            tx.Speak(8,1002,{next,0},2);
            std::vector<std::vector<std::uint8_t>> packets;
            tx.SendFrames(host,8,1003,sign,[&](g::Bytes bytes){packets.emplace_back(bytes.begin(),bytes.end());},true);
            require(packets.size()==3);
            std::reverse(packets.begin(),packets.end());
            for(unsigned now:{1010u,1050u})for(const auto& bytes:packets)
                require(rx.Receive(bytes,guest,8,now,verify,true,true,nullptr,false,true,true,true));
            const auto frames=rx.Heard(8);
            require(frames[4].stage==5&&frames[5].stage==1&&frames[6].stage==2&&frames[4].message.received==1010);
            require(frames[4].message.id==g::Attempt{prior,2}&&!frames[4].message.Fresh(1508,500));
            auto witness=prior;witness.token=g::HoldGenerations(8,9);
            tx.Publish(8,1010,{witness,0},g::Step::Offer,{},false,g::Family::Knife,g::ClipDecision{1},{},{},false,true,41);
            tx.SendFrames(guest,8,1011,sign,[&](g::Bytes bytes){
                require(!rx.Receive(bytes,host,8,1011,verify,true,true,nullptr,false,true,true,false));
                require(rx.Receive(bytes,host,8,1011,verify,true,true,nullptr,false,true,true,true));
            },true);
            require(rx.Latest(8,0).speechHold==41&&rx.Latest(8,0).id.grab==witness);
        }
        g::VoiceStage invalid{{{grab,1},g::Step::Started,{},1},5};
        require(!invalid.ValidFrom(true)&&!invalid.ValidFrom(false));
        invalid.message.step=g::Step::Released;invalid.message.hostDecision=true;
        require(invalid.ValidFrom(true)&&!invalid.ValidFrom(false));
        invalid.message.age=501;require(!invalid.ValidFrom(true));
    }
    std::puts("PASS r605 physical and copy roles, four clock stages, transient rebind, distinct help and one winning save");
    std::puts("PASS r605 default assist negotiation, both signed directions, capability off, tamper, retries, expiry, new scope and no action-lane writes");
    std::puts("PASS r605 continuous rebuild before and after first help on both seats, new grab and separate signed action generations");
    std::puts("PASS r605 down, terminal verdict, changed injury episode and stale standing reply cannot confirm a save");
    std::puts("PASS r605 transient retry, fixed deadline, independent stages and overlapping save and grab in reversed packet order");
}
}
