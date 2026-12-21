#pragma once
#include "../../freeze_telemetry.hpp"
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace native_join::native {
inline bool ReadBytes(std::uintptr_t at,void* out,std::size_t size) {
#ifdef NR_TEST_NATIVE_READ
    NR_TEST_NATIVE_READ(Bytes,at,size);
#endif
    if(at<0x10000||!out||!size||size>65536)return false;
    __try {std::memcpy(out,reinterpret_cast<const void*>(at),size);return true;}
    __except(NR_FREEZE_FILTER(87, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
}
