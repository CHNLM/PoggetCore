#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace PoggetCore::MCP {

// A persistent local shell. It owns only its own process tree and never owns
// the MCP transport. No pipe I/O or process wait runs on the UI thread.
class ConsoleSession {
public:
    struct Output { std::wstring text; bool error = false; };
    ConsoleSession() = default;
    ConsoleSession(const ConsoleSession&) = delete;
    ConsoleSession& operator=(const ConsoleSession&) = delete;
    ~ConsoleSession() { Stop(); }

    bool Running() const noexcept { return running_.load(); }
    DWORD LastErrorCode() const noexcept { return error_.load(); }

    bool Start(const std::wstring& directory) {
        Stop();
        error_ = 0;
        // ConPTY converts UTF-8 input into Unicode console events. Redirected
        // cmd stdin decodes multibyte input incorrectly on several Windows
        // versions, so ordinary anonymous stdin redirection is insufficient.
        auto kernel = GetModuleHandleW(L"kernel32.dll");
        createConsole_ = reinterpret_cast<CreateConsole>(GetProcAddress(kernel, "CreatePseudoConsole"));
        closeConsole_ = reinterpret_cast<CloseConsole>(GetProcAddress(kernel, "ClosePseudoConsole"));
        if (!createConsole_ || !closeConsole_) { error_ = ERROR_NOT_SUPPORTED; return false; }
        HANDLE childIn = nullptr, childOut = nullptr;
        const auto close = [](HANDLE& handle) {
            if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
            handle = nullptr;
        };
        const auto fail = [&]() {
            error_ = GetLastError();
            close(childIn); close(childOut);
            Stop();
            return false;
        };
        if (!CreatePipe(&childIn, &input_, nullptr, 0) ||
            !CreatePipe(&output_, &childOut, nullptr, 0)) return fail();
        const HRESULT consoleResult = createConsole_({ 120, 40 }, childIn, childOut, 0, &console_);
        if (FAILED(consoleResult)) { SetLastError(HRESULT_CODE(consoleResult)); return fail(); }
        job_ = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job_ || !SetInformationJobObject(job_, JobObjectExtendedLimitInformation,
            &limits, sizeof(limits))) return fail();

        // Pseudoconsole inheritance needs no inherited application handles.
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<BYTE> attributes(bytes);
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        // Explicit empty standard handles let Windows install the pseudoconsole
        // handles instead of copying redirected handles from a console parent.
        startup.StartupInfo.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
        startup.StartupInfo.wShowWindow = SW_HIDE;
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes)) return fail();
        const BOOL updated = UpdateProcThreadAttribute(startup.lpAttributeList, 0,
            PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console_, sizeof(console_), nullptr, nullptr);
        wchar_t system[MAX_PATH]{};
        const UINT length = GetSystemDirectoryW(system, MAX_PATH);
        std::wstring shell = std::wstring(system) + L"\\cmd.exe";
        std::wstring command = L"\"" + shell + L"\" /D /Q";
        PROCESS_INFORMATION process{};
        const BOOL created = updated && length && length < MAX_PATH && CreateProcessW(
            shell.c_str(), command.data(), nullptr, nullptr, FALSE,
            CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
            nullptr, directory.empty() ? nullptr : directory.c_str(), &startup.StartupInfo, &process);
        const DWORD createError = created ? ERROR_SUCCESS : GetLastError();
        DeleteProcThreadAttributeList(startup.lpAttributeList);
        if (!created) { SetLastError(createError); return fail(); }
        process_ = process.hProcess;
        if (!AssignProcessToJobObject(job_, process_) || ResumeThread(process.hThread) == static_cast<DWORD>(-1)) {
            const DWORD launchError = GetLastError();
            TerminateProcess(process_, launchError);
            CloseHandle(process.hThread);
            SetLastError(launchError);
            return fail();
        }
        CloseHandle(process.hThread);
        close(childIn); close(childOut);
        stopping_ = false;
        consoleClosed_ = false;
        running_ = true;
        try {
            reader_ = std::thread([this] { ReadLoop(); });
            writer_ = std::thread([this] { WriteLoop(); });
        } catch (...) { error_ = ERROR_NOT_ENOUGH_MEMORY; Stop(); return false; }
        return true;
    }

    // Enter sends a command or input to the current foreground program.
    // Multiline paste is allowed, but always requires an explicit submission.
    bool Submit(const std::wstring& text) {
        if (!Running() || text.empty() || text.size() > 8192 || text.find(L'\0') != std::wstring::npos) return false;
        std::wstring normalized;
        for (wchar_t c : text) {
            if (c == L'\r') continue;
            normalized += c == L'\n' ? L'\r' : c;
        }
        if (normalized.empty() || normalized.back() != L'\r') normalized += L'\r';
        const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, normalized.data(),
            static_cast<int>(normalized.size()), nullptr, 0, nullptr, nullptr);
        if (!size) return false;
        std::string bytes(static_cast<size_t>(size), '\0');
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, normalized.data(),
            static_cast<int>(normalized.size()), bytes.data(), size, nullptr, nullptr)) return false;
        std::lock_guard lock(mutex_);
        if (stopping_ || !running_ || queuedInput_ + bytes.size() > 32768) return false;
        queuedInput_ += bytes.size();
        commands_.push_back(std::move(bytes));
        wake_.notify_one();
        return true;
    }

    bool Interrupt() {
        std::lock_guard lock(mutex_);
        if (stopping_ || !running_ || queuedInput_ >= 32768) return false;
        commands_.push_front(std::string(1, '\x03'));
        ++queuedInput_;
        wake_.notify_one();
        return true;
    }

    std::vector<Output> Drain() {
        std::lock_guard lock(mutex_);
        std::vector<Output> result;
        result.swap(pending_);
        pendingChars_ = 0;
        if (droppedChars_) {
            result.insert(result.begin(), Output{ L"\n[output truncated: " + std::to_wstring(droppedChars_) + L" characters]\n", true });
            droppedChars_ = 0;
        }
        return result;
    }

    void Stop() noexcept {
        stopping_ = true;
        running_ = false;
        wake_.notify_all();
        if (job_) TerminateJobObject(job_, ERROR_CANCELLED);
        if (writer_.joinable()) CancelSynchronousIo(writer_.native_handle());
        // Continue draining while ClosePseudoConsole flushes its final output.
        // Stopping the reader first can deadlock pseudoconsole shutdown.
        if (console_ && closeConsole_) closeConsole_(console_);
        console_ = nullptr;
        consoleClosed_ = true;
        if (reader_.joinable()) CancelSynchronousIo(reader_.native_handle());
        if (writer_.joinable()) writer_.join();
        if (reader_.joinable()) reader_.join();
        for (HANDLE* handle : { &input_, &output_, &process_, &job_ }) {
            if (*handle) CloseHandle(*handle);
            *handle = nullptr;
        }
        std::lock_guard lock(mutex_);
        commands_.clear(); queuedInput_ = 0;
    }

