#pragma once

#ifdef POGGET_MCP

#include "McpProtocol.hpp"
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <vector>

namespace PoggetCore::MCP {

    enum class Access { read, write, destructive };

    struct Policy {
        bool allowRead = false;
        bool allowWrite = false;
        bool allowDestructive = false;
    };

    struct Operation {
        const char* name;
        const char* description;
        Access access;
        std::vector<std::string_view> required;
        std::vector<std::string_view> optional{};
    };

    struct FileIdentity {
        int index = -1;
        std::string path;
    };

    inline std::string MakeFileId(int index, std::string_view path) {
        return std::to_string(index) + ":" + std::string(path);
    }

    inline bool ParseFileId(std::string_view fileId, FileIdentity& output) {
        const auto separator = fileId.find(':');
        if (separator == std::string_view::npos || separator == 0 ||
            separator + 1 == fileId.size()) return false;
        int index = -1;
        const auto parsed = std::from_chars(fileId.data(),
            fileId.data() + separator, index);
        if (parsed.ec != std::errc{} || parsed.ptr != fileId.data() + separator ||
            index < 0) return false;
        output.index = index;
        output.path.assign(fileId.substr(separator + 1));
        return true;
    }

    inline const std::array<Operation, 37> Operations = {{
        { "pogget_personalization_schema", "Read the current theme/palette, authoritative Vina language, native layout, repeat/grid/item facts, background decoration, stable/seeded random, live state, executable examples and isolated visual preview workflow BEFORE writing style source.", Access::read, {} },
        { "pogget_preview_personalization_preset", "For image-capable clients: render an inspected saved preset on an owned temporary container with synthetic icons, return a PNG, then automatically delete that container and samples. No user files or desktop screenshots. Inspect actual image quality; success means rendering/cleanup, not an aesthetic pass. Neutral backdrop; compositor effects require separate review.", Access::write, { "preset_name", "expected_fingerprint" }, { "preview_view", "preview_width", "preview_height" } },
        { "pogget_list_personalization_presets", "List installed Vina personalization preset names. Read the target container and its actual preset before editing.", Access::read, {} },
        { "pogget_read_personalization_preset", "Read editable Vina source, SHA256 fingerprint and depends_on. A dependent source is its small delta, not the inherited full source: also read depends_on before overriding inherited paths. Required before edits or new presets. Never invent preset contents.", Access::read, { "preset_name" } },
        { "pogget_validate_personalization_preset", "Resolve Preset.dependsOn and validate the composed Vina source without saving or applying. Prefer dependency declarations plus minimal overrides/additions. Reports syntax, dependency, reference, type, action and layout errors.", Access::read, { "source" } },
        { "pogget_create_personalization_preset", "Create a NEW preset. Prefer source containing Preset { dependsOn: \"<inspected independent base>\" } plus ONLY overrides/additions. copy_from and expected_fingerprint identify the inspected original, even when source is a small delta. If the original is dependent, preserve its existing delta and same base; no dependency chains. Use a standalone copy only for explicitly requested independence or changes inheritance cannot express. source OR exact unique edits/append_source are accepted. Never overwrites or applies; use set_container_personalization afterwards.", Access::write, { "preset_name", "copy_from", "expected_fingerprint" }, { "source", "edits", "append_source" } },
        { "pogget_update_personalization_preset", "Edit an inspected preset using expected_fingerprint. For dependent presets, preserve Preset.dependsOn and edit only the delta; inherited properties are overridden in that delta. Supply source OR exact unique edits/append_source. Rejects stale source and unsaved editor changes. Shared users receive updates; create a separate dependency delta for container-only isolation.", Access::write, { "preset_name", "expected_fingerprint" }, { "source", "edits", "append_source" } },
        { "pogget_get_container_personalization", "Read a live container's effective preset, inheritance, fingerprint, source and editor state before changing personalization. Also reports live header and custom-element bounds for verification.", Access::read, { "container_id" } },
        { "pogget_change_personalization_state", "Set, toggle or reset one declared instance state variable. Read the container first; supply its applied fingerprint and state revision. Changes are session-only, isolated to this container; hovered/hoverProgress and native settings are read-only here. set requires state_value; toggle requires boolean state; reset restores the declared default.", Access::write, { "container_id", "expected_fingerprint", "expected_state_revision", "state_path", "state_operation" }, { "state_value" } },
        { "pogget_set_container_personalization", "Apply a validated saved preset to ONE inspected container. Requires its current expected_preset and the new preset's expected_fingerprint. Preserves inherited values as a local snapshot; leaves global settings unchanged. Returns persisted/applied status; read back to verify.", Access::write, { "container_id", "preset_name", "expected_preset", "expected_fingerprint" } },
        { "pogget_list_flow_modules", "Read the installed Flow block catalog, parameter contracts, typed input/output ports, branch rules and native JSON examples. Read before authoring; never invent block types or parameters.", Access::read, {} },
        { "pogget_list_flows", "List installed Flows with stable IDs, revisions, enabled and trust state. Use offset/limit for paging.", Access::read, {}, { "offset", "limit" } },
        { "pogget_get_flow", "Read a complete installed Flow definition and its fingerprint before explaining, modifying or optimizing it. Names are not IDs.", Access::read, { "flow_id" } },
        { "pogget_validate_flow", "Validate a native Flow document without saving or executing. Checks supported blocks, parameters, typed ports, branches and variable scope. Returns precise error paths.", Access::read, { "document" } },
        { "pogget_create_flow", "Create a validated Flow document with a new unique ID. Always saved disabled and untrusted. Returns an artifact displayed in chat. Only the user can trust and run it.", Access::write, { "document" } },
        { "pogget_update_flow", "Replace an installed Flow with a validated full document. First get_flow; preserve its ID and unrelated blocks/metadata. Requires the exact revision and fingerprint read. Refuses unsaved editor changes and concurrent changes. Always disables and requires fresh user trust, including previously trusted Flows. Does not execute.", Access::write, { "flow_id", "expected_revision", "expected_fingerprint", "document" } },
        { "pogget_list_containers", "List available Pogget containers and their stable IDs.", Access::read, {} },
        { "pogget_list_files", "List files belonging to one container.", Access::read, { "container_id" } },
        { "pogget_create_container", "Create a container with optional initial geometry, layout and style. New MCP containers default to the desktop bottom layer; use layout.layer for normal/topmost. Set layout.sort_mode before importing to keep added files sorted. ordinary maps files; mapped displays an existing directory; physical creates a native managed folder under target_directory or the configured root.", Access::write, { "name", "mode" }, { "target_directory", "geometry", "layout", "style" } },
        { "pogget_create_containers", "Create up to 64 containers with geometry, layout and style in one call. Returns ordered per-item results; successful items remain on failure. stop_on_error defaults to true.", Access::write, { "containers" }, { "stop_on_error" } },
        { "pogget_delete_container", "Remove a container and its mappings; keep physical files unchanged.", Access::destructive, { "container_id" } },
        { "pogget_rename_container", "Rename a container.", Access::write, { "container_id", "name" } },
        { "pogget_set_container_style", "Update supported style properties of a container.", Access::write, { "container_id", "style" } },
        { "pogget_delete_file", "Delete a file owned by a container.", Access::destructive, { "container_id", "file_id" } },
        { "pogget_move_file", "Move a file between containers.", Access::write, { "source_container_id", "file_id", "destination_container_id" } },
        { "pogget_copy_file", "Copy a file between containers.", Access::write, { "source_container_id", "file_id", "destination_container_id" } },
        { "pogget_get_desktop_layout", "Get monitor work areas, current window geometry, docking state and on-screen expanded bounds in screen pixels, sorting, icon spacing and layer. docking.enabled means native edge auto-hide: off-screen geometry is intentional, not an anomaly. Preserve docks during general organization; plan using docking.expanded_geometry/full_expanded_geometry and honor geometry_editable. Negative coordinates may belong to another monitor. Desktop organization should use the desktop bottom layer for ordinary containers.", Access::read, {} },
        { "pogget_set_container_geometry", "Move and resize an expanded, unlocked standalone container. Coordinates and sizes are visual bounds in screen pixels; the rectangle must fit a monitor work area. Native edge-docked containers are intentionally off-screen and cannot be moved here. Preserve their docking unless the user requested a normal position; then explicitly undock, re-read layout and move.", Access::write, { "container_id", "geometry" } },
        { "pogget_set_container_docking", "Reveal, retract or undock an existing native edge-docked container, only when requested by the user. Read desktop layout first. Reveal/retract retain docking and native pointer auto-hide; animations complete asynchronously, so re-read to verify. Undock restores the on-screen expanded bounds and persists the change, after which geometry can be adjusted. Never use this to repair intentional off-screen docking. Does not create new docks.", Access::write, { "container_id", "dock_action" } },
        { "pogget_set_container_layout", "Set native file sorting, grid/list view, icon size/spacing and desktop/normal/topmost layer. Reorders existing files immediately; later imports follow this sort mode. Omitted fields keep their values. Locked or free-grid containers require user intervention; layer changes require an expanded standalone container.", Access::write, { "container_id", "layout" } },
        { "pogget_set_container_layouts", "Set sorting, view, icon size/spacing and layer for up to 64 existing containers in one call, before or after a batch import. Validates all targets before changes. Ordered per-item results report partial effects; stop_on_error defaults to true.", Access::write, { "layouts" }, { "stop_on_error" } },
        { "pogget_inspect_directory", "Inspect immediate directory entries without changing files. Returns a bounded snapshot with entry IDs. Continue pages using directory_id and offset; re-inspect expired or changed snapshots.", Access::read, { "path" }, { "directory_id", "offset", "limit" } },
        { "pogget_request_organization_decision", "Request approval to map or move inspected files. Uses native PopSelection unless the user enabled automatic approval locally. action specifies the automatic choice; otherwise mapping is preferred when available. Cancellation authorizes nothing.", Access::write, { "directory_id", "entry_ids", "destination_container_ids" }, { "action" } },
        { "pogget_import_file", "Import one approved inspected file. The user decision fixes mapping versus moving; an Agent cannot override it. Physical moves return an operation_id; poll pogget_get_operation for the authoritative result. Never retry uncertain operations blindly.", Access::write, { "decision_id", "entry_id", "destination_container_id" } },
        { "pogget_import_files", "Import up to 256 approved files in one call. Each destination automatically arranges new files using its current layout.sort_mode; set layouts before importing if needed. Physical moves execute sequentially and return one aggregate operation_id. Item results follow request order, independently of visual sorting. Successful items remain on failure; stop_on_error defaults to true.", Access::write, { "decision_id", "items" }, { "stop_on_error" } },
        { "pogget_organize_files", "Approve and execute up to 256 file assignments in one call. Each assignment specifies entry_id and map_container_id and/or move_container_id. One PopSelection chooses map or move unless automatic approval is enabled locally. Every entry must have a destination for the selected action. Poll one aggregate operation_id for physical moves.", Access::write, { "directory_id", "assignments" }, { "action", "stop_on_error" } },
        { "pogget_get_operation", "Get a file or batch operation's state and actual outcomes. queued is not success. Batch item results support offset/limit and may be paged to fit transport limits; follow has_more_results and next_offset.", Access::read, { "operation_id" }, { "offset", "limit" } }
    }};

