#pragma once
#include "../src/tw_player_state.hpp"
#include "../src/partner_motion_warning.hpp"
#include <cmath>
#include <stdexcept>

namespace tw_ingress_tests {
namespace wire=standalone::tw_state;
namespace movement=standalone::tw_movement;

inline void DelayedLife(wire::Channel& channel,std::uint64_t ticket,const wire::Identity& owner){
    channel.Disconnect();channel.Bind(ticket,owner.place,owner.look);
    join_flow::Bytes32 key{};key[0]=0x46;
    const auto packet=[&](std::uint32_t seq,std::uint32_t interval,float position){
        wire::Frame frame;frame.ownerAlive=true;frame.lifeStartSeq=interval;frame.locator.position[0]=position;
        return wire::Wrap({wire::Kind::State,owner,seq,0},false,key,wire::Encode(frame));
    };
    std::uint64_t arrival=3500;
    const auto receive=[&](const join_flow::Datagram& bytes){
        wire::Header header;wire::Span payload;arrival+=8;
        return wire::Open(bytes,true,key,header,payload)&&
               channel.Receive(header,payload,ticket,arrival,static_cast<double>(arrival));
    };
    wire::Remote current;
    movement::Display drawn;
    const auto draw=[&]{
        return channel.DrawWith(ticket,owner.place,owner.look,static_cast<double>(arrival)+1.,16.,current,drawn,
                                [](std::uint32_t,wire::Span,double){return true;});
    };
    constexpr std::uint32_t old=0xffffe000u,fresh=0xcu;
    const auto delayedA=packet(old+31,old,80.f),delayedB=packet(old+32,old,81.f);
    Check(receive(packet(old,old,1.f))&&receive(packet(0xfffffff0u,old,1.f))&&draw()&&drawn.locatorValid,
          "a living signed stream reaches the sequence wrap");
    Check(receive(packet(fresh,fresh,20.f))&&receive(packet(fresh+1,fresh,20.f))&&
          !receive(delayedA)&&!receive(delayedB)&&receive(packet(fresh+2,fresh,20.f))&&draw()&&
          current.lifeStartSeq==fresh&&current.seq==fresh+2&&drawn.locatorValid&&drawn.locator.position[0]==20.f,
          "an entire older signed life burst cannot return across wrap after a new life is queued");
    Check(receive(packet(0x1800u,fresh,21.f))&&receive(packet(0x1000u,fresh,22.f))&&
          receive(packet(0x1801u,fresh,23.f))&&draw()&&current.lifeStartSeq==fresh&&current.seq==0x1801u,
          "the stock large-backward restart remains available within the current life");
}

inline void Units(){
    wire::Channel channel;
    const native_join::Place place{0x1234,0x8877,4};
    constexpr std::uint64_t ticket=7,look=0xabaab1234567ULL,clockBase=(1ULL<<48)+57;
    wire::Identity owner{place,look,82};
    channel.Bind(ticket,place,look);
    movement::Options options;
    options.fixedDelayMs=40.;
    options.dequantize=false;
    movement::peer.Configure(options);
    struct Reset {
        wire::Channel& channel;
        ~Reset(){channel.Disconnect();movement::peer.Configure({});}
    } reset{channel};

    const auto state=[&](std::uint32_t seq,double at,std::uint64_t offset,float x,std::uint64_t weapon,
                         bool alive=true,movement::Q4 rotation={0.f,0.f,0.f,1.f}){
        wire::Frame f;f.ownerAlive=alive;f.locator.position={x,1.f,2.f};f.locator.rotation=rotation;
        f.spineValid=true;f.spine[3]=1.f;f.spine[0]=x;
        f.flags[3]=static_cast<std::uint8_t>(seq&1u);f.flags[11]=110;f.weapon=weapon;
        return channel.Receive({wire::Kind::State,owner,seq,clockBase+offset},wire::Encode(f),ticket,
                               static_cast<std::uint64_t>(at),at);
    };
    const auto animation=[&](std::uint32_t seq,double at,std::uint32_t rawMs){
        join_flow::Datagram bits(12);
        native_join::Put(bits.data(),1,4);
        native_join::Put(bits.data()+4,rawMs,4);
        native_join::Put(bits.data()+9,1,2);
        return channel.Receive({wire::Kind::Animation,owner,seq,0},bits,ticket,static_cast<std::uint64_t>(at),at);
    };
    std::vector<std::pair<std::uint32_t,double>> calls;
    bool ringEmpty=true;
    std::uint32_t lastAnimationStamp{};
    const auto decode=[&](std::uint32_t seq,wire::Span bits,double arrival){
        calls.emplace_back(seq,arrival);
        bool clear=false;
        const auto stamp=movement::peer.Animation(seq,static_cast<std::uint32_t>(native_join::Get(bits.data()+4,4)),
                                                  arrival,&clear,&ringEmpty);
        lastAnimationStamp=stamp;
        if(clear)ringEmpty=true;
        if(stamp)ringEmpty=false;
        return stamp!=0;
    };
    wire::Remote current;
    movement::Display drawn;
    const auto draw=[&](double now){
        return channel.DrawWith(ticket,place,look,now,16.,current,drawn,decode);
    };
    Check(animation(10,100.125,49100)&&state(10,100.1875,12,0.f,0x8877),"m7 before first m5");
    Check(state(11,116.5,16012,1.f,0x8888)&&animation(11,116.75,49116),"m5 before second m7");
    Check(!state(11,116.75,16012,5.f,99)&&!animation(11,116.75,188),"independent immediate sequence admission");
    Check(animation(12,133.125,49133)&&state(12,134.875,33012,2.f,0x1234567812345678ULL),"m7 before third m5");
    Check(calls.empty()&&draw(150.5),"game thread consumes queued packets before first presentation");
    Check(calls.size()==3&&calls[0]==std::pair{10u,100.125}&&calls[1]==std::pair{11u,116.75}&&
          calls[2]==std::pair{12u,133.125},"every animation retains its individual arrival and FIFO position");
    Check(drawn.locatorValid&&drawn.buffered&&drawn.vectorsInterpolated&&drawn.sourceSeq==10&&drawn.upperSeq==11&&
          std::fabs(drawn.fraction-.6484375f)<1.e-6f,"first animation rebase preserves following position samples");
    Check(current.seq==12&&current.weapon==0x1234567812345678ULL&&current.flags[11]==110&&
          current.sourceUs==clockBase+12+static_cast<std::uint64_t>(16000.*drawn.fraction),
          "latest gameplay flags and weapon coexist with exact interpolated 64-bit owner clock");

    namespace warning=standalone::motion_warning;
    const auto placedJson=[&](bool placed){
        warning::Frame row{};
        warning::Placement(row,placed,drawn,current,200);
        warning::FinishPlacement(row,placed?"placed":"held");
        std::ostringstream out;warning::Encode(out,row,"final");return out.str();
    };
    const auto ages=placedJson(true);
    Check(ages.find("\"appliedAge\":100,")!=ages.npos&&ages.find("\"upperAge\":84,")!=ages.npos,
          "buffered arrival ages");
    current.lowerReceived=0;
    Check(placedJson(true).find("\"appliedAge\":null")!=ages.npos&&
          placedJson(false).find("\"upperAge\":null")!=ages.npos,"missing stamp or refused placement");
    Check(channel.DrawPrepared(ticket,place,look,151.,16.,current,drawn,true)&&drawn.sourceSeq==12&&drawn.upperSeq==12&&
          placedJson(true).find("\"appliedAge\":66,")!=ages.npos&&placedJson(true).find("\"upperAge\":66,")!=ages.npos,
          "latest owner age override");
    std::puts("PASS r549 channel placement ages, owner override, unavailable and refused");
    // Same modulo-64 index, but only two received states. Both source times still belong to the live window.
    ++owner.stream;
    ringEmpty=true;
    Check(animation(72,300.,50100)&&state(72,300.,60000,1.f,77),"new stream first state");
    Check(animation(136,1324.,51124)&&state(136,1324.,1084000,1.5f,88),"missing 63 state packets");
    Check(draw(1335.)&&drawn.buffered&&drawn.sourceSeq==72&&drawn.upperSeq==136&&drawn.fraction>0.f&&drawn.fraction<1.f&&
          current.sourceUs==clockBase+60000+static_cast<std::uint64_t>(1024000.*drawn.fraction),
          "lossy sequence modulo collision preserves both finisher source timestamps");

    Check(animation(137,1340.,51140)&&state(137,1340.,1100000,9.f,99),"queued material in old binding");
    const auto delivered=calls.size();
    channel.Bind(0,{},0);channel.Bind(ticket,place,look);
    Check(!state(137,1342.,7,0.f,99),"same-stream late state rejected at local seat fence");
    ++owner.stream;
    Check(state(1,1350.,8,3.f,10)&&draw(1350.)&&current.seq==1&&current.weapon==10&&
          !drawn.locatorValid&&calls.size()==delivered,"rebind discards every queued packet from retired actor");

    ++owner.stream;
    ringEmpty=true;
    const auto before=calls.size();
    Check(animation(1,1400.,8000)&&state(1,1401.,0,2.f,10)&&state(2,1410.,10000,3.f,11)&&
          animation(2,1411.,8016),"prepare packet burst received between game frames");
    unsigned ticks=0;
    const auto dispatch=[&](double){return 2500.+.25*static_cast<double>(ticks++);};
    Check(channel.PumpWith(ticket,place,look,decode,dispatch,&current)&&current.seq==2&&ticks==4&&
          calls.size()==before+2&&calls[before].second==2500.&&calls[before+1].second==2500.75,
          "reference game frame samples QPC separately for each dispatch");
    Check(state(3,1413.,16000,4.f,12)&&channel.DrawPrepared(ticket,place,look,2501.,16.,current,drawn)&&
          drawn.locatorValid&&current.seq==2&&current.weapon==11&&ticks==4,
          "packets arriving after the receive pump wait through the current draw");
    Check(channel.PumpWith(ticket,place,look,decode,dispatch,&current)&&ticks==5&&current.seq==3&&current.weapon==12,
          "following frame pumps exactly the deferred packet");

    // Keep both sides of a respawn in the same signed stream and outfit.
    ++owner.stream;ringEmpty=true;
    const movement::Q4 reversed{0.f,1.f,0.f,0.f};
    Check(animation(100,3200.,50000)&&state(100,3201.,100000,5.f,31)&&
          animation(101,3216.,50016)&&state(101,3217.,116000,5.5f,31)&&
          animation(102,3232.,50032)&&state(102,3233.,132000,6.f,31)&&draw(3240.)&&
          drawn.locatorValid&&current.ownerAlive,"a living movement history exists before handback");
    const auto identityArrival=[](double at){return at;};
    Check(state(103,3248.,148000,50.f,40,false)&&animation(103,3249.,50048)&&
          channel.PumpWith(ticket,place,look,decode,identityArrival,&current)&&
          current.seq==103&&!current.ownerAlive&&lastAnimationStamp==1048&&
          !channel.DrawPrepared(ticket,place,look,3250.,16.,current,drawn)&&!drawn.locatorValid,
          "a signed death retires the locator while the existing command clock continues");
    Check(state(104,3264.,164000,10.f,41,true,reversed)&&animation(104,3265.,50064)&&
          draw(3266.)&&current.seq==104&&current.ownerAlive&&!drawn.locatorValid&&lastAnimationStamp==1064,
          "the first living sample cannot extrapolate the dead pose or the previous life");
    Check(state(105,3280.,180000,10.f,41,true,reversed)&&animation(105,3281.,50080)&&
          draw(3282.)&&drawn.locatorValid&&drawn.sourceSeq>=104&&drawn.upperSeq>=104&&
          drawn.locator.position[0]==10.f&&std::abs(drawn.locator.rotation[1])>.99999f&&current.sourceUs>=clockBase+164000,
          "both placement endpoints, facing and owner clock now belong to the respawn");
    Check(state(106,3296.,196000,80.f,50,false)&&animation(106,3297.,50096)&&
          state(107,3312.,212000,20.f,51)&&animation(107,3313.,50112)&&
          draw(3314.)&&current.seq==107&&current.ownerAlive&&!drawn.locatorValid&&lastAnimationStamp==1112,
          "death and respawn drained in one pump still retire every old position and preserve animation time");

    channel.Disconnect();channel.Bind(ticket,place,look);
    for(const bool alive:std::array{true,true,false,true,true}){
        wire::Frame f;
        Check(channel.Begin(f,ticket,place,look),"sender prepares a signed lifecycle state");
        f.ownerAlive=alive;f.locator.position={static_cast<float>(f.seq),1.f,2.f};
        channel.Publish(std::move(f));
    }
    const auto lives=channel.Take();
    Check(lives.size()==5&&lives[0].lifeStartSeq==lives[0].seq&&lives[1].lifeStartSeq==lives[0].seq&&
          lives[2].lifeStartSeq==lives[2].seq&&lives[3].lifeStartSeq==lives[3].seq&&lives[4].lifeStartSeq==lives[3].seq,
          "the sender repeats its current signed life interval on every packet");
    const auto deliver=[&](std::size_t i,double at){
        const auto& f=lives.at(i);const wire::Header h{wire::Kind::State,f.owner,f.seq,0};
        return channel.Receive(h,wire::Encode(f),ticket,static_cast<std::uint64_t>(at),at);
    };
    Check(deliver(0,3400.)&&deliver(1,3416.)&&draw(3420.)&&drawn.locatorValid&&current.ownerAlive&&
          current.lifeStartSeq==lives[0].seq,
          "receiver displays the first signed life");
    // Deliberately lose the sole death message, and therefore every false signed bit.
    Check(deliver(3,3448.)&&draw(3450.)&&current.ownerAlive&&!drawn.locatorValid&&current.lifeStartSeq==lives[3].seq&&
          deliver(4,3464.)&&draw(3466.)&&drawn.locatorValid&&drawn.sourceSeq>=lives[3].seq&&drawn.upperSeq>=lives[3].seq,
          "the first living packet of a different interval fences old poses even when the entire death was lost");

    DelayedLife(channel,ticket,owner);
    const auto rejoin=[&](std::uint64_t oldTicket,std::uint64_t newTicket){
        channel.Bind(newTicket,place,look);
        const wire::Identity newPeer{place,look,1};
        wire::Frame first;first.ownerAlive=true;first.weapon=0x77;
        const wire::Header header{wire::Kind::State,newPeer,1,clockBase};
        const auto bytes=wire::Encode(first);
        Check(!channel.Receive(header,bytes,oldTicket,3000,3000.)&&
              channel.Receive(header,bytes,newTicket,3000,3000.)&&
              channel.PumpWith(newTicket,place,look,decode,dispatch,&current)&&
              current.owner==newPeer&&current.seq==1&&current.weapon==first.weapon,
              "a new ticket admits the new peer's first stream and first frame");
    };
    rejoin(ticket,ticket+1); // direct re-pair with the old actor still bound
    channel.Bind(0,{},0);
    rejoin(ticket+1,ticket+2); // the empty seat did not erase the preceding ticket's identity
}
} // namespace tw_ingress_tests
