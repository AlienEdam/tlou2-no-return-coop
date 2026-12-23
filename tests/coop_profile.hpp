#pragma once
#include "../src/coop_profile.hpp"
#include "../src/boss_test.hpp"
#include "../src/crash_report.hpp"

namespace coop_profile_tests {
inline void Run(){
    namespace fs=std::filesystem;
    namespace cr=standalone::reports;
    const auto dir=fs::temp_directory_path()/("coop-profile-"+std::to_string(GetCurrentProcessId()));
    auto check=[](bool ok){if(!ok)throw std::runtime_error("Co-op profile selection failed");};
    check(fs::create_directory(dir));
    const auto current=dir/L"NoReturnCoop.ini",old=dir/L"NoReturnStandalone.ini";
    auto read=[&]{return coop_profile::ReadPath(dir);};
    auto boss=[&]{return standalone::boss_test::Option(read().c_str());};
    check(read()==current&&boss()==0&&!fs::exists(current));
    {std::ofstream f(old);f<<"[NoReturnCoop]\nBossTest=6\n[NoReturnStandalone]\nBossTest=4\nJoinFlow=2\nCrashUpload=1\n";}
    const auto original=cr::VersionOf(old);
    check(original.valid&&original.exists&&read()==old&&boss()==4&&native_join::setup::Enabled(read().c_str()));
    check(cr::Enabled(read())&&!cr::Consent(read(),false)&&!fs::exists(current)&&cr::VersionOf(old)==original);
    {std::ofstream f(current);f<<"[NoReturnStandalone]\nBossTest=5\n";}
    check(read()==current&&boss()==0&&!cr::Enabled(read())&&!native_join::setup::Enabled(read().c_str()));
    {std::ofstream f(current);f<<"[NoReturnCoop]\nBossTest=2\n";}
    check(read()==current&&boss()==2&&cr::VersionOf(old)==original);
    fs::remove(old);
    check(boss()==2);
    fs::remove(current);
    check(fs::remove(dir));
    std::cout<<"PASS r789 INI selection, legacy section, read-only consent, current precedence and missing defaults\n";
}
}
