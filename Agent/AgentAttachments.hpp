#pragma once
#ifdef POGGET_MCP
#include "AgentSettings.hpp"
#include <filesystem>
#include <fstream>
#include <cwctype>

namespace PoggetCore::Agent {
class AttachmentCancellation {
    std::mutex mutex_;
    HANDLE thread_=nullptr;
public:
    std::atomic_bool requested{false};
    ~AttachmentCancellation(){if(thread_)CloseHandle(thread_);}
    void Bind(){
        std::lock_guard<std::mutex> lock(mutex_);
        if(!DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&thread_,0,FALSE,DUPLICATE_SAME_ACCESS))
            throw std::runtime_error("Could not prepare attachment reader");
        CheckCancelled(requested);
    }
    void Cancel(){requested=true;std::lock_guard<std::mutex> lock(mutex_);if(thread_)CancelSynchronousIo(thread_);}
};
inline bool SameAttachmentPath(const std::string& a,const std::string& b) {
    const auto left=Wide(a),right=Wide(b);
    return CompareStringOrdinal(left.c_str(),-1,right.c_str(),-1,TRUE)==CSTR_EQUAL;
}
inline ContextAttachment ReadContextAttachment(const std::filesystem::path& selected,const std::atomic_bool* cancellation=nullptr) {
    const auto check=[&]{if(cancellation)CheckCancelled(*cancellation);};check();
    const auto path=std::filesystem::absolute(selected).lexically_normal();
    const auto utf8=[](const std::wstring& text){
        const auto count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
        if(!count && !text.empty())throw std::runtime_error("Invalid Unicode in attachment");
        std::string encoded(count,'\0');
        WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),encoded.data(),count,nullptr,nullptr);
        return encoded;
    };
    ContextAttachment result{utf8(path.wstring()),utf8(path.filename().wstring()),"file",{}};
    if(result.name.empty())result.name=result.path;
    const auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES)throw std::runtime_error("Attachment no longer exists or cannot be accessed");
    if(attributes&FILE_ATTRIBUTE_DIRECTORY) {
        result.kind="directory";
        Array entries;bool truncated=false;
        for(const auto& entry:std::filesystem::directory_iterator(path)) {
            check();
            if(entries.size()==200){truncated=true;break;}
            std::error_code error;
            const bool directory=entry.is_directory(error);
            if(error)throw std::runtime_error("A directory entry could not be inspected");
            entries.emplace_back(Object{{"name",utf8(entry.path().filename().wstring())},{"directory",directory}});
            if(Serialize(entries).size()>56000){entries.pop_back();truncated=true;break;}
        }
        std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){return String(At(a,"name"))<String(At(b,"name"));});
        result.content=Serialize(Object{{"entries",std::move(entries)},{"truncated",truncated},{"recursive",false}});
        return result;
    }
    if(!std::filesystem::is_regular_file(path))throw std::runtime_error("Only regular files and directories can be attached");
    auto extension=path.extension().wstring();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t ch){return static_cast<wchar_t>(std::towlower(ch));});
    const std::wstring supported=L"|.txt|.md|.markdown|.csv|.tsv|.json|.jsonl|.xml|.yaml|.yml|.log|.ini|.toml|.vina|.flow|.cpp|.c|.h|.hpp|.cs|.py|.js|.ts|.tsx|.jsx|.html|.css|.sql|.ps1|.bat|.sh|.rs|.go|";
    result.content="Path reference only. File contents have not been read. Size: "+std::to_string(std::filesystem::file_size(path))+" bytes.";
    if(extension.empty() || supported.find(L"|"+extension+L"|")==std::wstring::npos)return result;
    if(std::filesystem::file_size(path)>65536)throw std::runtime_error("Text attachment exceeds 64 KiB; select a smaller document");
    check();
    // Do not wait on another writer or follow a file that changes during reading.
    struct Handle {HANDLE value=INVALID_HANDLE_VALUE;~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}} file;
    file.value=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file.value==INVALID_HANDLE_VALUE)throw std::runtime_error("Attachment is locked or cannot be read");
    LARGE_INTEGER size{};
    if(!GetFileSizeEx(file.value,&size) || size.QuadPart<0 || size.QuadPart>65536)throw std::runtime_error("Text attachment exceeds 64 KiB");
    std::string bytes(static_cast<size_t>(size.QuadPart),'\0');DWORD read=0;
    if(!ReadFile(file.value,bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr) || read!=bytes.size())throw std::runtime_error("Attachment could not be read completely");
    check();
    if(bytes.starts_with("\xEF\xBB\xBF"))bytes.erase(0,3);
    if(bytes.starts_with("\xFF\xFE") || bytes.starts_with("\xFE\xFF")) {
        if(bytes.size()%2)throw std::runtime_error("Invalid UTF-16 document");
        const bool little=static_cast<unsigned char>(bytes[0])==255;
        std::wstring wide;
        for(size_t i=2;i<bytes.size();i+=2) {
            const auto first=static_cast<unsigned char>(bytes[i]),second=static_cast<unsigned char>(bytes[i+1]);
            wide+=static_cast<wchar_t>(little?first+(second<<8):(first<<8)+second);
        }
        bytes=utf8(wide);
    }
    try{Wide(bytes);}catch(...){return result;} // Preserve unsupported encodings as an explicit reference.
    if(bytes.find('\0')!=std::string::npos)return result;
    if(bytes.size()>65536)throw std::runtime_error("Decoded attachment exceeds 64 KiB");
    result.kind="text";result.content=std::move(bytes);return result;
}
} // namespace PoggetCore::Agent
#endif
