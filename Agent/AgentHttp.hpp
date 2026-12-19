#pragma once
#ifdef POGGET_MCP
#include "AgentProtocol.hpp"
#include <windows.h>
#include <winhttp.h>
#include <mutex>
#include <chrono>
#pragma comment(lib, "winhttp.lib")

namespace PoggetCore::Agent {
inline std::wstring Wide(const std::string& value) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (!size && !value.empty()) throw std::runtime_error("Invalid UTF-8 text");
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), size);
    return result;
}
struct Endpoint { std::wstring host, path; INTERNET_PORT port = 0; bool secure = true; };
inline Endpoint ResolveEndpoint(const Model& model) {
    auto url = Wide(model.baseUrl);
    URL_COMPONENTS parts{}; parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = parts.dwUserNameLength = parts.dwPasswordLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || !parts.dwHostNameLength || parts.dwUserNameLength ||
        parts.dwPasswordLength || parts.dwExtraInfoLength || (parts.nScheme != INTERNET_SCHEME_HTTPS && parts.nScheme != INTERNET_SCHEME_HTTP))
        throw std::runtime_error("Enter a valid API base URL without credentials, query or fragment");
    Endpoint result;
    result.host.assign(parts.lpszHostName, parts.dwHostNameLength);
    result.path.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
    result.secure = parts.nScheme == INTERNET_SCHEME_HTTPS; result.port = parts.nPort;
    // Custom local inference servers may use HTTP; remote credentials require TLS.
    if (!result.secure && result.host != L"localhost" && result.host != L"127.0.0.1" && result.host != L"[::1]" && result.host != L"::1")
        throw std::runtime_error("Remote APIs require HTTPS");
    if (model.customEndpoint) {
        if (result.path.empty() || result.path == L"/") throw std::runtime_error("Enter the complete custom API endpoint path");
        return result;
    }
    while (!result.path.empty() && result.path.back() == L'/') result.path.pop_back();
    const std::wstring suffix = model.api == Api::OpenAI ? L"/chat/completions" : model.api == Api::Responses ? L"/responses" : L"/messages";
    for (const auto* known : { L"/chat/completions", L"/responses", L"/messages" }) {
        const std::wstring path=known;
        if (result.path.size()>=path.size() && result.path.compare(result.path.size()-path.size(),path.size(),path)==0 && path!=suffix)
            throw std::runtime_error("API endpoint does not match the selected request format");
    }
    if (result.path.size() >= suffix.size() && result.path.compare(result.path.size() - suffix.size(), suffix.size(), suffix) == 0) return result;
    if (result.path.empty()) result.path = L"/v1";
    result.path += suffix;
    return result;
}
inline void ValidateModel(const Model& model) {
    ResolveEndpoint(model);
    if (model.model.empty() || model.model.size() > 256 || model.name.empty() || model.name.size() > 256)
        throw std::runtime_error("Enter a display name and model name (up to 256 bytes)");
    if (model.key.size() > 8192 || model.key.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Invalid API key");
    if (model.effort != "default" && model.effort != "none" && model.effort != "low" && model.effort != "medium" && model.effort != "high")
        throw std::runtime_error("Invalid reasoning effort");
}
class HttpStream final {
    struct Handle { HINTERNET value = nullptr; ~Handle() { if (value) WinHttpCloseHandle(value); } };
    std::mutex mutex_;
    HINTERNET request_ = nullptr;
    std::atomic_bool cancelled_{false};
    void Release() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (request_) { WinHttpCloseHandle(request_); request_ = nullptr; }
    }
public:
    std::atomic_bool& Cancellation() { return cancelled_; }
    void Cancel() { cancelled_.store(true); Release(); }
    ~HttpStream() { Release(); }
    void Post(const Model& model, const std::string& body, const std::function<void(std::string_view)>& onData) {
        ValidateModel(model); CheckCancelled(cancelled_);
        if(body.size()>MAXDWORD)throw std::runtime_error("Request exceeds Windows HTTP limits");
        const auto endpoint = ResolveEndpoint(model);
        Handle session{WinHttpOpen(L"Pogget Agent/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
        if (!session.value) throw std::runtime_error("Unable to initialize HTTPS");
        WinHttpSetTimeouts(session.value, 15000, 15000, 30000, 90000);
        Handle connection{WinHttpConnect(session.value, endpoint.host.c_str(), endpoint.port, 0)};
        if (!connection.value) throw std::runtime_error("Unable to connect to API host");
        HINTERNET request = WinHttpOpenRequest(connection.value, L"POST", endpoint.path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, endpoint.secure ? WINHTTP_FLAG_SECURE : 0);
        if (!request) throw std::runtime_error("Unable to create API request");
        { std::lock_guard<std::mutex> lock(mutex_); request_ = request; }
        struct Cleanup { HttpStream* owner; ~Cleanup() { owner->Release(); } } cleanup{this};
        CheckCancelled(cancelled_);
        DWORD disabled = WINHTTP_DISABLE_REDIRECTS;
        WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled));
        std::wstring headers = L"Content-Type: application/json\r\nAccept: text/event-stream\r\n";
        if (!model.key.empty()) headers += model.api == Api::OpenAI ? L"Authorization: Bearer " + Wide(model.key) + L"\r\n" : L"x-api-key: " + Wide(model.key) + L"\r\n";
        if (model.api == Api::Anthropic) headers += L"anthropic-version: 2023-06-01\r\n";
        if (!WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(headers.size()),
            const_cast<char*>(body.data()), static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0) ||
            !WinHttpReceiveResponse(request, nullptr)) {
            CheckCancelled(cancelled_);
            throw std::runtime_error("API connection failed or timed out. Check the URL and network.");
        }
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
            throw std::runtime_error("Unable to read API status");
        if (status != 200) {
            const std::string hint = status == 401 || status == 403 ? "Check the API key and model access." :
                status == 402 ? "Check the API account balance." : status == 429 ? "Rate limit reached. Wait before retrying." :
                status == 400 || status == 404 || status == 422 ? "Check base URL, API format, model name and reasoning setting." :
                status >= 500 ? "The API is temporarily unavailable." : "Check the API configuration.";
            throw std::runtime_error("HTTP " + std::to_string(status) + ". " + hint);
        }
        wchar_t contentType[256]{}; size = sizeof(contentType);
        if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX, contentType, &size, WINHTTP_NO_HEADER_INDEX) ||
            std::wstring(contentType).find(L"text/event-stream") == std::wstring::npos)
            throw std::runtime_error("The API did not return an SSE stream. Check its API format.");
        const auto started = std::chrono::steady_clock::now();
        size_t total = 0;
        for (;;) {
            CheckCancelled(cancelled_);
            if (std::chrono::steady_clock::now() - started > std::chrono::minutes(10)) throw std::runtime_error("API response time limit reached");
            char bytes[8192]; DWORD read = 0;
            if (!WinHttpReadData(request, bytes, sizeof(bytes), &read)) {
                CheckCancelled(cancelled_); throw std::runtime_error("The response stream was interrupted. Retry the request.");
            }
            if (!read) break;
            total += read;
            if (total > 8 * 1024 * 1024) throw std::runtime_error("API stream exceeds size limit");
            onData(std::string_view(bytes, read));
        }
    }
};
} // namespace PoggetCore::Agent
#endif
