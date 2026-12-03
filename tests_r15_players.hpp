#pragma once
#include "src/r97_players.hpp"
#include "src/enemy_transport.hpp"
#include "src/world-sync/native-enemy-candidate-v15/wire.hpp"
#include "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/anim_replay.hpp"

// Historical wire compatibility. The r37 live player path runs in tests_tw_player_animation.hpp.
inline void R15PlayerSessionUnits(){
    namespace adapter=standalone::r97_players;
    namespace engine=nr_replay;
    struct Actors {
        alignas(16) std::array<std::uint8_t,0x400> local{},peer{};
        Actors(unsigned a,unsigned b){
            std::memcpy(local.data()+0x94,&a,sizeof(a));std::memcpy(peer.data()+0x94,&b,sizeof(b));
        }
        void Bind(std::uint64_t ticket,std::uint64_t node,std::uint32_t start){
            adapter::Bind(reinterpret_cast<std::uintptr_t>(local.data()),reinterpret_cast<std::uintptr_t>(peer.data()),ticket,node,0x77,start);
            adapter::Refresh(GetTickCount64());
        }
    };
    Actors hostActors{31,45},guestActors{62,87};
    const bool wasOn=engine::on.exchange(true),wasHuman=engine::humans.exchange(true);
    adapter::Install();
    constexpr std::uint64_t host=11,guest=27,node=0xd0;
    const std::array<std::uint32_t,10> command{
        nr_census::MakeCmd(nr_census::OpHeader,2),1,nr_census::MakeCmd(nr_census::OpClip,6),0x55,
        0x334455,0,0,0x40000000,nr_census::MakeCmd(nr_census::OpTerm,2),0
    };
    encounter_join::Digest key{};key[0]=66;nr_enemy::Signer signer(key);
    const auto sign=[&](adapter::Span bytes){return signer.Mac(bytes);};
    const auto verify=[&](adapter::Span bytes,adapter::Span mac){
        const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());
    };
    auto send=[&]{
        const auto epoch=engine::humanEpochs[engine::OwnerPlayerSlot].load();Check(epoch!=0,"sender owns a real r97 player slot");
        engine::Publish(engine::OwnerPlayerSlot,command.data(),static_cast<std::uint32_t>(command.size()),
                        static_cast<std::uint32_t>(engine::NowUs()),{epoch,{0x55,0x77,2}});
        std::vector<std::uint8_t> bytes;
        adapter::Send(sign,[&](adapter::Span packet){bytes.assign(packet.begin(),packet.end());return true;});
        Check(adapter::Marker(bytes)&&bytes.size()>80,"r97 emitted a signed portable player command list");return bytes;
    };
    auto accept=[&](const std::vector<std::uint8_t>& packet,bool expected){
        const auto before=engine::counters.rxStored.load();
        Check(adapter::Receive(packet,GetTickCount64(),verify),"the historical NPLR adapter dispatches to the original r97 receiver");
        Check(engine::counters.rxStored.load()==before+(expected?1u:0u),"only valid paired player lists reach the actual r97 replay queue");
        if(expected){
            const auto& q=engine::humanRx[engine::RemotePlayerSlot];const auto& entry=q.e[(q.next-1)%q.e.size()];
            Check(q.lastSeq&&entry.sequence==q.lastSeq&&entry.action&&entry.n==command.size()&&
                  std::equal(command.begin(),command.end(),entry.d.begin()),"the receiver stored the owner's complete decoded clip command");
        }
    };
    adapter::Pair(host,guest,true,8);
    hostActors.Bind(3,node,8);const auto fromHost=send();
    Check(!standalone::enemies::Receive(fromHost,sockaddr_in{},encounter_join::Address{},GetTickCount64()),
        "live r37 enemy transport declines the historical NPLR player packet");
    guestActors.Bind(1,node,8);accept(fromHost,true);accept(fromHost,false);
    const auto fromGuest=send();
    hostActors.Bind(3,node,8);accept(fromGuest,true);

    auto wrongSender=fromGuest;wrongSender[5]^=0x40;
    const auto replacement=sign(adapter::Span(wrongSender).first(wrongSender.size()-32));
    std::copy(replacement.begin(),replacement.end(),wrongSender.end()-32);accept(wrongSender,false);

    const auto beforeRebind=engine::humanEpochs[engine::RemotePlayerSlot].load();
    hostActors.Bind(4,node,8);
    Check(engine::humanEpochs[engine::RemotePlayerSlot].load()!=beforeRebind,"a local ticket change retires prior actor proof even between network ticks");
    accept(fromGuest,false);
    hostActors.Bind(4,node+1,8);const auto otherPlace=send();
    guestActors.Bind(1,node,8);accept(otherPlace,false);

    hostActors.Bind(4,node,0);const auto oldHub=send();
    guestActors.Bind(1,node,0);accept(oldHub,true);
    adapter::Pair(host,guest,true,9);guestActors.Bind(1,node,0);accept(oldHub,false);
    bool relabelled=false;
    adapter::Send(sign,[&](adapter::Span){relabelled=true;return true;});
    Check(!relabelled,"a published job from the previous hub cannot acquire this visit's tag");
    hostActors.Bind(4,node,0);const auto currentHub=send();
    guestActors.Bind(1,node,0);accept(currentHub,true);

    hostActors.Bind(4,node,9);const auto oldPair=send();
    adapter::Pair(host+1,guest,true,9);guestActors.Bind(1,node,9);accept(oldPair,false);
    adapter::Pair(host,guest+1,true,9);accept(oldPair,false);
    adapter::Pair(host,host,true,9);accept(oldPair,false);
    adapter::Pair(0,0,false);adapter::Bind(0,0,0,0,0,0);adapter::Refresh(GetTickCount64());
    engine::on=wasOn;engine::humans=wasHuman;
}
