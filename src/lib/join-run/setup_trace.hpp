#pragma once
#include "setup_session.hpp"
#include <ostream>

namespace native_join::setup {
// Under Shared::mutex. Keep the last attempts through cancellation and retries.
// No addresses, message bodies, codes, nonces or keys enter the status file.
struct AttemptTrace {
    Tick ticket{},began{},verified{},firstMenu{},lastMenu{},ready{},pageRequest{},pageSeen{};
    DWORD networkThread{},menuThread{};
    unsigned observedPort{},controlPort{},publicPort{},localPort{},sends{},sendFailures{},receives{},menuFrames{};
    // These are wire markers before authentication. Raw gameplay-socket
    // reads also include server discovery, even with no guest traffic.
    unsigned stunReads{},punchReads{},envelopeReads{};
    join_observation::SetupTraffic traffic;
    void DirectRead(bool envelope,bool stun){
        if(envelope)++envelopeReads;
        else if(stun)++stunReads;
        else ++punchReads;
    }
    std::uint64_t initialPops{},pops{};
    bool guest{},typed{},triedPublic{},triedLocal{},triedPunch{},wonPunch{};
    const char *lastSend="none",*lastReceive="none",*menu="unpolled",*dialog="unobserved",*response="none";
    const char* firstCloseFailure{};
    void CloseBlocked(const char* reason){
        if(!firstCloseFailure)firstCloseFailure=reason;
    }
    Stage stage{};
    Failure failure{};

    static const char* Packet(Span wire){
        if(wire.size()<6)return "short";
        if(!std::memcmp(wire.data(),"NJA2",4))return "probe";
        if(!std::memcmp(wire.data(),"NRJP",4)){
            constexpr const char* names[]{"unknown","hello","challenge","proof","accept","reject"};
            if(wire[5]<std::size(names))return names[wire[5]];
        }
        if(!std::memcmp(wire.data(),"NRJS",4)){
            constexpr const char* names[]{"unknown","here","ready","start","ack","cancel","unsupported","offer","confirmed","parallel_load","arrival_return","go","lobby"};
            if(wire[5]<std::size(names))return names[wire[5]];
        }
        return "unknown";
    }
    void Sent(Span wire,bool ok){
        // Poll may also send a retiring attempt's cancellation.
        if(wire.size()>=6&&!std::memcmp(wire.data(),"NRJS",4)&&
           (wire[5]==unsigned(Kind::Cancel)||wire[5]==unsigned(Kind::Unsupported)))return;
        lastSend=Packet(wire);++sends;if(!ok)++sendFailures;
    }
    void Ports(const Invite& invite){
        publicPort=invite.outside.port?invite.outside.port+2:0;
        localPort=invite.inside.port?invite.inside.port+2:0;
        observedPort=invite.observed.port;
        typed=invite.typed;
    }
    void Poll(const Session& session,Stage state,Tick now){
        if(!networkThread)networkThread=GetCurrentThreadId();
        stage=state;
        if(guest&&!triedPublic&&!triedLocal&&session.targets.target.port)
            (session.targets.Outside()?triedPublic:triedLocal)=true;
        triedPunch|=session.directStarted;
        wonPunch=session.link.verified&&session.link.punched;
        if(!verified&&session.link.verified)verified=now;
        if(!ready&&(guest?session.link.ready:session.link.other.kind==Kind::Ready))ready=now;
    }
    void Write(std::ostream& out)const{
        out<<"{\"attempt\":"<<ticket<<",\"role\":\""<<(guest?"guest":"host")
           <<"\",\"stage\":\""<<StageName(stage)<<"\",\"failure\":"<<unsigned(failure)
           <<",\"controlPort\":"<<controlPort<<",\"publicControl\":"<<publicPort<<",\"localControl\":"<<localPort
           <<",\"observedGame\":"<<observedPort<<",\"triedPunch\":"<<triedPunch<<",\"wonPunch\":"<<wonPunch
           <<",\"typed\":"<<typed<<",\"triedPublic\":"<<triedPublic<<",\"triedLocal\":"<<triedLocal
           <<",\"stunReads\":"<<stunReads<<",\"punchReads\":"<<punchReads<<",\"envelopeReads\":"<<envelopeReads
           <<",\"stunResponses\":"<<traffic.stunResponses<<",\"punchAuthenticated\":"<<traffic.punchAuthenticated
           <<",\"punchReplies\":"<<traffic.punchReplies<<",\"punchReplyFailures\":"<<traffic.punchReplyFailures
           <<",\"punchVerified\":"<<traffic.punchVerified<<",\"envelopeAuthenticated\":"<<traffic.envelopeAuthenticated
           <<",\"handshakeAuthenticated\":"<<traffic.handshakeAuthenticated<<",\"setupAuthenticated\":"<<traffic.setupAuthenticated
           <<",\"setupReplies\":"<<traffic.setupReplies<<",\"setupReplyFailures\":"<<traffic.setupReplyFailures
           <<",\"setupVerified\":"<<traffic.setupVerified
           <<",\"networkThread\":"<<networkThread<<",\"sent\":"<<sends<<",\"sendFailed\":"<<sendFailures
           <<",\"lastSent\":\""<<lastSend<<"\",\"received\":"<<receives<<",\"lastReceived\":\""<<lastReceive
           <<"\",\"beganMs\":"<<began<<",\"verifiedMs\":"<<verified<<",\"readyMs\":"<<ready
           <<",\"menuThread\":"<<menuThread<<",\"menuFrames\":"<<menuFrames
           <<",\"firstMenuMs\":"<<firstMenu<<",\"lastMenuMs\":"<<lastMenu
           <<",\"dialog\":\""<<dialog<<"\",\"response\":\""<<response<<"\",\"popCalls\":"<<pops<<",\"menu\":\""<<menu
           <<"\",\"firstCloseFailure\":\""<<(firstCloseFailure?firstCloseFailure:"none")
           <<"\",\"newRunRequestedMs\":"<<pageRequest<<",\"childObservedMs\":"<<pageSeen<<"}";
    }
};
struct SetupHistory {
    std::array<AttemptTrace,8> rows{};
    Tick count{};
    AttemptTrace& Current(){return rows[(count-1)%rows.size()];}
    void Begin(const Session& s,Stage stage,std::uint64_t pops){
        ++count;
        auto& r=Current();r={};r.ticket=s.ticket;r.began=GetTickCount64();r.guest=s.guest;
        r.stage=stage;r.initialPops=pops;r.controlPort=s.base+2;
        if(s.guest)r.Ports(s.targets.invite);
        join_observation::Context(s.ticket,s.tag);
        join_observation::Note(join_observation::Menu,s.guest?"join":"host",0,r.controlPort);
        if(s.guest)join_observation::Endpoints(s.targets.invite);
        join_observation::Context(0);
    }
    void Write(std::ostream& out)const{
        if(!count)return;
        out<<",\"setupAttempts\":[";
        const auto first=count>rows.size()?count-rows.size():0;
        for(auto i=first;i<count;++i){
            if(i!=first)out<<',';
            rows[i%rows.size()].Write(out);
        }
        out<<']';
    }
};
}