    // Application adapters must resolve IDs against live state and never trust paths
    // supplied by a remote client. This layer enforces access and request shape.
    using OperationAdapter = std::function<Json::Value(
        std::string_view, const Json::Value::Object&)>;
    using PolicyProvider = std::function<Policy()>;

    inline Json::Value ToolFailure(std::string message) {
        return Json::Value(Json::Value::Object{
            { "content", Json::Value::Array{
                Json::Value(Json::Value::Object{
                    { "type", "text" }, { "text", std::move(message) } }) } },
            { "isError", true } });
    }

    inline Json::Value ToolSuccess(Json::Value payload) {
        const std::string text = Protocol::Serialize(payload);
        return Json::Value(Json::Value::Object{
            { "content", Json::Value::Array{
                Json::Value(Json::Value::Object{
                    { "type", "text" }, { "text", text } }) } },
            { "structuredContent", std::move(payload) },
            { "isError", false } });
    }

    inline Json::Value IntegerSchema(std::int64_t minimum, std::int64_t maximum) {
        return Json::Value(Json::Value::Object{ { "type", "integer" },
            { "minimum", minimum }, { "maximum", maximum } });
    }

    inline Json::Value FieldSchema(std::string_view field);

    inline Json::Value ObjectSchema(std::initializer_list<std::string_view> required,
        std::initializer_list<std::string_view> optional = {}) {
        Json::Value::Object properties;
        Json::Value::Array names;
        for (const auto field : required) {
            properties.emplace_back(std::string(field), FieldSchema(field));
            names.emplace_back(std::string(field));
        }
        for (const auto field : optional) properties.emplace_back(std::string(field), FieldSchema(field));
        return Json::Value(Json::Value::Object{ { "type", "object" },
            { "properties", std::move(properties) }, { "required", std::move(names) },
            { "additionalProperties", false } });
    }

