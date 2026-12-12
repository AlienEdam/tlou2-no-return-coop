#pragma once
#include <memory>
#include "failed_board.hpp"
#include "failed_score_retirement.hpp"
#include "interaction_history.hpp"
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
struct BoardState {
    Id token{},post{},page{},focus{};
    int pending{};
    bool readPost{},readTop{},readFocus{},readPending{};
    bool operator==(const BoardState&)const=default;
};
inline interaction_history::History<BoardState,int> failedPages;
struct BlockingPage {
    Id token{},top{},child{};
    bool operator==(const BlockingPage&)const=default;
};
inline interaction_history::History<BlockingPage,int> blockingPages;
struct CleanupSample {
    Id token{};
    int before{},after{};
    bool preserved{};
    bool operator==(const CleanupSample&)const=default;
};
inline interaction_history::History<CleanupSample,int> failedCleanups;
struct WindowState {
    Id token{};
    int scene{},pause{},foreground{};
    bool operator==(const WindowState&)const=default;
};
inline interaction_history::History<WindowState,int> failedWindow;
inline void WriteFailedHistory(std::ostream& out){
    retirement::Write(out);
    out<<",\"hudCleanupHistory\":";
    failedCleanups.Write(out,[](auto& o,const CleanupSample& s,int){
        o<<",\"token\":"<<s.token<<",\"stackBefore\":"<<s.before<<",\"stackAfter\":"<<s.after
         <<",\"preserved\":"<<s.preserved;
    });
    out<<",\"windowHistory\":";
    failedWindow.Write(out,[](auto& o,const WindowState& w,int){
        o<<",\"token\":"<<w.token<<",\"scene\":"<<w.scene<<",\"pause\":"<<w.pause<<",\"foreground\":"<<w.foreground;
    });
    out<<",\"blockedStackChildren\":";
    blockingPages.Write(out,[](auto& o,const BlockingPage& b,int){
        o<<",\"token\":"<<b.token<<",\"top\":"<<b.top<<",\"child\":"<<b.child;
    });
    out<<",\"pageHistory\":";
    failedPages.Write(out,[](auto& o,const BoardState& p,int){
        o<<",\"token\":"<<p.token;
        auto field=[&](const char* name,bool known,auto value){o<<",\""<<name<<"\":";if(known)o<<value;else o<<"null";};
        field("post",p.readPost,p.post);field("page",p.readTop,p.page);
        field("focus",p.readFocus,p.focus);field("pending",p.readPending,p.pending);
    });
}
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
        struct Snapshot {
            decltype(last_) last;
            decltype(board_) board;
            decltype(counts_) counts;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard lock(mutex_);
            snapshot->last=last_;
            snapshot->board=board_;
            snapshot->counts=counts_;
        }
        out<<"{\"lastRefusal\":\""<<snapshot->last<<"\",\"refusals\":{";
        bool comma=false;
        for(const auto& [reason,count]:snapshot->counts){
            if(comma)out<<',';
            out<<'"'<<reason<<"\":"<<count;comma=true;
        }
        out<<"},\"encounter\":"<<snapshot->board.encounter<<",\"tick\":"<<snapshot->board.tick;
        auto field=[&](const char* name,bool known,auto value){
            out<<",\""<<name<<"\":";
            if(known)out<<value;else out<<"null";
        };
        field("postState",snapshot->board.readPost,snapshot->board.post);
        field("topPage",snapshot->board.readTop,snapshot->board.top);
        field("focusOwner",snapshot->board.readFocus,snapshot->board.focusOwner);
        field("pendingPages",snapshot->board.readPending,snapshot->board.pending);
        out<<'}';
    }
};
inline ReaderDiagnostics sampleReader,exitReader,contentReader;
}
