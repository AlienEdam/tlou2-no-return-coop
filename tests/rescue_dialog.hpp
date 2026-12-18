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
        for(unsigned stage:{1u,2u,3u,4u,5u}){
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
            require(receive(true)&&rx.Heard(8).stage==stage&&rx.Heard(8).message.id==id);
            tx.SendFrames(from,8,1060,sign,send,true);
            require(receive(true)&&rx.Heard(8).message.age==0&&!rx.Reply(8).sequence&&!rx.Latest(8,0).sequence);
            require(!rx.Heard(8).message.Fresh(1571,500)&&!rx.Heard(9).stage);
        }
        g::VoiceStage invalid{{{grab,1},g::Step::Started,{},1},5};
        require(!invalid.ValidFrom(true)&&!invalid.ValidFrom(false));
        invalid.message.step=g::Step::Released;invalid.message.hostDecision=true;
        require(invalid.ValidFrom(true)&&!invalid.ValidFrom(false));
        invalid.message.age=501;require(!invalid.ValidFrom(true));
    }
    std::puts("PASS r605 physical and copy roles, four clock stages, transient rebind, distinct help and one winning save");
    std::puts("PASS r605 default assist negotiation, both signed directions, capability off, tamper, retries, expiry, new scope and no action-lane writes");
    s::Key key{};key.scope=321;key.grab=777;key.stage=2;
    s::StockRequest(key);require(s::StockConsumed(key));
    key.stage=4;require(!s::StockConsumed(key));
    std::puts("PASS r605 stock request consumes its own stage without consuming late help");
}
}
