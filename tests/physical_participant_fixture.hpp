// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>

namespace physical_participant_fixture {
struct Role { const void* actor; };
extern "C" {
    extern void* NrMeleeSamplePresent;
    extern void* NrMeleeSampleAbsent;
    void NrTestSamplePresent();
    void NrTestSampleAbsent();
    const Role* NrTestSampleParticipant(const Role*, unsigned*);
}

inline bool Run(){
    int currentPlayer{}, otherActor{};
    const Role other{&otherActor}, local{&currentPlayer};
    std::array<const Role*,4> roles{nullptr,&other,nullptr,nullptr};
    auto find=[&]()->const Role*{
        for(const Role* role:roles)if(role&&role->actor==&currentPlayer)return role;
        return nullptr;
    };
    const auto previousPresent=NrMeleeSamplePresent, previousAbsent=NrMeleeSampleAbsent;
    NrMeleeSamplePresent=reinterpret_cast<void*>(&NrTestSamplePresent);
    NrMeleeSampleAbsent=reinterpret_cast<void*>(&NrTestSampleAbsent);
    unsigned route{};
    const bool missing=NrTestSampleParticipant(find(),&route)==nullptr&&route==2;
    roles[3]=&local;
    const bool present=NrTestSampleParticipant(find(),&route)==&local&&route==1;
    NrMeleeSamplePresent=previousPresent;
    NrMeleeSampleAbsent=previousAbsent;
    return missing&&present;
}
}
