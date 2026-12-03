#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace standalone::partner_wait {
// R6 hideout play: both PCs were paired in the same Theater with matching
// boards, and neither ever started the partner spawn. R7 records which
// presence condition held it back. It only observes.
enum Term : unsigned {
    NoLocal, NoPlace, NoBody, HereBoardUnknown, PeerBoardUnknown, BoardDiffers, RulesDiffer,
    PeerLookUnknown, PeerStale, PeerBodyNotReady, SceneDiffers, NodeDiffers, SubDiffers,
    StartDiffers, PlaceDiffers, Paused, TermCount
};
inline constexpr std::array<const char*,TermCount> Names{
    "noLocal","noPlace","noBody","hereBoardUnknown","peerBoardUnknown","boardDiffers","rulesDiffer",
    "peerLookUnknown","peerStale","peerBodyNotReady","sceneDiffers","nodeDiffers","subDiffers",
    "startDiffers","placeDiffers","paused"
};
struct Inputs {
    bool local{},place{},body{},hereBoard{},peerBoard{},boardEqual{},rulesEqual{},peerLook{},fresh{},
        peerBody{},sceneEqual{},nodeEqual{},subEqual{},startEqual{},samePlace{},paused{};
};
constexpr std::uint32_t Bit(Term t){return 1u<<t;}
// Every failing term is recorded, not only the first.
constexpr std::uint32_t Missing(const Inputs& in) {
    std::uint32_t m=0;
    if(!in.local)m|=Bit(NoLocal);
    if(!in.place)m|=Bit(NoPlace);
    else if(!in.body)m|=Bit(NoBody);
    if(!in.hereBoard)m|=Bit(HereBoardUnknown);
    if(!in.peerBoard)m|=Bit(PeerBoardUnknown);
    if(in.hereBoard&&in.peerBoard&&!in.boardEqual)m|=Bit(BoardDiffers);
    if(!in.rulesEqual)m|=Bit(RulesDiffer);
    if(!in.peerLook)m|=Bit(PeerLookUnknown);
    if(!in.fresh)m|=Bit(PeerStale);
    if(!in.peerBody)m|=Bit(PeerBodyNotReady);
    if(!in.sceneEqual)m|=Bit(SceneDiffers);
    if(!in.nodeEqual)m|=Bit(NodeDiffers);
    if(!in.subEqual)m|=Bit(SubDiffers);
    if(!in.startEqual)m|=Bit(StartDiffers);
    if(!in.samePlace)m|=Bit(PlaceDiffers);
    if(in.paused)m|=Bit(Paused);
    return m;
}
struct Counters {
    std::atomic<std::uint64_t> waits{},present{};
    std::array<std::atomic<std::uint64_t>,TermCount> terms{};
    std::atomic<std::uint32_t> last{},lastLocalScene{},lastPeerScene{};
    void Record(std::uint32_t missing,unsigned localScene,unsigned peerScene) {
        if(!missing){present.fetch_add(1,std::memory_order_relaxed);return;}
        waits.fetch_add(1,std::memory_order_relaxed);
        for(unsigned i=0;i<TermCount;++i)if(missing&(1u<<i))terms[i].fetch_add(1,std::memory_order_relaxed);
        last=missing;lastLocalScene=localScene;lastPeerScene=peerScene;
    }
    std::string Json() const {
        std::string out="{\"waitFrames\":"+std::to_string(waits.load())+",\"presentFrames\":"+std::to_string(present.load())+",\"lastMissing\":\"";
        const auto m=last.load();bool first=true;
        for(unsigned i=0;i<TermCount;++i)if(m&(1u<<i)){if(!first)out+='|';out+=Names[i];first=false;}
        out+="\",\"lastLocalScene\":"+std::to_string(lastLocalScene.load())+",\"lastPeerScene\":"+std::to_string(lastPeerScene.load());
        for(unsigned i=0;i<TermCount;++i)out+=",\""+std::string(Names[i])+"\":"+std::to_string(terms[i].load());
        return out+"}";
    }
};
inline Counters counters;
}