    inline Json::Value FieldSchema(std::string_view field) {
        if (field == "preview_view") return Json::Value::Object{{"type","string"},{"enum",Json::Value::Array{"grid","list"}}};
        if (field == "preview_width") return IntegerSchema(300, 960);
        if (field == "preview_height") return IntegerSchema(200, 720);
        if (field == "state_value") return Json::Value::Object{{"anyOf", Json::Value::Array{
            Json::Value::Object{{"type", "boolean"}},
            Json::Value::Object{{"type", "number"}},
            Json::Value::Object{{"type", "string"}, {"maxLength", std::int64_t(16384)}}}}};
        if (field == "state_operation") return Json::Value::Object{{"type", "string"}, {"enum", Json::Value::Array{"set", "toggle", "reset"}}};
        if (field == "expected_state_revision") return IntegerSchema(1, (std::numeric_limits<std::int64_t>::max)());
        if (field == "source" || field == "append_source") return Json::Value::Object{
            { "type", "string" }, { "maxLength", std::int64_t(131072) } };
        if (field == "edits") return Json::Value::Object{ { "type", "array" },
            { "maxItems", std::int64_t(64) }, { "items", ObjectSchema({ "old_text", "new_text" }) } };
        if (field == "old_text" || field == "new_text") return Json::Value::Object{
            { "type", "string" }, { "maxLength", std::int64_t(131072) },
            { "minLength", std::int64_t(field == "old_text" ? 1 : 0) } };
        if (field == "expected_revision") return IntegerSchema(0, (std::numeric_limits<std::int64_t>::max)());
        if (field == "expected_fingerprint") return Json::Value::Object{ { "type", "string" },
            { "minLength", std::int64_t(64) }, { "maxLength", std::int64_t(64) } };
        // The native Flow parser and runtime validators own the recursive document schema.
        if (field == "document") return Json::Value::Object{ { "type", "object" },
            { "properties", Json::Value::Object{} }, { "additionalProperties", true },
            { "description", "Native pogget.flow JSON object: format, schemaVersion, id, revision, name, publisher, description, enabled, trigger, actions. Obtain exact examples from pogget_list_flow_modules. No execution or trust fields." } };
        if (field == "layer") return Json::Value(Json::Value::Object{ { "type", "string" },
            { "enum", Json::Value::Array{ "desktop", "normal", "topmost" } },
            { "description", "desktop=bottom layer, recommended and default for new desktop organizers; respects the user's native desktop embedding setting. normal=ordinary window; topmost=always above other applications. Existing containers keep their layer when omitted." } });
        if (field == "layouts") return Json::Value(Json::Value::Object{ { "type", "array" },
            { "items", ObjectSchema({ "container_id", "layout" }) },
            { "minItems", std::int64_t(1) }, { "maxItems", std::int64_t(64) } });
        if (field == "stop_on_error") return Json::Value(Json::Value::Object{ { "type", "boolean" } });
        if (field == "action") return Json::Value(Json::Value::Object{ { "type", "string" },
            { "enum", Json::Value::Array{ "map", "move" } } });
        if (field == "dock_action") return Json::Value::Object{ { "type", "string" },
            { "enum", Json::Value::Array{ "reveal", "retract", "undock" } } };
        if (field == "tag_color") return Json::Value(Json::Value::Object{ { "type", "string" },
            { "minLength", std::int64_t(7) }, { "maxLength", std::int64_t(7) },
            { "pattern", "^#[0-9A-Fa-f]{6}$" }, { "description", "Tag color in #RRGGBB format; #F2F2F2 is the native ungrouped color." } });
        if (field == "containers" || field == "items" || field == "assignments") {
            auto item = field == "containers" ? ObjectSchema({ "name", "mode" }, { "target_directory", "geometry", "layout", "style" }) :
                field == "items" ? ObjectSchema({ "entry_id", "destination_container_id" }) :
                ObjectSchema({ "entry_id" }, { "map_container_id", "move_container_id" });
            return Json::Value(Json::Value::Object{ { "type", "array" }, { "items", std::move(item) },
                { "minItems", std::int64_t(1) }, { "maxItems", std::int64_t(field == "containers" ? 64 : 256) } });
        }
        if (field == "geometry") {
            return Json::Value(Json::Value::Object{
                { "type", "object" },
                { "properties", Json::Value(Json::Value::Object{
                    { "x", IntegerSchema(-100000, 100000) },
                    { "y", IntegerSchema(-100000, 100000) },
                    { "width", IntegerSchema(200, 16384) },
                    { "height", IntegerSchema(80, 16384) } }) },
                { "required", Json::Value::Array{ "x", "y", "width", "height" } },
                { "additionalProperties", false } });
        }
        if (field == "layout") {
            return Json::Value(Json::Value::Object{
                { "type", "object" },
                { "properties", Json::Value(Json::Value::Object{
                    { "sort_mode", Json::Value(Json::Value::Object{ { "type", "integer" },
                        { "minimum", std::int64_t(0) }, { "maximum", std::int64_t(8) },
                        { "description", "0=free, 1/2=name ascending/descending, 3/4=time ascending/descending, 5/6=extension ascending/descending, 7/8=size ascending/descending" } }) },
                    { "view", Json::Value(Json::Value::Object{ { "type", "string" },
                        { "enum", Json::Value::Array{ "grid", "list" } },
                        { "minLength", std::int64_t(1) }, { "maxLength", std::int64_t(8) } }) },
                    { "icon_size_level", Json::Value(Json::Value::Object{ { "type", "integer" },
                        { "minimum", std::int64_t(1) }, { "maximum", std::int64_t(7) },
                        { "description", "Native levels 1..7: 32,40,48,54,64,80,96 logical pixels in grid view, scaled by ui_scale. List view uses native smaller row icons." } }) },
                    { "spacing_mode", Json::Value(Json::Value::Object{ { "type", "integer" },
                        { "minimum", std::int64_t(0) }, { "maximum", std::int64_t(2) },
                        { "description", "0=compact, 1=standard, 2=wide" } }) },
                    { "spacing_type", Json::Value(Json::Value::Object{ { "type", "integer" },
                        { "minimum", std::int64_t(0) }, { "maximum", std::int64_t(1) },
                        { "description", "0=fixed spacing, 1=dynamic spacing adapting to available width" } }) },
                    { "layer", FieldSchema("layer") } }) },
                { "minProperties", std::int64_t(1) },
                { "additionalProperties", false } });
        }
        if (field == "offset") return IntegerSchema(0, 4096);
        if (field == "limit") return IntegerSchema(1, 200);
        if (field == "entry_ids" || field == "destination_container_ids") {
            return Json::Value(Json::Value::Object{ { "type", "array" },
                { "items", Json::Value(Json::Value::Object{ { "type", "string" },
                    { "minLength", std::int64_t(1) }, { "maxLength", std::int64_t(1024) } }) },
                { "minItems", std::int64_t(1) },
                { "maxItems", std::int64_t(field == "entry_ids" ? 256 : 64) },
                { "uniqueItems", true } });
        }
        if (field == "style") {
            return Json::Value(Json::Value::Object{
                { "type", "object" },
                { "properties", Json::Value(Json::Value::Object{
                    { "tag_color", FieldSchema("tag_color") },
                    { "tag_style", IntegerSchema(0, 4) },
                    { "corner_radius", Json::Value(Json::Value::Object{
                        { "type", "number" }, { "minimum", std::int64_t(0) },
                        { "maximum", std::int64_t(80) } }) },
                    { "background_alpha", Json::Value(Json::Value::Object{
                        { "type", "number" }, { "minimum", std::int64_t(0) },
                        { "maximum", std::int64_t(1) } }) } }) },
                { "minProperties", std::int64_t(1) }, { "additionalProperties", false } });
        }
        const bool path = field == "path" || field == "target_directory" || field == "file_id";
        Json::Value::Object schema{ { "type", "string" },
            { "minLength", std::int64_t(1) }, { "maxLength", std::int64_t(path ? 32767 : 1024) } };
        if (field == "mode") schema.emplace_back("enum", Json::Value::Array{ "ordinary", "mapped", "physical" });
        return Json::Value(std::move(schema));
    }

