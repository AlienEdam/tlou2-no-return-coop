#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace native_join::address_keyboard {
// Pinned native Keyboard state, not Windows virtual-key numbers. The editor
// reads the character/repeat maps at 8/0x28 and modifier masks through 0x167.
inline constexpr std::size_t StateSize=0x168,ManagerOffset=0x10a10;
using State=std::array<std::uint8_t,StateSize>;
using Keys=std::array<std::uint64_t,4>;
inline bool Has(const Keys& keys,unsigned key){return key<256&&(keys[key/64]&(1ULL<<(key%64)))!=0;}
inline void Set(Keys& keys,unsigned key){if(key<256)keys[key/64]|=1ULL<<(key%64);}
inline Keys Read(const State& state,std::size_t offset){Keys keys{};std::memcpy(keys.data(),state.data()+offset,sizeof(keys));return keys;}
inline void Write(State& state,std::size_t offset,const Keys& keys){std::memcpy(state.data()+offset,keys.data(),sizeof(keys));}
inline bool DigitOrDot(unsigned key){return (key>='0'&&key<='9')||key=='.';}
inline Keys FilterKeys(const Keys& source,bool selectAll,bool shift=false) {
    Keys result{};
    for(unsigned key=0;key<256;++key){
        if(!Has(source,key))continue;
        if(key>=0x80&&key<=0x89)Set(result,'0'+key-0x80);
        else if(key==0x8e)Set(result,'.');
        else if(key==':'||(key==';'&&shift))Set(result,':');
        else if(DigitOrDot(key)||(key=='a'&&selectAll)||key>=0x8f)Set(result,key);
    }
    return result;
}
inline void Filter(State& state,bool selectAll,bool shift=false){for(const auto offset:{8u,0x28u})Write(state,offset,FilterKeys(Read(state,offset),selectAll,shift));}
inline bool EditingKey(const Keys& keys,bool selectAll,bool shift=false) {
    const auto filtered=FilterKeys(keys,selectAll,shift);
    for(unsigned key=0;key<256;++key){
        if(!Has(filtered,key))continue;
        if(DigitOrDot(key)||key==':'||(key=='a'&&selectAll)||key==0xaa||key==0xab||
            key==0xaf||key==0xb0||key==0xb1||key==0xb2)return true;
    }
    return false;
}
inline bool Reclaim(bool active,bool focusedInPage,bool isField,bool insideField,bool editKey){
    return active&&focusedInPage&&!isField&&(insideField||editKey);
}
// Only the one verified read inside this editor may see the private snapshot.
// All other callers, including other UI and gameplay, receive the real manager.
inline bool UseSnapshot(bool scoped,std::uintptr_t caller,std::uintptr_t expected,int slot){
    return scoped&&caller==expected&&slot==1;
}
}
