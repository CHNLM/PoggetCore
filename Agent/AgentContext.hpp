#pragma once
// Included by AgentProtocol after its JSON/message helpers, outside its namespace.
#ifdef POGGET_MCP
namespace PoggetCore::Agent {
class ContextIndex {
    struct Source { std::string id, name, text; };
    std::vector<Source> sources_;
    size_t retainedBytes_=0;
    const std::atomic_bool& cancelled_;
    static std::string Fold(std::string value) {
        for(auto& ch:value)if(ch>='A' && ch<='Z')ch=static_cast<char>(ch+'a'-'A');
        return value;
    }
    static size_t Number(const Value& args,const char* key,size_t fallback,size_t maximum) {
        const auto& value=At(args,key);
        if(value.get_if<std::nullptr_t>())return fallback;
        const auto* number=value.get_if<int64_t>();
        if(!number || *number<0 || static_cast<uint64_t>(*number)>maximum)throw std::runtime_error(std::string("Invalid ")+key);
        return static_cast<size_t>(*number);
    }
    static std::string Text(const Value& args,const char* key) {
        const auto& value=At(args,key);if(value.get_if<std::nullptr_t>())return {};
        const auto* text=value.get_if<std::string>();
        if(!text)throw std::runtime_error(std::string(key)+" must be a string");return *text;
    }
    static size_t Boundary(const std::string& text,size_t position) {
        position=(std::min)(position,text.size());
        while(position && position<text.size() && (static_cast<unsigned char>(text[position])&0xc0)==0x80)--position;
        return position;
    }
    static std::string Escape(const std::string& key) {
        std::string result;
        for(const char ch:key){if(ch=='~')result+="~0";else if(ch=='/')result+="~1";else result+=ch;}
        return result;
    }
    static Value Inventory(const Value& value,int depth=0) {
        if(const auto* object=value.get_if<Object>()) {
            Object fields;
            for(const auto& [key,child]:*object) {
                if(fields.size()>=12){fields.emplace_back("_more_fields",true);break;}
                if(key.size()>256){fields.emplace_back("_long_key_omitted",true);continue;}
                fields.emplace_back(key,depth<1 || (!child.get_if<Object>() && !child.get_if<Array>())?Inventory(child,depth+1):Value("object/field; read by JSON pointer"));
            }
            return fields;
        }
        if(const auto* array=value.get_if<Array>())return Object{{"items",int64_t(array->size())}};
        if(const auto* string=value.get_if<std::string>();string && string->size()>240)return Object{{"bytes",int64_t(string->size())},{"preview",string->substr(0,Boundary(*string,160))}};
        return value;
    }
    const Source& Get(const std::string& id) const {
        for(const auto& source:sources_)if(source.id==id)return source;
        throw std::runtime_error("Unknown source_id. Inspect the current attachment/tool manifest; snapshots are conversation-local.");
    }
    static const Value& Pointer(const Value& root,const std::string& path) {
        const Value* current=&root;
        if(path.empty())return *current;
        if(path.front()!='/')throw std::runtime_error("path must be an RFC6901 JSON pointer");
        size_t start=1;
        while(true) {
            const auto end=path.find('/',start);const auto token=path.substr(start,end-start);
            std::string key;
            for(size_t i=0;i<token.size();++i) {
                if(token[i]!='~'){key+=token[i];continue;}
                if(++i>=token.size() || (token[i]!='0' && token[i]!='1'))throw std::runtime_error("Invalid JSON pointer escape");
                key+=token[i]=='0'?'~':'/';
            }
            if(const auto* object=current->get_if<Object>())current=Json::Find(*object,key);
            else if(const auto* array=current->get_if<Array>()) {
                size_t index=0;
                if(key.empty() || key.size()>9 || (key.size()>1 && key[0]=='0'))throw std::runtime_error("Invalid array index");
                for(char ch:key){if(ch<'0' || ch>'9')throw std::runtime_error("Invalid array index");index=index*10+static_cast<size_t>(ch-'0');}
                current=index<array->size()?&(*array)[index]:nullptr;
            }else current=nullptr;
            if(!current)throw std::runtime_error("JSON pointer does not exist");
            if(end==std::string::npos)return *current;
            start=end+1;
        }
    }
public:
    explicit ContextIndex(const std::atomic_bool& cancelled):cancelled_(cancelled){}
    static bool Owns(const std::string& name) {return name=="pogget_find_tools" || name=="pogget_search_context" || name=="pogget_read_context";}
    static Array Tools() {
        const auto string=[](const char* description){return Value(Object{{"type","string"},{"description",description}});};
        const auto integer=[](int maximum,int initial){return Value(Object{{"type","integer"},{"minimum",int64_t(0)},{"maximum",int64_t(maximum)},{"default",int64_t(initial)}});};
        const auto tool=[](const char* name,const char* description,Object fields,Array required){return Value(Object{{"name",name},{"description",description},{"inputSchema",Object{{"type","object"},{"properties",std::move(fields)},{"required",std::move(required)},{"additionalProperties",false}}}});};
        return {
            tool("pogget_find_tools","Discover permitted Pogget tools by literal name/keywords (space-separated words must all match). Empty query lists tools. Activates up to 4 exact contracts in the next request and returns their names; use offset/next_offset for more. The active contract window holds at most 12 discovered tools.",
                {{"query",string("Tool name or English keywords: flow schema, personalization, container, file, layout, organization")},{"offset",integer(10000,0)},{"limit",integer(4,4)}},{}),
            tool("pogget_search_context","Literal grep over immutable local tool/attachment snapshots. Returns bounded matching lines with RFC6901 JSON paths, byte offsets and pagination. No filesystem/network access. ASCII case-insensitive by default; other UTF-8 bytes match exactly. Omit source_id to search all snapshots.",
                {{"query",string("Nonempty literal text; not a regex")},{"source_id",string("Snapshot from tool/attachment manifest")},{"offset",integer(1000000,0)},{"limit",integer(40,20)},{"case_sensitive",Object{{"type","boolean"}}}},Array{"query"}),
            tool("pogget_read_context","Read only a selected RFC6901 JSON pointer or UTF-8 byte window in an immutable local snapshot. Empty path reads its raw JSON/text. Offset/next_offset are byte positions in that selected field; default 4096, maximum 8192 bytes. Continue only if needed.",
                {{"source_id",string("Exact source_id from a manifest or search hit")},{"path",string("RFC6901 pointer such as /structuredContent/modules/0 or /source; empty for whole snapshot")},{"offset",integer(16*1024*1024,0)},{"limit",integer(8192,4096)}},Array{"source_id"})};
    }
    void Restore(const std::vector<Message>& history) {
        for(size_t i=0;i<history.size();++i) {
            const auto& message=history[i];
            if(!message.localContent.empty())Add("tool/"+std::to_string(i),"saved tool result",message.localContent);
            for(size_t a=0;a<message.attachments.size();++a) {
                const auto& item=message.attachments[a];
                Add("attachment/"+std::to_string(i)+"/"+std::to_string(a),item.name,item.content);
            }
        }
    }
    void Add(std::string id,std::string name,std::string content) {
        if(content.size()>64*1024*1024-retainedBytes_)throw std::runtime_error("Local search snapshots exceed 64 MiB. Completed outcomes are retained; start a new conversation.");
        retainedBytes_+=content.size();sources_.push_back({std::move(id),std::move(name),std::move(content)});
    }
    std::string Retain(Message& message,size_t index,const std::string& name) {
        const auto full=message.text;
        // Small authoritative outcomes stay inline; large values are queried.
        if(full.size()<=4096)return full;
        const auto id="tool/"+std::to_string(index);
        message.localContent=full;Add(id,name,full);
        message.text=Serialize(Object{{"source_id",id},{"tool",name},{"bytes",int64_t(full.size())},
            {"isError",message.toolError},{"partial",true},{"fields",Inventory(Parse(full))},
            {"read_hint","Search by literal text or read the required JSON pointer; this manifest is not the full result."}});
        // Untrusted JSON can have wide nested objects and very long keys. Even
        // its inventory must stay bounded; the complete snapshot remains local.
        if(message.text.size()>8192)message.text=Serialize(Object{{"source_id",id},{"tool",name},{"bytes",int64_t(full.size())},
            {"isError",message.toolError},{"partial",true},{"inventory_omitted",true},
            {"read_hint","The field inventory exceeds 8192 bytes. Search this source or read a selected JSON pointer."}});
        return full;
    }
    Value Discover(const Value& args,const Array& catalog,Array& active) const {
        const auto query=Fold(Text(args,"query"));
        if(query.size()>256)throw std::runtime_error("Tool query exceeds 256 bytes");
        const auto offset=Number(args,"offset",0,10000),limit=Number(args,"limit",4,4);
        if(!limit)throw std::runtime_error("limit must be positive");
        Array found;size_t matched=0;
        for(const auto& tool:catalog) {
            CheckCancelled(cancelled_);
            const auto haystack=Fold(String(At(tool,"name"))+" "+String(At(tool,"description")));
            bool matches=true;size_t pos=0;
            while(pos<query.size()) {
                const auto end=query.find(' ',pos);const auto word=query.substr(pos,end-pos);
                if(!word.empty() && haystack.find(word)==std::string::npos){matches=false;break;}
                if(end==std::string::npos)break;pos=end+1;
            }
            if(!matches)continue;
            if(matched++<offset)continue;
            if(found.size()>=limit)return Object{{"tools",std::move(found)},{"has_more",true},{"next_offset",int64_t(offset+limit)}};
            const auto name=String(At(tool,"name"));
            const auto description=String(At(tool,"description"));
            found.emplace_back(Object{{"name",name},{"description",description.substr(0,Boundary(description,240))},{"contract_available_next_request",true}});
            if(std::none_of(active.begin(),active.end(),[&](const auto& item){return String(At(item,"name"))==name;})) {
                const auto evictable=[](const auto& item){const auto n=String(At(item,"name"));return !Owns(n) && n!="pogget_list_containers" && n!="pogget_get_desktop_layout";};
                if(std::count_if(active.begin(),active.end(),evictable)>=12)active.erase(std::find_if(active.begin(),active.end(),evictable));
                active.push_back(tool);
            }
        }
        return Object{{"tools",std::move(found)},{"has_more",false}};
    }
    Value Read(const Value& args) const {
        CheckCancelled(cancelled_);
        const auto& source=Get(Text(args,"source_id"));const auto path=Text(args,"path");
        std::string text=source.text;
        if(!path.empty()) {const auto root=Parse(text);const auto& field=Pointer(root,path);text=field.get_if<std::string>()?String(field):Serialize(field);}
        auto offset=Number(args,"offset",0,16*1024*1024);const auto limit=Number(args,"limit",4096,8192);
        if(!limit || offset>text.size())throw std::runtime_error("Invalid read range");
        offset=Boundary(text,offset);const auto end=Boundary(text,(std::min)(text.size(),offset+limit));
        if(end==offset && offset<text.size())throw std::runtime_error("limit is too small for the next UTF-8 character");
        return Object{{"source_id",source.id},{"path",path},{"offset",int64_t(offset)},{"text",text.substr(offset,end-offset)},
            {"bytes",int64_t(text.size())},{"has_more",end<text.size()},{"next_offset",int64_t(end)}};
    }
    Value Search(const Value& args) const {
        auto query=Text(args,"query");if(query.empty() || query.size()>256)throw std::runtime_error("query must contain 1..256 UTF-8 bytes");
        const auto sourceId=Text(args,"source_id");if(!sourceId.empty())Get(sourceId);
        bool sensitive=false;if(const auto* flag=At(args,"case_sensitive").get_if<bool>())sensitive=*flag;
        else if(!At(args,"case_sensitive").get_if<std::nullptr_t>())throw std::runtime_error("case_sensitive must be a boolean");
        if(!sensitive)query=Fold(query);
        const auto offset=Number(args,"offset",0,1000000),limit=Number(args,"limit",20,40);
        if(!limit)throw std::runtime_error("limit must be positive");
        Array matches;size_t seen=0,bytes=0;bool more=false;
        for(const auto& source:sources_) {
            if(!sourceId.empty() && source.id!=sourceId)continue;
            const auto visitText=[&](const std::string& text,const std::string& path) {
                size_t start=0,line=1;
                while(start<=text.size() && !more) {
                    CheckCancelled(cancelled_);
                    const auto stop=text.find('\n',start);const auto end=stop==std::string::npos?text.size():stop;
                    const auto original=text.substr(start,end-start);const auto scan=sensitive?original:Fold(original);
                    const auto hit=scan.find(query);
                    if(hit!=std::string::npos || (sensitive?path:Fold(path)).find(query)!=std::string::npos) {
                        if(seen++>=offset) {
                            if(matches.size()>=limit || bytes>10000){more=true;break;}
                            const auto excerptStart=Boundary(original,hit==std::string::npos || hit<120?0:hit-120);
                            const auto excerptEnd=Boundary(original,(std::min)(original.size(),excerptStart+320));
                            auto row=Value(Object{{"source_id",source.id},{"path",path},{"line",int64_t(line)},
                                {"offset",int64_t(start+excerptStart)},{"text",original.substr(excerptStart,excerptEnd-excerptStart)},
                                {"line_truncated",excerptStart!=0 || excerptEnd<original.size()}});
                            const auto rowBytes=Serialize(row).size();
                            if(rowBytes>11000)throw std::runtime_error("Matching JSON path is too long. Read the raw source by byte windows.");
                            if(bytes+rowBytes>11000){more=true;break;}
                            bytes+=rowBytes;matches.push_back(std::move(row));
                        }
                    }
                    if(stop==std::string::npos)break;start=stop+1;++line;
                }
            };
            Value root;Json::Error error;
            if(Json::Parse(source.text,root,error) && (root.get_if<Object>() || root.get_if<Array>())) {
                // Native MCP transports often duplicate structured data as one
                // escaped text block. Return the exact structured paths once.
                const auto& structured=At(root,"structuredContent");
                const auto duplicate=source.id.starts_with("tool/") && !structured.get_if<std::nullptr_t>()?Serialize(structured):std::string{};
                const auto walk=[&](auto&& self,const Value& value,const std::string& path)->void {
                    CheckCancelled(cancelled_);if(more)return;
                    if(!duplicate.empty() && path.starts_with("/content/") && path.ends_with("/text") && value.get_if<std::string>() && String(value)==duplicate)return;
                    if(const auto* object=value.get_if<Object>())for(const auto& [key,child]:*object)self(self,child,path+"/"+Escape(key));
                    else if(const auto* array=value.get_if<Array>())for(size_t i=0;i<array->size();++i)self(self,(*array)[i],path+"/"+std::to_string(i));
                    else visitText(value.get_if<std::string>()?String(value):Serialize(value),path);
                };walk(walk,root,"");
            }else visitText(source.text,"");
            if(more)break;
        }
        const auto next=offset+matches.size();
        return Object{{"matches",std::move(matches)},{"has_more",more},{"next_offset",int64_t(next)}};
    }
};
} // namespace PoggetCore::Agent
#endif