    inline Json::Value SchemaFor(const Operation& operation) {
        Json::Value::Object properties;
        Json::Value::Array required;
        for (std::string_view field : operation.required) {
            properties.emplace_back(std::string(field), FieldSchema(field));
            required.emplace_back(std::string(field));
        }
        for (std::string_view field : operation.optional)
            properties.emplace_back(std::string(field), FieldSchema(field));
        return Json::Value(Json::Value::Object{
            { "type", "object" }, { "properties", std::move(properties) },
            { "required", std::move(required) },
            { "additionalProperties", false } });
    }

    // Validate the same schema that is advertised to clients. Only the small
    // JSON Schema subset emitted above is accepted here.
    inline bool MatchesSchema(const Json::Value& value, const Json::Value& schemaValue) {
        const auto& schema = *schemaValue.get_if<Json::Value::Object>();
        if (const auto choices = Json::Find(schema, "anyOf")) {
            for (const auto& choice : *choices->get_if<Json::Value::Array>()) if (MatchesSchema(value, choice)) return true;
            return false;
        }
        const auto& type = *Json::Find(schema, "type")->get_if<std::string>();
        const auto bound = [&](std::string_view key, std::int64_t fallback) {
            const auto* item = Json::Find(schema, key);
            return item ? *item->get_if<std::int64_t>() : fallback;
        };
        if (type == "object") {
            const auto* object = value.get_if<Json::Value::Object>();
            if (!object || object->size() < static_cast<std::size_t>(bound("minProperties", 0))) return false;
            const auto& properties = *Json::Find(schema, "properties")->get_if<Json::Value::Object>();
            if (const auto* required = Json::Find(schema, "required"))
                for (const auto& field : *required->get_if<Json::Value::Array>())
                    if (!Json::Find(*object, *field.get_if<std::string>())) return false;
            std::vector<std::string_view> names;
            for (const auto& [key, member] : *object) {
                for (auto seen : names) if (seen == key) return false;
                names.push_back(key);
                const auto* property = Json::Find(properties, key);
                if (!property) {
                    const auto* additional = Json::Find(schema, "additionalProperties");
                    if (!additional || !additional->get_if<bool>() || !*additional->get_if<bool>()) return false;
                } else if (!MatchesSchema(member, *property)) return false;
            }
            return true;
        }
        if (type == "array") {
            const auto* array = value.get_if<Json::Value::Array>();
            if (!array || array->size() < static_cast<std::size_t>(bound("minItems", 0)) ||
                array->size() > static_cast<std::size_t>(bound("maxItems", 256))) return false;
            std::vector<std::string> seen;
            const auto* unique = Json::Find(schema, "uniqueItems");
            for (const auto& item : *array) {
                if (!MatchesSchema(item, *Json::Find(schema, "items"))) return false;
                if (unique && *unique->get_if<bool>()) {
                    const auto text = Protocol::Serialize(item);
                    for (const auto& previous : seen) if (previous == text) return false;
                    seen.push_back(text);
                }
            }
            return true;
        }
        if (type == "string") {
            const auto* text = value.get_if<std::string>();
            if (!text || text->size() < static_cast<std::size_t>(bound("minLength", 0)) ||
                text->size() > static_cast<std::size_t>(bound("maxLength", 1024)) ||
                text->find('\0') != std::string::npos) return false;
            if (Json::Find(schema, "pattern")) {
                if (text->size() != 7 || (*text)[0] != '#') return false;
                for (std::size_t i = 1; i < text->size(); ++i) {
                    const auto c = (*text)[i];
                    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return false;
                }
            }
            if (const auto* choices = Json::Find(schema, "enum")) {
                for (const auto& choice : *choices->get_if<Json::Value::Array>())
                    if (*choice.get_if<std::string>() == *text) return true;
                return false;
            }
            return true;
        }
        if (type == "boolean") return value.get_if<bool>() != nullptr;
        const auto* integer = value.get_if<std::int64_t>();
        const auto* real = value.get_if<double>();
        if (!integer && (type != "number" || !real)) return false;
        const double amount = integer ? static_cast<double>(*integer) : *real;
        return std::isfinite(amount) && (!Json::Find(schema, "minimum") || amount >= static_cast<double>(bound("minimum", 0))) &&
            (!Json::Find(schema, "maximum") || amount <= static_cast<double>(bound("maximum", 0)));
    }

