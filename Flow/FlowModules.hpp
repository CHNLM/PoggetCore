#pragma once

#include "../Storage/FlowStorage.hpp"
#include "FlowFormula.hpp"
#include "FlowReferenceSyntax.hpp"
#include "../ContainerIdentity.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

namespace PoggetCore::Flow {

    inline constexpr std::string_view TriggerManual = "pogget.trigger.manual";
    inline constexpr std::string_view TriggerDirectory = "pogget.trigger.directory";
    inline constexpr std::string_view TriggerContainer = "pogget.trigger.container";
    inline constexpr std::string_view TriggerSchedule = "pogget.trigger.schedule";
    inline constexpr std::string_view TriggerInterval = "pogget.trigger.interval";
    inline constexpr std::string_view TriggerLoop = TriggerInterval;
    inline constexpr std::string_view ActionMoveFile = "pogget.action.file.move";
    inline constexpr std::string_view ActionMapFile = "pogget.action.file.map";
    inline constexpr std::string_view ActionRegexRename = "pogget.action.file.regexRename";
    inline constexpr std::string_view ActionReadText = "pogget.action.file.readText";
    inline constexpr std::string_view ActionCreateContainer = "pogget.action.container.create";
    inline constexpr std::string_view ActionSetContainer = "pogget.action.container.set";
    inline constexpr std::string_view ActionRenameContainer = "pogget.action.container.rename";
    inline constexpr std::string_view ActionRunProgram = "pogget.action.program.run";
    inline constexpr std::string_view ActionCalculate = "pogget.action.calculate";
    inline constexpr std::string_view ActionGetDisplayInfo = "pogget.action.info.display";
    inline constexpr std::string_view ActionGetTime = "pogget.action.info.time";
    inline constexpr std::string_view ActionGetContainer = "pogget.action.info.container";
    inline constexpr std::string_view ControlIf = "pogget.control.if";
    inline constexpr std::string_view ControlLoop = "pogget.control.loop";
    inline constexpr std::string_view ControlBreak = "pogget.control.break";
    inline constexpr std::string_view ActionSetVariable = "pogget.action.variable.set";
    inline constexpr std::string_view Variable = ActionSetVariable;
    inline constexpr std::string_view InteractionTip = "pogget.interaction.tip";

    inline bool IsUtilityModule(std::string_view type) noexcept {
        return type == ActionCalculate || type == ActionGetDisplayInfo ||
            type == ActionGetTime || type == ActionGetContainer;
    }

    enum class MapInsertPosition {
        end,
        beginning
    };

    inline constexpr std::string_view MapInsertEnd = "end";
    inline constexpr std::string_view MapInsertBeginning = "beginning";
    // Preserve native/persisted IDs: shortcut mapping, managed sync, folder sync.
    inline constexpr std::string_view ContainerModeOrdinary = "ordinary";
    inline constexpr std::string_view ContainerModePhysical = "physical";
    inline constexpr std::string_view ContainerModeMapped = "mapped";

    enum class ModuleKind {
        manualTrigger,
        automaticTrigger,
        action,
        control,
        interaction
    };

    struct ModuleDescriptor {
        std::string_view type;
        ModuleKind kind;
        std::string_view displayName;
        bool producesValue = false;
    };

    enum class ModuleFieldKind {
        text,
        boolean,
        choice,
        file,
        folder,
        container
    };

    struct ModuleFieldDescriptor {
        std::string_view id;
        ModuleFieldKind kind = ModuleFieldKind::text;
        bool required = false;
        std::size_t maximumBytes = 0;
        bool deprecated = false;
    };

