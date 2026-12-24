#pragma once
#include "igd_http.hpp"
#include <map>
#include <shlwapi.h>
#include <wrl/client.h>
#include <xmllite.h>

#pragma comment(lib,"xmllite.lib")
#pragma comment(lib,"shlwapi.lib")

namespace native_join::internet::igd {
inline bool Number(std::string_view value,unsigned& n){
    if(value.empty())return false;
    const auto end=value.data()+value.size();
    const auto parsed=std::from_chars(value.data(),end,n);
    return parsed.ec==std::errc{}&&parsed.ptr==end;
}
using Fields=std::map<std::string,std::string>;
inline std::string Utf8(const wchar_t* text,UINT size){
    if(!size)return {};
    std::string value(size*3,'\0');
    const auto count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,static_cast<int>(size),
                                         value.data(),static_cast<int>(value.size()),nullptr,nullptr);
    value.resize(count);
    return value;
}
// Read through the end of the XML document. Only direct, unique result
// fields count. An empty element is present, an omitted one is not.
inline int Parse(const std::string& xml,int status,const std::string& service,
                 const std::string& action,Fields& fields){
    using Microsoft::WRL::ComPtr;
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(xml.data()),static_cast<UINT>(xml.size())));
    ComPtr<IXmlReader> reader;
    if(!stream||FAILED(CreateXmlReader(__uuidof(IXmlReader),&reader,nullptr))||
       FAILED(reader->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit))||
       FAILED(reader->SetInput(stream.Get())))return -1;
    constexpr auto soap="http://schemas.xmlsoap.org/soap/envelope/";
    const bool fault=status==500;
    bool body=false,response=false;
    std::string* field=nullptr;
    XmlNodeType node{};
    HRESULT hr{};
    while((hr=reader->Read(&node))==S_OK){
        UINT depth{},size{};
        const wchar_t* text{};
        if(FAILED(reader->GetDepth(&depth))||depth>12)return -1;
        if(node==XmlNodeType_Element){
            if(field||FAILED(reader->GetLocalName(&text,&size)))return -1;
            const auto name=Utf8(text,size);
            if(FAILED(reader->GetNamespaceUri(&text,&size)))return -1;
            const auto uri=Utf8(text,size);
            if(depth==0){
                if(name!="Envelope"||uri!=soap)return -1;
            }else if(depth==1){
                if(body||name!="Body"||uri!=soap)return -1;
                body=true;
            }else if(depth==2){
                if(response||name!=(fault?"Fault":action+"Response")||uri!=(fault?soap:service))return -1;
                response=true;
            }else if((!fault&&depth==3)||(fault&&depth==5&&name=="errorCode")){
                auto [it,inserted]=fields.try_emplace(name);
                if(!inserted)return -1;
                if(!reader->IsEmptyElement())field=&it->second;
            }
        }else if(node==XmlNodeType_EndElement){
            field=nullptr;
        }else if(field&&(node==XmlNodeType_Text||node==XmlNodeType_CDATA||node==XmlNodeType_Whitespace)){
            if(FAILED(reader->GetValue(&text,&size)))return -1;
            *field+=Utf8(text,size);
        }
    }
    if(hr!=S_FALSE||!response)return -1;
    if(!fault)return 0;
    unsigned error{};
    return Number(fields["errorCode"],error)&&error>=400&&error<=899?static_cast<int>(error):-1;
}
inline std::string Key(unsigned port){
    return "<NewRemoteHost></NewRemoteHost><NewExternalPort>"+std::to_string(port)+
           "</NewExternalPort><NewProtocol>UDP</NewProtocol>";
}
inline int Call(Route route,const char* url,const std::string& service,const std::string& action,
                const std::string& args,Fields& fields,Deadline limit,std::stop_token stop){
    if(service.empty()||service.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:.-_")!=service.npos)
        return -1;
    const std::string xml="<?xml version=\"1.0\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:"+action+
        " xmlns:u=\""+service+"\">"+args+"</u:"+action+"></s:Body></s:Envelope>";
    const auto payload="Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \""+service+"#"+action+
        "\"\r\nContent-Length: "+std::to_string(xml.size())+"\r\n\r\n"+xml;
    std::string body;
    const auto status=Connection(limit,stop).Request(route,url,payload,body);
    if(!status)return -1;
    return Parse(body,status,service,action,fields);
}
}