    inline bool ValidateArguments(const Operation& operation, const Json::Value::Object& arguments) {
        return MatchesSchema(Json::Value(arguments), SchemaFor(operation));
    }

    inline void RegisterPoggetTools(Protocol& protocol, PolicyProvider policyProvider,
        OperationAdapter adapter) {
        for (const auto& operation : Operations) {
            protocol.AddTool(Tool{ operation.name, operation.description,
                SchemaFor(operation),
                [operation, policyProvider, adapter](const Json::Value::Object& arguments) {
                    const Policy policy = policyProvider ? policyProvider() : Policy{};
                    if (operation.access == Access::read && !policy.allowRead)
                        return ToolFailure("Read access is disabled in Pogget MCP settings");
                    if (operation.access == Access::write && !policy.allowWrite)
                        return ToolFailure("Write access is disabled in Pogget MCP settings");
                    if (operation.access == Access::destructive &&
                        (!policy.allowWrite || !policy.allowDestructive))
                        return ToolFailure("Destructive access is disabled in Pogget MCP settings");
                    if (!ValidateArguments(operation, arguments))
                        return ToolFailure("Invalid tool arguments");
                    if (!adapter) return ToolFailure("Pogget is unavailable");
                    return adapter(operation.name, arguments);
                } });
        }
    }

} // namespace PoggetCore::MCP

#endif // POGGET_MCP
