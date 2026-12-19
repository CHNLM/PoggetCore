#pragma once

#ifdef POGGET_MCP

#include "McpTools.hpp"
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>

#pragma comment(lib, "Ole32.lib")

namespace PoggetCore::MCP {

    inline std::string NewToken() {
        GUID guid{};
        if (FAILED(CoCreateGuid(&guid))) throw std::runtime_error("Could not allocate operation ID");
        wchar_t text[40]{};
        if (!StringFromGUID2(guid, text, 40)) throw std::runtime_error("Could not format operation ID");
        std::string token;
        for (const wchar_t character : std::wstring_view(text)) token.push_back(static_cast<char>(character));
        return token;
    }

    struct FileStamp {
        DWORD volume = 0;
        DWORD indexHigh = 0;
        DWORD indexLow = 0;
        DWORD attributes = 0;
        std::uint64_t size = 0;
        std::uint64_t modified = 0;

        bool SameObject(const FileStamp& other) const noexcept {
            return volume == other.volume && indexHigh == other.indexHigh &&
                indexLow == other.indexLow && attributes == other.attributes;
        }
        bool Unchanged(const FileStamp& other) const noexcept {
            return SameObject(other) && size == other.size && modified == other.modified;
        }
        bool IsDirectory() const noexcept { return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0; }
    };

