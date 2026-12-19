#pragma once

#ifdef POGGET_MCP

#include "../Storage/FlowJson.hpp"
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace PoggetCore::MCP {

    namespace Json = Storage::FlowJson;

    struct Tool {
        std::string name;
        std::string description;
        Json::Value inputSchema;
        // The adapter owns validation of application state and authorization.
        std::function<Json::Value(const Json::Value::Object&)> invoke;
    };

    class Protocol {
        std::map<std::string, Tool> tools_;

        static Json::Value Object(Json::Value::Object value) {
            return Json::Value(std::move(value));
        }

        static Json::Value Response(const Json::Value& id, Json::Value payload,
            bool error = false) {
            return Object({ { "jsonrpc", "2.0" }, { "id", id },
                { error ? "error" : "result", std::move(payload) } });
        }

        static Json::Value Error(const Json::Value& id, std::int64_t code,
            std::string message) {
            return Response(id, Object({ { "code", code },
                { "message", std::move(message) } }), true);
        }

        static bool ValidId(const Json::Value& value) {
            return value.get_if<std::int64_t>() || value.get_if<std::string>();
        }

        static Json::Value ToolError(std::string message) {
            return Object({ { "content", Json::Value::Array{
                Object({ { "type", "text" }, { "text", std::move(message) } }) } },
                { "isError", true } });
        }

    public:
        bool AddTool(Tool tool) {
            if (tool.name.empty() || !tool.invoke ||
                !tool.inputSchema.get_if<Json::Value::Object>()) return false;
            auto name = tool.name;
            return tools_.emplace(std::move(name), std::move(tool)).second;
        }

        // An empty response denotes a JSON-RPC notification.
        std::string Handle(std::string_view request) const {
            Json::Value input;
            Json::Error parseError;
            Json::Limits limits;
            limits.maxInputBytes = 1024 * 1024;
            limits.maxDepth = 32;
            limits.maxValues = 10'000;
            limits.maxStringBytes = 256 * 1024;
            if (!Json::Parse(request, input, parseError, limits))
                return Serialize(Error(nullptr, -32700, "Parse error"));
            const auto* object = input.get_if<Json::Value::Object>();
            if (!object) return Serialize(Error(nullptr, -32600, "Invalid Request"));
            const auto* version = Json::Find(*object, "jsonrpc");
            const auto* methodValue = Json::Find(*object, "method");
            const auto* idValue = Json::Find(*object, "id");
            if (!version || !version->get_if<std::string>() ||
                *version->get_if<std::string>() != "2.0" ||
                !methodValue || !methodValue->get_if<std::string>() ||
                (idValue && !ValidId(*idValue)))
                return Serialize(Error(nullptr, -32600, "Invalid Request"));
            const std::string& method = *methodValue->get_if<std::string>();
            if (!idValue) return {};
            const auto* paramsValue = Json::Find(*object, "params");
            const auto* params = paramsValue ?
                paramsValue->get_if<Json::Value::Object>() : nullptr;
            if (paramsValue && !params)
                return Serialize(Error(*idValue, -32602, "Invalid params"));

            if (method == "initialize") {
                if (!params || !Json::Find(*params, "protocolVersion") ||
                    !Json::Find(*params, "protocolVersion")->get_if<std::string>())
                    return Serialize(Error(*idValue, -32602, "Invalid params"));
                return Serialize(Response(*idValue, Object({
                    { "protocolVersion", "2025-06-18" },
                    { "capabilities", Object({ { "tools", Object({}) } }) },
                    { "serverInfo", Object({ { "name", "pogget" },
                        { "version", "1.0" } }) }
                })));
            }
            if (method == "ping")
                return Serialize(Response(*idValue, Object({})));
            if (method == "tools/list") {
                Json::Value::Array list;
                for (const auto& [name, tool] : tools_)
                    list.push_back(Object({ { "name", name },
                        { "description", tool.description },
                        { "inputSchema", tool.inputSchema } }));
                return Serialize(Response(*idValue,
                    Object({ { "tools", std::move(list) } })));
            }
            if (method == "tools/call") {
                if (!params) return Serialize(Error(*idValue, -32602, "Invalid params"));
                const auto* nameValue = Json::Find(*params, "name");
                const auto* argumentsValue = Json::Find(*params, "arguments");
                const auto* name = nameValue ? nameValue->get_if<std::string>() : nullptr;
                const auto* arguments = argumentsValue ?
                    argumentsValue->get_if<Json::Value::Object>() : nullptr;
                if (!name || (argumentsValue && !arguments))
                    return Serialize(Error(*idValue, -32602, "Invalid params"));
                const auto tool = tools_.find(*name);
                if (tool == tools_.end())
                    return Serialize(Error(*idValue, -32602, "Unknown tool"));
                try {
                    const Json::Value::Object empty;
                    return Serialize(Response(*idValue,
                        tool->second.invoke(arguments ? *arguments : empty)));
                }
                catch (...) {
                    return Serialize(Response(*idValue,
                        ToolError("Tool execution failed")));
                }
            }
            return Serialize(Error(*idValue, -32601, "Method not found"));
        }

        static std::string Serialize(const Json::Value& value) {
            std::string text;
            Json::Error error;
            Json::Limits limits;
            limits.maxInputBytes = 1024 * 1024;
            if (!Json::Stringify(value, text, error, limits))
                return R"({"jsonrpc":"2.0","id":null,"error":{"code":-32603,"message":"Internal error"}})";
            return text;
        }
    };

} // namespace PoggetCore::MCP

#endif // POGGET_MCP
