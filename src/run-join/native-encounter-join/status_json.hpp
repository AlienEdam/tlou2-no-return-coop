#pragma once
#include <charconv>
#include <cstdint>
#include <string_view>

namespace encounter_join::status_json {
// Bounded reader for the bridge's status document. Nested diagnostics must
// never supply a root state, phase or counter. Validate the complete document
// before returning a member, so a partial/truncated file cannot arm anything.
class Reader {
    std::string_view text_;std::size_t at_{};
    void Space(){while(at_<text_.size()&&(text_[at_]==' '||text_[at_]=='\t'||text_[at_]=='\r'||text_[at_]=='\n'))++at_;}
    bool Take(char c){Space();if(at_>=text_.size()||text_[at_]!=c)return false;++at_;return true;}
    static bool Digit(char c){return c>='0'&&c<='9';}
    static bool Hex(char c){return Digit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
    bool String(std::string_view& raw,bool& escaped){
        if(!Take('"'))return false;const auto begin=at_;escaped=false;
        while(at_<text_.size()){
            const auto c=static_cast<unsigned char>(text_[at_++]);
            if(c=='"'){raw=text_.substr(begin,at_-begin-1);return true;}
            if(c<0x20)return false;
            if(c=='\\'){
                escaped=true;if(at_>=text_.size())return false;const auto e=text_[at_++];
                if(e=='u'){for(unsigned n=0;n<4;++n)if(at_>=text_.size()||!Hex(text_[at_++]))return false;}
                else if(e!='"'&&e!='\\'&&e!='/'&&e!='b'&&e!='f'&&e!='n'&&e!='r'&&e!='t')return false;
            }
        }
        return false;
    }
    bool Number(){
        if(at_<text_.size()&&text_[at_]=='-')++at_;
        if(at_>=text_.size())return false;
        if(text_[at_]=='0')++at_;
        else {if(text_[at_]<'1'||text_[at_]>'9')return false;while(at_<text_.size()&&Digit(text_[at_]))++at_;}
        if(at_<text_.size()&&text_[at_]=='.'){
            ++at_;const auto begin=at_;while(at_<text_.size()&&Digit(text_[at_]))++at_;if(begin==at_)return false;
        }
        if(at_<text_.size()&&(text_[at_]=='e'||text_[at_]=='E')){
            ++at_;if(at_<text_.size()&&(text_[at_]=='+'||text_[at_]=='-'))++at_;
            const auto begin=at_;while(at_<text_.size()&&Digit(text_[at_]))++at_;if(begin==at_)return false;
        }
        return true;
    }
    bool Value(unsigned depth){
        Space();if(depth>32||at_>=text_.size())return false;
        const auto c=text_[at_];
        if(c=='"'){std::string_view ignored;bool escaped{};return String(ignored,escaped);}
        if(c=='{'){
            ++at_;if(Take('}'))return true;
            for(;;){std::string_view key;bool escaped{};
                if(!String(key,escaped)||!Take(':')||!Value(depth+1))return false;
                if(Take('}'))return true;if(!Take(','))return false;
            }
        }
        if(c=='['){
            ++at_;if(Take(']'))return true;
            for(;;){if(!Value(depth+1))return false;if(Take(']'))return true;if(!Take(','))return false;}
        }
        for(const std::string_view literal:{"true","false","null"})
            if(text_.substr(at_,literal.size())==literal){at_+=literal.size();return true;}
        return Number();
    }
public:
    explicit Reader(std::string_view text):text_(text){}
    std::string_view Member(std::string_view wanted){
        if(text_.size()>256*1024||!Take('{'))return {};
        std::string_view result;bool found=false;
        if(!Take('}'))for(;;){
            std::string_view key;bool escaped{};
            // Our fixed root field names are emitted without escapes. Reject
            // alternative spellings instead of ambiguously accepting them.
            if(!String(key,escaped)||escaped||!Take(':'))return {};
            Space();const auto begin=at_;if(!Value(1))return {};
            if(key==wanted){if(found)return {};found=true;result=text_.substr(begin,at_-begin);}
            if(Take('}'))break;if(!Take(','))return {};
        }
        Space();return at_==text_.size()?result:std::string_view{};
    }
};
inline std::string_view Text(std::string_view json,std::string_view key){
    const auto raw=Reader(json).Member(key);
    if(raw.size()<2||raw.front()!='"'||raw.back()!='"'||raw.find('\\')!=std::string_view::npos)return {};
    return raw.substr(1,raw.size()-2);
}
inline std::uint64_t Number(std::string_view json,std::string_view key){
    const auto raw=Reader(json).Member(key);if(raw.empty())return 0;
    std::uint64_t value{};const auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),value);
    return parsed.ec==std::errc{}&&parsed.ptr==raw.data()+raw.size()?value:0;
}
}
