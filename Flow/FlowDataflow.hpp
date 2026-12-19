#pragma once

#include "FlowModules.hpp"
#include "FlowReferenceSyntax.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace PoggetCore::Flow {

    inline constexpr std::string_view ConditionFilePath = "file.path";
    inline constexpr std::string_view ConditionFileName = "file.name";
    inline constexpr std::string_view ConditionFileExtension = "file.extension";
    inline constexpr std::string_view ConditionFileExists = "file.exists";
    inline constexpr std::string_view ConditionTextInput = "input.text";
    inline constexpr std::string_view ConditionBooleanInput = "input.boolean";
    inline constexpr std::string_view ConditionNumberInput = "input.number";

    enum class FlowValueType {
        file,
        text,
        boolean,
        number
    };

    enum class FlowPortScope {
        following,
        thenBranch,
        elseBranch
    };

    enum class FlowPortSemantic {
        triggerFile,
        triggerPath,
        triggerName,
        triggerEventType,
        movedFile,
        moveSuccess,
        moveError,
        mappedFile,
        mapSuccess,
        mapError,
        renamedFile,
        renameSuccess,
        renameError,
        fileContent,
        readSuccess,
        readError,
        evaluatedFile,
        conditionResult,
        matchedFile,
        unmatchedFile,
        tipResult
        ,containerCreatedId
        ,containerCreatedName
        ,containerCreateSuccess
        ,containerCreateError
        ,containerRenameSuccess
        ,containerRenameError
        ,programSuccess
        ,programExitCode
        ,programError
        ,calculationResult
        ,informationValue
        ,operationSuccess
        ,operationError
        ,variableValue
        ,promptValue
        ,promptSelectionIndex
        ,loopIterations
    };

    struct FlowInputDescriptor {
        std::string_view id;
        FlowValueType valueType = FlowValueType::text;
        std::string_view legacyParameter;
    };

    struct FlowPortReference {
        std::string nodeId;
        std::string portId;
        std::string nodeDisplayName;
        std::string portAlias;
        std::string variableAlias;
        FlowValueType valueType = FlowValueType::text;
        FlowPortScope scope = FlowPortScope::following;
        FlowPortSemantic semantic = FlowPortSemantic::triggerPath;
        std::string legacyVariableAlias;
        std::string variableScope = "run";

        Storage::FlowInputBinding Binding() const {
            return { nodeId, portId };
        }
    };

    struct FlowDataflowValidationResult {
        bool valid = true;
        std::string message;
        std::string path;

        explicit operator bool() const noexcept { return valid; }
    };

    struct FlowConsumerReference {
        std::string nodeId;
        std::string inputId;
    };

    inline const Storage::FlowInputBinding* FindFlowInput(
        const Storage::FlowNode& node, std::string_view inputId) noexcept {
        const auto found = std::find_if(node.inputs.begin(), node.inputs.end(),
            [inputId](const auto& input) { return input.first == inputId; });
        return found == node.inputs.end() ? nullptr : &found->second;
    }

    inline void SetFlowInput(Storage::FlowNode& node, std::string inputId,
        Storage::FlowInputBinding binding) {
        const auto found = std::find_if(node.inputs.begin(), node.inputs.end(),
            [&inputId](const auto& input) { return input.first == inputId; });
        if (found == node.inputs.end())
            node.inputs.emplace_back(std::move(inputId), std::move(binding));
        else
            found->second = std::move(binding);
    }

    inline void ClearFlowInput(Storage::FlowNode& node,
        std::string_view inputId) {
        std::erase_if(node.inputs,
            [inputId](const auto& input) { return input.first == inputId; });
    }

    inline std::string FlowPortAlias(const Storage::FlowNode& node,
        std::string_view portId) {
        const auto found = std::find_if(node.portAliases.begin(), node.portAliases.end(),
            [portId](const auto& alias) { return alias.first == portId; });
        return found == node.portAliases.end() ? std::string{} : found->second;
    }

    inline std::string FlowVariableAlias(const Storage::FlowNode& node,
        std::string_view portId) {
        const auto found = std::find_if(node.variableAliases.begin(),
            node.variableAliases.end(), [portId](const auto& alias) {
                return alias.first == portId;
            });
        if (found != node.variableAliases.end()) return found->second;
        if (node.type == ActionSetVariable && portId == "value") {
            const auto* value = Storage::FlowJson::Find(node.parameters, "name");
            if (value) if (const auto* name = value->get_if<std::string>()) return *name;
        }
        return {};
    }

    inline std::vector<FlowInputDescriptor> DescribeFlowInputs(
        std::string_view type) {
        if (type == ActionMoveFile || type == ActionMapFile ||
            type == ActionRegexRename || type == ActionReadText ||
            type == ActionRunProgram)
            return { { "file", FlowValueType::file, "source" } };
        if (type == ControlIf) return {
            { "file", FlowValueType::file, "source" },
            { "text", FlowValueType::text, "left" },
            { "boolean", FlowValueType::boolean, "left" },
            { "number", FlowValueType::number, "left" }
        };
        if (type == ActionSetContainer) return {
            { "container", FlowValueType::text, "containerId" },
            { "x", FlowValueType::number, "x" }, { "y", FlowValueType::number, "y" },
            { "width", FlowValueType::number, "width" }, { "height", FlowValueType::number, "height" }
        };
        if (type == ActionRenameContainer) return {
            { "container", FlowValueType::text, "containerId" }
        };
        return {};
    }

    inline std::string EncodeFlowNodeId(std::string_view id) {
        static constexpr char digits[] = "0123456789abcdef";
        std::string encoded;
        encoded.reserve(id.size() * 2);
        for (const unsigned char value : id) {
            encoded.push_back(digits[value >> 4]);
            encoded.push_back(digits[value & 0x0f]);
        }
        return encoded;
    }

    // Legacy expression support is deliberately isolated here. New documents
    // persist FlowInputBinding instead of this runtime context key.
    inline std::string FlowOutputKey(std::string_view nodeId,
        std::string_view portId) {
        return "node." + EncodeFlowNodeId(nodeId) + "." + std::string(portId);
    }

    inline std::string FlowOutputKey(const Storage::FlowNode& node,
        std::string_view portId) {
        return FlowOutputKey(node.id, portId);
    }

    inline std::string FlowOutputExpression(const Storage::FlowNode& node,
        std::string_view portId) {
        return "${" + FlowOutputKey(node, portId) + "}";
    }

    inline FlowPortReference MakeFlowPort(const Storage::FlowNode& node,
        std::string_view portId, FlowValueType valueType, FlowPortScope scope,
        FlowPortSemantic semantic) {
        std::string legacyAlias;
        if ((portId == "file" && (node.type == ActionMoveFile || node.type == ActionMapFile || node.type == ActionRegexRename)) ||
            (portId == "content" && node.type == ActionReadText)) {
            if (const auto* value = Storage::FlowJson::Find(node.parameters, "result"))
                if (const auto* name = value->get_if<std::string>()) legacyAlias = *name;
        }
        const auto* scopeValue = Storage::FlowJson::Find(node.parameters, "scope");
        const auto* variableScope = scopeValue ? scopeValue->get_if<std::string>() : nullptr;
        return { node.id, std::string(portId), node.displayName,
            FlowPortAlias(node, portId), FlowVariableAlias(node, portId),
            valueType, scope, semantic, std::move(legacyAlias), variableScope ? *variableScope : "run" };
    }

    // Retained only to read existing documents and report diagnostics. New
    // editors expose one boolean result per operation, never an error variable.
    inline bool IsLegacyFlowErrorOutput(FlowPortSemantic semantic) noexcept {
        return semantic == FlowPortSemantic::moveError ||
            semantic == FlowPortSemantic::mapError ||
            semantic == FlowPortSemantic::renameError ||
            semantic == FlowPortSemantic::readError ||
            semantic == FlowPortSemantic::containerCreateError ||
            semantic == FlowPortSemantic::containerRenameError ||
            semantic == FlowPortSemantic::programError ||
            semantic == FlowPortSemantic::operationError;
    }

    inline bool IsUserVariableOutput(FlowPortSemantic semantic) noexcept {
        if (IsLegacyFlowErrorOutput(semantic)) return false;
        return semantic == FlowPortSemantic::triggerFile ||
            semantic == FlowPortSemantic::movedFile ||
            semantic == FlowPortSemantic::moveSuccess ||
            semantic == FlowPortSemantic::mappedFile ||
            semantic == FlowPortSemantic::mapSuccess ||
            semantic == FlowPortSemantic::renamedFile ||
            semantic == FlowPortSemantic::renameSuccess ||
            semantic == FlowPortSemantic::fileContent ||
            semantic == FlowPortSemantic::readSuccess ||
            semantic == FlowPortSemantic::conditionResult ||
            semantic == FlowPortSemantic::tipResult ||
            semantic == FlowPortSemantic::containerCreateSuccess ||
            semantic == FlowPortSemantic::containerRenameSuccess ||
            semantic == FlowPortSemantic::programSuccess ||
            semantic == FlowPortSemantic::programExitCode ||
            semantic == FlowPortSemantic::calculationResult ||
            semantic == FlowPortSemantic::informationValue ||
            semantic == FlowPortSemantic::operationSuccess ||
            semantic == FlowPortSemantic::variableValue ||
            semantic == FlowPortSemantic::promptValue ||
            semantic == FlowPortSemantic::promptSelectionIndex ||
            semantic == FlowPortSemantic::loopIterations;

    }

    inline bool IsLegacyFlowVariableOutput(FlowPortSemantic semantic) noexcept {
        return IsLegacyFlowErrorOutput(semantic) ||
            semantic == FlowPortSemantic::containerCreatedId ||
            semantic == FlowPortSemantic::containerCreatedName;
    }

    inline std::string LegacyFlowVariableBase(FlowPortSemantic semantic) {
        switch (semantic) {
        case FlowPortSemantic::triggerFile: return "trigger_file";
        case FlowPortSemantic::movedFile: return "moved_file";
        case FlowPortSemantic::moveSuccess: return "move_success";
        case FlowPortSemantic::moveError: return "move_error";
        case FlowPortSemantic::mappedFile: return "mapped_file";
        case FlowPortSemantic::mapSuccess: return "map_success";
        case FlowPortSemantic::mapError: return "map_error";
        case FlowPortSemantic::renamedFile: return "renamed_file";
        case FlowPortSemantic::renameSuccess: return "rename_success";
        case FlowPortSemantic::renameError: return "rename_error";
        case FlowPortSemantic::fileContent: return "file_content";
        case FlowPortSemantic::readSuccess: return "read_success";
        case FlowPortSemantic::readError: return "read_error";
        case FlowPortSemantic::conditionResult: return "condition_result";
        case FlowPortSemantic::tipResult: return "tip_result";
        case FlowPortSemantic::containerCreatedId: return "container_id";
        case FlowPortSemantic::containerCreatedName: return "container_name";
        case FlowPortSemantic::containerCreateSuccess: return "container_create_success";
        case FlowPortSemantic::containerCreateError: return "container_create_error";
        case FlowPortSemantic::containerRenameSuccess: return "container_rename_success";
        case FlowPortSemantic::containerRenameError: return "container_rename_error";
        case FlowPortSemantic::programSuccess: return "program_success";
        case FlowPortSemantic::programExitCode: return "program_exit_code";
        case FlowPortSemantic::programError: return "program_error";
        case FlowPortSemantic::calculationResult: return "calculation_result";
        case FlowPortSemantic::informationValue: return "info";
        case FlowPortSemantic::operationSuccess: return "step_success";
        case FlowPortSemantic::operationError: return "step_error";
        case FlowPortSemantic::variableValue: return "variable";
        case FlowPortSemantic::promptValue: return "prompt_value";
        case FlowPortSemantic::promptSelectionIndex: return "prompt_selection_index";
        case FlowPortSemantic::loopIterations: return "loop_iterations";
        default: return {};
        }
    }

    inline std::string DefaultFlowVariableBase(FlowPortSemantic semantic) {
        auto base = LegacyFlowVariableBase(semantic);
        constexpr std::string_view suffix = "_success";
        if (base.size() >= suffix.size() && base.ends_with(suffix))
            base.replace(base.size() - suffix.size(), suffix.size(), "_results_bool");
        return IsLegacyFlowVariableOutput(semantic) ? std::string{} : base;
    }

    inline constexpr std::string_view FlowFileVariables[] = {
        "FilePath", "FileName", "FileExtension", "FileDirectory"
    };

    inline bool IsFlowFileVariable(std::string_view name) noexcept {
        return std::find(std::begin(FlowFileVariables), std::end(FlowFileVariables), name) !=
            std::end(FlowFileVariables);
    }

    inline bool IsValidFlowVariableAlias(std::string_view name) noexcept {
        if (name.empty() || name.size() > 4096 || IsFlowFileVariable(name) ||
            !Storage::FlowJson::Detail::IsValidUtf8(name)) return false;
        // Dots belong to stable internal output keys, never to user aliases.
        return std::all_of(name.begin(), name.end(), [](unsigned char ch) {
            return ch >= 0x80 || (ch >= 'a' && ch <= 'z') ||
                (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
        });
    }

    struct FlowVariableReference {
        std::string expression;
        std::string alias;
    };

    inline std::vector<FlowVariableReference> ResolveFlowVariables(
        const std::vector<FlowPortReference>& available, bool legacy = false) {
        const auto exposed = [legacy](FlowPortSemantic semantic) {
            return IsUserVariableOutput(semantic) ||
                (legacy && IsLegacyFlowVariableOutput(semantic));
        };
        std::unordered_set<std::string> used;
        for (const auto& port : available)
            if (!port.variableAlias.empty())
                used.insert(port.variableAlias);
        std::vector<FlowVariableReference> variables;
        for (std::size_t index = 0; index < available.size(); ++index) {
            const auto& port = available[index];
            if (!exposed(port.semantic)) continue;
            // A variable assignment intentionally shadows the previous value
            // in the same visible scope. Keep the last producer for a name so
            // ${name} always resolves to the current value inside loops.
            if (!port.variableAlias.empty() && std::any_of(
                available.begin() + static_cast<std::ptrdiff_t>(index + 1),
                available.end(), [&port](const auto& later) {
                    return later.variableAlias == port.variableAlias;
                })) continue;
            auto alias = port.variableAlias;
            if (alias.empty()) {
                const auto base = port.semantic == FlowPortSemantic::informationValue ?
                    "info_" + port.portId : (legacy ? LegacyFlowVariableBase(port.semantic) :
                        DefaultFlowVariableBase(port.semantic));
                alias = base;
                for (std::size_t suffix = 2; !used.insert(alias).second; ++suffix)
                    alias = base + "_" + std::to_string(suffix);
            }
            variables.push_back({ "${" + FlowOutputKey(port.nodeId, port.portId) + "}",
                std::move(alias) });
        }
        return variables;
    }

    inline std::string NormalizeFlowExpression(std::string text) {
        for (const auto name : FlowFileVariables) {
            const auto legacy = "$" + std::string(name) + "$";
            const auto canonical = "${" + std::string(name) + "}";
            std::size_t position = 0;
            while ((position = text.find(legacy, position)) != std::string::npos) {
                text.replace(position, legacy.size(), canonical);
                position += canonical.size();
            }
        }
        return text;
    }

    // Single pass: a replacement must never be interpreted again as another alias.
    inline std::string TransformFlowExpression(std::string text,
        const std::vector<FlowPortReference>& available, bool display) {
        text = NormalizeFlowExpression(std::move(text));
        const auto references = References::Parse(std::string_view(text));
        // Literals and saved stable references need no alias table. This path is
        // also shared by validation, the editor and repeated loop execution.
        if (references.empty() || (!display && std::all_of(references.begin(), references.end(),
            [&text](const auto& span) {
                const auto key = std::string_view(text).substr(span.start + 2, span.length - 3);
                return key.starts_with("node.") || IsFlowFileVariable(key);
            }))) return text;
        const auto variables = ResolveFlowVariables(available);
        const auto legacyVariables = ResolveFlowVariables(available, true);
        std::string result;
        std::size_t cursor = 0;
        for (const auto& span : references) {
            result.append(text, cursor, span.start - cursor);
            const auto token = text.substr(span.start, span.length);
            const auto found = std::find_if(variables.begin(), variables.end(),
                [&](const auto& variable) {
                    return token == (display ? variable.expression : "${" + variable.alias + "}");
                });
            if (found != variables.end()) result += display ? "${" + found->alias + "}" : found->expression;
            else {
                std::string stable;
                for (const auto& variable : legacyVariables)
                    if (token == "${" + variable.alias + "}" || token == variable.expression) {
                        stable = variable.expression;
                        break;
                    }
                for (auto output = available.rbegin(); output != available.rend(); ++output) {
                    if (!stable.empty()) break;
                    const bool legacyResult = !output->legacyVariableAlias.empty() && token == "${" + output->legacyVariableAlias + "}";
                    const bool legacyFile = (token == "${movedPath}" && output->semantic == FlowPortSemantic::movedFile) ||
                        (token == "${mappedPath}" && output->semantic == FlowPortSemantic::mappedFile) ||
                        (token == "${event.path}" && output->semantic == FlowPortSemantic::triggerFile) ||
                        (token == "${event.name}" && output->semantic == FlowPortSemantic::triggerName) ||
                        (token == "${event.type}" && output->semantic == FlowPortSemantic::triggerEventType);
                    if (legacyResult || legacyFile) {
                        stable = "${" + FlowOutputKey(output->nodeId, output->portId) + "}";
                        break;
                    }
                }
                if (stable.empty()) result += token;
                else if (!display) result += stable;
                else {
                    const auto variable = std::find_if(variables.begin(), variables.end(),
                        [&](const auto& entry) { return entry.expression == stable; });
                    result += variable == variables.end() ? token : "${" + variable->alias + "}";
                }
            }
            cursor = span.End();
        }
        result.append(text, cursor, std::string::npos);
        return result;
    }

    inline bool IsFlowExpressionParameter(std::string_view type, std::string_view field) {
        if (field == "source") return type == ActionMoveFile || type == ActionMapFile ||
            type == ActionRegexRename || type == ActionReadText || type == ActionRunProgram || type == ControlIf;
        if (type == ActionMoveFile) return field == "destinationDirectory" || field == "destinationContainerId";
        if (type == ActionMapFile) return field == "containerId";
        if (type == ActionRegexRename) return field == "replacement";
        if (type == ControlIf) return field == "left" || field == "right";
        if (type == InteractionTip) return field == "title" || field == "message" ||
            field == "options" || field == "input" || field == "default";
        if (type == ActionSetVariable) return field == "value";
        if (type == ControlLoop) return field == "condition" || field == "start" ||
            field == "end" || field == "step";
        if (type == ActionCreateContainer) return field == "name" || field == "id" || field == "targetDirectory" ||
            field == "x" || field == "y" || field == "width" || field == "height";
        if (type == ActionRenameContainer) return field == "name" || field == "containerId";
        if (type == ActionSetContainer) return field == "containerId" || field == "x" || field == "y" || field == "width" || field == "height";
        if (type == ActionCalculate) return field == "formula";
        if (type == ActionGetContainer) return field == "query";
        if (type == ActionRunProgram) return field == "commandLine" || field == "executable" ||
            field == "arguments" || field == "workingDirectory";
        return false;
    }

    inline std::vector<FlowPortReference> DescribeFlowOutputs(
        const Storage::FlowNode& node) {
        if (node.id.empty()) return {};
        if (node.type == ActionCalculate || node.type == ActionGetDisplayInfo ||
            node.type == ActionGetTime || node.type == ActionGetContainer) {
            std::vector<FlowPortReference> ports;
            const auto add = [&](std::string_view id, FlowValueType type,
                FlowPortSemantic semantic = FlowPortSemantic::informationValue) {
                ports.push_back(MakeFlowPort(node, id, type, FlowPortScope::following, semantic));
            };
            if (node.type == ActionCalculate)
                add("result", FlowValueType::number, FlowPortSemantic::calculationResult);
            if (node.type == ActionGetDisplayInfo)
                for (const auto key : { "w", "h", "dpi", "scale", "x", "y",
                    "workX", "workY", "workW", "workH" }) add(key, FlowValueType::number);
            if (node.type == ActionGetTime) {
                add("time", FlowValueType::text);
                for (const auto key : { "timestamp", "timestampMs", "monotonicMs", "year", "month", "day", "hour", "minute", "second" })
                    add(key, FlowValueType::number);
            }
            if (node.type == ActionGetContainer) {
                // A stable ID is the container handle. Never persist native pointers
                // or HWNDs: later blocks resolve the live instance on the UI thread.
                for (const auto key : { "id", "name", "mode", "targetDirectory" }) add(key, FlowValueType::text);
                for (const auto key : { "x", "y", "w", "h" }) add(key, FlowValueType::number);
            }
            add("success", FlowValueType::boolean, FlowPortSemantic::operationSuccess);
            add("error", FlowValueType::text, FlowPortSemantic::operationError);
            return ports;
        }
        if (node.type == TriggerDirectory || node.type == TriggerContainer) {
            return {
                MakeFlowPort(node, "file", FlowValueType::file,
                    FlowPortScope::following, FlowPortSemantic::triggerFile),
                MakeFlowPort(node, "path", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::triggerPath),
                MakeFlowPort(node, "name", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::triggerName),
                MakeFlowPort(node, "eventType", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::triggerEventType)
            };
        }
        if (node.type == ActionMoveFile) {
            return {
                MakeFlowPort(node, "file", FlowValueType::file,
                    FlowPortScope::following, FlowPortSemantic::movedFile),
                MakeFlowPort(node, "success", FlowValueType::boolean,
                    FlowPortScope::following, FlowPortSemantic::moveSuccess),
                MakeFlowPort(node, "error", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::moveError)
            };
        }
        if (node.type == ActionMapFile) {
            return {
                MakeFlowPort(node, "file", FlowValueType::file,
                    FlowPortScope::following, FlowPortSemantic::mappedFile),
                MakeFlowPort(node, "success", FlowValueType::boolean,
                    FlowPortScope::following, FlowPortSemantic::mapSuccess),
                MakeFlowPort(node, "error", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::mapError)
            };
        }
        if (node.type == ActionRegexRename) {
            return {
                MakeFlowPort(node, "file", FlowValueType::file,
                    FlowPortScope::following, FlowPortSemantic::renamedFile),
                MakeFlowPort(node, "success", FlowValueType::boolean,
                    FlowPortScope::following, FlowPortSemantic::renameSuccess),
                MakeFlowPort(node, "error", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::renameError)
            };
        }
        if (node.type == ActionReadText) {
            return {
                MakeFlowPort(node, "content", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::fileContent),
                MakeFlowPort(node, "success", FlowValueType::boolean,
                    FlowPortScope::following, FlowPortSemantic::readSuccess),
                MakeFlowPort(node, "error", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::readError)
            };
        }
        if (node.type == ControlIf) {
            return {
                MakeFlowPort(node, "file", FlowValueType::file,
                    FlowPortScope::following, FlowPortSemantic::evaluatedFile),
                MakeFlowPort(node, "matched", FlowValueType::boolean,
                    FlowPortScope::following, FlowPortSemantic::conditionResult),
                MakeFlowPort(node, "then.file", FlowValueType::file,
                    FlowPortScope::thenBranch, FlowPortSemantic::matchedFile),
                MakeFlowPort(node, "else.file", FlowValueType::file,
                    FlowPortScope::elseBranch, FlowPortSemantic::unmatchedFile)
            };
        }
        if (node.type == InteractionTip) {
            return {
                MakeFlowPort(node, "accepted", FlowValueType::boolean,
                    FlowPortScope::following, FlowPortSemantic::tipResult),
                MakeFlowPort(node, "value", FlowValueType::text,
                    FlowPortScope::following, FlowPortSemantic::promptValue),
                MakeFlowPort(node, "selectedIndex", FlowValueType::number,
                    FlowPortScope::following, FlowPortSemantic::promptSelectionIndex)
            };
        }
        if (node.type == ActionSetVariable) {
            const auto type = [&node] {
                const auto* value = Storage::FlowJson::Find(node.parameters, "valueType");
                const auto* text = value ? value->get_if<std::string>() : nullptr;
                return text ? *text : std::string("text");
            }();
            return { MakeFlowPort(node, "value",
                type == "number" ? FlowValueType::number :
                type == "boolean" ? FlowValueType::boolean : FlowValueType::text,
                FlowPortScope::following, FlowPortSemantic::variableValue) };
        }
        if (node.type == ControlLoop) {
            return { MakeFlowPort(node, "iterations", FlowValueType::number,
                FlowPortScope::following, FlowPortSemantic::loopIterations) };
        }
        if (node.type == ActionCreateContainer) return {
            MakeFlowPort(node, "id", FlowValueType::text, FlowPortScope::following,
                FlowPortSemantic::containerCreatedId),
            MakeFlowPort(node, "name", FlowValueType::text, FlowPortScope::following,
                FlowPortSemantic::containerCreatedName),
            MakeFlowPort(node, "success", FlowValueType::boolean, FlowPortScope::following,
                FlowPortSemantic::containerCreateSuccess),
            MakeFlowPort(node, "error", FlowValueType::text, FlowPortScope::following,
                FlowPortSemantic::containerCreateError)
        };
        if (node.type == ActionSetContainer) return {
            MakeFlowPort(node,"id",FlowValueType::text,FlowPortScope::following,FlowPortSemantic::informationValue),
            MakeFlowPort(node,"x",FlowValueType::number,FlowPortScope::following,FlowPortSemantic::informationValue),
            MakeFlowPort(node,"y",FlowValueType::number,FlowPortScope::following,FlowPortSemantic::informationValue),
            MakeFlowPort(node,"w",FlowValueType::number,FlowPortScope::following,FlowPortSemantic::informationValue),
            MakeFlowPort(node,"h",FlowValueType::number,FlowPortScope::following,FlowPortSemantic::informationValue),
            MakeFlowPort(node,"success",FlowValueType::boolean,FlowPortScope::following,FlowPortSemantic::operationSuccess),
            MakeFlowPort(node,"error",FlowValueType::text,FlowPortScope::following,FlowPortSemantic::operationError)
        };
        if (node.type == ActionRenameContainer) return {
            MakeFlowPort(node, "success", FlowValueType::boolean, FlowPortScope::following,
                FlowPortSemantic::containerRenameSuccess),
            MakeFlowPort(node, "error", FlowValueType::text, FlowPortScope::following,
                FlowPortSemantic::containerRenameError)
        };
        if (node.type == ActionRunProgram) return {
            MakeFlowPort(node, "success", FlowValueType::boolean, FlowPortScope::following,
                FlowPortSemantic::programSuccess),
            MakeFlowPort(node, "exitCode", FlowValueType::text, FlowPortScope::following,
                FlowPortSemantic::programExitCode),
            MakeFlowPort(node, "error", FlowValueType::text, FlowPortScope::following,
                FlowPortSemantic::programError)
        };
        return {};
    }

    inline void AppendFlowOutputs(std::vector<FlowPortReference>& output,
        const Storage::FlowNode& node, FlowPortScope scope) {
        if (!node.enabled) return;
        for (auto& reference : DescribeFlowOutputs(node)) {
            const bool conditionResultInBranch = node.type == ControlIf &&
                reference.semantic == FlowPortSemantic::conditionResult &&
                (scope == FlowPortScope::thenBranch ||
                    scope == FlowPortScope::elseBranch);
            if (reference.scope != scope && !conditionResultInBranch) continue;
            if (std::none_of(output.begin(), output.end(),
                [&reference](const auto& existing) {
                    return existing.nodeId == reference.nodeId &&
                        existing.portId == reference.portId;
                })) output.push_back(std::move(reference));
        }
    }

    inline void AppendFlowLoopVariableOutput(
        std::vector<FlowPortReference>& output,
        const Storage::FlowNode& node) {
        if (!node.enabled || node.type != ControlLoop ||
            Storage::FlowJson::Find(node.parameters, "mode") == nullptr)
            return;
        const auto* modeValue = Storage::FlowJson::Find(node.parameters, "mode");
        const auto* mode = modeValue ? modeValue->get_if<std::string>() : nullptr;
        if (!mode || *mode != "for") return;
        const auto* variableValue = Storage::FlowJson::Find(node.parameters, "variable");
        const auto* variable = variableValue ? variableValue->get_if<std::string>() : nullptr;
        if (!variable || variable->empty()) return;
        auto reference = MakeFlowPort(node, "loopVariable", FlowValueType::number,
            FlowPortScope::following, FlowPortSemantic::loopIterations);
        reference.variableAlias = *variable;
        reference.portAlias = *variable;
        if (std::none_of(output.begin(), output.end(), [&reference](const auto& existing) {
            return existing.nodeId == reference.nodeId &&
                existing.portId == reference.portId;
        })) output.push_back(std::move(reference));
    }

    inline void AppendFlowListOutputs(std::vector<FlowPortReference>& output,
        const std::vector<Storage::FlowNode>& nodes) {
        for (const auto& node : nodes) {
            for (const auto& branch : node.branches)
                AppendFlowListOutputs(output, branch.second);
            AppendFlowOutputs(output, node, FlowPortScope::following);
        }
    }

    inline std::vector<FlowPortReference> FlowValuesBefore(
        const Storage::FlowDocument& document, std::size_t actionLimit) {
        std::vector<FlowPortReference> values;
        if (document.trigger && IsAutomaticTrigger(document.trigger->type))
            AppendFlowOutputs(values, *document.trigger, FlowPortScope::following);
        const auto count = (std::min)(actionLimit, document.actions.size());
        for (std::size_t index = 0; index < count; ++index)
            AppendFlowOutputs(values, document.actions[index], FlowPortScope::following);
        return values;
    }

    inline std::vector<FlowPortReference> FlowBranchValuesBefore(
        const Storage::FlowDocument& document, std::size_t parentIndex,
        std::string_view branchName, std::size_t childLimit) {
        auto values = FlowValuesBefore(document, parentIndex);
        if (parentIndex >= document.actions.size()) return values;
        const auto& parent = document.actions[parentIndex];
        const auto branchScope = branchName == "then" ? FlowPortScope::thenBranch :
            (branchName == "else" ? FlowPortScope::elseBranch :
                FlowPortScope::following);
        if (branchScope != FlowPortScope::following)
            AppendFlowOutputs(values, parent, branchScope);
        for (const auto& branch : parent.branches) {
            if (branch.first != branchName) continue;
            if (branchName == "body")
                AppendFlowLoopVariableOutput(values, parent);
            const auto count = (std::min)(childLimit, branch.second.size());
            for (std::size_t index = 0; index < count; ++index)
                AppendFlowOutputs(values, branch.second[index],
                    FlowPortScope::following);
            break;
        }
        return values;
    }

    inline bool FindFlowValuesBeforeNodeInList(
        const std::vector<Storage::FlowNode>& nodes, std::string_view nodeId,
        std::vector<FlowPortReference>& available,
        std::vector<FlowPortReference>& result) {
        for (const auto& node : nodes) {
            if (node.id == nodeId) {
                result = available;
                return true;
            }
            for (const auto& branch : node.branches) {
                auto branchAvailable = available;
                if (branch.first == "body") {
                    AppendFlowLoopVariableOutput(branchAvailable, node);
                }
                else AppendFlowOutputs(branchAvailable, node,
                    branch.first == "then" ? FlowPortScope::thenBranch :
                    FlowPortScope::elseBranch);
                if (FindFlowValuesBeforeNodeInList(branch.second, nodeId,
                    branchAvailable, result)) return true;
            }
            AppendFlowOutputs(available, node, FlowPortScope::following);
        }
        return false;
    }

    inline std::vector<FlowPortReference> FlowValuesBeforeNode(
        const Storage::FlowDocument& document, std::string_view nodeId) {
        std::vector<FlowPortReference> available;
        if (document.trigger && IsAutomaticTrigger(document.trigger->type))
            AppendFlowOutputs(available, *document.trigger, FlowPortScope::following);
        std::vector<FlowPortReference> result;
        FindFlowValuesBeforeNodeInList(document.actions, nodeId, available, result);
        return result;
    }

    inline const Storage::FlowNode* FindFlowNodeById(
        const std::vector<Storage::FlowNode>& nodes,
        std::string_view nodeId) noexcept {
        for (const auto& node : nodes) {
            if (node.id == nodeId) return &node;
            for (const auto& branch : node.branches)
                if (const auto* found = FindFlowNodeById(branch.second, nodeId))
                    return found;
        }
        return nullptr;
    }

    inline std::vector<FlowPortReference> FlowBranchValuesAtEnd(
        const Storage::FlowDocument& document, std::string_view parentNodeId,
        std::string_view branchName) {
        auto available = FlowValuesBeforeNode(document, parentNodeId);
        const auto* parent = FindFlowNodeById(document.actions, parentNodeId);
        if (!parent) return available;
        if (branchName == "body") {
            AppendFlowLoopVariableOutput(available, *parent);
        }
        else AppendFlowOutputs(available, *parent,
            branchName == "then" ? FlowPortScope::thenBranch :
            FlowPortScope::elseBranch);
        for (const auto& branch : parent->branches) {
            if (branch.first != branchName) continue;
            for (const auto& child : branch.second)
                AppendFlowOutputs(available, child, FlowPortScope::following);
            break;
        }
        return available;
    }

    inline std::optional<FlowPortReference> FindFlowOutput(
        const Storage::FlowDocument& document, std::string_view nodeId,
        std::string_view portId) {
        auto inspect = [nodeId, portId](const Storage::FlowNode& node)
            -> std::optional<FlowPortReference> {
            if (node.id != nodeId) return std::nullopt;
            for (auto& reference : DescribeFlowOutputs(node))
                if (reference.portId == portId) return reference;
            return std::nullopt;
        };
        if (document.trigger) {
            if (auto found = inspect(*document.trigger)) return found;
        }
        std::vector<const Storage::FlowNode*> pending;
        for (const auto& node : document.actions) pending.push_back(&node);
        while (!pending.empty()) {
            const auto* node = pending.back();
            pending.pop_back();
            if (auto found = inspect(*node)) return found;
            for (const auto& branch : node->branches)
                for (const auto& child : branch.second) pending.push_back(&child);
        }
        return std::nullopt;
    }

    inline void AppendFlowConsumers(
        const std::vector<Storage::FlowNode>& nodes,
        std::string_view producerId, std::string_view portId,
        std::vector<FlowConsumerReference>& consumers) {
        for (const auto& candidate : nodes) {
            for (const auto& input : candidate.inputs) {
                if (input.second.nodeId == producerId &&
                    input.second.portId == portId)
                    consumers.push_back({ candidate.id, input.first });
            }
            for (const auto& branch : candidate.branches)
                AppendFlowConsumers(branch.second, producerId, portId, consumers);
        }
    }

    // Compile before any metadata edit so imported/direct aliases also survive renames.
    inline bool CanonicalizeFlowExpressions(Storage::FlowDocument& document) {
        bool changed = false;
        const auto compile = [&](const auto& self, std::vector<Storage::FlowNode>& nodes,
            std::vector<FlowPortReference> available) -> void {
            for (auto& node : nodes) {
                for (auto& parameter : node.parameters) {
                    if (!IsFlowExpressionParameter(node.type, parameter.first)) continue;
                    if (auto* text = parameter.second.get_if<std::string>()) {
                        auto canonical = TransformFlowExpression(*text, available, false);
                        changed = changed || canonical != *text;
                        *text = std::move(canonical);
                    }
                }
                for (auto& branch : node.branches) {
                    auto branchAvailable = available;
                    if (branch.first == "body") {
                        AppendFlowLoopVariableOutput(branchAvailable, node);
                    }
                    else AppendFlowOutputs(branchAvailable, node, branch.first == "then" ?
                        FlowPortScope::thenBranch : FlowPortScope::elseBranch);
                    self(self, branch.second, std::move(branchAvailable));
                }
                AppendFlowOutputs(available, node, FlowPortScope::following);
            }
        };
        compile(compile, document.actions, FlowValuesBefore(document, 0));
        return changed;
    }

    inline std::vector<FlowConsumerReference> FlowConsumersOf(
        const Storage::FlowDocument& document, std::string_view producerId,
        std::string_view portId) {
        std::vector<FlowConsumerReference> consumers;
        AppendFlowConsumers(document.actions, producerId, portId, consumers);
        const auto expression = "${" + FlowOutputKey(producerId, portId) + "}";
        const auto inspect = [&](const auto& self, const std::vector<Storage::FlowNode>& nodes,
            std::vector<FlowPortReference> available) -> void {
            for (const auto& node : nodes) {
                for (const auto& parameter : node.parameters) {
                    if (!IsFlowExpressionParameter(node.type, parameter.first)) continue;
                    const auto* text = parameter.second.get_if<std::string>();
                    if (!text) continue;
                    const auto compiled = TransformFlowExpression(*text, available, false);
                    if (compiled.find(expression) == std::string::npos) continue;
                    if (std::none_of(consumers.begin(), consumers.end(), [&](const auto& consumer) {
                        return consumer.nodeId == node.id && consumer.inputId == parameter.first;
                    })) consumers.push_back({node.id, parameter.first});
                }
                for (const auto& branch : node.branches) {
                    auto branchAvailable = available;
                    if (branch.first == "body") {
                        AppendFlowLoopVariableOutput(branchAvailable, node);
                    }
                    else AppendFlowOutputs(branchAvailable, node, branch.first == "then" ?
                        FlowPortScope::thenBranch : FlowPortScope::elseBranch);
                    self(self, branch.second, std::move(branchAvailable));
                }
                AppendFlowOutputs(available, node, FlowPortScope::following);
            }
        };
        inspect(inspect, document.actions, FlowValuesBefore(document, 0));
        return consumers;
    }

    inline const FlowPortReference* FindVisibleFlowOutput(
        const std::vector<FlowPortReference>& available,
        const Storage::FlowInputBinding& binding) noexcept {
        const auto found = std::find_if(available.begin(), available.end(),
            [&binding](const auto& output) {
                return output.nodeId == binding.nodeId &&
                    output.portId == binding.portId;
            });
        return found == available.end() ? nullptr : &*found;
    }

    inline bool ValidateFlowExpression(std::string text,
        const std::vector<FlowPortReference>& available, bool localFile = false) {
        text = TransformFlowExpression(std::move(text), available, false);
        const auto spans = References::Parse(std::string_view(text));
        std::size_t cursor = 0;
        for (const auto& span : spans) {
            const auto opening = text.find("${", cursor);
            if (opening != span.start) return false;
            const auto key = text.substr(span.start + 2, span.length - 3);
            bool visible = false;
            for (const auto& output : available) {
                if (key == FlowOutputKey(output.nodeId, output.portId)) visible = true;
                if (output.valueType == FlowValueType::file && IsFlowFileVariable(key)) visible = true;
                if ((output.semantic == FlowPortSemantic::triggerFile && key.rfind("event.", 0) == 0 &&
                    (key == "event.path" || key == "event.name" || key == "event.type" || key == "event.containerId")) ||
                    (output.semantic == FlowPortSemantic::movedFile && key == "movedPath") ||
                    (output.semantic == FlowPortSemantic::mappedFile && key == "mappedPath")) visible = true;
            }
            if (!visible && !(localFile && IsFlowFileVariable(key))) return false;
            cursor = span.End();
        }
        return text.find("${", cursor) == std::string::npos;
    }

    inline FlowDataflowValidationResult ValidateNodeInputs(
        const Storage::FlowNode& node,
        const std::vector<FlowPortReference>& available,
        const std::string& path,
        std::unordered_set<std::string>& variableAliases) {
        for (const auto& parameter : node.parameters) {
            if (!IsFlowExpressionParameter(node.type, parameter.first)) continue;
            const auto* text = parameter.second.get_if<std::string>();
            const bool localFile = FindFlowInput(node, "file") != nullptr ||
                Storage::FlowJson::Find(node.parameters, "source") != nullptr;
            if (text && !ValidateFlowExpression(*text, available,
                localFile && parameter.first != "source"))
                return { false, "variable reference is incomplete or not visible before this module",
                    path + ".parameters." + parameter.first };
        }
        const auto descriptors = DescribeFlowInputs(node.type);
        for (std::size_t index = 0; index < node.inputs.size(); ++index) {
            const auto& input = node.inputs[index];
            if (std::any_of(node.inputs.begin(), node.inputs.begin() + index,
                [&input](const auto& existing) {
                    return existing.first == input.first;
                })) return { false, "input port cannot be connected more than once",
                    path + ".inputs." + input.first };
            const auto descriptor = std::find_if(descriptors.begin(), descriptors.end(),
                [&input](const auto& candidate) { return candidate.id == input.first; });
            if (descriptor == descriptors.end())
                return { false, "module does not declare this input port",
                    path + ".inputs." + input.first };
            const auto* output = FindVisibleFlowOutput(available, input.second);
            if (!output)
                return { false, "input source is not visible before this module",
                    path + ".inputs." + input.first };
            if (output->valueType != descriptor->valueType)
                return { false, "input and output port types do not match",
                    path + ".inputs." + input.first };
        }
        for (std::size_t index = 0; index < node.portAliases.size(); ++index) {
            const auto& alias = node.portAliases[index];
            if (std::any_of(node.portAliases.begin(), node.portAliases.begin() + index,
                [&alias](const auto& existing) {
                    return existing.first == alias.first;
                })) return { false, "output port cannot have more than one alias",
                    path + ".portAliases." + alias.first };
            const auto outputs = DescribeFlowOutputs(node);
            if (std::none_of(outputs.begin(), outputs.end(), [&alias](const auto& output) {
                return output.portId == alias.first;
            })) return { false, "module does not declare this output port",
                path + ".portAliases." + alias.first };
        }
        const auto visibleVariables = ResolveFlowVariables(available);
        if (node.type == ActionSetVariable) {
            const auto* value = Storage::FlowJson::Find(node.parameters, "name");
            const auto* name = value ? value->get_if<std::string>() : nullptr;
            if (!name || !IsValidFlowVariableAlias(*name))
                return { false, "variable name is invalid", path + ".parameters.name" };
            const auto declared = DescribeFlowOutputs(node).front().valueType;
            const auto variableScope = DescribeFlowOutputs(node).front().variableScope;
            for (const auto& output : available)
                if (output.variableAlias == *name) {
                    if (output.semantic != FlowPortSemantic::variableValue)
                        return {false,"mutable variable cannot overwrite an output alias",path+".parameters.name"};
                    if (output.valueType != declared)
                        return {false,"variable reassignment must retain its declared type",path+".parameters.valueType"};
                    if (output.variableScope != variableScope)
                        return {false,"variable reassignment must retain its scope",path+".parameters.scope"};
                }
            const bool visible = std::any_of(visibleVariables.begin(), visibleVariables.end(),
                [name](const auto& variable) { return variable.alias == *name; });
            if (!visible && !variableAliases.emplace(*name).second)
                return { false, "variable alias must be unique within the Flow",
                    path + ".parameters.name" };
        }
        for (std::size_t index = 0; index < node.variableAliases.size(); ++index) {
            const auto& alias = node.variableAliases[index];
            if (std::any_of(node.variableAliases.begin(),
                node.variableAliases.begin() + index,
                [&alias](const auto& existing) {
                    return existing.first == alias.first;
                })) return { false, "output port cannot have more than one variable alias",
                    path + ".variableAliases." + alias.first };
            if (!IsValidFlowVariableAlias(alias.second))
                return { false, "variable alias contains unsupported characters",
                    path + ".variableAliases." + alias.first };
            const auto outputs = DescribeFlowOutputs(node);
            const auto output = std::find_if(outputs.begin(), outputs.end(),
                [&alias](const auto& candidate) {
                    return candidate.portId == alias.first;
                });
            if (output == outputs.end() || (!IsUserVariableOutput(output->semantic) &&
                !IsLegacyFlowVariableOutput(output->semantic)))
                return { false, "module does not expose this output as a variable",
                    path + ".variableAliases." + alias.first };
            if (!variableAliases.emplace(alias.second).second)
                return { false, "variable alias must be unique within the Flow",
                    path + ".variableAliases." + alias.first };
            if (std::any_of(visibleVariables.begin(), visibleVariables.end(), [&alias](const auto& variable) {
                return variable.alias == alias.second;
            })) return { false, "variable alias must be unique within the Flow",
                path + ".variableAliases." + alias.first };
        }
        return {};
    }

    inline FlowDataflowValidationResult ValidateFlowNodeList(
        const std::vector<Storage::FlowNode>& nodes,
        std::vector<FlowPortReference>& available, const std::string& listPath,
        std::unordered_set<std::string>& variableAliases,
        std::size_t loopDepth = 0) {
        for (std::size_t index = 0; index < nodes.size(); ++index) {
            const auto& node = nodes[index];
            const auto path = listPath + "[" + std::to_string(index) + "]";
            if (node.type == ControlBreak && loopDepth == 0)
                return { false, "break module must be inside a loop body",
                    path + ".type" };
            auto result = ValidateNodeInputs(node, available, path, variableAliases);
            if (!result) return result;
            for (const auto& branch : node.branches) {
                auto branchAvailable = available;
                if (branch.first == "body") {
                    AppendFlowLoopVariableOutput(branchAvailable, node);
                }
                else AppendFlowOutputs(branchAvailable, node,
                    branch.first == "then" ? FlowPortScope::thenBranch :
                    FlowPortScope::elseBranch);
                result = ValidateFlowNodeList(branch.second, branchAvailable,
                    path + ".branches." + branch.first, variableAliases,
                    loopDepth + (node.type == ControlLoop && branch.first == "body" ? 1 : 0));
                if (!result) return result;
                if (node.type == ControlLoop && branch.first == "body")
                    AppendFlowListOutputs(available, branch.second);
            }
            AppendFlowOutputs(available, node, FlowPortScope::following);
        }
        return {};
    }

    inline FlowDataflowValidationResult ValidateFlowDataflow(
        const Storage::FlowDocument& document) {
        std::unordered_set<std::string> variableAliases;
        if (document.trigger) {
            const auto triggerResult = ValidateNodeInputs(
                *document.trigger, {}, "$.trigger", variableAliases);
            if (!triggerResult) return triggerResult;
        }
        auto available = FlowValuesBefore(document, 0);
        return ValidateFlowNodeList(document.actions, available, "$.actions",
            variableAliases);
    }

} // namespace PoggetCore::Flow
