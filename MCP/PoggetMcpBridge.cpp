#ifndef POGGET_MCP
#error PoggetMcpBridge must only be built in an MCP configuration.
#endif

#include "McpPipeTransport.hpp"
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

static bool ReadLineLimited(std::string& line, bool& tooLong) {
    line.clear();
    tooLong = false;
    bool received = false;
    for (;;) {
        const int next = std::cin.get();
        if (next == EOF) return received;
        received = true;
        if (next == '\n') return true;
        if (line.size() < PoggetCore::MCP::MaxPipeMessageBytes)
            line.push_back(static_cast<char>(next));
        else tooLong = true;
    }
}

int main() {
    const std::wstring name = PoggetCore::MCP::CurrentUserPipeName();
    if (name.empty()) {
        std::fputs("Pogget MCP: could not identify the current user.\n", stderr);
        return 1;
    }
    if (!WaitNamedPipeW(name.c_str(), 5000)) {
        std::fputs("Pogget MCP: enable the MCP service in Pogget settings.\n", stderr);
        return 1;
    }
    HANDLE pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        std::fputs("Pogget MCP: could not connect to Pogget.\n", stderr);
        return 1;
    }
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr)) {
        CloseHandle(pipe);
        return 1;
    }
    std::vector<char> response(PoggetCore::MCP::MaxPipeMessageBytes + 1);
    std::string request;
    bool tooLong = false;
    bool failed = false;
    while (ReadLineLimited(request, tooLong)) {
        if (tooLong) {
            std::fputs("Pogget MCP: request exceeds the 1 MiB limit.\n", stderr);
            failed = true;
            break;
        }
        if (request.empty()) continue;
        DWORD written = 0;
        if (!WriteFile(pipe, request.data(), static_cast<DWORD>(request.size()),
            &written, nullptr) || written != request.size()) {
            failed = true;
            break;
        }
        DWORD received = 0;
        if (!ReadFile(pipe, response.data(), static_cast<DWORD>(response.size()),
            &received, nullptr) || received == 0 ||
            received > PoggetCore::MCP::MaxPipeMessageBytes) {
            failed = true;
            break;
        }
        if (received == 1 && response[0] == ' ') continue;
        if (std::fwrite(response.data(), 1, received, stdout) != received ||
            std::fputc('\n', stdout) == EOF || std::fflush(stdout) != 0) {
            failed = true;
            break;
        }
    }
    CloseHandle(pipe);
    return failed || std::cin.bad() ? 1 : 0;
}
