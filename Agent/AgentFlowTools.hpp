#pragma once
#ifdef POGGET_MCP
#include "AgentProtocol.hpp"
#include "../Storage/FlowCatalog.hpp"
#include "../Flow/FlowDataflow.hpp"
#include "../Flow/FlowTrust.hpp"

namespace PoggetCore::Agent {
// Agent-local capabilities deliberately omit execution and trust operations.
// They cannot be invoked by external MCP clients or used to grant trust.
class FlowTools final {
    Storage::FlowCatalog catalog_;
    Flow::FlowTrustStore trust_;
    std::map<std::string, Storage::FlowCatalogEntry> inspected_;
    std::optional<Storage::FlowDocument> editor_;
    bool dirty_ = false, schemaRead_ = false;
    std::function<void(const Storage::FlowDocument&)> written_;

    static void Check(const Storage::FlowStorageResult& result) {
        if (!result) throw std::runtime_error(result.path + ": " + result.message);
    }
    static Value Document(const Storage::FlowDocument& document) {
        std::string json; Check(Storage::SerializeFlowJson(document, json)); return Parse(json);
    }
    Storage::FlowCatalogEntry Find(const std::string& id) const {
        if (id.empty() || id.size() > 256) throw std::runtime_error("A valid flow_id is required. List flows first.");
        auto scan = catalog_.Scan(); Check(scan.status);
        std::optional<Storage::FlowCatalogEntry> found;
        for (const auto& entry : scan.entries) {
            if (entry.state != Storage::FlowCatalogEntryState::ready || entry.document.id != id) continue;
            if (found) throw std::runtime_error("Ambiguous Flow ID. Resolve duplicate installed definitions first.");
            found = entry;
        }
        if (!found) throw std::runtime_error("Flow not found. List flows again; never guess IDs or file paths.");
        return *found;
    }
    static void ValidateNode(const Storage::FlowNode& node, const std::string& path,
        bool trigger, std::size_t loopDepth = 0) {
        const auto* descriptor = Flow::FindModule(node.type);
        if (!descriptor || node.version != 1) throw std::runtime_error(path + ": unsupported module or version");
        const bool isTrigger = descriptor->kind == Flow::ModuleKind::manualTrigger ||
            descriptor->kind == Flow::ModuleKind::automaticTrigger;
        if (isTrigger != trigger) throw std::runtime_error(path + ": trigger/action module is in the wrong position");
        const auto valid = Flow::ValidateModule(node, path);
        if (!valid) throw std::runtime_error(valid.path + ": " + valid.message);
        if (node.type == Flow::ControlBreak && !loopDepth) throw std::runtime_error(path + ": break requires a loop");
        for (const auto& [branch, nodes] : node.branches)
            for (std::size_t i = 0; i < nodes.size(); ++i)
                ValidateNode(nodes[i], path + ".branches." + branch + "[" + std::to_string(i) + "]",
                    false, loopDepth + (node.type == Flow::ControlLoop ? 1 : 0));
    }
    static Storage::FlowNode Example(std::string_view type) {
        Storage::FlowNode node; node.id = "step1"; node.type = type;
        using namespace Flow;
        if (type == TriggerDirectory) node.parameters = {{"path","C:\\Example"},{"event","created"},{"intervalMs",int64_t(2600)}};
        else if (type == TriggerContainer) node.parameters = {{"containerId","clipboard"},{"event","added"},{"intervalMs",int64_t(2600)}};
        else if (type == TriggerSchedule) node.parameters = {{"hour",int64_t(9)},{"minute",int64_t(0)}};
        else if (type == TriggerInterval) node.parameters = {{"intervalMs",int64_t(2600)},{"safeTimer",true}};
        else if (type == ActionMoveFile) node.parameters = {{"source","C:\\Example\\file.txt"},{"destinationDirectory","C:\\Archive"}};
        else if (type == ActionMapFile) node.parameters = {{"source","C:\\Example\\file.txt"},{"containerId","clipboard"},{"insertPosition","end"}};
        else if (type == ActionRegexRename) node.parameters = {{"source","C:\\Example\\file.txt"},{"pattern","^"},{"replacement","Archived-"}};
        else if (type == ActionReadText) node.parameters = {{"source","C:\\Example\\file.txt"},{"maximumBytes",int64_t(32768)}};
        else if (type == ControlIf) { node.parameters = {{"left","example"},{"operation","equals"},{"right","example"}}; node.branches = {{"then",{}},{"else",{}}}; }
        else if (type == ControlLoop) { node.parameters = {{"mode","for"},{"variable","i"},{"start","1"},{"end","3"},{"step","1"},{"maxIterations",int64_t(100)}}; node.branches = {{"body",{}}}; }
        else if (type == ActionSetVariable) node.parameters = {{"name","value"},{"value","1"},{"valueType","number"}};
        else if (type == InteractionTip) node.parameters = {{"title","Flow"},{"message","Hello"},{"mode","yesNo"}};
        else if (type == ActionCreateContainer) node.parameters = {{"name","Example"},{"mode","ordinary"}};
        else if (type == ActionRenameContainer) node.parameters = {{"containerId","clipboard"},{"name","Example"}};
        else if (type == ActionSetContainer) node.parameters = {{"containerId","clipboard"},{"y","200"}};
        else if (type == ActionRunProgram) node.parameters = {{"commandLine","notepad.exe"},{"wait",false}};
        else if (type == ActionCalculate) node.parameters = {{"formula","1 + 2"}};
        else if (type == ActionGetDisplayInfo) node.parameters = {{"monitor","primary"}};
        else if (type == ActionGetTime) node.parameters = {{"timezone","local"}};
        else if (type == ActionGetContainer) node.parameters = {{"by","id"},{"query","clipboard"}};
        return node;
    }
    static std::string ValueType(Flow::FlowValueType type) {
        switch (type) { case Flow::FlowValueType::file: return "file";
        case Flow::FlowValueType::number: return "number";
        case Flow::FlowValueType::boolean: return "boolean"; default: return "text"; }
    }
    Value Schema() {
        Array modules;
        for (const auto& descriptor : Flow::Modules) {
            Array fields, inputs, outputs;
            for (const auto& field : Flow::DescribeModuleFields(descriptor.type))
                fields.emplace_back(Object{{"id",std::string(field.id)},{"required",field.required},
                    {"max_bytes",int64_t(field.maximumBytes)}});
            const auto example = Example(descriptor.type);
            for (const auto& input : Flow::DescribeFlowInputs(descriptor.type))
                inputs.emplace_back(Object{{"id",std::string(input.id)},{"type",ValueType(input.valueType)}});
            for (const auto& output : Flow::DescribeFlowOutputs(example))
                outputs.emplace_back(Object{{"id",output.portId},{"type",ValueType(output.valueType)},
                    {"scope",output.scope == Flow::FlowPortScope::following ? "following" :
                        output.scope == Flow::FlowPortScope::thenBranch ? "then" : "else"}});
            modules.emplace_back(Object{{"type",std::string(descriptor.type)},{"meaning",std::string(descriptor.displayName)},
                {"position",Flow::IsManualTrigger(descriptor.type) || Flow::IsAutomaticTrigger(descriptor.type) ? "trigger" : "action"},
                {"fields",std::move(fields)},{"inputs",std::move(inputs)},{"outputs",std::move(outputs)},
                {"example",Storage::FlowDetail::EncodeNode(example)}});
        }
        Storage::FlowDocument sample; sample.id = "new-unique-flow-id"; sample.name = "Example"; sample.enabled = false;
        sample.trigger = Example(Flow::TriggerManual); sample.trigger->id = "trigger";
        sample.actions.push_back(Example(Flow::ActionCalculate));
        sample.actions.back().id="calculate";
        sample.actions.back().variableAliases={{"result","total"}};
        auto prompt=Example(Flow::InteractionTip);prompt.id="show-total";
        prompt.parameters={{"message","${total}"},{"mode","yesNo"}};sample.actions.push_back(prompt);
        auto mutableSample=sample;mutableSample.id="mutable-variable-example";
        mutableSample.actions.front().variableAliases={{"result","calculation_value"}};
        auto variable=Example(Flow::ActionSetVariable);variable.id="store-total";
        variable.parameters={{"name","total"},{"value","${calculation_value}"},{"valueType","number"}};
        mutableSample.actions.insert(mutableSample.actions.begin()+1,std::move(variable));
        return Object{{"modules",std::move(modules)},{"document_example",Document(sample)},
            {"mutable_variable_example",Document(mutableSample)},
            {"rules","Preserve existing node IDs, portAliases, variableAliases and extension data when editing. "
                "New flow/node IDs may be chosen uniquely; existing container/file IDs and actual paths must be inspected or supplied by the user. "
                "Examples are syntax illustrations, not real file paths. Parameters are strings unless examples show integers/booleans. "
                "inputs maps input IDs to {nodeId,portId} of a preceding in-scope output. "
                "variableAliases maps output port IDs to unique readable names; use ${name} in expression-enabled parameters. "
                "To name a calculated result total, set calculate.variableAliases={result:total} and use ${total} in the next prompt; no set-variable block is needed. "
                "To copy a result into mutable storage, alias calculate.result as calculation_value, then set-variable name=total,value=${calculation_value},valueType=number. "
                "Set-variable value accepts preceding in-scope output references. Never replace a requested computed value with a placeholder constant. "
                "Keep references within their scope, never forward or to disabled nodes. Operations expose success as a boolean; "
                "use a readable xxx_results_bool alias. Set-variable uses its name for the value output. "
                "If requires then and else branches; loops require body; break is valid only inside a loop. "
                "Conditions: left=file.path/file.name/file.extension/file.exists or input.text/input.boolean/input.number with the matching input binding; "
                "operation=exists/equals/notEquals/contains/matches/isTrue/greater/less/greaterOrEqual/lessOrEqual; right is a string. "
                "Directory event=any/created/removed/modified; container event=any/added/removed; monitor intervals 2600..1560000 in multiples of 2600. "
                "Timed loop intervalMs=10..86400000; schedule hour=0..23, minute=0..59. "
                "Container mode ordinary=references, physical=managed default folder, mapped=existing targetDirectory; layer=bottom/normal/top. "
                "Move requires exactly one destinationContainerId or destinationDirectory. Mapping insertPosition=end/beginning. "
                "Regex excludes grouping/backreferences/nested constructs. Prompt mode=yesNo/selection/input; options use |, input requires a label. "
                "Loop mode=while (condition) or for (variable/start/end/step strings); maxIterations integer 1..1000000. "
                "container.set is a general one-shot geometry operation, not an animation engine. "
                "Its x,y,width,height accept numeric formulas or typed numeric inputs (one source per field); omitted fields are retained. "
                "Bind container to an inspected info.container id, and numeric inputs to preceding calculate/variable/information number outputs. "
                "coordinateMode=absolute (default) uses physical screen pixels; relative adds x/y to the current live position; width/height always denote absolute sizes. "
                "persist=true (default) saves once after a successful update; persist=false changes only live bounds, suitable for frequent updates. "
                "It outputs the actual id,x,y,w,h plus success/error; geometry outputs have no numeric value on failure. Native locks, grouping and monitor bounds are enforced. "
                "No automatic motion, centering, easing or restoration is hidden inside this block. Compose behavior from triggers, state, time, formulas, conditions and position blocks. "
                "info.time timestamp is Unix seconds, timestampMs is Unix milliseconds, monotonicMs is increasing runtime milliseconds for duration calculations. "
                "calculate supports +,-,*,/,%,^,pi,e and abs,round,floor,ceil,sqrt,sin,cos,log,min,max,pow,clamp. sin/cos use radians. "
                "Set-variable name denotes typed mutable storage: scope=run (default) resets each trigger; scope=flow retains values between triggers in memory for this Flow only. "
                "operation=assign (default) evaluates and writes on every visit; initialize uses the supplied value only if the named storage does not exist yet. "
                "Reassignment must keep the variable type and scope; all references to that mutable variable observe updates, including inside loops. "
                "Flow state resets on definition changes, disable, trust loss, removal, runtime reconfiguration or restart; it is not persisted. "
                "Use state when a calculation needs a stable earlier value or an accumulated counter across events. Reading live geometry on each event gives the current value, not the initial value. "
                "Timed triggers with safeTimer=false use an independent 10ms-or-longer cadence without blocking other Flows; safeTimer=true uses the shared 2600ms pulse. "
                "Logic loops are bounded computation within one execution, not timers; no sleep or background motion exists in a logic loop. "
                "Boolean values must be true/false,yes/no,1/0; invalid variable assignment stops execution. "
                "Only save tools persist artifacts. All AI writes are disabled and require manual trust before running. Saving is not execution."}};
    }
public:
    explicit FlowTools(std::filesystem::path root,
        std::optional<Storage::FlowDocument> editor = {}, bool dirty = false,
        std::function<void(const Storage::FlowDocument&)> written = {})
        : catalog_(root), trust_(std::move(root)), editor_(std::move(editor)), dirty_(dirty), written_(std::move(written)) {}

