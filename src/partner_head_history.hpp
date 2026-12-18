// Local status only. Both seats use the original movement sequence numbers.
#pragma once
#include "partner_head_native.hpp"
#include <vector>

namespace standalone::partner_head {
class History {
    enum class Result { Sent, NoHead, NoBracket, Refused, Unreadable, Different, Matched };
    struct Row {
        std::uint64_t at{};
        SampleKey key{};
        Pose pose{};
        Result result{};
    };
    struct Lane {
        std::mutex mutex;
        std::uint64_t total{};
        std::atomic<std::uint64_t> busy{};
        std::array<Row,1536> rows{};
        template<class Observe> void Record(SampleKey key,Observe observe){
            if(!key.stream||!partner_input::enabled.load(std::memory_order_relaxed))return;
            const auto now=GetTickCount64();
            std::unique_lock lock(mutex,std::try_to_lock);
            if(!lock){++busy;return;}
            if(total){
                const auto& last=rows[(total-1)%rows.size()];
                if(last.key.stream==key.stream&&last.key.life==key.life&&last.key.look==key.look&&
                   now>=last.at&&now-last.at<100)return;
            }
            Row row{now,key};observe(row);
            rows[total++%rows.size()]=row;
        }
        void Write(std::ostream& out){
            std::vector<Row> copy;
            copy.reserve(rows.size());
            std::uint64_t first{};
            {
                std::lock_guard lock(mutex);
                first=total>rows.size()?total-rows.size():0;
                for(auto i=first;i<total;++i)copy.push_back(rows[i%rows.size()]);
            }
            out<<"{\"overwritten\":"<<first<<",\"busy\":"<<busy.load()<<",\"rows\":[";
            bool comma=false;
            for(const auto& row:copy){
                if(comma)out<<',';
                comma=true;
                const auto& k=row.key;
                out<<'['<<row.at<<','<<k.look<<','<<k.stream<<','<<k.life<<','<<k.lower<<','<<k.upper
                   <<','<<std::bit_cast<unsigned>(k.fraction)<<','<<static_cast<unsigned>(row.result)
                   <<','<<row.pose.skeleton<<','<<row.pose.hierarchy;
                for(const auto& q:row.pose.rotation)for(float x:q)out<<','<<std::bit_cast<unsigned>(x);
                out<<']';
            }
            out<<"]}";
        }
    };
    Lane sent_,display_;
public:
    void Sent(SampleKey key,const Pose& pose){
        sent_.Record(key,[&](Row& r){r.pose=pose;r.result=Valid(pose)?Result::Sent:Result::NoHead;});
    }
    void Missing(SampleKey key){
        display_.Record(key,[](Row& r){r.result=Result::NoBracket;});
    }
    template<class Current> void Display(const Snapshot& v,bool written,Current current){
        display_.Record(v.sample,[&](Row& row){
            row.pose=v.pose;
            if(!written){row.result=Result::Refused;return;}
            row.result=Result::Unreadable;
            if(!current())return;
            const auto view=Inspect(v.actor);
            if(!view.rows||view.look!=v.look||view.generation!=v.generation||
               view.skeleton!=v.pose.skeleton||view.hierarchy!=v.pose.hierarchy)return;
            auto read=v.pose;
            for(unsigned i=0;i<view.joint.size();++i)
                if(!SafeRW(view.rows+48ull*view.joint[i]+16,read.rotation[i].data(),sizeof(Q4),false))return;
            if(view!=Inspect(v.actor)||!current())return;
            row.result=read.rotation==v.pose.rotation?Result::Matched:Result::Different;
        });
    }
    void Write(std::ostream& out){
        out<<"{\"sent\":";sent_.Write(out);out<<",\"display\":";display_.Write(out);out<<'}';
    }
};
inline History history;
}
