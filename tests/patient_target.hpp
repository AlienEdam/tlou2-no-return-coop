#pragma once
#include "../src/coop_revive_target_policy.hpp"
#include <array>
#include <cassert>
#include <cstdio>

namespace r256_patient_target_tests {
inline void Run(){
    using namespace standalone::coop_revive_target;
    struct Handle{std::uintptr_t slot;unsigned generation;};
    struct Actor{std::uint64_t id;};
    struct Attack{std::uint64_t move,attacker,defender;bool valid;};
    const std::array<Actor,2> actors{{{17},{23}}};
    const Handle patient{17,5},standing{23,8},scripted{91,1},recycled{23,9},empty{};
    struct Room{unsigned run{7},encounter{9};};
    struct Key:Room{explicit operator bool()const{return run&&encounter;}};
    struct Enemy{Key key{};bool alive{true},killed{},friendly{},paired{},peerAlive{};};
    struct ThreatTable{
        struct Entry{unsigned level;};
        mutable std::array<unsigned,2> levels{3,2};
        Entry Read(unsigned seat)const{return {levels[seat]};}
        void Apply(unsigned seat,Entry prior,unsigned level,bool raise)const{
            assert(prior.level==levels[seat]&&level==0&&!raise);
            levels[seat]=level;
        }
    };
    const Room room{};
    Enemy enemy{};
    for(bool host:{true,false})for(unsigned patientPlayer:{0u,1u}){
        const unsigned seat=host?patientPlayer:1-patientPlayer;
        for(bool paired:{false,true})for(bool peerAlive:{false,true}){
            enemy.paired=paired;enemy.peerAlive=peerAlive;
            assert(LocalThreat(enemy,room));
            ThreatTable table{};
            ClearDownedAwareness(table,1u<<seat,[]{return false;});
            assert(table.levels[0]==3&&table.levels[1]==2);
            const auto survivor=table.levels[1-seat];
            ClearDownedAwareness(table,1u<<seat,[]{return true;});
            assert(table.levels[seat]==0&&table.levels[1-seat]==survivor);
            assert(DirectedLiveAttack(Attack{32,301,actors[seat].id,true},32,301,actors,1u<<seat));
            assert(!DirectedLiveAttack(Attack{32,301,actors[1-seat].id,true},32,301,actors,1u<<seat));
        }
    }
    enemy.friendly=true;assert(!LocalThreat(enemy,room));enemy.friendly=false;
    enemy.killed=true;assert(!LocalThreat(enemy,room));enemy.killed=false;
    enemy.alive=false;assert(!LocalThreat(enemy,room));enemy.alive=true;
    ++enemy.key.encounter;assert(!LocalThreat(enemy,room));
    std::puts("PASS r480 local hostile threat eligibility on both seats across peer bind and death");
    struct OwnerSight{std::array<unsigned,2> player;unsigned target;};
    for(bool host:{false,true})for(unsigned patientPlayer:{0u,1u}){
        const unsigned patientSeat=host?patientPlayer:1-patientPlayer;
        const unsigned survivorSeat=1-patientSeat;
        const unsigned survivorPlayer=1-patientPlayer;
        OwnerSight owner{{0,0},255};
        const auto choose=[&](unsigned down,bool current){
            return StandingSeat(down,true,[&](unsigned seat){
                return current&&(host?KnownOpponent(owner.player[seat]):SignedStanding(owner,seat));
            });
        };
        for(unsigned level:{0u,1u,2u,3u,4u,255u}){
            owner.player[survivorPlayer]=level;
            assert(choose(1u<<patientSeat,true)==((level>=2&&level<=4)?survivorSeat:2u));
            assert(choose(1u<<patientSeat,false)==2&&choose(0,true)==2&&choose(3,true)==2);
        }
        owner.player[survivorPlayer]=0;owner.target=survivorPlayer;
        if(!host)assert(choose(1u<<patientSeat,true)==survivorSeat);
        owner.target=patientPlayer;
        assert(choose(1u<<patientSeat,true)==2);
    }
    std::puts("PASS r480 recognized standing opponent with no selected target, both patients and observers, search and revive");
    for(unsigned seat=0;seat<2;++seat){
        const unsigned down=1u<<seat,other=1-seat;
        unsigned queries{};
        const auto visible=[&](unsigned s){++queries;return s==other;};
        assert(StandingSeat(down,true,visible)==other&&queries==1);
        assert(StandingSeat(down,false,visible)==2&&StandingSeat(3,true,visible)==2&&queries==1);
        assert(StandingSeat(down,true,[](unsigned){return false;})==2);
        assert(DirectedLiveAttack(Attack{32,301,actors[seat].id,true},32,301,actors,down));
        assert(!DirectedLiveAttack(Attack{32,301,actors[other].id,true},32,301,actors,down));
        assert(!DirectedLiveAttack(Attack{32,actors[seat].id,301,true},32,301,actors,down));
        assert(!DirectedLiveAttack(Attack{31,301,actors[seat].id,true},32,301,actors,down));
    }
    assert(MayChangeForced(patient,empty,true)&&MayChangeForced(empty,empty,false));
    assert(MayChangeForced(standing,standing,false)&&!MayChangeForced(recycled,standing,false));
    assert(!MayChangeForced(scripted,standing,false)&&!MayChangeForced(scripted,empty,false));
    RetiredAttack one{},two{};
    assert(!one.Reject(3,301,401,8,false)&&one.Reject(3,301,401,8,true));
    assert(one.Reject(3,301,401,8,false)&&one.Reject(3,301,401,7,false));
    assert(!two.Reject(3,302,402,8,false)&&!one.Reject(3,301,401,9,false));
    assert(!one.Reject(5,301,401,8,false)&&!one.Reject(5,303,401,7,false));
    Handle pose=patient;
    auto use=[] {return PatientTargetUse(100,100+RawTargetReturn,[](std::uintptr_t& caller){caller=100+StrafePoseReturn;return true;});};
    assert(FilterHeld(&pose,&pose,[](auto){return true;},[]{return true;},use)==HeldResult::KeptForStrafe&&SameTarget(pose,patient));
    std::puts("PASS r256 infected abandon exact patient attacks, retain safe pose reads and retire stale replay on both seats");
}
}
