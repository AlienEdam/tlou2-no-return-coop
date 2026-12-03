#pragma once
#include <mutex>
#include <sstream>
#include "run-join/native-world-import/board_import.hpp"

namespace lobby_report {
using world_import::Settings;

class LastComparison {
    struct Sample {
        std::uint64_t count{},attempt{};
        Settings local{},host{};
        world_import::BoardOutcome result{};
    };
    mutable std::mutex mutex_;
    Sample last_{};

    static void WriteSettings(std::ostream& out,const Settings& s) {
        out<<"{\"mode\":"<<s.mode<<",\"seed\":"<<s.seed<<",\"runTemplate\":\""<<s.runTemplate
           <<"\",\"preset\":"<<s.difficulty<<",\"axes\":[";
        for(std::size_t i=0;i<s.axes.size();++i){if(i)out<<',';out<<s.axes[i];}
        out<<"]}";
    }
public:
    void Note(std::uint64_t attempt,const Settings& local,const Settings& host,const world_import::BoardOutcome& result) {
        std::lock_guard lock(mutex_);
        last_={last_.count+1,attempt,local,host,result};
    }
    void Write(std::ostream& out) const {
        Sample s;
        {std::lock_guard lock(mutex_);s=last_;}
        out<<"{\"guestComparisons\":"<<s.count;
        if(s.count){
            out<<",\"attempt\":"<<s.attempt<<",\"local\":";WriteSettings(out,s.local);
            out<<",\"hostBoard\":";WriteSettings(out,s.host);
            out<<",\"mismatches\":[";
            bool first=true;
            const auto field=[&](bool equal,const char* name){
                if(equal)return;
                if(!first)out<<',';
                first=false;out<<'\"'<<name<<'\"';
            };
            field(s.local.mode==s.host.mode,"mode");field(s.local.seed==s.host.seed,"seed");
            field(s.local.runTemplate==s.host.runTemplate,"runTemplate");field(s.local.difficulty==s.host.difficulty,"preset");
            constexpr const char* axes[]={"player","enemies","allies","resources","stealth"};
            for(std::size_t i=0;i<s.local.axes.size();++i)field(s.local.axes[i]==s.host.axes[i],axes[i]);
            out<<"],\"boardImport\":"<<static_cast<unsigned>(s.result.state)
               <<",\"boardReason\":"<<static_cast<unsigned>(s.result.reason);
        }
        out<<'}';
    }
};
}
