#pragma once
// A real upstream raw-list fallback packet. The list declares a single slot,
// produces an empty pose into it, and publishes it through the terminator.
namespace tw_channel_tests {
namespace m=standalone::tw_state;
inline join_flow::Datagram BindCommands(std::uint32_t ms){
    constexpr std::array<std::uint32_t,6> list{0x20003,1,0x2000d,0,0x20004,0};
    constexpr unsigned bits=17+32*6;
    join_flow::Datagram b(11+(bits+7)/8);
    native_join::Put(b.data(),1234,4);native_join::Put(b.data()+4,ms,4);
    b[8]=1;native_join::Put(b.data()+9,bits,2);
    unsigned cursor{};
    const auto put=[&](std::uint32_t n,unsigned width){
        for(unsigned bit=0;bit<width;++bit,++cursor)
            b[11+cursor/8]|=static_cast<std::uint8_t>(((n>>bit)&1u)<<(cursor%8));
    };
    put(0,1);put(static_cast<std::uint32_t>(list.size()),16);
    for(const auto word:list)put(word,32);
    return b;
}
inline void Units(){
    join_flow::Bytes32 key{},foreign{};key[2]=5;foreign[2]=9;
    const native_join::Place here{11,7,1};const m::Identity owner{here,14,7};
    m::Frame frame;frame.ownerAlive=true;frame.spineValid=true;frame.spine[3]=1;frame.flags[3]=1;frame.flags[11]=185;
    const m::Header h{m::Kind::State,owner,43,123456789123ULL};
    const auto payload=m::Encode(frame);
    const auto state=m::Wrap(h,false,key,payload);join_flow::Span view;
    m::Header opened;
    Check(m::Open(state,true,key,opened,view)&&opened.owner==owner&&opened.seq==43&&opened.sourceUs==h.sourceUs,
          "movement scope and unsigned owner clock survive LAN framing");
    Check(!m::Open(state,false,key,opened,view)&&!m::Open(state,true,foreign,opened,view),"reject source reflection and foreign session");
    auto changed=state;changed[36]^=1;Check(!m::Open(changed,true,key,opened,view),"reject tampering with signed room");
    const auto list=BindCommands(972);Check(m::CommandsValid(list),"valid upstream bit-packed raw-list frame");
    auto shortList=list;shortList.pop_back();Check(!m::CommandsValid(shortList),"refuse truncated command list");
    m::frames.Bind(1,here,14);
    Check(!m::frames.Receive(h,payload,2,100,100.)&&m::frames.Receive(h,payload,1,100,100.),"ticket gates ordinary state");
    Check(!m::frames.Receive(h,payload,1,100,100.),"refuse duplicate state");
    m::frames.Bind(0,{},0);m::frames.Bind(1,here,14);
    Check(!m::frames.Receive(h,payload,1,101,101.),"late same-room state from retired seats cannot rebind");
    m::Header second=h;second.seq++;Check(m::frames.Receive(second,payload,1,101,101.),"live peer continues across receiver seat change");
    second.owner.stream++;second.seq++;
    Check(m::frames.Receive(second,payload,1,102,102.),"peer actor generation change");
    auto stale=h;stale.seq+=8;Check(!m::frames.Receive(stale,payload,1,103,103.),"refuse previous peer generation even with newer frame");
    m::PingClock ping;ping.Reset();
    Check(m::frames.oneWayMs==60.&&ping.Due(100.)&&ping.Pong(100.,140.)&&m::frames.oneWayMs==20.,"first RTT seeds one-way estimate");
    Check(!ping.Pong(100.,150.)&&!ping.Due(2099.)&&ping.Due(2100.)&&ping.Pong(2100.,2180.)&&m::frames.oneWayMs==25.,"two-second ping and reference RTT smoothing");
    m::frames.Disconnect();
}
}