    static Array Tools() {
        const Value id(Object{{"type","string"},{"description","Exact ID from list/read; omit to read the currently open Flow."}});
        const Value document(Object{{"type","object"},{"description","Complete pogget.flow document following pogget_flow_schema, including id and revision. Preserve existing metadata, aliases and extension fields."}});
        const auto tool = [](const char* name, const char* description, Object properties, Array required) -> Value {
            return Object{{"name",name},{"description",description},{"inputSchema",Object{{"type","object"},
                {"properties",std::move(properties)},{"required",std::move(required)},{"additionalProperties",false}}}};
        };
        return {
            tool("pogget_flow_list","List installed Flow summaries and current editor ID. Read a Flow before explaining or editing it.",
                {{"offset",Object{{"type","integer"},{"minimum",int64_t(0)}}}},{}),
            tool("pogget_flow_read","Read the complete saved Flow and current editor draft, if applicable. Required before editing an existing Flow.",{{"flow_id",id}},{}),
            tool("pogget_flow_schema","Read authoritative native block meanings, parameter examples, input/output ports and reference/branch rules. Call in EVERY user request before authoring or editing, including follow-up edits; a prior conversation turn does not satisfy this requirement.",{},{}),
            tool("pogget_flow_create","Validate and save a NEW disabled, untrusted Flow. Choose a unique document.id and node IDs; revision must be 0. Returns an artifact button in chat. Never executes.",{{"document",document}},{"document"}),
            tool("pogget_flow_update","Validate and replace an existing inspected Flow. Preserve id and inspected revision. Rejects concurrent edits or unsaved editor changes. Disables it and requires trust again. Returns a chat artifact.",{{"document",document}},{"document"})
        };
    }
    static bool Owns(std::string_view name) {
        return name=="pogget_flow_list" || name=="pogget_flow_read" || name=="pogget_flow_schema" ||
            name=="pogget_flow_create" || name=="pogget_flow_update";
    }

