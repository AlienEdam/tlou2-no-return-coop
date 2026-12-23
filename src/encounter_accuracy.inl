// Included in standalone. Only GameFrame enters these routines. Native addresses
// and borrowed storage never leave a read or cross the scoreboard lock.
namespace scoreboard::accuracy {
namespace menu=failed_board::return_ui;
namespace pins=standalone::retail::scoreboard;
using native_join::menu::Sid;
using encounter_start::Box;
constexpr Id Manager=Sid("ss-score-manager-1"),Title=Sid("HUD_SCORE_ACCURACY"),Percent=Sid("percent");
constexpr Id Normal=Sid("NUMBER_DECIMAL_PERCENT"),Small=Sid("NUMBER_DECIMAL_X_PERCENT_SINGLE");

inline Id Symbol(Id script,Id field){
    using Read=bool(__fastcall*)(Id,Id,Id*);
    const auto read=reinterpret_cast<Read>(mem::game+pins::ReadSymbol.rva);
    Id value{};
    if(read(script,field,&value))return value;
    const auto parent=menu::Object(menu::pins::ParentScript,script);
    return parent&&read(parent,field,&value)?value:0;
}

// darray-create(self, -1, true) produces a named dynamic array. Resolve just
// that storage kind. The VM darray-at wrapper would allocate a temporary box
// and require a live VM. These score arrays contain only plain tags 7 and 13.
struct Array {
    Id symbol{},body{},data{};
    unsigned generation{},count{};
    bool operator==(const Array&)const=default;
    bool Open(Id key){
        if(!key)return false;
        struct View {Id table,name,definition,flat,dynamic,custom;} view{};
        using Resolve=View*(__fastcall*)(View*,Id);
        const auto resolve=reinterpret_cast<Resolve>(mem::game+pins::ResolveArray.rva);
        if(resolve(&view,key)!=&view||view.name!=key||view.definition||view.flat||view.custom||!view.dynamic)return false;
        body=view.dynamic;
        std::uint8_t flags{};unsigned capacity{};Id owner{};
        return mem::Read(body+0xc,flags)&&!(flags&1)&&mem::Read(body+0x94,generation)&&generation&&
            mem::Read(body+0xc0,symbol)&&symbol==key&&mem::Read(body+0x100,owner)&&!owner&&
            mem::Read(body+0x110,data)&&data&&mem::Read(body+0x118,count)&&count&&count<=6&&
            mem::Read(body+0x11c,capacity)&&count<=capacity;
    }
    Id At(unsigned index,unsigned tag)const{
        Box box{};
        return index<count&&mem::Read(data+index*sizeof(Box),box)&&box.tag==tag?box.payload:0;
    }
};
struct Snapshot {
    Id script{},state{},overview{},row{};
    Array scores{},overviews{},main{};
    int count{-1};
    bool operator==(const Snapshot&)const=default;
    const char* Read(unsigned board){
        script=menu::Script(Manager);
        if(!script)return "score manager missing";
        state=menu::State(script);
        if(state!=Sid("wait-for-post-flow-encounter-complete")&&state!=Sid("wait-for-post-flow-run-complete"))
            return "score manager not finished";
        if(!scores.Open(Symbol(script,Sid("score-data")))||!overviews.Open(Symbol(script,Sid("overview-data")))||
           scores.count!=overviews.count||scores.body==overviews.body)return "score arrays unavailable";
        // The overview's +0x1c is the ddict board index used by the tab.
        // Its +0x18 is rank. Never use the Run overview as a performance row.
        const unsigned latest=scores.count-1;
        overview=overviews.At(latest,13);
        int index{};
        if(!overview||!mem::Read(overview+0x1c,index)||index<0||unsigned(index)!=board)return "different encounter";
        if(!main.Open(scores.At(latest,7))||main.body==overviews.body||main.body==scores.body)
            return "main score array unavailable";
        for(unsigned i=0;i<main.count;++i){
            const auto entry=main.At(i,13);
            Id title{},type{};
            if(!entry||entry==overview||!mem::Read(entry,title)||!title)return "invalid score row";
            if(title!=Title)continue;
            if(row)return "duplicate accuracy";
            if(!mem::Read(entry+0x20,type)||type!=Percent)return "invalid accuracy type";
            if(!mem::Read(entry+0x18,count)||count<0||count>10000)return "invalid accuracy count";
            row=entry;
        }
        return row?nullptr:"accuracy missing";
    }
};
inline const char* Read(unsigned board,unsigned& count){
    if(!accuracySupported)return "accuracy pins unavailable";
    __try{
        Snapshot first{},again{};
        if(const auto reason=first.Read(board))return reason;
        if(again.Read(board)||first!=again)return "score changed during read";
        count=unsigned(first.count);
        return nullptr;
    }__except(EXCEPTION_EXECUTE_HANDLER){return "score reader fault";}
}
inline void Observe(const Display& d,Id now){
    if(!d.room||!d.ending||!d.token||d.retired||!d.read.Due(now))return;
    auto token=[&]{return encounter_outcome::journal.ScoreToken(d.room.start);};
    unsigned value=UnknownAccuracy;
    const auto reason=token()==d.token?Read(d.boardIndex,value):"result changed";
    ledger.RecordAccuracy(d,now,token(),value,reason);
}

// get-formatted-score-decimal rounds abs(count / 100.f) * 100.f back
// to the same integer throughout 0..10000. Use its exact two cipher forms
// and the buffer writer below cipher-box-formatted-number-string.
inline AccuracyCell Format(unsigned count){
    AccuracyCell cell{count};
    if(count>10000||!percentSupported||!native_join::ui::originalLocalize)return cell;
    __try{
        const bool small=count<100;
        const Id key=small?Small:Normal;
        auto table=reinterpret_cast<void*>(mem::game+pins::NameTable);
        bool found{};
        const auto source=native_join::ui::originalLocalize(table,key,&found);
        if(!found||!source||!*source)return cell;
        using FormatNumber=void(__fastcall*)(void*,char*,int,Id,unsigned,unsigned,unsigned,unsigned,void*,bool);
        const auto format=reinterpret_cast<FormatNumber>(mem::game+pins::FormatNumber.rva);
        std::array<char,64> text{};
        const unsigned a=count/100,b=count/10%10,c=count%10;
        format(table,text.data(),int(text.size()),key,small?b:a,small?c:b,small?0:c,0,nullptr,true);
        const auto n=strnlen_s(text.data(),text.size());
        if(!n||n>=text.size()-1||!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(n),nullptr,0))
            return cell;
        for(std::size_t i=0;i<n;++i)if(static_cast<unsigned char>(text[i])<32||text[i]=='<'||text[i]=='>')return cell;
        cell.text=text;
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return cell;
}
}