private:
    void Emit(std::wstring text, bool error) {
        if (text.empty()) return;
        std::lock_guard lock(mutex_);
        // A hidden tab or a flooding child must not grow application memory.
        while (!pending_.empty() && pendingChars_ + text.size() > 65408) {
            droppedChars_ += pending_.front().text.size();
            pendingChars_ -= pending_.front().text.size();
            pending_.erase(pending_.begin());
        }
        pendingChars_ += text.size();
        pending_.push_back({ std::move(text), error });
    }

    bool ReadAvailable(HANDLE pipe, std::string& tail) {
        DWORD available = 0, count = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (!available) return true;
        char buffer[4096];
        if (!ReadFile(pipe, buffer, (std::min)(available, static_cast<DWORD>(sizeof(buffer))), &count, nullptr) || !count) return false;
        tail.append(buffer, count);
        // Retain an incomplete UTF-8 sequence across pipe read boundaries.
        size_t end = tail.size(), start = end;
        while (start && (static_cast<unsigned char>(tail[start - 1]) & 0xC0) == 0x80) --start;
        if (start) {
            const auto lead = static_cast<unsigned char>(tail[start - 1]);
            const size_t expected = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
            if (end - start + 1 < expected) end = start - 1;
        }
        if (!end) return true;
        const int size = MultiByteToWideChar(CP_UTF8, 0, tail.data(), static_cast<int>(end), nullptr, 0);
        std::wstring text(static_cast<size_t>(size), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, tail.data(), static_cast<int>(end), text.data(), size);
        tail.erase(0, end);
        Emit(std::move(text), false);
        return true;
    }

    void ReadLoop() noexcept {
        try {
            std::string outTail;
            bool reportedExit = false;
            for (;;) {
                const bool readable = ReadAvailable(output_, outTail);
                if (stopping_ && consoleClosed_) break;
                if (!readable) break;
                if (!stopping_ && !reportedExit && WaitForSingleObject(process_, 0) == WAIT_OBJECT_0) {
                    // Drain buffered output after process exit, including large bursts.
                    DWORD out = 0;
                    PeekNamedPipe(output_, nullptr, 0, nullptr, &out, nullptr);
                    if (out) continue;
                    DWORD code = 0;
                    GetExitCodeProcess(process_, &code);
                    Emit(L"\n[exit " + std::to_wstring(code) + L"]\n", code != 0);
                    reportedExit = true;
                    running_ = false;
                    wake_.notify_all();
                }
                Sleep(5);
            }
        } catch (...) { error_ = ERROR_NOT_ENOUGH_MEMORY; }
        running_ = false;
        wake_.notify_all();
    }

    void WriteLoop() noexcept {
        try {
            while (!stopping_) {
                std::string command;
                {
                    std::unique_lock lock(mutex_);
                    wake_.wait(lock, [this] { return stopping_ || !running_ || !commands_.empty(); });
                    if (stopping_ || !running_) break;
                    command = std::move(commands_.front()); commands_.pop_front();
                    queuedInput_ -= command.size();
                }
                size_t offset = 0;
                while (offset < command.size() && !stopping_) {
                    DWORD written = 0;
                    if (!WriteFile(input_, command.data() + offset,
                        static_cast<DWORD>(command.size() - offset), &written, nullptr) || !written) {
                        error_ = GetLastError(); running_ = false; wake_.notify_all(); return;
                    }
                    offset += written;
                }
            }
        } catch (...) { error_ = ERROR_NOT_ENOUGH_MEMORY; running_ = false; wake_.notify_all(); }
    }

    using CreateConsole = HRESULT(WINAPI*)(COORD, HANDLE, HANDLE, DWORD, HANDLE*);
    using CloseConsole = void(WINAPI*)(HANDLE);
    CreateConsole createConsole_ = nullptr;
    CloseConsole closeConsole_ = nullptr;
    HANDLE console_ = nullptr;
    HANDLE input_ = nullptr, output_ = nullptr, process_ = nullptr, job_ = nullptr;
    std::atomic<bool> consoleClosed_{ true };
    std::atomic<bool> stopping_{ true }, running_{ false };
    std::atomic<DWORD> error_{ 0 };
    std::thread reader_, writer_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::string> commands_;
    size_t queuedInput_ = 0, pendingChars_ = 0, droppedChars_ = 0;
    std::vector<Output> pending_;
};

} // namespace PoggetCore::MCP
