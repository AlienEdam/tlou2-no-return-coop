#pragma once
#include "../src/start_report.hpp"
#include "../src/pin_audit.hpp"
namespace r269_tests {
inline void Run(){
    using namespace standalone::start_report;
    Check(HostIsGame(L"C:/Games/The Last of Us Part II Remastered/tlou-ii.exe")&&HostIsGame(L"C:/x/TLOU-II.EXE")&&HostIsGame(L"tlou-ii.exe"),
          "the game process runs the plugin");
    for(const auto* helper:{L"C:/Games/T/crs-handler.exe",L"C:/Games/T/crs-uploader.exe",L"C:/Games/T/crs-video.exe",
                            L"C:/Games/T/launcher.exe",L"C:/Games/T/tlou-ii-l.exe",L"C:/Games/T/loader-smoke.exe",L"tlou-ii.exe.bak"})
        Check(!HostIsGame(helper),"helper processes that load winmm.dll stay silent");
    pinRva=0;pinLength=0;refusedLine=0;
    Note(0xef9965,32);
    Check(!Refused(4242)&&refusedLine==4242&&pinRva==0xef9965&&pinLength==32,"refusal records its line and the last failed pin range");
    const std::array<std::uint8_t,6> file{0x48,0x89,0x5c,0x24,0x08,0x57},patched{0x48,0x89,0x5c,0xe9,0x10,0x20},same=file;
    Check(FirstDiff(patched,file)==3&&FirstDiff(same,file)==-1&&FirstDiff(std::span(file).first(4),file)==4,
          "live bytes are compared with the exe file from the first foreign byte");
    std::cout<<"PASS r269 helper processes stay silent and refused bindings name their pin\n";
}
}

namespace pin_entry_tests {
inline void Run(){
    using standalone::pin_audit::Destination;
    const std::array<std::uint8_t,5> back{0xe9,0xf0,0xff,0xff,0xff};
    const std::array<std::uint8_t,6> indirect{0xff,0x25,0,0,0,0};
    Check(Destination(back,100)==89 && !Destination(std::span(back).first(4),100) &&
          !Destination(indirect,100),"bounded decoding rejects truncated entry jumps and sign-extends rel32");
    std::cout<<"PASS r272 entry jump decoding respects signed displacement and instruction boundaries\n";
}
}