    Value Call(const std::string& name, const Value& arguments) {
        if (!arguments.get_if<Object>()) throw std::runtime_error("Flow tool arguments must be an object");
        for (const auto& [key,value] : *arguments.get_if<Object>()) {
            const bool allowed = (name == "pogget_flow_list" && key == "offset") ||
                (name == "pogget_flow_read" && key == "flow_id") ||
                ((name == "pogget_flow_create" || name == "pogget_flow_update") && key == "document");
            if (!allowed) throw std::runtime_error("Unknown Flow tool argument: " + key);
            if (key == "flow_id" && (!value.get_if<std::string>() || String(value).empty()))
                throw std::runtime_error("flow_id must be a nonempty string, or omit it for the current editor");
        }
        if (name == "pogget_flow_schema") { auto result = Schema(); schemaRead_ = true; return result; }
        if (name == "pogget_flow_list") {
            auto scan = catalog_.Scan(); Check(scan.status);
            int64_t offset = 0;
            if (const auto* value = Json::Find(*arguments.get_if<Object>(),"offset")) {
                const auto* number = value->get_if<int64_t>();
                if (!number || *number < 0) throw std::runtime_error("offset must be a nonnegative integer"); offset = *number;
            }
            Array entries;
            const auto start = (std::min)(static_cast<uint64_t>(offset),static_cast<uint64_t>(scan.entries.size()));
            const auto end = (std::min)(scan.entries.size(),static_cast<size_t>(start)+50);
            for (auto i = static_cast<size_t>(start); i < end; ++i) {
                const auto& entry = scan.entries[i];
                if (entry.state != Storage::FlowCatalogEntryState::ready) continue;
                entries.emplace_back(Object{{"id",entry.document.id},{"name",entry.document.name},
                    {"revision",entry.document.revision},{"enabled",entry.document.enabled}});
            }
            return Object{{"flows",std::move(entries)},{"current_flow_id",editor_ ? editor_->id : ""},
                {"editor_dirty",dirty_},{"has_more",end < scan.entries.size()},{"next_offset",int64_t(end)}};
        }
        if (name == "pogget_flow_read") {
            auto id = String(At(arguments,"flow_id")); if (id.empty() && editor_) id = editor_->id;
            auto entry = Find(id);
            Value result(Object{{"document",Document(entry.document)},{"trusted",trust_.Inspect(entry.path,id).trusted()},
                {"editor_dirty",editor_ && editor_->id == id && dirty_}});
            if (editor_ && editor_->id == id && dirty_) result.get_if<Object>()->emplace_back("editor_document",Document(*editor_));
            // Do not permit a save after an oversized read the model never received.
            if (Serialize(result).size() > MaxText - 4096) throw std::runtime_error("Flow is too large for the agent; edit it in the Flow editor.");
            inspected_[id] = std::move(entry); return result;
        }
        if (name != "pogget_flow_create" && name != "pogget_flow_update") throw std::runtime_error("Unknown Flow tool");
        if (!schemaRead_) throw std::runtime_error("Call pogget_flow_schema in this user request before authoring Flow blocks, even if it was read in a previous conversation turn. Then retry this save.");
        Storage::FlowDocument document;
        const auto bytes = Serialize(At(arguments,"document"));
        if (bytes.size() > MaxText / 2) throw std::runtime_error("Flow exceeds the agent editing size limit");
        Check(Storage::ParseFlowJson(bytes,document));
        if (document.name.find_first_not_of(" \t\r\n") == std::string::npos) throw std::runtime_error("Flow name cannot be blank");
        if (!document.trigger || !document.trigger->enabled) throw std::runtime_error("Flow needs an enabled trigger");
        ValidateNode(*document.trigger,"$.trigger",true);
        for (std::size_t i = 0; i < document.actions.size(); ++i) ValidateNode(document.actions[i],"$.actions["+std::to_string(i)+"]",false);
        const auto dataflow = Flow::ValidateFlowDataflow(document);
        if (!dataflow) throw std::runtime_error(dataflow.path + ": " + dataflow.message);
        document.enabled = false;
        std::filesystem::path installed;
        if (name == "pogget_flow_create") {
            if (document.revision != 0) throw std::runtime_error("New Flow revision must be 0");
            auto scan = catalog_.Scan(); Check(scan.status);
            for (const auto& entry : scan.entries) if (entry.document.id == document.id)
                throw std::runtime_error("Flow ID already exists. Read it and use update; do not retry creation with a different ID.");
            std::string error;
            if (!trust_.Forget(document.id,error)) throw std::runtime_error("Could not revoke previous Flow trust: " + error);
            Check(catalog_.CreateManaged(document,installed));
        } else {
            const auto found = inspected_.find(document.id);
            if (found == inspected_.end()) throw std::runtime_error("Read this Flow in the current request before editing.");
            if (editor_ && editor_->id == document.id && dirty_) throw std::runtime_error("The Flow editor has unsaved changes. Save or discard them in the editor before asking the agent to modify this Flow.");
            // A revision bump and disabled state invalidate the old fingerprint;
            // do not renew trust, even when the original document was trusted.
            installed = found->second.path;
            Check(catalog_.ReplaceDocumentManaged(installed,found->second.document,document,&document));
        }
        inspected_[document.id] = {installed,document,Storage::FlowCatalogEntryState::ready,{}};
        bool refreshPending = false;
        try { if (written_) written_(document); }
        catch (...) { refreshPending = true; } // A notification failure cannot undo a committed write.
        return Object{{"saved",true},{"flow_id",document.id},{"name",document.name},{"revision",document.revision},
            {"enabled",false},{"requires_trust",true},{"refresh_pending",refreshPending},
            {"message","Saved. Open the Flow artifact to inspect and manually trust it before running."}};
    }
    // Compose with the permission-checked native MCP dispatcher. Errors become
    // tool results so the model can repair invalid parameters without a replay.
    std::string Route(const std::string& raw, const Rpc& native = {}) {
        const auto request = Parse(raw);
        const auto method = String(At(request,"method"));
        if (method == "tools/list") {
            Array tools = Tools();
            if (native) {
                const auto response = Parse(native(raw));
                const auto* list = At(At(response,"result"),"tools").get_if<Array>();
                if (!list) throw std::runtime_error("Could not load native MCP tools");
                // The in-app Agent uses one Flow contract with editor-aware writes.
                // Alternate native MCP Flow contracts must not compete with it.
                std::set<std::string> names;
                for(const auto& tool:tools) names.insert(String(At(tool,"name")));
                for(const auto& tool:*list) {
                    const auto name=String(At(tool,"name"));
                    if(name=="pogget_list_flow_modules" || name=="pogget_list_flows" || name=="pogget_get_flow" ||
                        name=="pogget_validate_flow" || name=="pogget_create_flow" || name=="pogget_update_flow")continue;
                    if(!name.empty() && names.insert(name).second)tools.push_back(tool);
                }
            }
            return Serialize(Object{{"jsonrpc","2.0"},{"id",At(request,"id")},{"result",Object{{"tools",std::move(tools)}}}});
        }
        const auto& params = At(request,"params"); const auto name = String(At(params,"name"));
        if (method == "tools/call" && Owns(name)) {
            Value payload; bool failed = false;
            try { payload = Call(name,At(params,"arguments")); }
            catch (const std::exception& error) { failed = true; payload = Object{{"message",error.what()}}; }
            Value result(Object{{"isError",failed},{"content",Array{Object{{"type","text"},
                {"text",failed ? Serialize(payload) : "Flow tool completed. The authoritative result is in structuredContent."}}}},
                {"structuredContent",std::move(payload)}});
            return Serialize(Object{{"jsonrpc","2.0"},{"id",At(request,"id")},{"result",std::move(result)}});
        }
        if (native) return native(raw);
        throw std::runtime_error("Native MCP tool is unavailable");
    }
};
} // namespace PoggetCore::Agent
#endif