    inline constexpr std::array<ModuleFieldDescriptor, 5> DirectoryFields{ {
        { "path", ModuleFieldKind::folder, true, 32 * 1024 },
        { "event", ModuleFieldKind::choice, true, 32 },
        { "nameRegex", ModuleFieldKind::text, false, 128 },
        { "recursive", ModuleFieldKind::boolean, false, 0 },
        { "intervalMs", ModuleFieldKind::text, false, 0 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 5> ContainerFields{ {
        { "containerId", ModuleFieldKind::container, true, 256 },
        { "event", ModuleFieldKind::choice, true, 32 },
        { "nameRegex", ModuleFieldKind::text, false, 128 },
        { "intervalMs", ModuleFieldKind::text, false, 0 },
        { "runOnStart", ModuleFieldKind::boolean, false, 0 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 2> ScheduleFields{ {
        { "hour", ModuleFieldKind::choice, true, 0 },
        { "minute", ModuleFieldKind::choice, true, 0 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 2> IntervalFields{ {
        { "intervalMs", ModuleFieldKind::text, true, 0 },
        { "safeTimer", ModuleFieldKind::boolean, false, 0 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 4> MoveFields{ {
        { "source", ModuleFieldKind::file, false, 32 * 1024 },
        { "destinationContainerId", ModuleFieldKind::container, false, 256 },
        { "destinationDirectory", ModuleFieldKind::folder, false, 32 * 1024 },
        { "result", ModuleFieldKind::text, false, 128, true }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 4> MapFields{ {
        { "source", ModuleFieldKind::file, false, 32 * 1024 },
        { "containerId", ModuleFieldKind::container, true, 256 },
        { "insertPosition", ModuleFieldKind::choice, false, 16 },
        { "result", ModuleFieldKind::text, false, 128, true }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 4> RegexRenameFields{ {
        { "source", ModuleFieldKind::file, false, 32 * 1024 },
        { "pattern", ModuleFieldKind::text, true, 128 },
        { "replacement", ModuleFieldKind::text, false, 512 },
        { "result", ModuleFieldKind::text, false, 128, true }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 3> ReadTextFields{ {
        { "source", ModuleFieldKind::file, false, 32 * 1024 },
        { "maximumBytes", ModuleFieldKind::choice, false, 0 },
        { "result", ModuleFieldKind::text, false, 128, true }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 4> IfFields{ {
        { "source", ModuleFieldKind::file, false, 32 * 1024 },
        { "left", ModuleFieldKind::choice, true, 128 },
        { "operation", ModuleFieldKind::choice, true, 32 },
        { "right", ModuleFieldKind::text, false, 4096 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 2> TipFields{ {
        { "title", ModuleFieldKind::text, false, 512 },
        { "message", ModuleFieldKind::text, true, 16 * 1024 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 6> PromptFields{ {
        { "title", ModuleFieldKind::text, false, 512 },
        { "message", ModuleFieldKind::text, false, 16 * 1024 },
        { "mode", ModuleFieldKind::choice, false, 32 },
        { "options", ModuleFieldKind::text, false, 16 * 1024 },
        { "input", ModuleFieldKind::text, false, 16 * 1024 },
        { "default", ModuleFieldKind::text, false, 16 * 1024 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 5> VariableFields{ {
        { "name", ModuleFieldKind::text, true, 4096 },
        { "value", ModuleFieldKind::text, true, 16 * 1024 },
        { "valueType", ModuleFieldKind::choice, false, 16 },
        { "scope", ModuleFieldKind::choice, false, 16 },
        { "operation", ModuleFieldKind::choice, false, 16 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 7> LoopFields{ {
        { "mode", ModuleFieldKind::choice, false, 16 },
        { "condition", ModuleFieldKind::text, false, 4096 },
        { "variable", ModuleFieldKind::text, false, 4096 },
        { "start", ModuleFieldKind::text, false, 4096 },
        { "end", ModuleFieldKind::text, false, 4096 },
        { "step", ModuleFieldKind::text, false, 4096 },
        { "maxIterations", ModuleFieldKind::text, false, 0 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 9> CreateContainerFields{ {
        { "name", ModuleFieldKind::text, true, 512 },
        { "id", ModuleFieldKind::text, false, 4096 },
        { "mode", ModuleFieldKind::choice, true, 16 },
        { "targetDirectory", ModuleFieldKind::folder, false, 32 * 1024 },
        { "x", ModuleFieldKind::text, false, 4096 },
        { "y", ModuleFieldKind::text, false, 4096 },
        { "width", ModuleFieldKind::text, false, 4096 },
        { "height", ModuleFieldKind::text, false, 4096 }
        ,{ "layer", ModuleFieldKind::choice, false, 16 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 1> CalculateFields{ {
        { "formula", ModuleFieldKind::text, true, 4096 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 1> DisplayInfoFields{ {
        { "monitor", ModuleFieldKind::choice, false, 16 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 1> TimeFields{ {
        { "timezone", ModuleFieldKind::choice, false, 16 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 2> GetContainerFields{ {
        { "by", ModuleFieldKind::choice, true, 16 },
        { "query", ModuleFieldKind::text, true, 4096 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 2> RenameContainerFields{ {
        { "containerId", ModuleFieldKind::container, false, 256 },
        { "name", ModuleFieldKind::text, true, 512 }
    } };
    inline constexpr std::array<ModuleFieldDescriptor, 7> SetContainerFields{{
        {"containerId",ModuleFieldKind::container,false,256},
        {"x",ModuleFieldKind::text,false,4096}, {"y",ModuleFieldKind::text,false,4096},
        {"width",ModuleFieldKind::text,false,4096}, {"height",ModuleFieldKind::text,false,4096},
        {"coordinateMode",ModuleFieldKind::choice,false,16}, {"persist",ModuleFieldKind::boolean,false,0}
    }};
    inline constexpr std::array<ModuleFieldDescriptor, 6> RunProgramFields{ {
        { "source", ModuleFieldKind::file, false, 32 * 1024 },
        { "commandLine", ModuleFieldKind::text, false, 32 * 1024 },
        { "executable", ModuleFieldKind::text, false, 32 * 1024 },
        { "arguments", ModuleFieldKind::text, false, 32 * 1024 },
        { "workingDirectory", ModuleFieldKind::folder, false, 32 * 1024 },
        { "wait", ModuleFieldKind::boolean, false, 0 }
    } };

    inline std::span<const ModuleFieldDescriptor> DescribeModuleFields(
        std::string_view type) noexcept {
        if (type == TriggerDirectory) return DirectoryFields;
        if (type == TriggerContainer) return ContainerFields;
        if (type == TriggerSchedule) return ScheduleFields;
        if (type == TriggerInterval) return IntervalFields;
        if (type == ActionMoveFile) return MoveFields;
        if (type == ActionMapFile) return MapFields;
        if (type == ActionRegexRename) return RegexRenameFields;
        if (type == ActionReadText) return ReadTextFields;
        if (type == ControlIf) return IfFields;
        if (type == InteractionTip) return PromptFields;
        if (type == ActionSetVariable) return VariableFields;
        if (type == ControlLoop) return LoopFields;
        if (type == ActionCreateContainer) return CreateContainerFields;
        if (type == ActionRenameContainer) return RenameContainerFields;
        if (type == ActionSetContainer) return SetContainerFields;
        if (type == ActionRunProgram) return RunProgramFields;
        if (type == ActionCalculate) return CalculateFields;
        if (type == ActionGetDisplayInfo) return DisplayInfoFields;
        if (type == ActionGetTime) return TimeFields;
        if (type == ActionGetContainer) return GetContainerFields;
        return {};
    }

    inline constexpr std::array<ModuleDescriptor, 22> Modules{ {
        { TriggerManual, ModuleKind::manualTrigger, "Manual trigger", false },
        { TriggerDirectory, ModuleKind::automaticTrigger, "Directory monitor", false },
        { TriggerContainer, ModuleKind::automaticTrigger, "Container monitor", false },
        { TriggerSchedule, ModuleKind::automaticTrigger, "Scheduled time", false },
        { TriggerInterval, ModuleKind::automaticTrigger, "Timed loop", false },
        { ActionMoveFile, ModuleKind::action, "Move file", true },
        { ActionMapFile, ModuleKind::action, "Map file", true },
        { ActionRegexRename, ModuleKind::action, "Regex rename", true },
        { ActionReadText, ModuleKind::action, "Read text file", true },
        { ControlIf, ModuleKind::control, "If", false },
        { ControlLoop, ModuleKind::control, "Logic loop", false },
        { ControlBreak, ModuleKind::control, "Break", false },
        { ActionSetVariable, ModuleKind::action, "Set variable", true },
        { InteractionTip, ModuleKind::interaction, "Show prompt", false },
        { ActionCreateContainer, ModuleKind::action, "Create container", true },
        { ActionRenameContainer, ModuleKind::action, "Rename container", true },
        { ActionSetContainer, ModuleKind::action, "Container position (numeric coordinates and optional size)", true },
        { ActionRunProgram, ModuleKind::action, "Execute command", true },
        { ActionCalculate, ModuleKind::action, "Calculate", true },
        { ActionGetDisplayInfo, ModuleKind::action, "Get display information", true },
        { ActionGetTime, ModuleKind::action, "Get current time", true },
        { ActionGetContainer, ModuleKind::action, "Get container", true }
    } };

    inline const ModuleDescriptor* FindModule(std::string_view type) noexcept {
        for (const auto& module : Modules)
            if (module.type == type) return &module;
        return nullptr;
    }

    inline bool IsManualTrigger(std::string_view type) noexcept {
        const auto* module = FindModule(type);
        return module && module->kind == ModuleKind::manualTrigger;
    }

    inline bool IsAutomaticTrigger(std::string_view type) noexcept {
        const auto* module = FindModule(type);
        return module && module->kind == ModuleKind::automaticTrigger;
    }

    inline bool IsAutomaticFlow(const Storage::FlowDocument& document) noexcept {
        return document.trigger && IsAutomaticTrigger(document.trigger->type);
    }

    inline bool ContainsCustomCommand(const Storage::FlowNode& node) noexcept {
        if (node.type == ActionRunProgram) return true;
        for (const auto& branch : node.branches)
            for (const auto& child : branch.second)
                if (ContainsCustomCommand(child)) return true;
        return false;
    }

    inline bool ContainsCustomCommand(const Storage::FlowDocument& document) noexcept {
        if (document.trigger && ContainsCustomCommand(*document.trigger)) return true;
        return std::any_of(document.actions.begin(), document.actions.end(),
            [](const auto& node) { return ContainsCustomCommand(node); });
    }

    struct ModuleValidationResult {
        bool valid = true;
        std::string message;
        std::string path;

        explicit operator bool() const noexcept { return valid; }
    };

    namespace Detail {
        inline ModuleValidationResult Formula(const Storage::FlowNode& node,
            std::string_view name, const std::string& path, bool required = false) {
            const auto* value = Storage::FlowJson::Find(node.parameters, name);
            if (!value && !required) return {};
            const auto* text = value ? value->get_if<std::string>() : nullptr;
            if (!text || text->empty() || text->size() > 4096)
                return { false, "formula must be a nonempty string of at most 4096 bytes",
                    path + ".parameters." + std::string(name) };
            // Runtime checks numeric domains using the actual input values.
            return {};
        }
        inline ModuleValidationResult Error(std::string path, std::string message) {
            return { false, std::move(message), std::move(path) };
        }

        inline const Storage::FlowJson::Value* Parameter(
            const Storage::FlowNode& node, std::string_view name) noexcept {
            return Storage::FlowJson::Find(node.parameters, name);
        }

        inline std::string StringParameter(const Storage::FlowNode& node,
            std::string_view name, std::string fallback = {}) {
            const auto* value = Parameter(node, name);
            const auto* text = value ? value->get_if<std::string>() : nullptr;
            return text ? *text : std::move(fallback);
        }

        inline bool IsVariableName(std::string_view name) noexcept {
            if (name.empty() || name.size() > 4096 ||
                !Storage::FlowJson::Detail::IsValidUtf8(name)) return false;
            return std::all_of(name.begin(), name.end(), [](unsigned char ch) {
                return ch >= 0x80 || (ch >= 'a' && ch <= 'z') ||
                    (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
            });
        }

        inline ModuleValidationResult RequireString(const Storage::FlowNode& node,
            std::string_view name, const std::string& path, std::size_t maximum,
            bool allowEmpty = false) {
            const auto* value = Parameter(node, name);
            const auto* text = value ? value->get_if<std::string>() : nullptr;
            if (!text) return Error(path + ".parameters." + std::string(name),
                "parameter must be a string");
            if (!allowEmpty && text->empty())
                return Error(path + ".parameters." + std::string(name),
                    "parameter cannot be empty");
            if (maximum != 0 && text->size() > maximum)
                return Error(path + ".parameters." + std::string(name),
                    "parameter exceeds its size limit");
            return {};
        }

        inline ModuleValidationResult OptionalString(const Storage::FlowNode& node,
            std::string_view name, const std::string& path, std::size_t maximum) {
            const auto* value = Parameter(node, name);
            if (!value) return {};
            const auto* text = value->get_if<std::string>();
            if (!text) return Error(path + ".parameters." + std::string(name),
                "parameter must be a string");
            if (maximum != 0 && text->size() > maximum)
                return Error(path + ".parameters." + std::string(name),
                    "parameter exceeds its size limit");
            return {};
        }

        inline ModuleValidationResult OptionalBool(const Storage::FlowNode& node,
            std::string_view name, const std::string& path) {
            const auto* value = Parameter(node, name);
            if (value && !value->get_if<bool>())
                return Error(path + ".parameters." + std::string(name),
                    "parameter must be a boolean");
            return {};
        }

        inline ModuleValidationResult OptionalIntegerRange(
            const Storage::FlowNode& node, std::string_view name,
            const std::string& path, std::int64_t minimum,
            std::int64_t maximum, std::int64_t multiple = 1) {
            const auto* value = Parameter(node, name);
            if (!value) return {};
            const auto* integer = value->get_if<std::int64_t>();
            if (!integer) return Error(path + ".parameters." + std::string(name),
                "parameter must be an integer");
            if (*integer < minimum || *integer > maximum ||
                (multiple > 1 && *integer % multiple != 0))
                return Error(path + ".parameters." + std::string(name),
                    "integer parameter is outside its allowed range");
            return {};
        }

        inline ModuleValidationResult RequireIntegerRange(
            const Storage::FlowNode& node, std::string_view name,
            const std::string& path, std::int64_t minimum,
            std::int64_t maximum) {
            if (!Parameter(node, name)) return Error(
                path + ".parameters." + std::string(name),
                "parameter must be an integer");
            return OptionalIntegerRange(node, name, path, minimum, maximum);
        }

        inline bool StringIsOneOf(const Storage::FlowNode& node,
            std::string_view name, std::initializer_list<std::string_view> values) {
            const auto* value = Parameter(node, name);
            const auto* text = value ? value->get_if<std::string>() : nullptr;
            if (!text) return false;
            for (const auto candidate : values)
                if (*text == candidate) return true;
            return false;
        }

        inline bool HasInput(const Storage::FlowNode& node,
            std::string_view name) noexcept {
            return std::any_of(node.inputs.begin(), node.inputs.end(),
                [name](const auto& input) { return input.first == name; });
        }

        inline ModuleValidationResult FileSource(const Storage::FlowNode& node,
            const std::string& path) {
            if (HasInput(node, "file"))
                return OptionalString(node, "source", path, 32 * 1024);
            return RequireString(node, "source", path, 32 * 1024);
        }

        inline bool IsSafeRegexPattern(std::string_view pattern) noexcept {
            if (pattern.size() > 128) return false;
            bool escaped = false;
            bool inClass = false;
            for (const unsigned char character : pattern) {
                if (escaped) {
                    if (character >= '0' && character <= '9') return false;
                    escaped = false;
                    continue;
                }
                if (character == '\\') {
                    escaped = true;
                    continue;
                }
                if (character == '[') inClass = true;
                else if (character == ']') inClass = false;
                else if (!inClass && (character == '(' || character == ')' ||
                    character == '|' || character == '{' || character == '}')) return false;
            }
            return !escaped && !inClass;
        }

        // File-extension filters may use a bounded alternation of literal
        // extension patterns.  Keep this separate from the general regex
        // policy so grouping/backtracking constructs remain unavailable.
        inline bool IsSafeExtensionPattern(std::string_view pattern) noexcept {
            if (pattern.empty() || pattern.size() > 128) return false;
            std::size_t start = 0;
            std::size_t alternatives = 0;
            while (start <= pattern.size()) {
                const auto end = pattern.find('|', start);
                const auto part = pattern.substr(start,
                    end == std::string_view::npos ? end : end - start);
                if (part.size() < 3 || part.substr(0, 2) != "\\." || part.back() != '$' ||
                    !IsSafeRegexPattern(part)) return false;
                if (++alternatives > 16) return false;
                if (end == std::string_view::npos) break;
                start = end + 1;
            }
            return alternatives > 0;
        }

        inline ModuleValidationResult OptionalSafeRegex(const Storage::FlowNode& node,
            std::string_view name, const std::string& path) {
            auto result = OptionalString(node, name, path, 128);
            if (!result) return result;
            const auto* value = Parameter(node, name);
            const auto* text = value ? value->get_if<std::string>() : nullptr;
            if (text && !text->empty() && !IsSafeRegexPattern(*text))
                return Error(path + ".parameters." + std::string(name),
                    "regular expression uses an unsupported or unsafe construct");
            return {};
        }
    }

    inline ModuleValidationResult ValidateModule(const Storage::FlowNode& node,
        const std::string& path = "$.node") {
        const auto* descriptor = FindModule(node.type);
        if (!descriptor)
            return Detail::Error(path + ".type", "module type is not supported by this runtime");

        if (node.type != ControlIf && node.type != ControlLoop && !node.branches.empty())
            return Detail::Error(path + ".branches",
                "this module type does not accept branches");

        const auto fields = DescribeModuleFields(node.type);
        for (std::size_t index = 0; index < node.parameters.size(); ++index) {
            const auto& parameter = node.parameters[index];
            if (std::none_of(fields.begin(), fields.end(), [&parameter](const auto& field) {
                return field.id == parameter.first;
            })) return Detail::Error(path + ".parameters." + parameter.first,
                "parameter is not declared by the module schema");
            if (std::any_of(node.parameters.begin(), node.parameters.begin() + index,
                [&parameter](const auto& existing) {
                    return existing.first == parameter.first;
                })) return Detail::Error(path + ".parameters." + parameter.first,
                    "module parameter cannot be declared more than once");
        }

        ModuleValidationResult result;
        if (descriptor->kind == ModuleKind::manualTrigger) {
            if (!node.parameters.empty())
                return Detail::Error(path + ".parameters",
                    "manual trigger does not accept parameters");
            return {};
        }
        if (node.type == TriggerDirectory) {
            if (!(result = Detail::RequireString(node, "path", path, 32 * 1024))) return result;
            if (!(result = Detail::RequireString(node, "event", path, 32))) return result;
            if (!Detail::StringIsOneOf(node, "event",
                { "any", "created", "removed", "modified" }))
                return Detail::Error(path + ".parameters.event", "unsupported directory event");
            if (!(result = Detail::OptionalSafeRegex(node, "nameRegex", path))) return result;
            if (!(result = Detail::OptionalBool(node, "recursive", path))) return result;
            return Detail::OptionalIntegerRange(node, "intervalMs", path,
                2'600, 1'560'000, 2'600);
        }
        if (node.type == TriggerContainer) {
            if (!(result = Detail::RequireString(node, "containerId", path, 256))) return result;
            if (!(result = Detail::RequireString(node, "event", path, 32))) return result;
            if (!Detail::StringIsOneOf(node, "event", { "any", "added", "removed" }))
                return Detail::Error(path + ".parameters.event", "unsupported container event");
            if (!(result = Detail::OptionalSafeRegex(node, "nameRegex", path))) return result;
            if (!(result = Detail::OptionalBool(node, "runOnStart", path))) return result;
            return Detail::OptionalIntegerRange(node, "intervalMs", path,
                2'600, 1'560'000, 2'600);
        }
        if (node.type == TriggerSchedule) {
            if (!(result = Detail::RequireIntegerRange(node, "hour", path, 0, 23)))
                return result;
            return Detail::RequireIntegerRange(node, "minute", path, 0, 59);
        }
        if (node.type == TriggerInterval) {
            if (!(result = Detail::RequireIntegerRange(node, "intervalMs", path,
                10, 86'400'000))) return result;
            if (!(result = Detail::OptionalBool(node, "safeTimer", path))) return result;
            return {};
        }
        if (node.type == ActionMoveFile) {
            if (!(result = Detail::FileSource(node, path))) return result;
            if (!(result = Detail::OptionalString(node, "destinationContainerId", path,
                256))) return result;
            if (!(result = Detail::OptionalString(node, "destinationDirectory", path,
                32 * 1024))) return result;
            const auto container = Detail::Parameter(node, "destinationContainerId");
            const auto directory = Detail::Parameter(node, "destinationDirectory");
            const auto* containerText = container ? container->get_if<std::string>() : nullptr;
            const auto* directoryText = directory ? directory->get_if<std::string>() : nullptr;
            const bool hasContainer = containerText && !containerText->empty();
            const bool hasDirectory = directoryText && !directoryText->empty();
            if (hasContainer == hasDirectory)
                return Detail::Error(path + ".parameters",
                    "move file requires exactly one destination container or directory");
            return Detail::OptionalString(node, "result", path, 128);
        }
        if (node.type == ActionMapFile) {
            if (!(result = Detail::FileSource(node, path))) return result;
            if (!(result = Detail::RequireString(node, "containerId", path, 256))) return result;
            if (!(result = Detail::OptionalString(node, "insertPosition", path, 16)))
                return result;
            if (Detail::Parameter(node, "insertPosition") &&
                !Detail::StringIsOneOf(node, "insertPosition",
                    { MapInsertEnd, MapInsertBeginning }))
                return Detail::Error(path + ".parameters.insertPosition",
                    "unsupported map insertion position");
            return Detail::OptionalString(node, "result", path, 128);
        }
        if (node.type == ActionRegexRename) {
            if (!(result = Detail::FileSource(node, path))) return result;
            if (!(result = Detail::RequireString(node, "pattern", path, 128))) return result;
            if (!(result = Detail::OptionalString(node, "replacement", path, 512)))
                return result;
            const auto* patternValue = Detail::Parameter(node, "pattern");
            const auto* pattern = patternValue ? patternValue->get_if<std::string>() : nullptr;
            if (!pattern || !Detail::IsSafeRegexPattern(*pattern))
                return Detail::Error(path + ".parameters.pattern",
                    "regular expression uses an unsupported or unsafe construct");
            return Detail::OptionalString(node, "result", path, 128);
        }
        if (node.type == ActionReadText) {
            if (!(result = Detail::FileSource(node, path))) return result;
            if (!(result = Detail::OptionalIntegerRange(node, "maximumBytes", path,
                1, 32 * 1024))) return result;
            return Detail::OptionalString(node, "result", path, 128);
        }
        if (node.type == InteractionTip) {
            if (!(result = Detail::OptionalString(node, "title", path, 512))) return result;
            if (!(result = Detail::OptionalString(node, "message", path, 16 * 1024))) return result;
            if (!(result = Detail::OptionalString(node, "mode", path, 32))) return result;
            if (!(result = Detail::OptionalString(node, "options", path, 16 * 1024))) return result;
            if (!(result = Detail::OptionalString(node, "input", path, 16 * 1024))) return result;
            if (!(result = Detail::OptionalString(node, "default", path, 16 * 1024))) return result;
            const auto mode = Detail::StringIsOneOf(node, "mode", { "yesNo", "selection", "input" });
            if (Detail::Parameter(node, "mode") && !mode)
                return Detail::Error(path + ".parameters.mode", "unsupported prompt mode");
            if (Detail::StringIsOneOf(node, "mode", { "selection" }) &&
                (!Detail::Parameter(node, "options") || Detail::StringParameter(node, "options").empty()))
                return Detail::Error(path + ".parameters.options", "selection prompt requires options");
            if (Detail::StringIsOneOf(node, "mode", { "selection" })) {
                const auto options = Detail::StringParameter(node, "options");
                if (References::Parse(std::string_view(options)).empty()) {
                    std::size_t nonEmpty = 0;
                    std::size_t start = 0;
                    while (start <= options.size()) {
                        const auto end = options.find('|', start);
                        if (end == start) {
                            // Empty choices are ignored by the runtime.
                        }
                        else ++nonEmpty;
                        if (end == std::string::npos) break;
                        start = end + 1;
                    }
                    if (nonEmpty < 2)
                        return Detail::Error(path + ".parameters.options",
                            "selection prompt requires at least two options");
                }
            }
            if (Detail::StringIsOneOf(node, "mode", { "input" }) &&
                (!Detail::Parameter(node, "input") || Detail::StringParameter(node, "input").empty()))
                return Detail::Error(path + ".parameters.input", "input prompt requires an input label");
            if (!Detail::Parameter(node, "message") && !Detail::Parameter(node, "options") && !Detail::Parameter(node, "input"))
                return Detail::Error(path + ".parameters", "prompt requires message, options or input");
            return {};
        }
        if (node.type == ActionSetVariable) {
            if (!(result = Detail::RequireString(node, "name", path, 4096))) return result;
            const auto* name = Detail::Parameter(node, "name")->get_if<std::string>();
            if (!Detail::IsVariableName(*name))
                return Detail::Error(path + ".parameters.name", "variable name is invalid");
            if (!(result = Detail::RequireString(node, "value", path, 16 * 1024, true))) return result;
            if (!(result = Detail::OptionalString(node, "valueType", path, 16))) return result;
            if (Detail::Parameter(node, "valueType") && !Detail::StringIsOneOf(node,
                "valueType", { "text", "number", "boolean" }))
                return Detail::Error(path + ".parameters.valueType", "unsupported variable type");
            for (const auto key : { "scope", "operation" })
                if (!(result = Detail::OptionalString(node, key, path, 16))) return result;
            if (Detail::Parameter(node, "scope") && !Detail::StringIsOneOf(node, "scope", { "run", "flow" }))
                return Detail::Error(path + ".parameters.scope", "variable scope must be run or flow");
            if (Detail::Parameter(node, "operation") && !Detail::StringIsOneOf(node, "operation", { "assign", "initialize" }))
                return Detail::Error(path + ".parameters.operation", "variable operation must be assign or initialize");
            return {};
        }
        if (node.type == ControlBreak) {
            if (!node.parameters.empty() || !node.branches.empty())
                return Detail::Error(path + ".parameters", "break does not accept parameters or branches");
            return {};
        }
        if (node.type == ControlLoop) {
            const auto mode = Detail::StringParameter(node, "mode", "while");
            if (mode != "while" && mode != "for")
                return Detail::Error(path + ".parameters.mode", "loop mode must be while or for");
            if (mode == "while") {
                if (!(result = Detail::RequireString(node, "condition", path, 4096, true))) return result;
            }
            else {
                if (!(result = Detail::RequireString(node, "variable", path, 4096))) return result;
                const auto* variable = Detail::Parameter(node, "variable")
                    ->get_if<std::string>();
                if (!variable || !Detail::IsVariableName(*variable))
                    return Detail::Error(path + ".parameters.variable",
                        "loop variable name is invalid");
                if (!(result = Detail::RequireString(node, "start", path, 4096))) return result;
                if (!(result = Detail::RequireString(node, "end", path, 4096))) return result;
                if (!(result = Detail::OptionalString(node, "step", path, 4096))) return result;
            }
            for (const auto key : { "condition", "start", "end", "step" })
                if (!(result = Detail::OptionalString(node, key, path, 4096))) return result;
            if (!(result = Detail::OptionalIntegerRange(node, "maxIterations", path,
                1, 1'000'000))) return result;
            bool hasBody = false;
            for (const auto& branch : node.branches) {
                if (branch.first != "body" || hasBody)
                    return Detail::Error(path + ".branches." + branch.first,
                        "loop only accepts one body branch");
                hasBody = true;
            }
            if (!hasBody) return Detail::Error(path + ".branches", "loop requires a body branch");
            return {};
        }
        if (node.type == ActionCreateContainer) {
            if (!(result = Detail::OptionalString(node, "id", path, 4096))) return result;
            if (const auto* value = Detail::Parameter(node, "id")) {
                const auto& id = *value->get_if<std::string>();
                if (!id.empty() && References::Parse(std::string_view(id)).empty() &&
                    !IsValidNewContainerId(std::string_view(id)))
                    return Detail::Error(path + ".parameters.id",
                        "container ID must use 1-64 letters, digits, underscores or hyphens and cannot be reserved");
            }
            for (const auto key : { "x", "y", "width", "height" })
                if (!(result = Detail::Formula(node, key, path))) return result;
            if (!(result = Detail::OptionalString(node, "layer", path, 16))) return result;
            if (Detail::Parameter(node, "layer") && !Detail::StringIsOneOf(node, "layer",
                { "bottom", "bottommost", "normal", "middle", "top", "topmost" }))
                return Detail::Error(path + ".parameters.layer", "unsupported container layer");
            if ((Detail::Parameter(node, "x") != nullptr) != (Detail::Parameter(node, "y") != nullptr))
                return Detail::Error(path + ".parameters", "position requires both x and y");
            if (!(result = Detail::RequireString(node, "name", path, 512))) return result;
            if (!(result = Detail::RequireString(node, "mode", path, 16))) return result;
            if (!Detail::StringIsOneOf(node, "mode",
                { ContainerModeOrdinary, ContainerModePhysical, ContainerModeMapped }))
                return Detail::Error(path + ".parameters.mode", "unsupported container mode");
            if (!(result = Detail::OptionalString(node, "targetDirectory", path,
                32 * 1024))) return result;
            const auto* target = Detail::Parameter(node, "targetDirectory");
            const auto* targetText = target ? target->get_if<std::string>() : nullptr;
            const bool hasTarget = targetText && !targetText->empty();
            const auto* mode = Detail::Parameter(node, "mode");
            const auto* modeText = mode ? mode->get_if<std::string>() : nullptr;
            if (modeText && (std::string_view(*modeText) == ContainerModeMapped) != hasTarget)
                return Detail::Error(path + ".parameters", "folder sync requires a target directory; mapping and managed sync do not accept one");
            return {};
        }
        if (node.type == ActionSetContainer) {
            if (!Detail::HasInput(node,"container") && !(result=Detail::RequireString(node,"containerId",path,256))) return result;
            if (!(result=Detail::OptionalString(node,"containerId",path,256))) return result;
            bool any=false;
            for (const auto key:{"x","y","width","height"}) {
                any=any||Detail::Parameter(node,key)||Detail::HasInput(node,key);
                if (!(result=Detail::Formula(node,key,path))) return result;
                if (Detail::Parameter(node,key) && Detail::HasInput(node,key))
                    return Detail::Error(path+".parameters."+key,"use a formula or numeric input, not both");
            }
            if (!any) return Detail::Error(path+".parameters","container position requires at least one geometry field");
            if (!(result=Detail::OptionalString(node,"coordinateMode",path,16))) return result;
            if (Detail::Parameter(node,"coordinateMode")&&!Detail::StringIsOneOf(node,"coordinateMode",{"absolute","relative"}))
                return Detail::Error(path+".parameters.coordinateMode","coordinateMode must be absolute or relative");
            if (!(result=Detail::OptionalBool(node,"persist",path))) return result;
            return {};
        }
        if (node.type == ActionRenameContainer) {
            const bool hasBinding = Detail::HasInput(node, "container");
            if (!hasBinding && !(result = Detail::RequireString(node, "containerId", path, 256))) return result;
            if (hasBinding && !(result = Detail::OptionalString(node, "containerId", path, 256))) return result;
            return Detail::RequireString(node, "name", path, 512);
        }
        if (node.type == ActionCalculate) return Detail::Formula(node, "formula", path, true);
        if (node.type == ActionGetDisplayInfo || node.type == ActionGetTime) {
            const auto key = node.type == ActionGetTime ? "timezone" : "monitor";
            if (!(result = Detail::OptionalString(node, key, path, 16))) return result;
            if (Detail::Parameter(node, key) && !(node.type == ActionGetTime ?
                Detail::StringIsOneOf(node, key, { "local", "utc" }) :
                Detail::StringIsOneOf(node, key, { "primary", "cursor" })))
                return Detail::Error(path + ".parameters." + key, "unsupported information source");
            return {};
        }
        if (node.type == ActionGetContainer) {
            if (!Detail::StringIsOneOf(node, "by", { "id", "name" }))
                return Detail::Error(path + ".parameters.by", "lookup requires id or name");
            return Detail::RequireString(node, "query", path, 4096);
        }
        if (node.type == ActionRunProgram) {
            if (!(result = Detail::OptionalString(node, "source", path, 32 * 1024))) return result;
            if (Detail::Parameter(node, "commandLine")) {
                if (!(result = Detail::RequireString(node, "commandLine", path, 32 * 1024))) return result;
                if (Detail::Parameter(node, "executable") || Detail::Parameter(node, "arguments"))
                    return Detail::Error(path + ".parameters.commandLine", "use command lines or legacy executable and arguments");
            }
            else if (!(result = Detail::RequireString(node, "executable", path, 32 * 1024))) return result;
            if (!(result = Detail::OptionalString(node, "arguments", path, 32 * 1024))) return result;
            if (!(result = Detail::OptionalString(node, "workingDirectory", path, 32 * 1024))) return result;
            if (!(result = Detail::OptionalBool(node, "wait", path))) return result;
            return {};
        }
        if (node.type == ControlIf) {
            if (!(result = Detail::RequireString(node, "left", path, 128))) return result;
            if (Detail::StringIsOneOf(node, "left",
                { "file.path", "file.name", "file.extension", "file.exists" })) {
                if (!(result = Detail::FileSource(node, path))) return result;
            }
            else if (!(result = Detail::OptionalString(node, "source", path,
                32 * 1024))) return result;
            if (!(result = Detail::RequireString(node, "operation", path, 32))) return result;
            if (!Detail::StringIsOneOf(node, "operation",
                { "exists", "equals", "notEquals", "contains", "matches", "isTrue",
                  "greater", "less", "greaterOrEqual", "lessOrEqual" }))
                return Detail::Error(path + ".parameters.operation", "unsupported condition operation");
            if (!(result = Detail::OptionalString(node, "right", path, 4096))) return result;
            if (Detail::StringIsOneOf(node, "operation", { "matches" })) {
                const auto* right = Detail::Parameter(node, "right");
                const auto* pattern = right ? right->get_if<std::string>() : nullptr;
                const bool extensionPattern = Detail::StringIsOneOf(node, "left",
                    { "file.extension" }) && pattern &&
                    Detail::IsSafeExtensionPattern(*pattern);
                if (pattern && pattern->find("${") == std::string::npos &&
                    !Detail::IsSafeRegexPattern(*pattern) && !extensionPattern)
                    return Detail::Error(path + ".parameters.right",
                        "regular expression uses an unsupported or unsafe construct");
            }
            bool hasThen = false;
            bool hasElse = false;
            for (const auto& branch : node.branches) {
                if (branch.first == "then") {
                    if (hasThen) return Detail::Error(path + ".branches.then",
                        "if module cannot contain duplicate then branches");
                    hasThen = true;
                }
                else if (branch.first == "else") {
                    if (hasElse) return Detail::Error(path + ".branches.else",
                        "if module cannot contain duplicate else branches");
                    hasElse = true;
                }
                else return Detail::Error(path + ".branches." + branch.first,
                    "if module only accepts then and else branches");
            }
            if (!hasThen || !hasElse)
                return Detail::Error(path + ".branches",
                    "if module requires then and else branches");
            return {};
        }
        return {};
    }

} // namespace PoggetCore::Flow
