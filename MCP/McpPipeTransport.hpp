#pragma once

#ifdef POGGET_MCP

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#include <atomic>
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#pragma comment(lib, "Advapi32.lib")

namespace PoggetCore::MCP {

    inline constexpr DWORD MaxPipeMessageBytes = 1024 * 1024;

    inline std::wstring CurrentUserPipeName() {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return {};
        DWORD length = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &length);
        std::vector<BYTE> buffer(length);
        const bool obtained = length > 0 && GetTokenInformation(token,
            TokenUser, buffer.data(), length, &length) != FALSE;
        CloseHandle(token);
        if (!obtained) return {};
        wchar_t* sid = nullptr;
        if (!ConvertSidToStringSidW(
            reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid)) return {};
        DWORD session = 0;
        if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) {
            LocalFree(sid);
            return {};
        }
        std::wstring name = L"\\\\.\\pipe\\Pogget.MCP." +
            std::wstring(sid) + L"." + std::to_wstring(session);
        LocalFree(sid);
#ifdef POGGET_MCP_TESTING
        name += L".Fixture";
#endif
        return name;
    }

    class PipeServer {
    public:
        using Handler = std::function<std::string(std::string_view)>;

        explicit PipeServer(Handler handler, std::wstring suffix = {})
            : handler_(std::move(handler)), suffix_(std::move(suffix)) {}
        PipeServer(const PipeServer&) = delete;
        PipeServer& operator=(const PipeServer&) = delete;
        ~PipeServer() { Stop(); }

        bool Start() {
            if (!threads_.empty() || !handler_) return false;
            try { threads_.reserve(ClientLimit); }
            catch (...) { return false; }
            const auto baseName = CurrentUserPipeName();
            if (baseName.empty()) return false;
            for (wchar_t c : suffix_)
                if (!((c >= L'0' && c <= L'9') ||
                    (c >= L'A' && c <= L'Z') ||
                    (c >= L'a' && c <= L'z') || c == L'.' || c == L'-'))
                    return false;
            pipeName_ = baseName + suffix_;
            const auto sidStart = baseName.find(L"S-1-");
            const auto sidEnd = baseName.find(L'.', sidStart);
            if (sidStart == std::wstring::npos || sidEnd == std::wstring::npos ||
                sidEnd <= sidStart) return false;
            const std::wstring sddl = L"D:P(A;;GA;;;" +
                baseName.substr(sidStart, sidEnd - sidStart) + L")";
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(),
                SDDL_REVISION_1, &securityDescriptor_, nullptr)) return false;
            SECURITY_ATTRIBUTES attributes{};
            attributes.nLength = sizeof(attributes);
            attributes.lpSecurityDescriptor = securityDescriptor_;
            attributes.bInheritHandle = FALSE;
            // Create the first instance before reporting readiness. The first
            // instance flag prevents attaching to a pipe owned by another process.
            std::array<HANDLE, ClientLimit> pipes{};
            for (size_t i = 0; i < pipes.size(); ++i) {
                pipes[i] = CreateNamedPipeW(pipeName_.c_str(),
                    PIPE_ACCESS_DUPLEX | (i == 0 ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                    PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                    ClientLimit, MaxPipeMessageBytes, MaxPipeMessageBytes, 0, &attributes);
                if (pipes[i] == INVALID_HANDLE_VALUE) {
                    for (size_t j = 0; j < i; ++j) CloseHandle(pipes[j]);
                    LocalFree(securityDescriptor_); securityDescriptor_ = nullptr;
                    return false;
                }
            }
            stopping_.store(false);
            for (size_t i = 0; i < pipes.size(); ++i) {
                running_.fetch_add(1);
                try { threads_.emplace_back([this, pipe = pipes[i]] { Run(pipe); }); }
                catch (...) {
                    running_.fetch_sub(1);
                    for (size_t j = i; j < pipes.size(); ++j) CloseHandle(pipes[j]);
                    Stop();
                    if (securityDescriptor_) { LocalFree(securityDescriptor_); securityDescriptor_ = nullptr; }
                    return false;
                }
            }
            return true;
        }

        void Stop() {
            if (threads_.empty()) return;
            stopping_.store(true);
            // Retry cancellation until the worker has exited: a single cancel
            // can race with entering ConnectNamedPipe/ReadFile/WriteFile.
            while (running_.load()) {
                for (auto& thread : threads_) CancelSynchronousIo(thread.native_handle());
                HANDLE wake = CreateFileW(pipeName_.c_str(), GENERIC_READ | GENERIC_WRITE,
                    0, nullptr, OPEN_EXISTING, 0, nullptr);
                if (wake != INVALID_HANDLE_VALUE) CloseHandle(wake);
                Sleep(10);
            }
            for (auto& thread : threads_) thread.join();
            threads_.clear();
            LocalFree(securityDescriptor_);
            securityDescriptor_ = nullptr;
        }

        const std::wstring& PipeName() const noexcept { return pipeName_; }
        bool IsRunning() const noexcept { return running_.load() != 0; }

    private:
        void Run(HANDLE pipe) {
            try {
            std::vector<char> input(MaxPipeMessageBytes + 1);
            for (;;) {
                if (stopping_.load()) break;
                const BOOL connected = ConnectNamedPipe(pipe, nullptr);
                if (!connected && GetLastError() != ERROR_PIPE_CONNECTED) {
                    const DWORD error = GetLastError();
                    if (stopping_.load()) break;
                    DisconnectNamedPipe(pipe);
                    if (error == ERROR_NO_DATA || error == ERROR_PIPE_NOT_CONNECTED) continue;
                    break; // Let the application recreate a failed listener.
                }
                if (stopping_.load()) {
                    DisconnectNamedPipe(pipe);
                    break;
                }
                for (;;) {
                    DWORD count = 0;
                    const BOOL read = ReadFile(pipe, input.data(),
                        static_cast<DWORD>(input.size()), &count, nullptr);
                    if (!read || count == 0 || count > MaxPipeMessageBytes ||
                        stopping_.load()) break;
                    std::string response;
                    try { response = handler_(std::string_view(input.data(), count)); }
                    catch (...) { response = R"({"jsonrpc":"2.0","id":null,"error":{"code":-32603,"message":"Internal error"}})"; }
                    if (response.size() > MaxPipeMessageBytes) break;
                    // Empty messages acknowledge notifications to the bridge.
                    if (response.empty()) response = " ";
                    DWORD written = 0;
                    if (!WriteFile(pipe, response.data(),
                        static_cast<DWORD>(response.size()), &written, nullptr) ||
                        written != response.size()) break;
                }
                DisconnectNamedPipe(pipe);
                if (stopping_.load()) break;
                // Reuse the first instance. Keeping it open removes the
                // disconnect/recreate availability gap and ownership race.
            }
            } catch (...) { /* Report stopped; the application supervisor retries. */ }
            CloseHandle(pipe);
            running_.fetch_sub(1);
        }

        Handler handler_;
        std::wstring suffix_;
        std::wstring pipeName_;
        PSECURITY_DESCRIPTOR securityDescriptor_ = nullptr;
        std::atomic<bool> stopping_{ false };
        // A stalled or persistent agent must not monopolize the local service.
        static constexpr DWORD ClientLimit = 4;
        std::atomic<unsigned> running_{ 0 };
        std::vector<std::thread> threads_;
    };

} // namespace PoggetCore::MCP

#endif // POGGET_MCP
