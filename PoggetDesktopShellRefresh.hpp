#pragma once

#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <array>
#include <memory>
#include <string>

#ifdef _MSC_VER
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#endif
#endif

namespace PoggetCore::DesktopShellRefresh {
#ifdef _WIN32
    // Compare actual known-folder paths rather than assuming that a directory
    // named "Desktop" is the desktop. Normalize Win32/extended UNC spellings too.
    inline std::filesystem::path ShellPath(const std::filesystem::path& path) {
        auto text = path.wstring();
        if (text.starts_with(L"\\\\?\\UNC\\")) text = L"\\\\" + text.substr(8);
        else if (text.starts_with(L"\\\\?\\")) text.erase(0, 4);
        std::error_code error;
        auto absolute = std::filesystem::absolute(std::filesystem::path(text), error);
        if (error) return {};
        auto normalized = absolute.lexically_normal();
        while (!normalized.has_filename() && normalized != normalized.root_path())
            normalized = normalized.parent_path();
        return normalized;
    }

    inline bool SamePath(const std::filesystem::path& left,
        const std::filesystem::path& right) {
        if (left.empty() || right.empty()) return false;
        const auto a = ShellPath(left).wstring();
        const auto b = ShellPath(right).wstring();
        return !a.empty() && !b.empty() &&
            ::CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
    }
#endif

    // Call only after a committed move/rename, independently of UI callbacks.
    // Directory notifications let Explorer re-enumerate the real state without
    // inventing a deletion when a protected-profile source had to be retained.
    inline void NotifyCommittedMove(const std::filesystem::path& source,
        const std::filesystem::path& destination, bool sourceRetained = false) noexcept {
#ifdef _WIN32
        try {
            if (source.empty() || destination.empty() || SamePath(source, destination)) return;
            const auto sourceParent = ShellPath(source).parent_path();
            const auto destinationParent = ShellPath(destination).parent_path();
            std::filesystem::path notified;
            const std::array<const KNOWNFOLDERID*, 2> desktopIds{&FOLDERID_Desktop, &FOLDERID_PublicDesktop};
            for (const auto* id : desktopIds) {
                PWSTR value = nullptr;
                const auto status = ::SHGetKnownFolderPath(*id, KF_FLAG_DONT_VERIFY, nullptr, &value);
                const std::unique_ptr<wchar_t, decltype(&::CoTaskMemFree)> folder(value, &::CoTaskMemFree);
                if (FAILED(status) || !folder || !*folder) continue;
                const auto desktop = ShellPath(folder.get());
                if (desktop.empty() || SamePath(desktop, notified)) continue;
                if ((!sourceRetained && SamePath(sourceParent, desktop)) ||
                    SamePath(destinationParent, desktop)) {
                    // Target just the affected desktop directory. FLUSHNOWAIT
                    // queues delivery without waiting for Explorer to repaint;
                    // Shell can coalesce directory updates during large batches.
                    ::SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW | SHCNF_FLUSHNOWAIT,
                        desktop.c_str(), nullptr);
                    notified = desktop;
                }
            }
        } catch (...) {
            // Desktop refresh is best effort and must never change a completed
            // file operation into a reported failure (or trigger a duplicate retry).
        }
#else
        (void)source;
        (void)destination;
        (void)sourceRetained;
#endif
    }
}
