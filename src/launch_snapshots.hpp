#pragma once
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace standalone::snapshots {
namespace fs=std::filesystem;
using Number=unsigned long long;
struct Owner { Number pid{},birth{}; };
inline bool NumberAt(std::string_view& text,Number& value,char delimiter){
    const auto end=text.find(delimiter);
    if(end==std::string_view::npos||!end)return false;
    const auto result=std::from_chars(text.data(),text.data()+end,value);
    if(result.ec!=std::errc{}||result.ptr!=text.data()+end)return false;
    text.remove_prefix(end+1);return true;
}
inline std::string Prefix(Owner owner){
    return "{\"processId\":"+std::to_string(owner.pid)+",\"processCreationFiletime\":"+std::to_string(owner.birth)+",";
}
inline Owner Identity(const fs::path& file){
    char buf[128]{};
    std::ifstream in(file,std::ios::binary);in.read(buf,sizeof(buf));
    std::string_view text(buf,static_cast<size_t>(in.gcount()));
    constexpr std::string_view first="{\"processId\":",second="\"processCreationFiletime\":";
    Owner id;
    if(text.starts_with(first)){
        text.remove_prefix(first.size());
        if(NumberAt(text,id.pid,',')&&text.starts_with(second)){
            text.remove_prefix(second.size());
            if(NumberAt(text,id.birth,',')&&id.pid&&id.birth)return id;
        }
    }
    // Older JSON has no owner. Keep its last write time without assigning another process's PID.
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if(!GetFileAttributesExW(file.c_str(),GetFileExInfoStandard,&info))return {};
    return {0,(Number(info.ftLastWriteTime.dwHighDateTime)<<32)|info.ftLastWriteTime.dwLowDateTime};
}
inline fs::path Named(const fs::path& folder,const std::string& stem,Owner id){
    return folder/(stem+"."+std::to_string(id.pid)+"."+std::to_string(id.birth)+".json");
}
inline void Prune(const fs::path& folder,const std::string& stem,size_t keep){
    const auto prefix=stem+".";
    std::vector<std::pair<Number,fs::path>> archived;
    std::error_code ec;
    for(fs::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec)){
        const auto filename=it->path().filename().wstring();
        if(!std::all_of(filename.begin(),filename.end(),[](wchar_t x){return x>0&&x<128;}))continue;
        std::string ascii;
        ascii.reserve(filename.size());
        for(const auto ch:filename)ascii.push_back(static_cast<char>(ch));
        std::string_view tail(ascii);
        if(!tail.starts_with(prefix))continue;
        tail.remove_prefix(prefix.size());
        Owner id;
        if(NumberAt(tail,id.pid,'.')&&NumberAt(tail,id.birth,'.')&&tail=="json"&&it->is_regular_file(ec))
            archived.emplace_back(id.birth,it->path());
    }
    if(ec||archived.size()<=keep)return;
    std::sort(archived.begin(),archived.end());
    for(size_t i=0;i<archived.size()-keep;++i)fs::remove(archived[i].second,ec);
}
// A quiet terminal report has one payload and two directory entries on NTFS.
inline bool PublishCanonical(const fs::path& named,const fs::path& canonical){
    if(named==canonical)return true; // Rotate found a locked canonical file.
    auto temp=named;temp+=L".link";
    DeleteFileW(temp.c_str());
    if(!CreateHardLinkW(temp.c_str(),named.c_str(),nullptr))return false;
    if(MoveFileExW(temp.c_str(),canonical.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
    DeleteFileW(temp.c_str());
    return false;
}
inline fs::path Rotate(const fs::path& folder,const std::string& stem,Owner current){
    const auto live=folder/(stem+".json");
    std::error_code ec;
    bool available=true;
    if(fs::exists(live,ec)){
        const bool regular=fs::is_regular_file(fs::symlink_status(live,ec));
        const auto old=regular?Identity(live):Owner{};
        const auto archive=Named(folder,stem,old);
        if(old.birth && fs::equivalent(live,archive,ec))
            available=DeleteFileW(live.c_str())!=FALSE;
        else
            available=old.birth&&MoveFileW(live.c_str(),archive.c_str());
    }else available=!ec;
    // A locked canonical file still counts as a previous launch.
    Prune(folder,stem,available?8:7);
    return available?live:Named(folder,stem,current);
}
}
