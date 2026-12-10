#pragma once
#include "failed_board.hpp"
#include <map>
#include <mutex>
#include <ostream>
#include <string_view>

namespace standalone::failed_board {
struct BoardObservation {
    Id encounter{},tick{},post{},top{},focusOwner{};
    int pending{};
    bool readPost{},readTop{},readFocus{},readPending{};
};
class ReaderDiagnostics {
    std::mutex mutex_;
    std::map<std::string_view,unsigned> counts_;
    std::string_view last_{"none"};
    BoardObservation board_{};
public:
    bool Reject(std::string_view reason){
        std::lock_guard lock(mutex_);
        ++counts_[reason];last_=reason;
        return false;
    }
    void Observe(BoardObservation board){
        std::lock_guard lock(mutex_);
        board_=board;
    }
    void Write(std::ostream& out){
        std::lock_guard lock(mutex_);
        out<<"{\"lastRefusal\":\""<<last_<<"\",\"refusals\":{";
        bool comma=false;
        for(const auto& [reason,count]:counts_){
            if(comma)out<<',';
            out<<'"'<<reason<<"\":"<<count;comma=true;
        }
        out<<"},\"encounter\":"<<board_.encounter<<",\"tick\":"<<board_.tick;
        auto field=[&](const char* name,bool known,auto value){
            out<<",\""<<name<<"\":";
            if(known)out<<value;else out<<"null";
        };
        field("postState",board_.readPost,board_.post);
        field("topPage",board_.readTop,board_.top);
        field("focusOwner",board_.readFocus,board_.focusOwner);
        field("pendingPages",board_.readPending,board_.pending);
        out<<'}';
    }
};
inline ReaderDiagnostics sampleReader,exitReader,contentReader;
}
