#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace boundary_support {
template<class T> bool Read(std::uintptr_t address,T& output) {
    SIZE_T copied{};
    return address>=0x10000 && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),&output,sizeof(output),&copied)
        && copied==sizeof(output);
}
std::wstring ModulePath(HMODULE module) {
    std::wstring path(32768,L'\0');const auto n=GetModuleFileNameW(module,path.data(),static_cast<DWORD>(path.size()));
    if(!n || n>=path.size()) throw std::runtime_error("module path");path.resize(n);return path;
}
std::string FileHash(const std::wstring& path) {
    BCRYPT_ALG_HANDLE algorithm{};BCRYPT_HASH_HANDLE hash{};
    HANDLE file=INVALID_HANDLE_VALUE;
    auto close=[&]{if(file!=INVALID_HANDLE_VALUE) CloseHandle(file);if(hash) BCryptDestroyHash(hash);if(algorithm) BCryptCloseAlgorithmProvider(algorithm,0);};
    try {
        if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0
            || BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)<0) throw std::runtime_error("hash initialization");
        file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("image open");
        std::vector<std::uint8_t> data(1024*1024);DWORD count{};
        for(;;) {
            if(!ReadFile(file,data.data(),static_cast<DWORD>(data.size()),&count,nullptr)) throw std::runtime_error("image read");
            if(!count) break;
            if(BCryptHashData(hash,data.data(),count,0)<0) throw std::runtime_error("image hash");
        }
        std::array<std::uint8_t,32> digest{};
        if(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)<0) throw std::runtime_error("hash finish");
        std::ostringstream out;out<<std::hex<<std::setfill('0');for(auto b:digest) out<<std::setw(2)<<unsigned(b);
        close();return out.str();
    } catch(...) {close();throw;}
}
bool Image(std::uintptr_t base,DWORD stamp,DWORD size) {
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    return Read(base,dos) && dos.e_magic==IMAGE_DOS_SIGNATURE && dos.e_lfanew>0 && dos.e_lfanew<4096
        && Read(base+dos.e_lfanew,nt) && nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64
        && nt.FileHeader.TimeDateStamp==stamp && nt.OptionalHeader.SizeOfImage==size;
}
std::string Hex(std::uint64_t v) {std::ostringstream out;out<<"0x"<<std::hex<<v;return out.str();}
}
