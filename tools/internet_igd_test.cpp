#include "../src/lib/join-run/internet_igd.hpp"

int main(int argc,char** argv) {
    if(argc!=3||std::string_view(argv[1])!="internet-igd-loopback")return 2;
    const auto port=std::stoul(argv[2]);if(!port||port>65535)return 2;
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 3;
    struct Cleanup{~Cleanup(){WSACleanup();}} cleanup;
    native_join::internet::Gateway gateway({0x7f000001,0x7f000001},0x7f000001,static_cast<unsigned short>(port));
    native_join::internet::Mapping map(gateway,28771,true);
    return map.Tick(1,true)&&map.Get().field=="203.0.113.101:28773"?0:4;
}
