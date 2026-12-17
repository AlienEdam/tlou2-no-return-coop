// Local room identity survives transport resets. Only the two Hunted values
// survive a lease loss. Other managers continue to consult the live agreement.
struct HuntedEncounter {
    struct Key {Id seed{},node{},sub{},start{};bool operator==(const Key&)const=default;};
    struct Row {
        Key key{};Id began{},lost{},peak{},lastRead{};
        const char* why{"none"};
        unsigned cap{1},count{};float rate{1};
        bool host{},agreed{},observed{},leased{};
        std::array<Id,wave_spawns::Capacity> ids{};
    };
    std::mutex guard;
    std::array<Row,8> rows{};
    unsigned next{};bool live{};
    std::atomic<unsigned> missed{};
    void Update(Key k,bool leave,bool host,Settings settings,Id expiry,Id now,const char* reason){
        std::lock_guard lock(guard);
        if(leave){live=false;return;}
        if(!k.start||!k.node||!k.sub){
            if(!live)return;
            auto& last=rows[(next-1)%8];
            // A disconnect can erase start before the lease update arrives.
            // Never acquire an agreement from an incomplete room.
            if(last.leased&&((k.node&&k.sub&&!k.start)||expiry<=now||!settings.Valid())){
                last.leased=false;last.lost=now;
                last.why=std::string_view(reason)!="eligible"?reason:!k.start?"start lost":"agreement expired";
            }
            if((k.seed&&k.seed!=last.key.seed)||(k.node&&k.node!=last.key.node)||
               (k.sub&&k.sub!=last.key.sub)||(k.start&&k.start!=last.key.start))live=false;
            return;
        }
        if(!live||rows[(next-1)%8].key!=k){
            auto& r=rows[next++%8];r={};r.key=k;r.host=host;r.began=now;live=true;
        }
        auto& r=rows[(next-1)%8];
        if(expiry>now&&settings.Valid()){
            if(!r.agreed){r.cap=settings.cap;r.rate=settings.rate;r.agreed=true;}
            r.leased=true;
        }else if(r.leased){
            r.leased=false;r.lost=now;
            r.why=std::string_view(reason)=="eligible"?"agreement expired":reason;
        }
    }
    Settings Read(Settings current,bool allowed,Id now){
        std::lock_guard lock(guard);
        if(!live||!allowed)return current;
        auto& r=rows[(next-1)%8];r.observed=true;r.lastRead=now;
        if(r.agreed){current.cap=r.cap;current.rate=r.rate;}
        return current;
    }
    void Peak(Id n){
        if(n>INT_MAX)return;
        std::unique_lock lock(guard,std::try_to_lock);
        if(!lock){++missed;return;}
        if(live){auto& r=rows[(next-1)%8];if(r.host)r.peak=(std::max)(n,r.peak);}
    }
    bool HostActive(){
        std::unique_lock lock(guard,std::try_to_lock);
        if(!lock||!live)return false;
        const auto& r=rows[(next-1)%8];
        return r.host&&r.agreed&&r.observed;
    }
    void Spawn(Id id){
        std::unique_lock lock(guard,std::try_to_lock);
        if(!lock){++missed;return;}
        if(!id||!live)return;
        auto& r=rows[(next-1)%8];
        if(!r.host||std::find(r.ids.begin(),r.ids.begin()+r.count,id)!=r.ids.begin()+r.count)return;
        if(r.count<r.ids.size())r.ids[r.count++]=id;else ++missed;
    }
    void Json(std::ostream& out){
        std::array<Row,8> copy;unsigned end;
        {std::lock_guard lock(guard);copy=rows;end=next;}
        out<<",\"huntedEncounters\":{\"missed\":"<<missed.load()<<",\"records\":[";
        bool comma=false;
        for(auto i=end>8?end-8:0;i<end;++i){
            const auto& r=copy[i%8];if(!r.observed)continue;
            if(comma)out<<',';comma=true;
            out<<"{\"start\":"<<r.key.start<<",\"node\":"<<r.key.node<<",\"sub\":"<<r.key.sub<<",\"began\":"<<r.began
               <<",\"host\":"<<r.host<<",\"negotiated\":"<<r.agreed<<",\"capFactor\":"<<r.cap<<",\"rate\":"<<r.rate
               <<",\"lastRead\":"<<r.lastRead<<",\"leaseLoss\":"<<r.lost<<",\"reason\":\""<<r.why<<"\",\"peak\":";
            if(r.host)out<<r.peak;else out<<"null";
            out<<",\"spawnIds\":[";
            for(unsigned j=0;j<r.count;++j){if(j)out<<',';out<<r.ids[j];}
            out<<"]}";
        }
        out<<"]}";
    }
};
inline HuntedEncounter hunted;
