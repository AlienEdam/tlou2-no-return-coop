#pragma once
// Synthetic score-manager memory for the real GameFrame reader. The first
// encounter and the Run overview deliberately contain plausible wrong counts.
namespace fake::scores {
using native_join::menu::Sid;
using encounter_start::Box;
struct Row {
    Id title{Sid("HUD_SCORE_ACCURACY")},padding{},description{};
    int count{6666},index{3};
    Id type{Sid("percent")};
    float points{12.0f};
    char tail[20]{};
};
static_assert(sizeof(Row)==64&&offsetof(Row,count)==0x18&&offsetof(Row,type)==0x20);
struct Storage {
    char pad[0x94]{};
    unsigned generation{1};
    char gap[0x28]{};
    Id name{};
    char unused[0x38]{};
    Id owner{},reserved{};
    Box* data{};
    unsigned count{},capacity{6};
};
static_assert(offsetof(Storage,name)==0xc0&&offsetof(Storage,owner)==0x100&&offsetof(Storage,data)==0x110);
inline Row result,other,overview;
inline Box mainRows[6]{},outerRows[2]{},overviews[2]{};
inline Storage mainData,outer,overviewData;
inline unsigned calls{},formats{};
inline bool inherited{},unsupported{},change{},raise{},localeComma{},unavailable{},mutateToken{};
inline Id token{41},state{},manager{1};
inline void Reset(){
    result={};other={};other.title=Sid("HUD_SCORE_TIME");overview={};overview.count=4;overview.type=Sid("int-value");
    mainData={};outer={};overviewData={};
    mainRows[0]={(Id)&other,0,13};mainRows[1]={(Id)&result,0,13};
    mainData.name=77;mainData.data=mainRows;mainData.count=2;
    outerRows[0]={88,0,7};outerRows[1]={77,0,7};
    outer.name=22;outer.data=outerRows;outer.count=2;
    overviews[0]={(Id)&other,0,13};overviews[1]={(Id)&overview,0,13};
    overviewData.name=33;overviewData.data=overviews;overviewData.count=2;
    state=Sid("wait-for-post-flow-encounter-complete");token=41;manager=1;
    inherited=unsupported=change=raise=localeComma=unavailable=mutateToken=false;
    calls=formats=0;
}
inline bool Symbol(Id script,Id field,Id* value){
    ++calls;
    if(raise)RaiseException(0xe0123405,0,0,nullptr);
    if(inherited&&script!=2)return false;
    if(field==Sid("score-data"))*value=22;
    else if(field==Sid("overview-data"))*value=33;
    else return false;
    if(change&&calls==3)++result.count;
    if(mutateToken)token=42;
    return true;
}
inline Id* Resolve(Id* view,Id key){
    view[1]=key;
    if(unsupported)view[5]=1;
    if(key==22)view[4]=(Id)&outer;
    if(key==33)view[4]=(Id)&overviewData;
    if(key==77)view[4]=(Id)&mainData;
    return view;
}
inline void Number(void* table,char* text,int size,Id key,unsigned a,unsigned b,unsigned c,unsigned d,void* arg,bool group){
    CHECK(table==reinterpret_cast<void*>(1234)&&!arg&&group&&d==0);
    ++formats;
    const bool small=key==Sid("NUMBER_DECIMAL_X_PERCENT_SINGLE");
    CHECK(small||key==Sid("NUMBER_DECIMAL_PERCENT"));
    CHECK(small?(a<10&&b<10&&!c):(a>=1&&a<=100&&b<10&&c<10));
    std::snprintf(text,size,"%u%c%u%u%%",small?0:a,localeComma?',':'.',small?a:b,small?b:c);
}
}
