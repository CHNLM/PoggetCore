#pragma once

#include "../PoggetHistoryFileSystem.hpp"
#include "VinaRandom.hpp"
#include "VinaStorage.hpp"
#include <cstddef>
#include <cstring>
#include <string_view>
#include <vector>

namespace PoggetCore::ManagedContainerDirectory {
namespace fs = std::filesystem;
namespace hfs = HistoryFileSystem;

inline constexpr std::wstring_view UnavailablePathPrefix = L"vui!UnavailablePath:";

inline bool IsUnavailablePath(std::wstring_view path) {
    return path.starts_with(UnavailablePathPrefix);
}

inline std::wstring UnavailablePath(std::wstring_view path) {
    if (IsUnavailablePath(path)) return std::wstring(path);
    constexpr wchar_t digits[] = L"0123456789abcdef";
    std::wstring result(UnavailablePathPrefix);
    for (const wchar_t unit : path)
        for (const int shift : {12, 8, 4, 0}) result += digits[(unit >> shift) & 15];
    return result;
}

inline std::wstring DisplayPath(std::wstring_view path) {
    if (!IsUnavailablePath(path)) return std::wstring(path);
    const auto encoded = path.substr(UnavailablePathPrefix.size());
    if (encoded.size() % 4 != 0) return std::wstring(path);
    constexpr std::wstring_view digits = L"0123456789abcdef";
    std::wstring result;
    for (size_t offset = 0; offset < encoded.size(); offset += 4) {
        unsigned unit = 0;
        for (size_t i = offset; i < offset + 4; ++i) {
            const auto digit = digits.find(encoded[i]);
            if (digit == digits.npos) return std::wstring(path);
            unit = (unit << 4) | static_cast<unsigned>(digit);
        }
        result += static_cast<wchar_t>(unit);
    }
    return result;
}

inline bool SameName(std::wstring_view left, std::wstring_view right) noexcept {
    return !left.empty() && !right.empty() &&
        CompareStringOrdinal(left.data(), static_cast<int>(left.size()),
            right.data(), static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
}

inline std::wstring TrimTitle(std::wstring_view title) {
    const auto first = title.find_first_not_of(L" \t\r\n");
    if (first == title.npos) return {};
    return std::wstring(title.substr(first, title.find_last_not_of(L" \t\r\n") - first + 1));
}

inline bool IsManagedRootName(std::wstring_view name) {
    if (name.size() < 3 || name.size() > 100 || !SameName(name.substr(0, 2), L"u_") ||
        name.back() == L'.' || name.back() == L' ') return false;
    for (const auto ch : name) {
        if (ch < 32 || std::wstring_view(L"<>:\"/\\|?*").find(ch) != name.npos) return false;
    }
    return true;
}

inline bool IsManagedRootPath(const fs::path& path) {
    if (!path.is_absolute()) return false;
    const auto normalized = path.lexically_normal();
    return IsManagedRootName(normalized.filename().wstring()) &&
        SameName(normalized.parent_path().filename().wstring(), L"user_storage") &&
        SameName(normalized.parent_path().parent_path().filename().wstring(), L".pogget");
}

inline std::wstring NormalizeManagedRootName(std::wstring_view value) {
    auto name = TrimTitle(value);
    if (name.empty()) return {};
    if (name.size() < 2 || !SameName(std::wstring_view(name).substr(0, 2), L"u_"))
        name.insert(0, L"u_");
    return IsManagedRootName(name) ? name : std::wstring{};
}

inline std::wstring_view DeviceStem(std::wstring_view name) {
    auto stem = name.substr(0, name.find(L'.'));
    while (!stem.empty() && stem.back() == L' ') stem.remove_suffix(1);
    return stem;
}

inline bool IsDeviceName(std::wstring_view name) {
    const auto stem = DeviceStem(name);
    return SameName(stem, L"CON") || SameName(stem, L"PRN") || SameName(stem, L"AUX") ||
        SameName(stem, L"NUL") || SameName(stem, L"CONIN$") || SameName(stem, L"CONOUT$") ||
        (stem.size() == 4 && (SameName(stem.substr(0, 3), L"COM") ||
            SameName(stem.substr(0, 3), L"LPT")) &&
            std::wstring_view(L"123456789\u00b9\u00b2\u00b3").find(stem.back()) != stem.npos);
}

inline std::wstring FolderName(std::wstring_view title) {
    std::wstring name = TrimTitle(title);
    for (auto& ch : name) {
        if (ch < 32 || std::wstring_view(L"<>:\"/\\|?*").find(ch) != name.npos) ch = L'_';
    }
    // Leave space for the collision suffix and for the files under the directory.
    if (name.size() > 100) {
        name.resize(100);
        if (name.back() >= 0xD800 && name.back() <= 0xDBFF) name.pop_back();
    }
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    if (name.empty()) return L"Unnamed";
    if (IsDeviceName(name)) name.insert(DeviceStem(name).size(), 1, L'_');
    return name;
}

inline std::wstring Hex(const void* data, std::size_t size) {
    constexpr wchar_t digits[] = L"0123456789abcdef";
    const auto bytes = static_cast<const unsigned char*>(data);
    std::wstring text;
    text.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        text += digits[bytes[i] >> 4];
        text += digits[bytes[i] & 15];
    }
    return text;
}

class Handle {
    HANDLE value_;
public:
    explicit Handle(HANDLE value) noexcept : value_(value) {}
    ~Handle() { if (*this) CloseHandle(value_); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const noexcept { return value_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const noexcept { return value_; }
};

inline DWORD Attributes(const fs::path& path) {
    return GetFileAttributesW(hfs::FileSystemAccessPath(path).c_str());
}

inline bool IsMissing(DWORD error) noexcept {
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

inline bool IsLocalDirectory(HANDLE handle) {
    FILE_ATTRIBUTE_TAG_INFO info{};
    return GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &info, sizeof(info)) &&
        (info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
        !(info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

inline std::wstring Identity(HANDLE handle) {
    FILE_ID_INFO info{};
    if (!GetFileInformationByHandleEx(handle, FileIdInfo, &info, sizeof(info))) return {};
    return Hex(&info.VolumeSerialNumber, sizeof(info.VolumeSerialNumber)) +
        Hex(info.FileId.Identifier, sizeof(info.FileId.Identifier));
}

inline Handle OpenDirectory(const fs::path& path, DWORD access = FILE_READ_ATTRIBUTES) {
    return Handle(CreateFileW(hfs::FileSystemAccessPath(path).c_str(), access,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
}

inline std::wstring DirectoryIdentity(const fs::path& path) {
    const auto handle = OpenDirectory(path);
    return handle && IsLocalDirectory(handle.get()) ? Identity(handle.get()) : L"";
}

inline std::wstring ActualLeafName(HANDLE directory) {
    const DWORD length = GetFinalPathNameByHandleW(directory, nullptr, 0, FILE_NAME_NORMALIZED);
    if (!length) return {};
    std::wstring result(length, L'\0');
    const DWORD copied = GetFinalPathNameByHandleW(directory, result.data(), length, FILE_NAME_NORMALIZED);
    if (!copied || copied >= length) return {};
    result.resize(copied);
    return fs::path(result).filename().wstring();
}

inline fs::path Candidate(const fs::path& root, const std::wstring& name, bool collision) {
    if (!collision) return root / name;
    const auto suffix = static_cast<unsigned short>(Vina::Random::NewSeed());
    return root / (name + L"_" + Hex(&suffix, sizeof(suffix)));
}

inline fs::path Create(const fs::path& root, std::wstring_view title,
    const fs::path& reserved = {}) {
    if (!root.is_absolute()) return {};
    const auto name = FolderName(title);
    for (int i = 0; i < 64; ++i) {
        const auto path = Candidate(root, name, i != 0);
        if (!reserved.empty() && SameName(path.wstring(), reserved.wstring())) continue;
        if (CreateDirectoryW(hfs::FileSystemAccessPath(path).c_str(), nullptr)) return path;
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) return {};
    }
    return {};
}

inline fs::path Destination(const fs::path& source, std::wstring_view title) {
    const auto name = FolderName(title);
    const auto current = source.filename().wstring();
    for (int i = 0; i < 64; ++i) {
        auto path = Candidate(source.parent_path(), name, i != 0);
        if (i == 1 && current.size() == name.size() + 5 &&
            SameName(std::wstring_view(current).substr(0, name.size()), name) &&
            current[name.size()] == L'_' &&
            current.find_first_not_of(L"0123456789abcdef", name.size() + 1) == current.npos) {
            path = source.parent_path() / (name + current.substr(name.size()));
        }
        if (SameName(path.wstring(), source.wstring())) return path;
        if (Attributes(path) != INVALID_FILE_ATTRIBUTES) continue;
        if (IsMissing(GetLastError())) return path;
        return {};
    }
    return {};
}

inline bool Rename(HANDLE source, const fs::path& destination) {
    const auto name = hfs::FileSystemAccessPath(destination).wstring();
    const auto nameBytes = name.size() * sizeof(wchar_t);
    const auto size = offsetof(FILE_RENAME_INFO, FileName) + nameBytes + sizeof(wchar_t);
    std::vector<std::max_align_t> buffer(
        (size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
    auto& info = *reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
    info.ReplaceIfExists = FALSE;
    info.RootDirectory = nullptr;
    info.FileNameLength = static_cast<DWORD>(nameBytes);
    std::memcpy(info.FileName, name.data(), nameBytes);
    return SetFileInformationByHandle(source, FileRenameInfo, &info, static_cast<DWORD>(size)) != FALSE;
}

inline bool Rebase(std::wstring& path, const fs::path& before, const fs::path& after) {
    const fs::path original(path);
    if (!original.is_absolute()) return false;
    const auto normalized = original.lexically_normal();
    auto part = normalized.begin();
    for (const auto& component : before) {
        if (part == normalized.end() || !SameName(part->native(), component.native())) return false;
        ++part;
    }
    auto rewritten = after;
    for (; part != normalized.end(); ++part) rewritten /= *part;
    path = rewritten.wstring();
    return true;
}

inline bool RebaseStoredPaths(VinaStorageObjectMap& object, const fs::path& before, const fs::path& after) {
    bool changed = false;
    for (auto item = object.begin(); item != object.end(); ++item) {
        const auto& key = item->first;
        auto& value = item.value();
        if (auto* nested = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(&value); nested && *nested) {
            changed = RebaseStoredPaths((*nested)->data, before, after) || changed;
        } else if (key == L"TargetFolder" || key == L"path" || key == L"originalPath" ||
            key == L"ProfileDirectory") {
            if (auto* path = std::get_if<std::wstring>(&value)) changed = Rebase(*path, before, after) || changed;
        }
    }
    return changed;
}

inline constexpr wchar_t RenameRoot[] = L"PendingFolderRename";
inline constexpr wchar_t RootRenameRoot[] = L"PendingManagedRootRename";
inline constexpr wchar_t IdentityField[] = L"ManagedFolderIdentity";
struct PendingRename {
    std::wstring id;
    fs::path before;
    fs::path after;
    std::wstring identity;
    std::wstring title;
};

struct PendingRootRename {
    fs::path before;
    fs::path after;
    std::wstring identity;
};

inline PendingRename ReadPendingRename(VinaStorage& storage) {
    return {
        storage.GetFromRoot<std::wstring>(RenameRoot, L"id"),
        storage.GetFromRoot<std::wstring>(RenameRoot, L"before"),
        storage.GetFromRoot<std::wstring>(RenameRoot, L"after"),
        storage.GetFromRoot<std::wstring>(RenameRoot, L"identity"),
        storage.GetFromRoot<std::wstring>(RenameRoot, L"title")
    };
}

inline void RecordPendingRename(VinaStorage& storage, const PendingRename& rename) {
    auto journal = storage[RenameRoot];
    journal[L"id"] = rename.id;
    journal[L"before"] = rename.before.wstring();
    journal[L"after"] = rename.after.wstring();
    journal[L"identity"] = rename.identity;
    journal[L"title"] = rename.title;
}

inline PendingRootRename ReadPendingRootRename(VinaStorage& storage) {
    return {
        storage.GetFromRoot<std::wstring>(RootRenameRoot, L"before"),
        storage.GetFromRoot<std::wstring>(RootRenameRoot, L"after"),
        storage.GetFromRoot<std::wstring>(RootRenameRoot, L"identity")
    };
}

inline void RecordPendingRootRename(VinaStorage& storage, const PendingRootRename& rename) {
    auto journal = storage[RootRenameRoot];
    journal[L"before"] = rename.before.wstring();
    journal[L"after"] = rename.after.wstring();
    journal[L"identity"] = rename.identity;
}

enum class RootRenameLocation { Before, After, Unavailable };

inline RootRenameLocation LocateRootRename(const PendingRootRename& rename) {
    if (rename.identity.empty() || !rename.before.is_absolute() || !rename.after.is_absolute() ||
        !SameName(rename.before.parent_path().wstring(), rename.after.parent_path().wstring())) {
        return RootRenameLocation::Unavailable;
    }
    const auto after = OpenDirectory(rename.after);
    if (after && IsLocalDirectory(after.get()) && Identity(after.get()) == rename.identity &&
        SameName(ActualLeafName(after.get()), rename.after.filename().wstring())) {
        return RootRenameLocation::After;
    }
    const auto before = OpenDirectory(rename.before);
    if (before && IsLocalDirectory(before.get()) && Identity(before.get()) == rename.identity &&
        SameName(ActualLeafName(before.get()), rename.before.filename().wstring())) {
        return RootRenameLocation::Before;
    }
    return RootRenameLocation::Unavailable;
}

enum class RenameLocation { Before, After, Unavailable };

inline RenameLocation Locate(const PendingRename& rename) {
    if (rename.identity.empty() || !rename.before.is_absolute() || !rename.after.is_absolute() ||
        !SameName(rename.before.parent_path().wstring(), rename.after.parent_path().wstring())) {
        return RenameLocation::Unavailable;
    }
    const auto current = OpenDirectory(rename.after);
    if (current && IsLocalDirectory(current.get()) && Identity(current.get()) == rename.identity) {
        if (!SameName(rename.before.wstring(), rename.after.wstring()) ||
            ActualLeafName(current.get()) == rename.after.filename().wstring()) return RenameLocation::After;
        if (ActualLeafName(current.get()) == rename.before.filename().wstring()) return RenameLocation::Before;
        return RenameLocation::Unavailable;
    }
    if (DirectoryIdentity(rename.before) == rename.identity) return RenameLocation::Before;
    return RenameLocation::Unavailable;
}

inline void ApplyRename(VinaStorage& desktop, VinaStorage& quickPanel, const PendingRename& rename) {
    RebaseStoredPaths(const_cast<VinaStorageObjectMap&>(desktop.GetRootObjectMap(L"Components")),
        rename.before, rename.after);
    RebaseStoredPaths(const_cast<VinaStorageObjectMap&>(desktop.GetRootObjectMap(L"FolderProfiles")),
        rename.before, rename.after);
    for (const auto* root : { L"TempList", L"TempIcons", L"TempPhysIcons" }) {
        RebaseStoredPaths(const_cast<VinaStorageObjectMap&>(quickPanel.GetRootObjectMap(root)),
            rename.before, rename.after);
    }
    desktop[L"Components"][L"ComID_" + rename.id][L"title"] = rename.title;
    desktop[L"Components"][L"ComID_" + rename.id][IdentityField] = rename.identity;
}
} // namespace PoggetCore::ManagedContainerDirectory
