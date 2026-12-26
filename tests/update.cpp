// SPDX-License-Identifier: GPL-3.0-only
// The updater without the game: signed notices, interrupted downloads and the
// swap of a plugin that Windows has loaded. "live" also reads a real GitHub file.
#include "../src/update_service.hpp"
#include "../src/update_key.hpp"
#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>
#include <thread>

using namespace standalone::update;
namespace fs=std::filesystem;
static void Check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static std::string Hex(std::span<const std::uint8_t> bytes){
    std::string out;char two[3];
    for(auto b:bytes){sprintf_s(two,"%02x",b);out+=two;}
    return out;
}
static Hash HashOf(std::string_view text){Sha256 sha;Hash h{};sha.Add(text.data(),text.size());Check(sha.Finish(h),"hash");return h;}
struct Signer {
    BCRYPT_ALG_HANDLE algorithm{};BCRYPT_KEY_HANDLE key{};Key pub{};
    Signer(){
        std::array<std::uint8_t,sizeof(BCRYPT_ECCKEY_BLOB)+64> blob{};ULONG size{};
        Check(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_ECDSA_P256_ALGORITHM,nullptr,0)>=0&&
            BCryptGenerateKeyPair(algorithm,&key,256,0)>=0&&BCryptFinalizeKeyPair(key,0)>=0&&
            BCryptExportKey(key,nullptr,BCRYPT_ECCPUBLIC_BLOB,blob.data(),static_cast<ULONG>(blob.size()),&size,0)>=0,"test key");
        std::copy_n(blob.data()+sizeof(BCRYPT_ECCKEY_BLOB),64,pub.data());
    }
    ~Signer(){BCryptDestroyKey(key);BCryptCloseAlgorithmProvider(algorithm,0);}
    std::string Sign(const std::string& body)const{
        auto digest=HashOf(body);Signature s{};ULONG size{};
        Check(BCryptSignHash(key,nullptr,digest.data(),32,s.data(),64,&size,0)>=0&&size==64,"sign");
        return body+"signature="+Hex(s)+"\n";
    }
    std::string Notice(unsigned revision,std::string_view plugin,const std::string& name="v0.9.1")const{
        return Sign("no-return-coop-update 1\nversion=r"+std::to_string(revision)+"\nname="+name+"\nsize="+
            std::to_string(plugin.size())+"\nsha256="+Hex(HashOf(plugin))+"\n");
    }
};
static std::string Load(const fs::path& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
static void Save(const fs::path& p,std::string_view text){std::ofstream(p,std::ios::binary).write(text.data(),static_cast<std::streamsize>(text.size()));}

static void Notices(){
    const Signer owner,stranger;
    const std::string plugin="new plugin";
    const auto good=owner.Notice(824,plugin);
    const auto read=Read(good,owner.pub);
    Check(read&&read->revision==824&&read->name=="v0.9.1"&&read->size==plugin.size()&&read->hash==HashOf(plugin),"signed notice");
    std::string windows;for(char c:good){if(c=='\n')windows+='\r';windows+=c;}
    Check(Read(windows,owner.pub).has_value(),"CRLF copy");
    Check(!Read(good,stranger.pub)&&!Read(good,Key{})&&!Read(stranger.Notice(824,plugin),owner.pub),"other key or no key");
    for(std::size_t i=0;i<good.size()-1;++i){
        auto bad=good;bad[i]=bad[i]=='1'?'2':'1';
        Check(!Read(bad,owner.pub),"one changed character");
        Check(!Read(good.substr(0,i),owner.pub),"cut short");
    }
    Check(!Read(good+"x",owner.pub)&&!Read(good+good,owner.pub)&&!Read("",owner.pub)&&!Read("signature=",owner.pub),"extra or empty");
    const auto hash=Hex(HashOf(plugin));
    const auto body=[&](std::string version,std::string name,std::string size){
        return owner.Sign("no-return-coop-update 1\nversion="+version+"\nname="+name+"\nsize="+size+"\nsha256="+hash+"\n");
    };
    Check(Read(body("r9","v1","5"),owner.pub).has_value(),"smallest notice");
    for(const auto& bad:{body("824","v1","5"),body("r0","v1","5"),body("r-1","v1","5"),body("r99999999999","v1","5"),
        body("r824/..","v1","5"),body("r9","","5"),body("r9","<br>","5"),body("r9","%s","5"),body("r9",std::string(25,'a'),"5"),
        body("r9","v1","0"),body("r9","v1","5x"),body("r9","v1","268435457"),body("r9","v1\nextra=1","5")})
        Check(!Read(bad,owner.pub),"signed but malformed");
    Check(Revision("standalone-r824")==824&&Revision("r1000")==1000,"own release number");
    std::puts("PASS r824 update notice: only the owner's untouched, well-formed file is accepted");
}
struct Fake {
    std::map<std::wstring,std::string> pages;
    std::size_t cut=SIZE_MAX;Service* cancel{};unsigned* calls{};
    template<class Sink> bool operator()(const std::wstring& path,Sink sink)const{
        if(calls)++*calls;
        const auto at=pages.find(path);if(at==pages.end())return false;
        const std::string_view all=at->second;
        for(std::size_t i=0;i<all.size();i+=7){
            if(path.ends_with(L".asi")){if(i>=cut)return false;if(cancel&&i>=21)cancel->cancelled=true;}
            const auto part=all.substr(i,7);
            if(!sink(std::span<const char>(part.data(),part.size())))return false;
        }
        return true;
    }
};
static const std::wstring Latest=L"/AlienEdam/tlou2-no-return-coop/releases/latest/download/update.txt",
    Asi=L"/AlienEdam/tlou2-no-return-coop/releases/download/r825/NoReturnCoop.asi";
static void Runs(const fs::path& root){
    const Signer owner;
    const std::string old="old plugin",fresh="this is the whole new plugin file, longer than one piece";
    const Files files{root/L"NoReturnCoop.asi",root/L"NoReturnCoop"/L"update"};
    const auto run=[&](Fake fake,Stage end,unsigned requests,bool accept=true){
        fs::remove_all(root);fs::create_directories(root);Save(files.plugin,old);
        Service state;unsigned calls{};fake.calls=&calls;
        if(fake.cancel)fake.cancel=&state;
        std::jthread worker([&]{Run(state,fake,824,owner.pub,files);});
        if(accept){
            const auto until=GetTickCount64()+5000;
            while(state.stage<Stage::Unreachable&&GetTickCount64()<until)Sleep(1);
            if(state.stage==Stage::Offer){
                Check(calls==1&&Load(files.plugin)==old&&!fs::exists(files.folder),"nothing is fetched or written before UPDATE");
                state.Accept();
            }
        }
        worker.join();
        Check(state.stage==end&&calls==requests,"final state");
        Check(!fs::exists(files.Fresh()),"no download left behind");
        Check(Load(files.plugin)==(end==Stage::Installed?fresh:old),"plugin file");
        Check(fs::exists(files.Previous())==(end==Stage::Installed),"previous version kept only after an update");
        if(end==Stage::Installed)Check(state.percent==100&&Load(files.Previous())==old,"complete");
    };
    const auto notice=owner.Notice(825,fresh);
    run({{{Latest,notice},{Asi,fresh}}},Stage::Installed,2);
    run({{}},Stage::Unreachable,1);
    run({{{Latest,"<html>not found</html>"}}},Stage::Unreachable,1);
    run({{{Latest,std::string(5000,'a')}}},Stage::Unreachable,1);
    run({{{Latest,owner.Notice(824,fresh)}}},Stage::Current,1);
    run({{{Latest,owner.Notice(818,fresh)}}},Stage::Current,1);
    run({{{Latest,notice}}},Stage::Failed,2);
    run({{{Latest,notice},{Asi,fresh}},14},Stage::Failed,2);
    run({{{Latest,notice},{Asi,fresh.substr(1)}}},Stage::Failed,2);
    run({{{Latest,notice},{Asi,fresh+"x"}}},Stage::Failed,2);
    auto changed=fresh;changed[9]^=1;
    run({{{Latest,notice},{Asi,changed}}},Stage::Failed,2);
    Service marker;
    run({{{Latest,notice},{Asi,fresh}},SIZE_MAX,&marker},Stage::Cancelled,2);
    std::puts("PASS r824 update run: asks first, and a failed, changed or cancelled download leaves the old version alone");
}
static void Loaded(const fs::path& root){
    fs::remove_all(root);fs::create_directories(root/L"keep");
    wchar_t system[MAX_PATH]{};GetSystemDirectoryW(system,MAX_PATH);
    const auto plugin=root/L"NoReturnCoop.asi",fresh=root/L"keep"/L"new",previous=root/L"keep"/L"old";
    fs::copy_file(fs::path(system)/L"version.dll",plugin);
    const auto module=LoadLibraryW(plugin.c_str());Check(module!=nullptr,"load");
    const auto before=Load(plugin);
    Save(fresh,"new");
    Check(Swap(plugin,fresh,previous)&&Load(plugin)=="new"&&Load(previous)==before,"replace a loaded plugin");
    // A missing download must never leave the game without a plugin.
    Check(!Swap(plugin,fresh,root/L"keep"/L"other")&&Load(plugin)=="new","old file goes back");
    FreeLibrary(module);
    const auto held=CreateFileW(plugin.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Save(fresh,"newer");
    Check(!Swap(plugin,fresh,root/L"keep"/L"third")&&Load(plugin)=="new","locked file stays");
    CloseHandle(held);
    std::puts("PASS r824 update swap: works on a loaded plugin and rolls back");
}
int main(int argc,char** argv){
    try{
        const std::string mode=argc>1?argv[1]:"";
        if(mode=="live"){
            // Follows GitHub's real redirects. Reads one published file, writes nothing.
            std::size_t size{};
            Check(Https{}(L"/AlienEdam/tlou2-no-return-coop/releases/latest/download/NoReturn-Coop-r818.zip",
                [&](std::span<const char> b){size+=b.size();return true;})&&size>1000000,"GitHub download");
            Check(!Https{}(Latest+L".missing",[](std::span<const char>){return true;}),"missing file");
            std::printf("PASS live GitHub download, %zu bytes\n",size);
            return 0;
        }
        if(mode=="notice"&&argc==4){
            Key key{};Check(Unhex(argv[3],key),"key");
            const auto read=Read(Load(argv[2]),key);Check(read.has_value(),"notice was refused");
            std::printf("PASS notice for r%u %s, %llu bytes\n",read->revision,read->name.c_str(),read->size);
            return 0;
        }
        const auto root=fs::temp_directory_path()/(L"nr-update-"+std::to_wstring(GetCurrentProcessId()));
        Notices();Runs(root);Loaded(root);
        fs::remove_all(root);
        return 0;
    }catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}
}