    inline bool ReadStamp(HANDLE handle, FileStamp& stamp) {
        BY_HANDLE_FILE_INFORMATION info{};
        if (handle == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle, &info) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        stamp = { info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow,
            info.dwFileAttributes,
            (std::uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow,
            (std::uint64_t(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime };
        return true;
    }

    inline bool ReadStamp(const std::filesystem::path& path, FileStamp& stamp) {
        HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return false;
        const bool valid = ReadStamp(handle, stamp);
        CloseHandle(handle);
        return valid;
    }

    // Pin every directory component during a transfer. Directory renames and
    // replacement with junctions are blocked for the lifetime of this lease.
    // Relative, network, device, ADS and reparse paths are intentionally rejected.
    class DirectoryLease {
        std::vector<HANDLE> handles_;
        DirectoryLease() = default;
    public:
        std::filesystem::path path;
        FileStamp stamp;
        DirectoryLease(const DirectoryLease&) = delete;
        DirectoryLease& operator=(const DirectoryLease&) = delete;
        ~DirectoryLease() { for (HANDLE handle : handles_) CloseHandle(handle); }

        static std::shared_ptr<DirectoryLease> Acquire(const std::filesystem::path& requested) {
            const auto raw = requested.wstring();
            if (raw.size() < 3 || raw[1] != L':' ||
                !((raw[0] >= L'A' && raw[0] <= L'Z') || (raw[0] >= L'a' && raw[0] <= L'z')) ||
                (raw[2] != L'\\' && raw[2] != L'/') ||
                raw.find(L':', 2) != std::wstring::npos || raw.find(L'\0') != std::wstring::npos)
                return {};
            for (const auto& part : requested.relative_path()) {
                const auto text = part.wstring();
                if (text == L".." || text == L"." ||
                    (!text.empty() && (text.back() == L'.' || text.back() == L' '))) return {};
            }
            auto lease = std::shared_ptr<DirectoryLease>(new DirectoryLease);
            lease->path = requested.lexically_normal();
            std::filesystem::path current = lease->path.root_path();
            auto pin = [&]() {
                const HANDLE handle = CreateFileW(current.c_str(), FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
                if (handle == INVALID_HANDLE_VALUE) return false;
                lease->handles_.push_back(handle);
                return ReadStamp(handle, lease->stamp) && lease->stamp.IsDirectory();
            };
            if (!pin()) return {};
            for (const auto& part : lease->path.relative_path()) {
                if (part.empty()) continue;
                if (lease->handles_.size() >= 128) return {};
                current /= part;
                if (!pin()) return {};
            }
            return lease;
        }
    };

    struct DirectoryEntry {
        std::string id;
        std::filesystem::path path;
        FileStamp stamp;
        bool supported = false;
    };

    struct DirectorySnapshot {
        std::string id;
        std::filesystem::path path;
        FileStamp stamp;
        std::vector<DirectoryEntry> entries;
        bool truncated = false;
        std::chrono::steady_clock::time_point expires;

        const DirectoryEntry* Find(std::string_view entryId) const {
            for (const auto& entry : entries) if (entry.id == entryId) return &entry;
            return nullptr;
        }
    };

    class DirectoryCatalog {
        std::mutex mutex_;
        std::map<std::string, std::shared_ptr<const DirectorySnapshot>> snapshots_;
    public:
        std::shared_ptr<const DirectorySnapshot> Get(const std::string& id) {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto found = snapshots_.find(id);
            if (found == snapshots_.end() || found->second->expires <= std::chrono::steady_clock::now()) return {};
            return found->second;
        }

        std::shared_ptr<const DirectorySnapshot> Inspect(const std::filesystem::path& path,
            std::string& error) {
            auto lease = DirectoryLease::Acquire(path);
            if (!lease) { error = "Directory must be an accessible absolute local path without reparse points"; return {}; }
            auto snapshot = std::make_shared<DirectorySnapshot>();
            snapshot->id = NewToken();
            snapshot->path = lease->path;
            snapshot->stamp = lease->stamp;
            snapshot->expires = std::chrono::steady_clock::now() + std::chrono::minutes(10);
            std::error_code ec;
            std::filesystem::directory_iterator iterator(snapshot->path, ec), end;
            if (ec) { error = "Directory enumeration failed"; return {}; }
            for (; iterator != end; iterator.increment(ec)) {
                if (ec) break;
                if (snapshot->entries.size() == 4096) { snapshot->truncated = true; break; }
                DirectoryEntry entry;
                entry.path = iterator->path();
                entry.supported = ReadStamp(entry.path, entry.stamp);
                snapshot->entries.push_back(std::move(entry));
            }
            if (ec) { error = "Directory changed or became inaccessible during enumeration"; return {}; }
            std::sort(snapshot->entries.begin(), snapshot->entries.end(), [](const auto& left, const auto& right) {
                return left.path.native() < right.path.native();
            });
            for (std::size_t i = 0; i < snapshot->entries.size(); ++i)
                snapshot->entries[i].id = std::to_string(i);
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto it = snapshots_.begin(); it != snapshots_.end(); ) {
                if (it->second->expires <= std::chrono::steady_clock::now()) it = snapshots_.erase(it);
                else ++it;
            }
            if (snapshots_.size() >= 8) {
                const auto oldest = std::min_element(snapshots_.begin(), snapshots_.end(), [](const auto& left, const auto& right) {
                    return left.second->expires < right.second->expires;
                });
                snapshots_.erase(oldest);
            }
            snapshots_.emplace(snapshot->id, snapshot);
            return snapshot;
        }
    };

    struct ApprovedDestination {
        std::string id;
        bool physical = false;
        std::filesystem::path directory;
        FileStamp stamp;
    };

    struct OrganizationAssignment {
        std::string entryId;
        std::string mapTarget;
        std::string moveTarget;
    };

    struct OrganizationDecision {
        std::string id;
        std::string mode;
        std::shared_ptr<const DirectorySnapshot> directory;
        std::set<std::string> entryIds;
        std::map<std::string, ApprovedDestination> destinations;
        std::map<std::string, std::string> plannedDestinations;
        std::uint64_t accessGeneration = 0;
        std::chrono::steady_clock::time_point expires;
        // Records are retained even on worker failure. A retry receives the
        // same outcome instead of executing the physical operation twice.
        struct Outcome { std::string destinationId; Json::Value result; };
        std::map<std::string, Outcome> consumed;
    };

} // namespace PoggetCore::MCP

#endif // POGGET_MCP
