#pragma once
#include "../src/door_sync.hpp"
#include "../src/chain_release.hpp"
#include <cstdio>
#include <stdexcept>

namespace door_sync_tests {
namespace d=standalone::doors;
inline void Require(bool yes,const char* what){if(!yes)throw std::runtime_error(what);}
inline void Chains(){
    namespace c=standalone::chains;
    const d::Id name=standalone::boss_infected::Names[3];
    Require(c::Read(c::Sid("chained"))==d::State::Closed&&c::Read(c::Sid("chained-struggle"))==d::State::Closed&&
            c::Read(c::Sid("yank-back"))==d::State::Closed&&c::Read(c::Unchained)==d::State::Open&&
            c::Read(c::Dead)==d::State::Open&&c::Read(c::Sid("setup"))==d::State::Unavailable&&c::Read(0)==d::State::Unavailable,"chain states");
    const standalone::breakables::Room room{11,22,7,8,16,{101,102,5},native_join::Scene::Encounter};
    const auto sign=[](d::Span data){
        std::array<std::uint8_t,32> tag{};
        for(size_t i=0;i<data.size();++i)tag[i%32]^=data[i];
        return tag;
    };
    const auto verify=[&](d::Span data,d::Span mac){auto tag=sign(data);return std::equal(tag.begin(),tag.end(),mac.begin());};
    for(bool host:{false,true}){
        const d::Seat us{room,host},them{room,!host};
        d::Channel a{c::Magic},b{c::Magic},door;a.Bind(us);b.Bind(them);door.Bind(them);
        std::vector<std::uint8_t> wire;
        auto exchange=[&](d::Channel& from,d::Channel& to,d::Id now){
            from.Send(now,sign,[&](d::Span bytes){
                wire.assign(bytes.begin(),bytes.end());
                Require(c::Marker(bytes)&&!d::Marker(bytes)&&to.Receive(bytes,now,verify),"chain packet");
            });
        };
        c::Seen seen;
        auto publish=[&](d::Channel& from,d::Seat seat,d::Id now){
            seen.Drain(now,[&](d::Id id){
                if(from.Current(now)!=seat)return false;
                from.Publish(seat,{id,0},now);return true;
            });
        };
        seen.Note(name,1000);seen.Note(12345,1000);publish(a,us,1000);
        Require(!a.published&&seen.released==1,"a release waits for the partner, an unknown name is ignored");
        exchange(a,b,1000);
        Require(!door.Receive(wire,1000,verify),"a door channel never takes a chain message");
        exchange(b,a,1000);
        publish(a,us,1010);publish(a,us,1020);
        Require(a.published==1,"one release, one message");
        exchange(a,b,1020);
        d::Id state=c::Sid("chained");unsigned events{};
        auto pump=[&](d::Channel& to,d::Seat seat,d::Id now){
            to.Drain(seat,now,[&](d::Delivery& item){
                return d::Reconcile(item,now,[&](d::Id id){Require(id==name,"wrong infected");return c::Read(state);},
                    [&](d::Opening e){Require(e.door==name,"wrong infected freed");++events;return true;});
            });
        };
        pump(b,them,1021);pump(b,them,1030);
        Require(events==1&&b.Pending(),"one stock event while the script reacts");
        state=c::Unchained;pump(b,them,1040);
        Require(events==1&&b.confirmed==1&&!b.Pending(),"freed on the partner's PC");
        // The partner sees its own infected go free and says so. Nothing happens twice.
        exchange(b,a,1050);seen.Note(name,1050);publish(b,them,1055);exchange(b,a,1055);pump(a,us,1056);
        Require(events==1&&a.alreadyOpen==1,"the answer frees nothing again");
        exchange(a,b,1060);
        state=c::Dead;a.Publish(us,{name,0},1100);exchange(a,b,1100);pump(b,them,1101);
        Require(events==1&&b.alreadyOpen==1,"a dead infected is left alone");
    }
    c::Seen late;late.Note(name,1000);late.Drain(3000,[](d::Id){return false;});
    late.Drain(3001,[](d::Id)->bool{throw std::runtime_error("old release kept");});
    // The network thread read its clock just before the game thread published.
    {
        const d::Seat us{room,true},them{room,false};
        d::Channel a,b;a.Bind(us);b.Bind(them);
        const auto pass=[&](d::Channel& from,d::Channel& to,d::Id now){
            from.Send(now,sign,[&](d::Span bytes){Require(to.Receive(bytes,now,verify),"door packet");});
        };
        pass(a,b,9000);pass(b,a,9000);pass(a,b,9750);pass(b,a,9750);
        a.Publish(us,{name,1},10001);a.Publish(us,{name+1,1},10000);
        Require(a.published==2,"two published");
        unsigned sent{};
        a.Send(10000,sign,[&](d::Span bytes){sent=static_cast<unsigned>(bytes.size());});
        unsigned idle{};
        d::Channel quiet;quiet.Bind(us);quiet.Send(10000,sign,[&](d::Span bytes){idle=static_cast<unsigned>(bytes.size());});
        Require(sent>idle,"a fresh door is sent, not dropped");
    }
    std::puts("PASS r841 chained infected freed on one PC is freed once on the other");
}
inline void Run(){
    const standalone::breakables::Room room{11,22,7,8,16,{101,102,5},native_join::Scene::Encounter};
    for(bool host:{false,true}){
        const d::Seat owner{room,host},peer{room,!host};
        d::Channel a,b;a.Bind(owner);b.Bind(peer);
        const auto sign=[](d::Span data){
            std::array<std::uint8_t,32> tag{};
            for(size_t i=0;i<data.size();++i)tag[i%32]^=data[i];
            return tag;
        };
        const auto verify=[&](d::Span data,d::Span mac){auto tag=sign(data);return std::equal(tag.begin(),tag.end(),mac.begin());};
        const d::Opening opening{0xa772,host?0x9341ull:0ull};
        std::vector<std::uint8_t> wire;
        auto exchange=[&](d::Channel& from,d::Channel& to,d::Id now){
            from.Send(now,sign,[&](d::Span bytes){
                wire.assign(bytes.begin(),bytes.end());
                Require(to.Receive(bytes,now,verify),"door packet rejected");
            });
        };
        Require(!a.Current(999).room,"unnegotiated door capability");
        exchange(a,b,1000);exchange(b,a,1000);
        a.Publish(owner,opening,1001);exchange(a,b,1001);
        const auto original=wire;
        d::Packet decoded;
        auto payload=d::Span(wire).first(wire.size()-32);
        Require(d::Decode(payload,decoded)&&decoded.from==owner&&decoded.serial==1&&decoded.opening==opening,"door TW wire roundtrip");
        Require(!d::Decode(payload.first(payload.size()-1),decoded),"truncated door payload");
        wire.back()^=1;Require(!b.Receive(wire,1002,verify),"bad door MAC");
        Require(!a.Receive(original,1002,verify),"reflected door message");
        Require(b.Receive(original,1002,verify),"in-flight retransmission");
        unsigned calls{};bool open{};
        auto read=[&](d::Id id){Require(id==opening.door,"wrong door queried");return open?d::State::Open:d::State::Closed;};
        auto apply=[&](d::Opening event){Require(event==opening,"wrong opening leaf");++calls;return true;};
        auto pump=[&](d::Id now){
            b.Drain(peer,now,[&](d::Delivery& item){return d::Reconcile(item,now,read,apply);});
        };
        pump(1002);pump(1003);Require(calls==1&&b.Pending(),"deferred stock readback repeated event");
        open=true;pump(1004);Require(!b.Pending()&&b.confirmed==1,"stock open readback");
        Require(b.Receive(original,1005,verify)&&!b.Pending(),"completed retransmission repeated event");
        exchange(b,a,1006);
        a.Publish(owner,{opening.door,99},1007);exchange(a,b,1007);pump(1008);
        Require(calls==1&&b.alreadyOpen==1,"later leaf replaced first applied opening");
        exchange(b,a,1009);
        open=false;a.Publish(owner,opening,1010);exchange(a,b,1010);pump(1011);
        Require(calls==2,"a closed door could not reopen");
        open=true;pump(1012);exchange(b,a,1013);
        open=false;b.Publish(peer,{opening.door,17},1014);
        a.Publish(owner,opening,1014);exchange(a,b,1014);pump(1015);
        Require(calls==2&&b.Pending(),"simultaneous peer open restarted local stock");
        open=true;pump(1016);Require(b.alreadyOpen==2,"simultaneous first state readback");
        b.ObserveLocal(peer,1016,read);
        Require(!b.WatchingLocal(),"confirmed local opener still blocks a later reopen");
        auto other=peer;other.room.place.start++;b.Bind(other);
        Require(!b.Receive(original,1017,verify),"previous room opening");
    }
    unsigned sends{};
    for(d::Id leaf:{d::Id{},d::Id{271}}){
        const auto box=[&](d::Id tag,d::Id state){Require(tag==7&&state==leaf,"boxed door state");return d::Id{99};};
        const auto send=[&](std::array<d::Id,3> args){
            Require(args==std::array<d::Id,3>{31,17,99},"stock event arguments");++sends;return true;
        };
        Require(d::Dispatch({17,leaf},31,box,send),"stock opening dispatch");
        Require(!d::Dispatch({17,leaf},31,[](d::Id,d::Id){return d::Id{};},send),"invalid box sent");
    }
    Require(sends==2,"stock event count");
    d::Delivery missing{1,2000,{3,5}};
    auto unavailable=[](d::Id){return d::State::Unavailable;};
    unsigned missingCalls{};
    auto invalid=[&](d::Opening){++missingCalls;return false;};
    Require(d::Reconcile(missing,2000,unavailable,invalid)==d::Outcome::Pending,"unresolved object");
    Require(d::Reconcile(missing,4000,unavailable,invalid)==d::Outcome::Unconfirmed,"missing door timeout");
    Require(missingCalls==0,"drove missing door");
    Chains();
    std::puts("PASS r473 TW player door encode, decode, stock apply, readback and idempotence");
}
}
