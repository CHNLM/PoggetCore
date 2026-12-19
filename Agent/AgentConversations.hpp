#pragma once
#ifdef POGGET_MCP
#include "AgentSettings.hpp"
#include <filesystem>
#include <fstream>

namespace PoggetCore::Agent {
struct ConversationInfo { std::string id, title, modelId; int64_t updated = 0; std::string modelSignature; bool customTitle = false; };
struct Conversation : ConversationInfo {
    std::vector<Message> messages;
    Array presentation;
    std::string draft;
    std::vector<ContextAttachment> attachments;
    bool retry = false;
};
inline std::string NewConversationId() {
    GUID id{}; if (FAILED(CoCreateGuid(&id))) throw std::runtime_error("Could not create conversation ID");
    wchar_t value[40]{}; StringFromGUID2(id,value,40);
    std::string text; for (auto ch : std::wstring(value)) if (ch!=L'{' && ch!=L'}') text+=static_cast<char>(ch);
    return text;
}
inline Value EncodeMessage(const Message& msg) {
    Array calls,images;
    for (const auto& call:msg.calls) calls.emplace_back(Object{{"id",call.id},{"name",call.name},{"arguments",call.arguments}});
    for (const auto& image:msg.images) images.emplace_back(Object{{"mime",image.mime},{"data",image.data}});
    return Object{{"role",msg.role},{"text",msg.text},{"local_content",msg.localContent},{"tool_id",msg.toolId},{"error",msg.toolError},
        {"calls",std::move(calls)},{"reasoning",msg.reasoning},{"blocks",msg.blocks},{"images",std::move(images)},{"attachments",EncodeAttachments(msg.attachments)}};
}
inline Message DecodeMessage(const Value& value) {
    Message msg(String(At(value,"role")),String(At(value,"text")));
    msg.localContent=String(At(value,"local_content"));
    msg.attachments=DecodeAttachments(At(value,"attachments"));
    if (msg.role!="user" && msg.role!="assistant" && msg.role!="tool") throw std::runtime_error("Invalid conversation message");
    msg.toolId=String(At(value,"tool_id")); msg.reasoning=String(At(value,"reasoning"));
    if (const auto* flag=At(value,"error").get_if<bool>())msg.toolError=*flag;
    if (const auto* blocks=At(value,"blocks").get_if<Array>())msg.blocks=*blocks;
    if (const auto* calls=At(value,"calls").get_if<Array>())for(const auto& call:*calls)
        msg.calls.push_back({String(At(call,"id")),String(At(call,"name")),String(At(call,"arguments"))});
    if (const auto* images=At(value,"images").get_if<Array>())for(const auto& img:*images) {
        auto mime=String(At(img,"mime")),data=String(At(img,"data"));
        if ((mime!="image/jpeg" && mime!="image/png") || data.size()>768*1024 || msg.images.size()>=8)throw std::runtime_error("Invalid saved image");
        msg.images.push_back({std::move(mime),std::move(data)});
    }
    return msg;
}
class ConversationStore {
    std::filesystem::path root_;
    std::filesystem::path Path(const std::string& id) const {
        if (id.size()!=36 || id.find_first_not_of("0123456789abcdefABCDEF-")!=std::string::npos)throw std::runtime_error("Invalid conversation ID");
        return root_ / (id+".chat");
    }
    static ConversationInfo Metadata(const std::string& encrypted) {
        const auto value=Parse(UnprotectKey(encrypted));
        const auto* version=At(value,"version").get_if<int64_t>();
        const auto* time=At(value,"updated").get_if<int64_t>();
        if(!version || *version!=1 || !time)throw std::runtime_error("Unsupported conversation data");
        ConversationInfo info{String(At(value,"id")),String(At(value,"title")),String(At(value,"model_id")),*time,String(At(value,"model_signature"))};
        if(const auto* custom=At(value,"custom_title").get_if<bool>())info.customTitle=*custom;
        return info;
    }
public:
    explicit ConversationStore(std::filesystem::path root):root_(std::move(root)){}
    std::vector<ConversationInfo> List(size_t* damaged=nullptr) const {
        std::vector<ConversationInfo> result;
        std::error_code error;
        if(!std::filesystem::exists(root_,error)) {if(error)throw std::runtime_error("Could not read conversation folder");return result;}
        for(const auto& entry:std::filesystem::directory_iterator(root_)) {
            if(entry.path().extension()!=L".chat" || !entry.is_regular_file())continue;
            try {
                std::ifstream input(entry.path(),std::ios::binary);std::string header;
                char ch=0;while(input.get(ch) && ch!='\n' && header.size()<=65536)header+=ch;
                if(!input || header.size()>65536)throw std::runtime_error("Invalid conversation header");
                auto info=Metadata(header);
                if(Path(info.id).filename()!=entry.path().filename())throw std::runtime_error("Conversation identity mismatch");
                result.push_back(std::move(info));
            }catch(...){if(damaged)++*damaged;}
        }
        std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.updated!=b.updated?a.updated>b.updated:a.id<b.id;});
        return result;
    }
    void Save(const Conversation& chat) const {
        const auto destination=Path(chat.id);
        Array messages;for(const auto& msg:chat.messages)messages.push_back(EncodeMessage(msg));
        const auto header=ProtectKey(Serialize(Object{{"version",int64_t(1)},{"id",chat.id},{"title",chat.title},{"model_id",chat.modelId},{"updated",chat.updated},{"model_signature",chat.modelSignature},{"custom_title",chat.customTitle}}));
        const auto plain=SerializeContext(Object{{"messages",std::move(messages)},{"presentation",chat.presentation},{"draft",chat.draft},{"retry",chat.retry},{"attachments",EncodeAttachments(chat.attachments)}},true);
        if(plain.size()>MAXDWORD)throw std::runtime_error("Conversation exceeds Windows storage limits");
        const auto bytes=header+"\n"+ProtectKey(plain);
        std::filesystem::create_directories(root_);
        const auto temporary=root_/(chat.id+"."+NewConversationId()+".tmp");
        struct File {HANDLE handle=INVALID_HANDLE_VALUE;~File(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}} file;
        file.handle=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file.handle==INVALID_HANDLE_VALUE)throw std::runtime_error("Could not write conversation");
        bool success=true;size_t offset=0;
        while(offset<bytes.size()) {DWORD written=0;const auto count=static_cast<DWORD>((std::min)(bytes.size()-offset,size_t(1024*1024)));
            if(!WriteFile(file.handle,bytes.data()+offset,count,&written,nullptr) || !written){success=false;break;}offset+=written;}
        if(success)success=FlushFileBuffers(file.handle)!=FALSE;
        CloseHandle(file.handle);file.handle=INVALID_HANDLE_VALUE;
        if(success)success=MoveFileExW(temporary.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        if(!success){DeleteFileW(temporary.c_str());throw std::runtime_error("Could not safely save conversation");}
    }
    void Rename(const std::string& id,const std::string& title) const {
        const auto label=Wide(title);
        if(label.empty() || label.size()>160 || label.find_first_not_of(L" \t\r\n\u3000")==std::wstring::npos ||
            std::any_of(label.begin(),label.end(),[](wchar_t ch){return ch<0x20;}))throw std::runtime_error("Invalid conversation title");
        auto chat=Read(id);chat.title=title;chat.customTitle=true;Save(chat);
    }
    void Remove(const std::string& id) const {
        const auto path=Path(id);
        if(!DeleteFileW(path.c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND)throw std::runtime_error("Could not delete conversation");
    }
    Conversation Read(const std::string& id) const {
        std::ifstream input(Path(id),std::ios::binary);std::string header;
        char ch=0;while(input.get(ch) && ch!='\n' && header.size()<=65536)header+=ch;
        if(!input || header.size()>65536)throw std::runtime_error("Could not read conversation");
        Conversation chat;static_cast<ConversationInfo&>(chat)=Metadata(header);
        if(chat.id!=id)throw std::runtime_error("Conversation identity mismatch");
        const std::string body((std::istreambuf_iterator<char>(input)),{});
        const auto plain=UnprotectKey(body,(std::numeric_limits<size_t>::max)());
        Value value;Json::Error error;Json::Limits limits;
        limits.maxInputBytes=(std::max)(limits.maxInputBytes,plain.size());limits.maxValues=limits.maxArrayItems=limits.maxObjectMembers=limits.maxInputBytes;
        limits.maxStringBytes=limits.maxInputBytes;
        if(!Json::Parse(plain,value,error,limits))throw std::runtime_error("Damaged conversation data");
        const auto* messages=At(value,"messages").get_if<Array>();
        const auto* presentation=At(value,"presentation").get_if<Array>();
        if(!messages || !presentation)throw std::runtime_error("Invalid conversation contents");
        for(const auto& msg:*messages)chat.messages.push_back(DecodeMessage(msg));
        chat.presentation=*presentation;chat.draft=String(At(value,"draft"));
        chat.attachments=DecodeAttachments(At(value,"attachments"));
        if(const auto* flag=At(value,"retry").get_if<bool>())chat.retry=*flag;
        return chat;
    }
};
} // namespace PoggetCore::Agent
#endif
