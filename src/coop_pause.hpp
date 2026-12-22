#pragma once
#include "coop_time_inputs.hpp"
#include <span>
#include "lib/join-run/menu_document.hpp"
#include <atomic>
#include <array>
#include <cstring>
#include <string_view>
#include <mutex>

namespace standalone::coop_pause {
using Id=std::uint64_t;
using native_join::menu::Sid;
inline bool enabled=true;
inline std::atomic<Id> liveUntil{};
constexpr Id Probe=Sid("nr-pause-page"),Select=Sid("nr-pause-command"),Path=Sid("nr-pause-path"),
    Result=Sid("nr-pause-result");
constexpr Id Stack=Sid("hudMenuStack");
enum class Action:unsigned { Stock,Disable,Push,Pop,Navigate };

// The online mod's to1 page is not a No Return asset. Take the actual path
// from the existing WidgetFile callback. Never ask Menu2 to load a guess.
struct Page {
    char path[128]{};
    Id name{},top{};
};
inline bool Identify(const char* raw,const native_join::menu::Container* doc,Page& page){
    using namespace native_join::menu;
    if(!raw||!doc||doc->kind!=5||doc->count!=1||!doc->values||!doc->types||doc->types[0]!=6)return false;
    std::string_view name(raw);
    if(name.ends_with(".widget"))name.remove_suffix(7);
    if(name.size()>=sizeof(page.path)||!name.size()||name.find("pause")==name.npos||
       name.find("card")!=name.npos||name.find("component")!=name.npos||name.starts_with("to1/"))return false;
    const auto* root=reinterpret_cast<const Container*>(doc->values[0]);
    const int field=Field(root,NodesKey);
    if(field<0||root->types[field]!=5)return false;
    const auto* nodes=reinterpret_cast<const Container*>(root->values[field]);
    if(!nodes||nodes->kind!=5||!nodes->count||nodes->count>512||!nodes->values||!nodes->types)return false;
    bool resume=false,options=false;
    for(unsigned i=0;i<nodes->count;++i){
        if(nodes->types[i]!=6)continue;
        const auto* node=reinterpret_cast<const Container*>(nodes->values[i]);
        const auto n=Field(node,Sid("name"));
        if(n<0||node->types[n]!=4||!node->values[n])continue;
        const std::string_view text(reinterpret_cast<const char*>(node->values[n]));
        resume|=text.find("Resume")!=text.npos||text.find("resume")!=text.npos;
        options|=text.find("Options")!=text.npos||text.find("options")!=text.npos||
                 text.find("Settings")!=text.npos||text.find("settings")!=text.npos;
    }
    if(!resume||!options)return false;
    page={};std::memcpy(page.path,name.data(),name.size());
    page.name=Sid(page.path);
    page.top=Sid("canvas.hudRoot.hudMenuStack.");
    for(unsigned char c:name)page.top=(page.top^c)*0x100000001b3ULL;
    return true;
}
inline bool ReadPage(const char* path,const native_join::menu::Container* doc,Page& page){
    __try{return Identify(path,doc,page);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Strings passed to Menu2 remain immutable for the process lifetime, including
// when a document unloads during a deferred page request.
class Catalogue {
    struct Entry {Page page{};void* file{};};
    std::array<Entry,8> entries_{};
    std::mutex mutex_;
public:
    std::atomic<const Page*> current{};
    void Loaded(void* file,const Page& page){
        if(!file||!page.name)return;
        std::lock_guard lock(mutex_);
        for(auto& e:entries_)if(e.page.name==page.name||!e.page.name){
            if(!e.page.name)e.page=page;
            e.file=file;Publish();return;
        }
    }
    void Unloaded(void* file){
        std::lock_guard lock(mutex_);
        for(auto& e:entries_)if(e.file==file)e.file=nullptr;
        Publish();
    }
private:
    void Publish(){
        const Page* only{};
        for(const auto& e:entries_)if(e.file){
            if(only){only=nullptr;break;}
            only=&e.page;
        }
        current.store(only);
    }
};
inline Catalogue pages;
struct Controller {
    bool pressed{},owned{};
    // Catalogue entries have immutable, process-lifetime storage. A request
    // can complete even after the next heartbeat or a document unload.
    const Page* target{};
    // An empty stack is a valid result. A missing/malformed result is not
    // evidence of removal. Remember pressed input even if selection failed.
    Id Event(const Page* page,bool live,std::span<const Id> a){
        if(a.empty())return 0;
        const auto cmd=a[0];
        const auto* candidate=target?target:page;
        coop_time::Inputs inputs{.page=candidate&&(target||live)};
        if(cmd==coop_pause::Probe){
            inputs.player=a.size()==2&&a[1]<=1;
            if(!inputs.player){pressed=true;return 0;}
            const auto* selected=Probe(page,live,a[1]!=0);
            return inputs.Valid()&&selected?selected->name:0;
        }
        inputs.page=inputs.page&&a.size()>=2&&a[1]==candidate->name;
        if(cmd==Path){
            inputs.script=a.size()==2;
            return inputs.Valid()?reinterpret_cast<Id>(Request(page,a[1],live)):0;
        }
        inputs.script=a.size()>=4&&a[2]!=UINT64_MAX&&a[3]<=1;
        if(cmd==Select){
            inputs.player=a.size()==6&&a[4]<=1;
            inputs.script=inputs.script&&a.size()==6&&a[5]<=1;
            if(!inputs.Valid()){pressed=!inputs.player||a[4]!=0;return 0;}
            return unsigned(Step(page,live,a[5]!=0,a[4]!=0,a[2],a[3]!=0));
        }
        if(cmd==Result&&a.size()==4&&inputs.Valid())return unsigned(ResultOf(a[1],a[2],a[3]!=0));
        return 0;
    }
    const Page* Probe(const Page* available,bool live,bool down){
        if(target)return target;
        if(live&&available)return available;
        pressed=down;
        return nullptr;
    }
    Action Step(const Page* p,bool live,bool paused,bool down,Id top,bool listed){
        const bool edge=down&&!pressed;
        pressed=down;
        if(target){
            if(listed||top==target->top){
                owned=true;
                if(paused)return Action::Stock;
                return edge&&top==target->top?Action::Pop:Action::Navigate;
            }
            // Absence confirms removal only after the page was visible.
            // A pending, possibly refused push has no effect on stock input.
            if(!owned)return Action::Stock;
            target=nullptr;owned=false;
            if(down)return Action::Stock;
        }
        if(!p||!live||paused||listed||top==p->top)return Action::Stock;
        return edge?Action::Push:Action::Stock;
    }
    const char* Request(const Page* p,Id name,bool live){
        if(target||!p||!live||name!=p->name)return nullptr;
        target=p;
        return target->path;
    }
    Action ResultOf(Id name,Id top,bool listed){
        if(!target||target->name!=name)return Action::Stock;
        if(listed||top==target->top){
            owned=true;
            return Action::Navigate; // includes a refused or deferred pop
        }
        if(!owned)return Action::Stock;
        target=nullptr;owned=false;
        return Action::Disable; // consume the press that actually closed it
    }
};
inline Controller menu;
} // namespace standalone::coop_pause
