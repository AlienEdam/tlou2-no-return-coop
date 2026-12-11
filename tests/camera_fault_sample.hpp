#pragma once
#include "../tools/camera_fault_sample.hpp"
#include <sstream>
#include <iostream>
#include <type_traits>
#include <stdexcept>
namespace camera_fault_tests {
inline void Run() {
    using namespace camera_fault_sample;
    constexpr Word image=0x140000000, action=0x50000, player=0x60000;
    std::array<BYTE,4096> stack{};
    EXCEPTION_RECORD record{};
    record.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;
    record.ExceptionAddress=reinterpret_cast<void*>(image+faultRva);
    record.NumberParameters=2;
    CONTEXT ctx{};
    ctx.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;
    ctx.Rip=image+faultRva; ctx.Rbx=action; ctx.Rdi=player; ctx.Rsi=0x70000;
    std::memcpy(stack.data(),&record,sizeof(record));
    std::memcpy(stack.data()+512,&ctx,sizeof(ctx));
    const auto match=Find(stack,image);
    if (!match || match->action!=action || match->player!=player || match->otherRow!=ctx.Rsi)
        throw std::runtime_error("missing saved melee camera context");
    if (Find(std::span(stack).subspan(512),image) || Find(stack,image+8))
        throw std::runtime_error("context without matching null-read record");
    std::memcpy(stack.data()+2560,&ctx,sizeof(ctx));
    if (Find(stack,image)) throw std::runtime_error("ambiguous saved context");
    std::ostringstream out;
    Write(out,*match,image,[&](Word address,auto& result) {
        // One stale registration, one empty registration and two unreadable slots.
        Word value{};
        if(address==action+0x10e8) value=0x70000;
        else if(address==action+0x10f0) value=0;
        else if(address==0x70000) value=image+0x2d1f8e0;
        else if(address==0x700d0) value=0x80000;
        else if(address==0x700d8) value=9;
        else if(address==0x80008) value=player;
        else if(address==player+0x94) value=10;
        else return false;
        result=static_cast<std::remove_reference_t<decltype(result)>>(value);
        return true;
    });
    const auto json=out.str();
    if(json.find("\"generation\":9,\"slotBody\":393216,\"bodyGeneration\":10")==std::string::npos ||
       json.find("\"address\":0,")==std::string::npos || json.find("\"address\":null,")==std::string::npos)
        throw std::runtime_error("lost missing or stale camera participant evidence");
    std::cout<<"PASS r379 freeze captures the missing melee camera participant on its faulting worker\n";
}
}
