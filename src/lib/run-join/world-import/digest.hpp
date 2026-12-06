#pragma once
#include <windows.h>
#include <bcrypt.h>
#include "world_target.hpp"

namespace world_import {
// SHA256 of canonical text as lowercase hex, the form run_snapshot.py reports
// as sharedSha256. Empty on failure or oversized input.
inline std::string Sha256Hex(std::string_view bytes) {
    BCRYPT_ALG_HANDLE algorithm{};BCRYPT_HASH_HANDLE hash{};std::array<std::uint8_t,32> digest{};bool ok=false;
    if(bytes.size()<=MaxCanonicalBytes && BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0) {
        if(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)>=0) {
            ok=BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),0)>=0
                && BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)>=0;
            BCryptDestroyHash(hash);
        }
        BCryptCloseAlgorithmProvider(algorithm,0);
    }
    if(!ok)return {};
    static constexpr char digits[]="0123456789abcdef";std::string out;
    for(auto b:digest){out+=digits[b>>4];out+=digits[b&15];}
    return out;
}
}
