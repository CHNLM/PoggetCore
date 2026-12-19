#pragma once
#ifdef POGGET_MCP
#include "AgentHttp.hpp"
#include <wincrypt.h>
#pragma comment(lib, "crypt32.lib")

namespace PoggetCore::Agent {
inline std::string ProtectKey(const std::string& key) {
    if (key.empty()) return {};
    if (key.size()>MAXDWORD) throw std::runtime_error("Encrypted data exceeds Windows limits");
    DATA_BLOB input{static_cast<DWORD>(key.size()), reinterpret_cast<BYTE*>(const_cast<char*>(key.data()))}, output{};
    if (!CryptProtectData(&input, L"Pogget Agent API key", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
        throw std::runtime_error("Windows could not encrypt the API key");
    struct Free { DATA_BLOB& blob; ~Free() { SecureZeroMemory(blob.pbData, blob.cbData); LocalFree(blob.pbData); } } free{output};
    static constexpr char hex[] = "0123456789abcdef";
    std::string result; result.reserve(output.cbData * 2);
    for (DWORD i = 0; i < output.cbData; ++i) { result += hex[output.pbData[i] >> 4]; result += hex[output.pbData[i] & 15]; }
    return result;
}
inline std::string UnprotectKey(const std::string& value, size_t maxEncoded = 65536) {
    if (value.empty()) return {};
    if (value.size() > maxEncoded || value.size() % 2 || value.size()/2 > MAXDWORD) throw std::runtime_error("Invalid encrypted data");
    std::vector<BYTE> bytes;
    auto nibble = [](char ch) -> int { if(ch >= '0' && ch <= '9') return ch - '0'; if(ch >= 'a' && ch <= 'f') return ch - 'a' + 10; throw std::runtime_error("Invalid encrypted API key"); };
    for (size_t i = 0; i < value.size(); i += 2) bytes.push_back(static_cast<BYTE>((nibble(value[i]) << 4) | nibble(value[i + 1])));
    DATA_BLOB input{static_cast<DWORD>(bytes.size()), bytes.data()}, output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
        throw std::runtime_error("API key belongs to another Windows account or is damaged. Enter it again.");
    std::string key(reinterpret_cast<char*>(output.pbData), output.cbData);
    SecureZeroMemory(output.pbData, output.cbData); LocalFree(output.pbData);
    return key;
}
struct Profiles {
    std::vector<Model> models;
    std::string selected;
    bool keyUnavailable = false;
};
inline std::string ModelSignature(const Model& model) {
    return Serialize(Object{{"base_url",model.baseUrl},{"model",model.model},{"api",int64_t(model.api)},{"custom_endpoint",model.customEndpoint}});
}
inline std::string SaveProfiles(const Profiles& profiles) {
    Array values;
    for (const auto& model : profiles.models) {
        ValidateModel(model);
        values.emplace_back(Object{{"id",model.id},{"name",model.name},{"base_url",model.baseUrl},
            {"key_dpapi",ProtectKey(model.key)},{"model",model.model},{"api",model.api==Api::OpenAI?"openai":model.api==Api::Responses?"responses":"anthropic"},
            {"custom_endpoint",model.customEndpoint},{"vision",model.vision},{"effort",model.effort}});
    }
    return Serialize(Object{{"version",int64_t(1)},{"selected",profiles.selected},{"models",std::move(values)}});
}
inline Profiles LoadProfiles(const std::string& text) {
    Profiles result;
    if (text.empty()) return result;
    const auto root = Parse(text);
    const auto* version = At(root,"version").get_if<int64_t>();
    const auto* models = At(root,"models").get_if<Array>();
    if (!version || *version != 1 || !models || models->size()>64) throw std::runtime_error("Invalid model settings");
    result.selected = String(At(root,"selected"));
    std::set<std::string> ids;
    for (const auto& value : *models) {
        Model model;
        model.id=String(At(value,"id")); model.name=String(At(value,"name")); model.baseUrl=String(At(value,"base_url"));
        model.model=String(At(value,"model")); model.effort=String(At(value,"effort"));
        const auto api=String(At(value,"api"));
        if (api!="openai" && api!="anthropic" && api!="responses") throw std::runtime_error("Unknown API format");
        model.api=api=="anthropic"?Api::Anthropic:api=="responses"?Api::Responses:Api::OpenAI;
        if (const auto* flag=At(value,"custom_endpoint").get_if<bool>()) model.customEndpoint=*flag;
        if (const auto* flag=At(value,"vision").get_if<bool>()) model.vision=*flag;
        if (model.id.empty() || model.id.size()>256 || !ids.insert(model.id).second) throw std::runtime_error("Invalid model identifier");
        try {model.key=UnprotectKey(String(At(value,"key_dpapi")));} catch (...) { result.keyUnavailable=true; }
        ValidateModel(model); result.models.push_back(std::move(model));
    }
    if (!ids.count(result.selected)) result.selected=result.models.empty()?"":result.models.front().id;
    return result;
}
} // namespace PoggetCore::Agent
#endif
