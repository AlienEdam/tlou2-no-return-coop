struct RunnerBinding {
    guest_combat::Actor actor{};
    std::uintptr_t body{};
    bool operator==(const RunnerBinding&)const=default;
};
inline RunnerBinding RunnerOf(const Pair& pair){return {pair.attacker,pair.attackerBody};}
inline void WriteRunner(std::ostream& out,const RunnerBinding& r){
    out<<"{\"entity\":"<<r.actor.id<<",\"slot\":"<<r.actor.handle.slot<<",\"generation\":"<<r.actor.handle.generation
       <<",\"reserved\":"<<r.actor.handle.reserved<<",\"body\":"<<r.body<<'}';
}
inline void WriteStrikeParent(std::ostream& out,const Action& a){
    out<<"{\"instance\":"<<a.instance<<",\"move\":"<<a.name<<",\"generation\":"<<a.generation
       <<",\"lineageValid\":"<<(a.lineage.Valid()?"true":"false")<<",\"lineage\":"<<a.lineage.id
       <<",\"context\":"<<a.lineage.context<<",\"step\":"<<a.lineage.step<<'}';
}
class RunnerBindingJournal {
    struct Row {
        Id scope{},episode{},serial{},tick{};unsigned phase{};const char* event{};bool host{};
        RunnerBinding accepted{},observed{},acceptedDefender{},observedDefender{};Action parent{};
        std::optional<Action> current{};
    };
    std::mutex lock_;
    std::deque<Row> rows_;
public:
    void Note(Id scope,const Move& stage,bool host,Id now,const char* event,const Pair& accepted,const Pair& observed,const Action& parent,
              std::optional<Action> current=std::nullopt){
        std::lock_guard guard(lock_);
        const auto a=RunnerOf(accepted),b=RunnerOf(observed);
        const RunnerBinding oldDefender{accepted.defender,accepted.defenderBody},newDefender{observed.defender,observed.defenderBody};
        for(auto it=rows_.rbegin();it!=rows_.rend();++it){
            if(it->scope!=scope||it->episode!=stage.episode||it->phase!=stage.phase.index||it->serial!=stage.serial||
               it->host!=host||std::string_view(it->event)!=event)continue;
            if(it->accepted==a&&it->observed==b&&it->parent==parent&&it->current==current&&
               it->acceptedDefender==oldDefender&&it->observedDefender==newDefender)return;
            break;
        }
        if(rows_.size()==128)rows_.pop_front();
        rows_.push_back({scope,stage.episode,stage.serial,now,stage.phase.index,event,host,a,b,oldDefender,newDefender,parent,current});
    }
    std::string Json(){
        std::deque<Row> copy;{std::lock_guard guard(lock_);copy=rows_;}
        std::ostringstream out;out<<'[';bool first=true;
        for(const auto& r:copy){
            if(!first)out<<',';first=false;
            out<<"{\"scope\":"<<r.scope<<",\"episode\":"<<r.episode<<",\"serial\":"<<r.serial<<",\"tick\":"<<r.tick
               <<",\"phase\":"<<r.phase<<",\"host\":"<<(r.host?"true":"false")<<",\"event\":\""<<r.event<<"\",\"accepted\":";
            WriteRunner(out,r.accepted);out<<",\"observed\":";WriteRunner(out,r.observed);
            out<<",\"acceptedDefender\":";WriteRunner(out,r.acceptedDefender);
            out<<",\"observedDefender\":";WriteRunner(out,r.observedDefender);
            out<<",\"currentAction\":";if(r.current)WriteStrikeParent(out,*r.current);else out<<"null";
            out<<",\"parent\":";WriteStrikeParent(out,r.parent);out<<'}';
        }
        out<<']';return out.str();
    }
};
inline RunnerBindingJournal runnerBindings;
