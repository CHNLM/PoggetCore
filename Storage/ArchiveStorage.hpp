#pragma once

#include "../PoggetShellItemPath.hpp"
#include "ContainerFolderProfiles.hpp"
#include "VinaStorage.hpp"
#include <array>

namespace PoggetCore::ArchiveStorage {
namespace fs = std::filesystem;
namespace folders = ManagedContainerDirectory;
namespace profiles = ContainerFolderProfiles;
using profiles::Map;
using profiles::Object;

inline constexpr wchar_t Manifest[] = L"Archive.vina";
inline constexpr wchar_t DeviceState[] = L"ArchiveDevices";
inline constexpr wchar_t Registry[] = L"ArchiveRegistry.vina";
inline constexpr wchar_t RestoreJournal[] = L"ArchiveRestore.vina";
inline constexpr std::array Documents{
    L"DesktopContainer.vina", L"MagnetCom.vina", L"QuickPanelCom.vina", L"Pogget.vina"};
enum class Document { Desktop, Magnet, QuickPanel, Preferences };

// The same Pogget.vina schema also contains device integration and permission
// choices. List the keys that may safely be applied when opening a shared archive.
inline constexpr const wchar_t* PortablePreferences[] = {
    L"themeBaseColor", L"doubleClickAction", L"AutoAlignMode", L"GlidingShortcuts",
    L"groupAlogorithm", L"ShortcutMappingMode", L"showContainersOnStartup",
    L"showPoggetMain", L"containerStartAnimation"
};

inline const wchar_t* FileName(Document document) { return Documents[static_cast<size_t>(document)]; }

inline VinaStorageValue Clone(const VinaStorageValue& value);
inline Map Clone(const Map& source) {
    Map result;
    for (const auto& [key, value] : source) result[key] = Clone(value);
    return result;
}
inline VinaStorageValue Clone(const VinaStorageValue& value) {
    if (const auto* object = std::get_if<Object>(&value); object && *object)
        return profiles::Box(Clone((*object)->data));
    return value;
}
inline VinaStorageRootMap Clone(const VinaStorageRootMap& source) {
    VinaStorageRootMap result;
    for (const auto& [key, value] : source) result[key] = Clone(value);
    return result;
}

inline bool IsRealDirectory(const fs::path& path) {
    const auto attrs = folders::Attributes(path);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

inline std::optional<std::string> ReadBytes(const fs::path& path) {
    const auto access = folders::hfs::FileSystemAccessPath(path);
    const folders::Handle file(CreateFileW(access.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!file) return {};
    BY_HANDLE_FILE_INFORMATION information{};
    if (!GetFileInformationByHandle(file.get(), &information) || information.nFileSizeHigh ||
        information.nFileSizeLow > 32 * 1024 * 1024 ||
        (information.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return {};
    std::string bytes(information.nFileSizeLow, '\0');
    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr) ||
        count != bytes.size()) return {};
    return bytes;
}

inline VinaStorageRootMap Read(const fs::path& path) {
    auto bytes = ReadBytes(path);
    auto roots = bytes ? VinaStorage::ParseSnapshot(std::move(*bytes)) : std::nullopt;
    if (!roots) throw std::runtime_error("Archive configuration is unavailable or damaged.");
    return std::move(*roots);
}

inline void Save(const fs::path& path, const VinaStorageRootMap& data,
    const std::string* expected = nullptr) {
    VinaStorage storage;
    // Validate before handing the path to storage, whose normal recovery
    // behavior is appropriate only for a configuration we own.
    const auto attrs = folders::Attributes(path);
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        const auto bytes = ReadBytes(path);
        if (!bytes || !VinaStorage::ParseSnapshot(*bytes))
            throw std::runtime_error("Archive configuration is unavailable or damaged.");
        if (expected && *expected != *bytes)
            throw std::runtime_error("The archive configuration changed before publication.");
        if (*bytes == VinaStorage::EncodeSnapshot(data)) return;
    }
    else if (!folders::IsMissing(GetLastError())) throw std::runtime_error("Cannot access archive configuration.");
    storage.Load(path.wstring());
    if (expected && ReadBytes(path) != *expected)
        throw std::runtime_error("The archive configuration changed before publication.");
    storage.SaveSnapshot(data);
}

inline bool IsIdentifier(std::wstring_view id) {
    return id.size() == 32 && id.find_first_not_of(L"0123456789abcdef") == id.npos;
}

inline std::wstring ReadId(const fs::path& root) {
    if (!IsRealDirectory(root) || !IsRealDirectory(root / L"config")) return {};
    const auto path = root / L"config" / Manifest;
    if (folders::Attributes(path) == INVALID_FILE_ATTRIBUTES && folders::IsMissing(GetLastError()))
        return {};
    const auto manifest = Read(path);
    const auto row = manifest.find(L"Archive");
    if (row == manifest.end() || profiles::Value<int>(row->second, L"Version") != 1)
        throw std::runtime_error("Unsupported Pogget archive version.");
    const auto id = profiles::Value<std::wstring>(row->second, L"Id");
    if (!IsIdentifier(id)) throw std::runtime_error("Invalid Pogget archive identity.");
    return id;
}

inline bool IsPathInside(const fs::path& path, const fs::path& root, fs::path& relative) {
    if (!path.is_absolute()) return false;
    auto text = path.lexically_normal().wstring();
    return folders::Rebase(text, root, L"") && !(relative = fs::path(text)).empty();
}

inline bool SafeRelative(const fs::path& path) {
    if (path.empty() || path.has_root_path()) return false;
    for (const auto& part : path) {
        const auto name = part.wstring();
        if (name.empty() || name == L"." || name == L".." || name.back() == L'.' ||
            name.back() == L' ' || name.find_first_of(L":*?<>|\"") != name.npos ||
            std::any_of(name.begin(), name.end(), [](wchar_t character) { return character < 32; }) ||
            folders::IsDeviceName(name)) return false;
    }
    return true;
}

inline bool SafeAbsolute(std::wstring_view path) {
    std::wstring normalized(path);
    std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
    if (VinaPathStartsWithInsensitive(normalized, L"\\\\?\\UNC\\"))
        normalized = L"\\\\" + normalized.substr(8);
    else if (normalized.starts_with(L"\\\\?\\"))
        normalized.erase(0, 4);
    while (normalized.size() > 3 && normalized.back() == L'\\') normalized.pop_back();

    const fs::path value(normalized);
    if (!value.is_absolute()) return false;
    if (normalized.starts_with(L"\\\\") &&
        (!SafeRelative(fs::path(value.root_name().wstring().substr(2))) ||
            value.relative_path().empty())) return false;
    return value.relative_path().empty() || SafeRelative(value.relative_path());
}

inline bool ValidArchiveName(std::wstring_view name) {
    return !name.empty() && name.size() <= 100 &&
        name.find_first_of(L"\\/") == name.npos &&
        SafeRelative(fs::path(std::wstring(name))) &&
        !folders::SameName(name, L".pogget") && !folders::SameName(name, L".pogget_config");
}

struct ArchiveEntry {
    std::wstring id;
    fs::path path;
    std::wstring name;
};

inline std::wstring ArchiveName(const fs::path& root) {
    auto leaf = root.filename().wstring();
    if (folders::SameName(leaf, L".pogget")) leaf = root.parent_path().filename().wstring();
    return leaf.empty() ? root.wstring() : leaf;
}

inline ArchiveEntry InspectArchive(const fs::path& root) {
    const auto id = ReadId(root);
    if (id.empty()) throw std::runtime_error("No Pogget archive was found in the selected folder.");
    const auto manifest = Read(root / L"config" / Manifest);
    const auto name = profiles::Value<std::wstring>(manifest.at(L"Archive"), L"Name");
    return {id, root, ValidArchiveName(name) ? name : ArchiveName(root)};
}

inline void RecordArchive(VinaStorage& registry, const ArchiveEntry& entry) {
    registry[L"Archives"][entry.id][L"Path"] = entry.path.wstring();
    registry[L"Archives"][entry.id][L"Name"] = entry.name;
}

inline std::vector<ArchiveEntry> RegisteredArchives(const fs::path& local) {
    const auto path = local / Registry;
    if (folders::Attributes(path) == INVALID_FILE_ATTRIBUTES && folders::IsMissing(GetLastError())) return {};
    const auto registry = Read(path);
    std::vector<ArchiveEntry> entries;
    const auto archives = registry.find(L"Archives");
    if (archives == registry.end()) return entries;
    for (const auto& [id, value] : archives->second) {
        if (!IsIdentifier(id)) continue;
        const auto& record = profiles::Nested(archives->second, id);
        const fs::path root(profiles::Value<std::wstring>(record, L"Path"));
        if (!root.is_absolute()) continue;
        const auto name = profiles::Value<std::wstring>(record, L"Name");
        entries.push_back({id, root, name.empty() ? ArchiveName(root) : name});
    }
    return entries;
}

inline void RegisterArchive(const fs::path& local, const ArchiveEntry& entry) {
    VinaStorage registry;
    registry.Load((local / Registry).wstring());
    if (!registry.IsWritable() || ReadId(entry.path) != entry.id)
        throw std::runtime_error("Could not register the verified Pogget archive.");
    RecordArchive(registry, entry);
    registry.Save();
}

inline ArchiveEntry CreateEmptyArchive(const fs::path& parent, const std::wstring& name) {
    if (!parent.is_absolute() || !IsRealDirectory(parent) || !ValidArchiveName(name))
        throw std::runtime_error("Invalid archive name or parent folder.");
    const auto root = parent / name;
    if (folders::Attributes(root) != INVALID_FILE_ATTRIBUTES || !folders::IsMissing(GetLastError()))
        throw std::runtime_error("The archive destination already exists or is inaccessible.");
    const auto id = profiles::NewRevision() + profiles::NewRevision();
    const auto stage = parent / (L".Pogget-Creating-" + id);
    if (!fs::create_directory(stage)) throw std::runtime_error("Could not prepare the new archive.");
    try {
        const auto config = stage / L"config";
        for (const auto* document : Documents) Save(config / document, {});
        VinaStorageRootMap manifest;
        manifest[L"Archive"][L"Version"] = 1;
        manifest[L"Archive"][L"Id"] = id;
        manifest[L"Archive"][L"Name"] = name;
        Save(config / Manifest, manifest);
        if (!MoveFileExW(folders::hfs::FileSystemAccessPath(stage).c_str(),
                folders::hfs::FileSystemAccessPath(root).c_str(), MOVEFILE_WRITE_THROUGH))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                "Could not publish the new archive");
    } catch (...) {
        // Remove only files this transaction created, even if other files appeared in staging.
        std::error_code ignored;
        for (const auto* document : Documents) fs::remove(stage / L"config" / document, ignored);
        fs::remove(stage / L"config" / Manifest, ignored);
        fs::remove(stage / L"config", ignored);
        fs::remove(stage, ignored);
        throw;
    }
    return {id, root, name};
}

inline void RenameArchive(const fs::path& local, ArchiveEntry entry, const std::wstring& name) {
    if (!ValidArchiveName(name) || ReadId(entry.path) != entry.id)
        throw std::runtime_error("Invalid archive name or identity.");
    const auto path = entry.path / L"config" / Manifest;
    const auto before = ReadBytes(path);
    if (!before) throw std::runtime_error("Archive manifest is unavailable.");
    auto manifest = VinaStorage::ParseSnapshot(*before);
    if (!manifest || profiles::Value<std::wstring>(manifest->at(L"Archive"), L"Id") != entry.id)
        throw std::runtime_error("The archive changed before it could be renamed.");
    (*manifest)[L"Archive"][L"Name"] = name;
    Save(path, *manifest, &*before);
    entry.name = name;
    RegisterArchive(local, entry);
}

inline void RetireArchive(const fs::path& local, const ArchiveEntry& entry, const std::wstring& activeId) {
    if (!IsIdentifier(entry.id) || !IsIdentifier(activeId) || entry.id == activeId ||
        !entry.path.is_absolute() || !IsRealDirectory(entry.path))
        throw std::runtime_error("The archive must be closed before it can be deleted.");
    VinaStorage registry;
    registry.Load((local / Registry).wstring());
    const auto& archived = profiles::Nested(registry.GetRootObjectMap(L"Archives"), entry.id);
    if (archived.empty()) return;  // Already completed before a restart.
    if (registry.GetFromRoot<std::wstring>(L"Active", L"Id") != activeId ||
        !folders::SameName(profiles::Value<std::wstring>(archived, L"Path"), entry.path.wstring()))
        throw std::runtime_error("The registered archive location has changed.");
    const auto config = entry.path / L"config";
    const auto retired = entry.path / (L".Pogget-Deleted-" + entry.id);
    if (ReadId(entry.path) == entry.id) {
        const auto source = folders::OpenDirectory(config, DELETE | FILE_READ_ATTRIBUTES);
        if (!source) throw std::system_error(static_cast<int>(GetLastError()),
            std::system_category(), "Could not open the archive configuration");
        const auto identity = folders::Identity(source.get());
        if (identity.empty() || !folders::IsLocalDirectory(source.get()) ||
            ReadId(entry.path) != entry.id || folders::DirectoryIdentity(config) != identity)
            throw std::runtime_error("The archive configuration changed before it could be deleted.");
        if (!folders::Rename(source.get(), retired))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                "Could not move the archive configuration");
    } else {
        if (folders::Attributes(config) != INVALID_FILE_ATTRIBUTES || !folders::IsMissing(GetLastError()) ||
            !IsRealDirectory(retired) ||
            profiles::Value<std::wstring>(Read(retired / Manifest).at(L"Archive"), L"Id") != entry.id)
            throw std::runtime_error("The archive configuration changed before it could be deleted.");
    }
    registry[L"Archives"][entry.id].remove();
    registry.Save();
}

inline bool IsDeviceField(Document document, std::wstring_view key) {
    if (key == L"originalPath" || key == L"containerDir" ||
        key == folders::IdentityField || key == L"AutoFadeDragStat" ||
        key == L"IsModal" || key == L"EdgeDocked" || key == L"EdgeDockSide" ||
        key == L"monitor" || key.starts_with(L"adaptive_")) return true;
    if (document == Document::Desktop && (key == L"isMinimized" || key == L"IntegratedPos" ||
        key == L"IsHoverMinimized" || key == L"IsEmbeddedLayer" || key == L"IsUpwardExpand")) return true;
    return key == L"x" || key == L"y" || key == L"cx" || key == L"cy" ||
        key == L"z" || key == L"width" || key == L"height" ||
        key == L"base_w" || key == L"base_h" || key == L"base_dpi";
}

inline bool IsResolutionField(Document document, std::wstring_view key) {
    if (key == L"originalPath" || key == L"containerDir" || key == folders::IdentityField)
        return false;
    return IsDeviceField(document, key) ||
        (document == Document::Desktop && profiles::IsLocalResolutionField(key));
}

inline void ProjectFields(Map& object, const fs::path& root, Document document) {
    std::vector<std::wstring> remove;
    for (auto it = object.begin(); it != object.end(); ++it) {
        const auto& key = it->first;
        if (IsDeviceField(document, key)) {
            remove.push_back(key);
            continue;
        }
        if (auto* nested = std::get_if<Object>(&it.value()); nested && *nested)
            ProjectFields((*nested)->data, root, document);
        if (key == L"TargetFolder" || key == L"path" || key == L"ProfileDirectory") {
            auto* path = std::get_if<std::wstring>(&it.value());
            if (path && folders::IsUnavailablePath(*path)) {
                *path = folders::DisplayPath(*path);
                continue;
            }
            fs::path relative;
            if (path && IsPathInside(*path, root, relative) && SafeRelative(relative))
                it.value() = relative.wstring();
        }
    }
    for (const auto& key : remove) object.erase(key);
}

inline VinaStorageRootMap Project(const VinaStorageRootMap& source, const fs::path& root, Document document) {
    if (document == Document::Preferences) {
        VinaStorageRootMap result;
        if (const auto settings = source.find(L"PoggetRef"); settings != source.end()) {
            for (const auto* key : PortablePreferences) {
                const auto value = settings->second.find(key);
                if (value != settings->second.end()) result[L"PoggetRef"][key] = Clone(value->second);
            }
        }
        return result;
    }
    auto result = Clone(source);
    result.erase(folders::RenameRoot);
    result.erase(profiles::LocalViews);
    if (document == Document::Desktop) {
        auto& components = result[L"Components"];
        for (auto it = components.begin(); it != components.end(); ++it) {
            auto* entry = std::get_if<Object>(&it.value());
            if (!entry || !*entry) continue;
            auto& data = (*entry)->data;
            for (const auto* name : profiles::ResolutionScopedFields) data.erase(name);
            if (!profiles::IsComponent(data)) continue;
            // Folder-local ordering belongs to the portable profile. Existing
            // absolute icon paths and restore origins stay in the device view.
            for (const auto* key : profiles::Fields) data.erase(key);
            data.erase(L"Icons");
        }
        auto& states = result[profiles::LocalProfiles];
        for (auto it = states.begin(); it != states.end(); ++it) {
            auto* state = std::get_if<Object>(&it.value());
            if (!state || !*state) continue;
            (*state)->data.erase(L"Published");
            (*state)->data.erase(L"Revision");
        }
    }
    for (auto it = result.begin(); it != result.end(); ++it) ProjectFields(it.value(), root, document);
    return result;
}

inline void ExpandPaths(Map& object, const fs::path& root) {
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (auto* nested = std::get_if<Object>(&it.value()); nested && *nested)
            ExpandPaths((*nested)->data, root);
        const auto& field = it->first;
        if (field != L"TargetFolder" && field != L"path" && field != L"ProfileDirectory")
            continue;
        auto* path = std::get_if<std::wstring>(&it.value());
        if (!path || path->empty() || *path == L"NULL" || path->starts_with(L"vui!")) continue;
        // Icon rows can store Windows Shell parsing names as well as files.
        if (field == L"path" && (VinaIsVirtualShellItemPath(*path) ||
            path->find(L"://") != path->npos || path->starts_with(L"icon@"))) continue;
        const fs::path value(*path);
        if (SafeAbsolute(*path)) continue;
        // Keep the original value round-trippable, but never let an invalid relative
        // path reach filesystem operations that could resolve it against the CWD.
        *path = SafeRelative(value) ? (root / value).wstring() : folders::UnavailablePath(*path);
    }
}

inline bool IsManagedFolderLocation(const fs::path& path, const fs::path& root) {
    fs::path relative;
    auto base = root.lexically_normal();
    if (!base.has_filename() && base.has_relative_path()) base = base.parent_path();
    auto directory = path.lexically_normal();
    if (!directory.has_filename() && directory.has_relative_path()) directory = directory.parent_path();
    if (!SafeAbsolute(path.native()) || !IsPathInside(directory, base, relative) || !SafeRelative(relative) ||
        relative.has_parent_path() || folders::SameName(relative.wstring(), L"config")) return false;
    const auto attrs = folders::Attributes(path);
    return attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

inline void ProtectManagedFolders(Map& components, const fs::path& root) {
    for (const auto& [key, value] : components) {
        const auto* entry = std::get_if<Object>(&value);
        if (!entry || !*entry || !profiles::IsComponent((*entry)->data)) continue;
        auto& data = (*entry)->data;
        const auto path = profiles::Value<std::wstring>(data, L"TargetFolder");
        if (profiles::Value<bool>(data, L"IsCustomTarget") || IsManagedFolderLocation(path, root)) continue;
        fs::path relative;
        const auto original = IsPathInside(path, root, relative) ? relative.wstring() : path;
        data[L"TargetFolder"] = folders::UnavailablePath(original);
    }
}

inline bool HasArchive(const fs::path& path) noexcept {
    try { return !ReadId(path).empty(); }
    catch (...) { return false; }
}

inline std::wstring CurrentId(const fs::path& local) {
    try {
        const auto registry = Read(local / Registry);
        const auto id = profiles::Value<std::wstring>(registry.at(L"Active"), L"Id");
        if (IsIdentifier(id)) return id;
    } catch (...) {}
    return {};
}

inline bool IsLegacyArchive(const fs::path& local, const std::wstring& id) {
    try {
        return IsIdentifier(id) && profiles::Value<std::wstring>(
            Read(local / Registry).at(L"Active"), L"LegacyArchiveId") == id;
    } catch (...) { return false; }
}

inline std::wstring RegisteredId(const fs::path& local, const fs::path& root) {
    try {
        auto normalized = root.lexically_normal();
        if (!normalized.has_filename()) normalized = normalized.parent_path();
        for (const auto& entry : RegisteredArchives(local))
            if (folders::SameName(normalized.wstring(), entry.path.wstring())) return entry.id;
    } catch (...) {}
    return {};
}

inline fs::path ResolutionRoot(const fs::path& local, std::wstring_view id) {
    if (IsIdentifier(id)) return local / DeviceState / id / L"ResolutionMemories";
    return local / L"Backups" / L"ResolutionMemories";
}

inline void CopyPortableDefinitions(const fs::path& source, const fs::path& target,
    const std::function<void(const fs::path&, const fs::path&)>& copy) {
    for (const auto* name : {L"Flow", L"Presets"}) {
        const auto directory = source / name;
        if (folders::Attributes(directory) == INVALID_FILE_ATTRIBUTES &&
            folders::IsMissing(GetLastError())) continue;
        if (!IsRealDirectory(directory)) throw std::runtime_error("Invalid portable definitions folder.");
        for (fs::recursive_directory_iterator it(directory), end; it != end; ++it) {
            const auto attrs = folders::Attributes(it->path());
            if (attrs == INVALID_FILE_ATTRIBUTES) throw std::runtime_error("Definitions changed during backup.");
            if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) {
                it.disable_recursion_pending();
                continue;
            }
            if (attrs & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (std::wstring_view(name) == L"Flow" &&
                (it.depth() != 0 || !folders::SameName(it->path().extension().wstring(), L".json")))
                continue;
            const auto relative = it->path().lexically_relative(source);
            copy(it->path(), target / relative);
        }
    }
}

inline void CopyRegularFile(const fs::path& from, const fs::path& to) {
    fs::create_directories(to.parent_path());
    if (!CopyFileW(folders::hfs::FileSystemAccessPath(from).c_str(),
            folders::hfs::FileSystemAccessPath(to).c_str(), TRUE))
        throw std::runtime_error("Could not copy archive data.");
}

inline bool ApplyDeviceFields(Map& portable, const Map& device, Document document, bool resolutions,
    bool resolutionOnly = false) {
    bool applied = false;
    for (const auto& [key, value] : device) {
        const bool localField = resolutions ? IsResolutionField(document, key) :
            IsDeviceField(document, key);
        if (localField || (!resolutionOnly && IsDeviceField(document, key))) {
            if (key == L"originalPath" && profiles::Value<std::wstring>(portable, L"path") !=
                profiles::Value<std::wstring>(device, L"path")) continue;
            portable[key] = Clone(value);
            applied = true;
        } else if (portable.count(key)) {
            auto* nested = std::get_if<Object>(&portable.at(key));
            const auto* old = std::get_if<Object>(&value);
            if (nested && *nested && old && *old)
                applied = ApplyDeviceFields((*nested)->data, (*old)->data, document, resolutions,
                    resolutionOnly) || applied;
        }
    }
    return applied;
}

inline bool ApplyResolutionMemory(VinaStorageRootMap& working, VinaStorageRootMap memory,
    Document document) {
    if (document == Document::Desktop) {
        const auto views = memory.find(profiles::LocalViews);
        auto components = memory.find(L"Components");
        if (views != memory.end() && components != memory.end()) {
            for (auto it = components.value().begin(); it != components.value().end(); ++it) {
                auto* component = std::get_if<Object>(&it.value());
                if (!component || !*component) continue;
                for (const auto& [key, value] : profiles::Nested(views->second, it->first))
                    (*component)->data[key] = Clone(value);
            }
        }
    }
    bool applied = false;
    for (auto it = working.begin(); it != working.end(); ++it) {
        if (it->first == profiles::LocalProfiles || it->first == profiles::LocalViews ||
            it->first == folders::RenameRoot) continue;
        const auto cached = memory.find(it->first);
        if (cached == memory.end()) continue;
        if (document == Document::Desktop &&
            (it->first == L"Components" || it->first == L"MergedHostProfiles")) {
            for (auto component = it.value().begin(); component != it.value().end(); ++component) {
                if (!cached->second.count(component->first)) continue;
                auto* box = std::get_if<Object>(&component.value());
                if (!box || !*box) continue;
                const auto& saved = profiles::Nested(cached->second, component->first);
                for (const auto* key : profiles::ResolutionScopedFields)
                    if (!saved.count(key)) applied = (*box)->data.erase(key) != 0 || applied;
                if (!saved.count(L"FreeGridPreviousIconSpacingMode"))
                    applied = (*box)->data.erase(L"FreeGridPreviousIconSpacingMode") != 0 || applied;
            }
        }
        applied = ApplyDeviceFields(it.value(), cached->second, document, true, true) || applied;
    }
    return applied;
}

inline VinaStorageRootMap Materialize(VinaStorageRootMap portable, const VinaStorageRootMap& device,
    const fs::path& root, Document document, bool perResolution = true) {
    if (document == Document::Preferences) {
        auto result = Clone(device);
        auto& settings = result[L"PoggetRef"];
        const auto supplied = portable.find(L"PoggetRef");
        for (const auto* key : PortablePreferences) {
            settings.erase(key);
            if (supplied == portable.end()) continue;
            const auto value = supplied->second.find(key);
            if (value != supplied->second.end()) settings[key] = Clone(value->second);
        }
        return result;
    }
    for (auto it = portable.begin(); it != portable.end(); ++it) {
        ExpandPaths(it.value(), root);
        const auto local = device.find(it->first);
        if (local != device.end()) ApplyDeviceFields(it.value(), local->second, document,
            perResolution && document == Document::Desktop && (it->first == L"Components" ||
                it->first == L"MergedHostProfiles"));
    }
    if (document != Document::Desktop) return portable;
    const auto rename = device.find(folders::RenameRoot);
    if (rename != device.end() && !rename->second.empty()) portable[folders::RenameRoot] = Clone(rename->second);

    auto& components = portable[L"Components"];
    ProtectManagedFolders(components, root);
    const auto localComponents = device.find(L"Components");
    const auto localViews = device.find(profiles::LocalViews);
    auto& states = portable[profiles::LocalProfiles];
    for (auto it = components.begin(); it != components.end(); ++it) {
        auto* entry = std::get_if<Object>(&it.value());
        if (!entry || !*entry || !profiles::IsComponent((*entry)->data)) continue;
        auto& data = (*entry)->data;
        const auto path = profiles::Value<std::wstring>(data, L"TargetFolder");
        const bool custom = profiles::Value<bool>(data, L"IsCustomTarget");
        const auto& state = profiles::Nested(states, it->first);
        if (!custom) {
            const auto observed = folders::DirectoryIdentity(path);
            const auto previous = localComponents == device.end() ? std::wstring{} : profiles::Value<std::wstring>(
                profiles::Nested(localComponents->second, it->first), folders::IdentityField);
            fs::path previousPath = localComponents == device.end() ? fs::path{} : fs::path(folders::DisplayPath(
                profiles::Value<std::wstring>(profiles::Nested(localComponents->second, it->first), L"TargetFolder")));
            if (SafeRelative(previousPath)) previousPath = root / previousPath;
            if (!previous.empty() && !observed.empty() && previous != observed &&
                folders::SameName(path, previousPath.wstring())) {
                data[folders::IdentityField] = previous;
                fs::path relative;
                const auto original = IsPathInside(path, root, relative) ? relative.wstring() : path;
                data[L"TargetFolder"] = folders::UnavailablePath(original);
                continue;
            }
            data[folders::IdentityField] = observed.empty() ? previous : observed;
        }
        profiles::Import(data, path, profiles::Nested(state, L"Portable"));
        if (localComponents == device.end() || !folders::SameName(path, profiles::Value<std::wstring>(
                profiles::Nested(localComponents->second, it->first), L"TargetFolder"))) continue;
        const auto localStates = device.find(profiles::LocalProfiles);
        if (localStates == device.end() || !states.count(it->first)) {
            if (localViews != device.end()) {
                for (const auto& [name, value] : profiles::Nested(localViews->second, it->first))
                    if (perResolution && IsResolutionField(document, name)) data[name] = Clone(value);
            }
            continue;
        }
        auto* current = std::get_if<Object>(&states.at(it->first));
        const auto& previous = profiles::Nested(localStates->second, it->first);
        const bool sameProfile = profiles::Equal(profiles::Nested(state, L"Portable"),
            profiles::Nested(previous, L"Portable"));
        auto view = profiles::LocalView(profiles::Nested(localComponents->second, it->first));
        if (localViews != device.end()) {
            const auto& savedView = profiles::Nested(localViews->second, it->first);
            if (!savedView.empty()) view = savedView;
        }
        for (const auto& [name, value] : view) {
            if (sameProfile || (perResolution && IsResolutionField(document, name))) data[name] = Clone(value);
        }
        if (current && *current && sameProfile) {
            (*current)->data[L"Revision"] = profiles::Value<std::wstring>(previous, L"Revision");
            (*current)->data[L"Published"] = profiles::Value<bool>(previous, L"Published");
        }
    }
    return portable;
}

inline std::wstring Fingerprint(std::string_view bytes) {
    return profiles::RevisionToken(L"", bytes);
}

inline std::wstring FileFingerprint(const fs::path& path) {
    const auto bytes = ReadBytes(path);
    if (!bytes) throw std::runtime_error("A required archive file is missing or inaccessible.");
    return Fingerprint(*bytes);
}

inline void KeepMovedManagedFolders(VinaStorageRootMap& portable, VinaStorageRootMap& device,
    const VinaStorageRootMap& working, const fs::path& root) {
    auto boxes = portable.find(L"Components");
    const auto current = working.find(L"Components");
    const auto saved = device.find(L"Components");
    if (boxes == portable.end() || current == working.end() || saved == device.end()) return;
    for (auto it = boxes.value().begin(); it != boxes.value().end(); ++it) {
        auto* component = std::get_if<Object>(&it.value());
        if (!component || !*component || profiles::Value<bool>((*component)->data, L"IsCustomTarget")) continue;
        auto& data = (*component)->data;
        const fs::path original(profiles::Value<std::wstring>(data, L"TargetFolder"));
        if (!SafeRelative(original) || original.has_parent_path()) continue;
        const auto before = root / original;
        if (folders::Attributes(before) != INVALID_FILE_ATTRIBUTES || !folders::IsMissing(GetLastError())) continue;
        const auto& active = profiles::Nested(current->second, it->first);
        const auto& previous = profiles::Nested(saved->second, it->first);
        const auto identity = profiles::Value<std::wstring>(previous, folders::IdentityField);
        const fs::path path(profiles::Value<std::wstring>(active, L"TargetFolder"));
        fs::path relative;
        if (identity.empty() || profiles::Value<bool>(active, L"IsCustomTarget") ||
            !IsPathInside(path, root, relative) || relative.has_parent_path() ||
            folders::SameName(relative.wstring(), L"config") || folders::DirectoryIdentity(path) != identity) continue;
        data[L"TargetFolder"] = relative.wstring();
        if (auto states = portable.find(profiles::LocalProfiles); states != portable.end()) {
            auto profile = states.value().find(it->first);
            if (profile != states.value().end()) {
                auto* state = std::get_if<Object>(&profile.value());
                if (state && *state) (*state)->data[L"ProfileDirectory"] = relative.wstring();
            }
        }
        for (auto row = device.begin(); row != device.end(); ++row)
            folders::RebaseStoredPaths(row.value(), before, path);
    }
}

inline void RecoverRestore(const fs::path& local) {
    const auto journal = local / RestoreJournal;
    if (folders::Attributes(journal) == INVALID_FILE_ATTRIBUTES && folders::IsMissing(GetLastError())) return;
    const auto data = Read(journal);
    const auto& state = data.at(L"Restore");
    const auto id = profiles::Value<std::wstring>(state, L"ArchiveId");
    const auto transaction = profiles::Value<std::wstring>(state, L"Transaction");
    const fs::path root(profiles::Value<std::wstring>(state, L"Root"));
    if (!IsIdentifier(id) || !IsIdentifier(transaction) || !root.is_absolute() ||
        !IsRealDirectory(root)) throw std::runtime_error("Invalid archive restore journal.");
    const auto current = root / L"config";
    const auto prepared = root / (L".Pogget-Restore-" + transaction);
    const auto previous = root / (L".Pogget-Previous-" + transaction);
    const auto localStage = local / (L".Archive-Restore-" + transaction);
    const auto validateConfig = [&](const fs::path& directory) {
        if (!IsRealDirectory(directory))
            throw std::runtime_error("The archive restore directory is unavailable.");
        const auto manifest = Read(directory / Manifest);
        if (profiles::Value<std::wstring>(manifest.at(L"Archive"), L"Id") != id)
            throw std::runtime_error("The restore directory has an unexpected archive identity.");
    };
    const auto verifyFiles = [&](const fs::path& directory, const Map& fingerprints) {
        if (!IsRealDirectory(directory)) throw std::runtime_error("Restore staging is missing.");
        for (const auto* name : Documents) {
            if (FileFingerprint(directory / name) != profiles::Value<std::wstring>(fingerprints, name))
                throw std::runtime_error("Restore staging is incomplete or damaged.");
        }
    };
    const auto verifyDefinitions = [&](const fs::path& directory) {
        const auto definitions = data.find(L"Definitions");
        if (definitions == data.end()) return;
        for (const auto& [key, value] : definitions->second) {
            const auto& entry = profiles::Nested(definitions->second, key);
            const fs::path relative(profiles::Value<std::wstring>(entry, L"Path"));
            if (!SafeRelative(relative) ||
                FileFingerprint(directory / relative) != profiles::Value<std::wstring>(entry, L"Hash"))
                throw std::runtime_error("A staged definition is damaged.");
        }
    };
    verifyFiles(localStage, data.at(L"DeviceFiles"));
    const auto& restored = data.at(L"RestoredFiles");
    if (IsRealDirectory(prepared)) {
        validateConfig(prepared);
        verifyFiles(prepared, restored);
        verifyDefinitions(prepared);
        if (!IsRealDirectory(previous)) {
            validateConfig(current);
            verifyFiles(current, data.at(L"BeforeFiles"));
            if (!MoveFileExW(current.c_str(), previous.c_str(), MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("Could not reserve the existing archive configuration.");
        }
        if (!MoveFileExW(prepared.c_str(), current.c_str(), MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not publish the restored configuration. The previous copy is preserved.");
    }
    validateConfig(current);
    verifyFiles(current, restored);
    verifyDefinitions(current);
    if (!IsRealDirectory(previous) || !IsRealDirectory(localStage))
        throw std::runtime_error("The archive restore staging files are missing.");
    for (size_t index = 0; index < Documents.size(); ++index) {
        const auto name = Documents[index];
        const auto document = static_cast<Document>(index);
        const auto restored = Read(localStage / name);
        Save(local / name, restored);
        Save(local / DeviceState / id / name,
            document == Document::Preferences ? Project(restored, root, document) : restored);
        const auto baseline = local / DeviceState / id / (std::wstring(name) + L".revision");
        if (folders::Attributes(baseline) != INVALID_FILE_ATTRIBUTES &&
            !DeleteFileW(folders::hfs::FileSystemAccessPath(baseline).c_str()))
            throw std::runtime_error("Could not reset the restored archive revision.");
    }
    if (!DeleteFileW(folders::hfs::FileSystemAccessPath(journal).c_str()))
        throw std::runtime_error("Could not finalize archive restore.");
    std::error_code error;
    for (const auto* name : Documents) fs::remove(localStage / name, error);
    fs::remove(localStage, error);
}

class Session {
    mutable std::recursive_mutex mutex_;
    fs::path root_;
    fs::path local_;
    std::wstring id_;
    std::wstring name_;
    std::array<std::string, Documents.size()> committed_;
    bool attached_ = false;
    bool perResolution_ = true;
    fs::path BaselinePath(Document document) const {
        return local_ / DeviceState / id_ / (std::wstring(FileName(document)) + L".revision");
    }

    void RecordBaseline(Document document, const VinaStorageRootMap& working) {
        VinaStorageRootMap version;
        version[L"Revision"][L"Archive"] = Fingerprint(committed_[static_cast<size_t>(document)]);
        version[L"Revision"][L"Working"] = Fingerprint(VinaStorage::EncodeSnapshot(Project(working, root_, document)));
        Save(BaselinePath(document), version);
    }

    void CaptureBackupDefinitions(const fs::path& destination, VinaStorageRootMap& snapshot) const {
        CopyPortableDefinitions(root_ / L"config", destination, [&](const fs::path& path, const fs::path& output) {
            const auto before = ReadBytes(path);
            CopyRegularFile(path, output);
            if (!before || ReadBytes(output) != before || ReadBytes(path) != before)
                throw std::runtime_error("Could not verify the portable definition copy.");
            auto& entries = snapshot[L"Definitions"];
            Map value;
            value[L"Path"] = output.lexically_relative(destination).wstring();
            value[L"Hash"] = Fingerprint(*before);
            entries[L"File_" + std::to_wstring(entries.size())] = profiles::Box(std::move(value));
        });
        snapshot[L"Backup"][L"DefinitionCount"] = static_cast<int>(snapshot[L"Definitions"].size());
    }

public:
    bool Active() const { std::lock_guard lock(mutex_); return attached_; }
    std::wstring Id() const { std::lock_guard lock(mutex_); return id_; }
    std::wstring Name() const { std::lock_guard lock(mutex_); return name_; }
    fs::path Root() const { std::lock_guard lock(mutex_); return root_; }
    fs::path BackupRoot() const { std::lock_guard lock(mutex_); return local_ / L"Backups" / id_; }
    fs::path DeviceRoot() const { std::lock_guard lock(mutex_); return local_ / DeviceState / id_; }

    void Rename(const std::wstring& name) {
        std::lock_guard lock(mutex_);
        if (!attached_) throw std::runtime_error("No archive is open.");
        RenameArchive(local_, {id_, root_, name_}, name);
        name_ = name;
    }

    void Checkpoint(Document document, const VinaStorage& storage) const {
        std::lock_guard lock(mutex_);
        if (!Active()) return;
        if (document == Document::Preferences)
            Save(DeviceRoot() / FileName(document), Project(storage.GetRoots(), root_, document));
        else Save(DeviceRoot() / FileName(document), storage.GetRoots());
    }

    bool Relocate(const fs::path& root) {
        std::lock_guard lock(mutex_);
        if (!Active() || ReadId(root) != id_) return false;
        root_ = root.lexically_normal();
        return true;
    }

    void WriteBackup(const fs::path& destination) const {
        std::lock_guard lock(mutex_);
        if (!Active() || ReadId(root_) != id_)
            throw std::runtime_error("The archive is unavailable for backup.");
        const auto target = destination / L"Archive";
        if (!fs::create_directory(target)) throw std::runtime_error("Backup staging is already in use.");
        VinaStorageRootMap snapshot;
        snapshot[L"Backup"][L"Version"] = 1;
        snapshot[L"Backup"][L"ArchiveId"] = id_;
        snapshot[L"Backup"][L"SourceRoot"] = root_.wstring();
        for (size_t i = 0; i < Documents.size(); ++i) {
            const auto name = Documents[i];
            const auto source = ReadBytes(root_ / L"config" / name);
            if (!source || *source != committed_[i])
                throw std::runtime_error("The archive changed while creating a backup.");
            CopyRegularFile(root_ / L"config" / name, target / name);
            if (ReadBytes(target / name) != source)
                throw std::runtime_error("Could not verify the archived configuration copy.");
            snapshot[L"Files"][name] = Fingerprint(*source);
            const auto local = ReadBytes(destination / name);
            if (!local) throw std::runtime_error("The backup is missing its local recovery configuration.");
            snapshot[L"LocalFiles"][name] = Fingerprint(*local);
        }
        CaptureBackupDefinitions(target, snapshot);
        Save(destination / L"Manifest.vina", snapshot);
    }

    void ValidateBackup(const fs::path& source) const {
        std::lock_guard lock(mutex_);
        const auto manifest = Read(source / L"Manifest.vina");
        const auto header = manifest.find(L"Backup");
        const auto files = manifest.find(L"Files");
        const auto local = manifest.find(L"LocalFiles");
        if (header == manifest.end() || files == manifest.end() || local == manifest.end() ||
            profiles::Value<int>(header->second, L"Version") != 1 ||
            profiles::Value<std::wstring>(header->second, L"ArchiveId") != id_)
            throw std::runtime_error("This backup belongs to another archive or is not supported.");
        for (const auto* name : Documents) {
            const auto bytes = ReadBytes(source / L"Archive" / name);
            if (!bytes || Fingerprint(*bytes) != profiles::Value<std::wstring>(files->second, name))
                throw std::runtime_error("The backup is incomplete or damaged.");
            const auto device = ReadBytes(source / name);
            if (!device || Fingerprint(*device) != profiles::Value<std::wstring>(local->second, name))
                throw std::runtime_error("The backup is missing an intact local recovery file.");
        }
        const auto definitions = manifest.find(L"Definitions");
        if (profiles::Value<int>(header->second, L"DefinitionCount", -1) !=
            static_cast<int>(definitions == manifest.end() ? 0 : definitions->second.size()))
            throw std::runtime_error("The backup definition list is incomplete.");
        if (definitions != manifest.end()) {
            for (const auto& [key, value] : definitions->second) {
                const auto& entry = profiles::Nested(definitions->second, key);
                const fs::path relative(profiles::Value<std::wstring>(entry, L"Path"));
                if (!SafeRelative(relative)) throw std::runtime_error("Invalid backup file path.");
                const auto bytes = ReadBytes(source / L"Archive" / relative);
                if (!bytes || Fingerprint(*bytes) != profiles::Value<std::wstring>(entry, L"Hash"))
                    throw std::runtime_error("A backed-up definition is damaged.");
            }
        }
    }

    void PrepareRestore(const fs::path& source) const {
        std::lock_guard lock(mutex_);
        ValidateBackup(source);
        if (ReadId(root_) != id_ || folders::Attributes(local_ / RestoreJournal) != INVALID_FILE_ATTRIBUTES)
            throw std::runtime_error("Another archive restore is already pending or the archive is unavailable.");
        const auto manifest = Read(source / L"Manifest.vina");
        const fs::path oldRoot(profiles::Value<std::wstring>(manifest.at(L"Backup"), L"SourceRoot"));
        if (!oldRoot.is_absolute()) throw std::runtime_error("Invalid backup source root.");
        const auto transaction = profiles::NewRevision() + profiles::NewRevision();
        const auto stage = local_ / (L".Archive-Restore-" + transaction);
        const auto config = root_ / (L".Pogget-Restore-" + transaction);
        if (!fs::create_directory(stage) || !fs::create_directory(config))
            throw std::runtime_error("Could not stage archive restore.");
        VinaStorageRootMap journal;
        CopyRegularFile(root_ / L"config" / Manifest, config / Manifest);
        for (size_t i = 0; i < Documents.size(); ++i) {
            const auto name = Documents[i];
            journal[L"BeforeFiles"][name] = FileFingerprint(root_ / L"config" / name);
            CopyRegularFile(source / L"Archive" / name, config / name);
            const auto packed = ReadBytes(config / name);
            if (!packed || Fingerprint(*packed) != profiles::Value<std::wstring>(manifest.at(L"Files"), name))
                throw std::runtime_error("A restored archive configuration failed validation.");
            const auto document = static_cast<Document>(i);
            auto device = Read((document == Document::Preferences ? local_ : source) / name);
            if (document != Document::Preferences) {
                for (auto it = device.begin(); it != device.end(); ++it)
                    folders::RebaseStoredPaths(it.value(), oldRoot, root_);
            }
            device.erase(folders::RenameRoot);
            auto portable = Read(config / name);
            if (document == Document::Desktop) {
                KeepMovedManagedFolders(portable, device, Read(local_ / name), root_);
                Save(config / name, portable);
            }
            auto restored = Materialize(std::move(portable), device, root_, document, perResolution_);
            Save(stage / name, restored);
            journal[L"RestoredFiles"][name] = FileFingerprint(config / name);
            journal[L"DeviceFiles"][name] = FileFingerprint(stage / name);
        }
        const auto definitions = manifest.find(L"Definitions");
        if (definitions != manifest.end()) {
            journal[L"Definitions"] = Clone(definitions->second);
            for (const auto& [key, value] : definitions->second) {
                const auto& entry = profiles::Nested(definitions->second, key);
                const fs::path relative(profiles::Value<std::wstring>(entry, L"Path"));
                if (!SafeRelative(relative) || (relative.begin()->wstring() != L"Flow" &&
                    relative.begin()->wstring() != L"Presets"))
                    throw std::runtime_error("Invalid portable definition path in backup.");
                CopyRegularFile(source / L"Archive" / relative, config / relative);
                const auto bytes = ReadBytes(config / relative);
                if (!bytes || Fingerprint(*bytes) != profiles::Value<std::wstring>(entry, L"Hash"))
                    throw std::runtime_error("A restored definition failed validation.");
            }
        }
        journal[L"Restore"][L"ArchiveId"] = id_;
        journal[L"Restore"][L"Root"] = root_.wstring();
        journal[L"Restore"][L"Transaction"] = transaction;
        Save(local_ / RestoreJournal, journal);
    }

    void PrepareLegacyRestore(const fs::path& source) const {
        std::lock_guard lock(mutex_);
        if (!IsLegacyArchive(local_, id_) || !IsRealDirectory(source))
            throw std::runtime_error("This legacy backup belongs to another archive.");
        const auto staging = BackupRoot() / (L".Legacy-" + profiles::NewRevision());
        fs::create_directories(BackupRoot());
        if (!fs::create_directory(staging)) throw std::runtime_error("Could not stage the legacy backup.");
        const auto clean = [&] {
            std::error_code error;
            fs::remove_all(staging, error);
        };
        try {
            const auto target = staging / L"Archive";
            fs::create_directory(target);
            VinaStorageRootMap snapshot;
            snapshot[L"Backup"][L"Version"] = 1;
            snapshot[L"Backup"][L"ArchiveId"] = id_;
            snapshot[L"Backup"][L"SourceRoot"] = root_.wstring();
            fs::path oldRoot;
            if (ReadBytes(source / FileName(Document::Preferences))) {
                const auto settings = Read(source / FileName(Document::Preferences));
                const auto found = settings.find(L"PoggetRef");
                if (found != settings.end())
                    oldRoot = profiles::Value<std::wstring>(found->second, L"containerDir");
            }
            bool copied = false;
            for (size_t index = 0; index < Documents.size(); ++index) {
                const auto name = Documents[index];
                const auto document = static_cast<Document>(index);
                auto location = source / name;
                const auto attributes = folders::Attributes(location);
                if (attributes == INVALID_FILE_ATTRIBUTES && folders::IsMissing(GetLastError()))
                    location = local_ / name;
                else copied = true;
                auto working = Read(location);
                if (location != local_ / name && document != Document::Preferences &&
                    oldRoot.is_absolute() && !folders::SameName(oldRoot.wstring(), root_.wstring())) {
                    for (auto it = working.begin(); it != working.end(); ++it)
                        folders::RebaseStoredPaths(it.value(), oldRoot, root_);
                }
                if (document == Document::Desktop) {
                    VinaStorage desktop;
                    Save(staging / name, working);
                    desktop.Load((staging / name).wstring());
                    profiles::RestoreViews(desktop);
                    profiles::PrimeProfiles(desktop, perResolution_);
                    working = Clone(desktop.GetRoots());
                }
                Save(staging / name, working);
                Save(target / name, Project(working, root_, document));
                snapshot[L"Files"][name] = FileFingerprint(target / name);
                snapshot[L"LocalFiles"][name] = FileFingerprint(staging / name);
            }
            if (!copied) throw std::runtime_error("The legacy backup has no configuration files.");
            CaptureBackupDefinitions(target, snapshot);
            Save(staging / L"Manifest.vina", snapshot);
            PrepareRestore(staging);
        } catch (...) {
            clean();
            throw;
        }
        clean();
    }

    void Attach(const fs::path& root, const fs::path& local,
        const std::array<VinaStorage*, Documents.size()>& stores,
        bool perResolution = true) {
        std::lock_guard lock(mutex_);
        attached_ = false;
        perResolution_ = perResolution;
        root_ = root.lexically_normal();
        if (!root_.has_filename()) root_ = root_.parent_path();
        local_ = local;
        if (!root_.is_absolute() || !IsRealDirectory(root_))
            throw std::runtime_error("Pogget archive folder is unavailable.");
        VinaStorage registry;
        registry.Load((local / Registry).wstring());
        const auto previousId = registry.GetFromRoot<std::wstring>(L"Active", L"Id");
        const auto attachingId = registry.GetFromRoot<std::wstring>(L"Active", L"Attaching");
        id_ = ReadId(root_);
        const fs::path previousRoot(profiles::Value<std::wstring>(
            profiles::Nested(registry.GetRootObjectMap(L"Archives"), id_), L"Path"));
        bool created = false;
        if (id_.empty()) {
            const auto destination = root_ / L"config";
            if (folders::Attributes(destination) != INVALID_FILE_ATTRIBUTES ||
                !folders::IsMissing(GetLastError()))
                throw std::runtime_error("The archive config folder is already in use.");
            id_ = profiles::NewRevision() + profiles::NewRevision();
            const auto stage = root_ / (L".Pogget-Archive-" + id_);
            if (!fs::create_directory(stage)) throw std::runtime_error("Could not stage archive.");
            for (size_t i = 0; i < Documents.size(); ++i) {
                const auto data = Project(stores[i]->GetRoots(), root_, static_cast<Document>(i));
                Save(stage / Documents[i], data);
            }
            if (previousId.empty()) CopyPortableDefinitions(local_, stage, CopyRegularFile);
            VinaStorageRootMap manifest;
            manifest[L"Archive"][L"Version"] = 1;
            manifest[L"Archive"][L"Id"] = id_;
            Save(stage / Manifest, manifest);
            const auto oldMemories = ResolutionRoot(local_, L"");
            if (previousId.empty() && IsRealDirectory(oldMemories)) {
                for (const auto& item : fs::directory_iterator(oldMemories)) {
                    if (!item.path().filename().wstring().starts_with(L"ResMem_") ||
                        !IsRealDirectory(item.path())) continue;
                    for (const auto* name : {FileName(Document::Desktop), FileName(Document::Magnet),
                            FileName(Document::QuickPanel)}) {
                        const auto source = item.path() / name;
                        if (ReadBytes(source))
                            CopyRegularFile(source, ResolutionRoot(local_, id_) / item.path().filename() / name);
                    }
                }
            }
            const auto trust = local_ / L"Flow" / L"Flow.vina";
            if (previousId.empty() && ReadBytes(trust)) CopyRegularFile(trust, DeviceRoot() / L"Flow.vina");
            if (!MoveFileExW(stage.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("Could not commit archive.");
            created = true;
        }
        const bool useWorking = previousId == id_ && attachingId.empty();
        std::array<VinaStorageRootMap, Documents.size()> prepared;
        std::array<std::optional<std::string>, Documents.size()> expected;
        std::array<VinaStorageRootMap, Documents.size()> publications;
        if (created) {
            for (size_t i = 0; i < Documents.size(); ++i) {
                prepared[i] = Clone(stores[i]->GetRoots());
                const auto document = static_cast<Document>(i);
                if (document == Document::Preferences) continue;
                for (auto row = prepared[i].begin(); row != prepared[i].end(); ++row)
                    ExpandPaths(row.value(), root_);
                if (document == Document::Desktop)
                    ProtectManagedFolders(prepared[i][L"Components"], root_);
            }
        } else {
            for (size_t i = 0; i < Documents.size(); ++i) {
                const auto document = static_cast<Document>(i);
                const auto path = root_ / L"config" / Documents[i];
                auto portable = Read(path);
                auto working = Clone(stores[i]->GetRoots());
                if (previousRoot.is_absolute() && !folders::SameName(previousRoot.wstring(), root_.wstring())) {
                    for (auto it = working.begin(); it != working.end(); ++it)
                        folders::RebaseStoredPaths(it.value(), previousRoot, root_);
                }
                auto device = useWorking ? working : VinaStorageRootMap{};
                if (!useWorking) {
                    const auto saved = DeviceRoot() / Documents[i];
                    if (folders::Attributes(saved) != INVALID_FILE_ATTRIBUTES) {
                        device = Read(saved);
                        if (previousRoot.is_absolute() && !folders::SameName(previousRoot.wstring(), root_.wstring())) {
                            for (auto it = device.begin(); it != device.end(); ++it)
                                folders::RebaseStoredPaths(it.value(), previousRoot, root_);
                        }
                    }
                }
                const auto baselinePath = BaselinePath(document);
                if ((useWorking || !device.empty()) && folders::Attributes(baselinePath) != INVALID_FILE_ATTRIBUTES) {
                    const auto revisions = Read(baselinePath);
                    const auto base = revisions.find(L"Revision");
                    if (base == revisions.end()) throw std::runtime_error("Invalid archive recovery record.");
                    auto pending = Project(device, root_, document);
                    const auto pendingBytes = VinaStorage::EncodeSnapshot(pending);
                    if (Fingerprint(pendingBytes) != profiles::Value<std::wstring>(base->second, L"Working")) {
                        const auto current = ReadBytes(path);
                        if (!current) throw std::runtime_error("Could not read archive recovery revision.");
                        if (*current != pendingBytes) {
                            if (Fingerprint(*current) != profiles::Value<std::wstring>(base->second, L"Archive"))
                                throw std::runtime_error("Both the local copy and the archive changed. Both copies have been preserved.");
                            expected[i] = *current;
                            publications[i] = Clone(pending);
                        }
                        portable = std::move(pending);
                    }
                }
                prepared[i] = Materialize(std::move(portable),
                    document == Document::Preferences ? stores[i]->GetRoots() : device,
                    root_, document, perResolution_);
            }
        }
        if (previousId != id_) {
            registry[L"Active"][L"Attaching"] = id_;
            if (created && previousId.empty()) registry[L"Active"][L"LegacyArchiveId"] = id_;
            registry.Save();
        }
        for (size_t i = 0; i < Documents.size(); ++i) {
            const auto path = root_ / L"config" / Documents[i];
            if (expected[i]) Save(path, publications[i], &*expected[i]);
            const auto content = ReadBytes(path);
            if (!content) throw std::runtime_error("Could not verify archive configuration.");
            committed_[i] = *content;
            const auto document = static_cast<Document>(i);
            Save(DeviceRoot() / Documents[i], document == Document::Preferences ?
                Project(prepared[i], root_, document) : prepared[i]);
            stores[i]->SaveSnapshot(prepared[i]);
            RecordBaseline(document, prepared[i]);
        }
        const auto entry = InspectArchive(root_);
        RecordArchive(registry, entry);
        registry[L"Active"][L"Id"] = id_;
        registry[L"Active"][L"Attaching"].remove();
        registry.Save();
        name_ = entry.name;
        attached_ = true;
    }

    void Commit(Document document, const VinaStorage& storage) {
        std::lock_guard lock(mutex_);
        if (!Active()) return;
        Checkpoint(document, storage);
        const auto i = static_cast<size_t>(document);
        const auto data = Project(storage.GetRoots(), root_, document);
        const auto encoded = VinaStorage::EncodeSnapshot(data);
        const auto path = root_ / L"config" / FileName(document);
        if (!IsRealDirectory(root_ / L"config") || ReadId(root_) != id_)
            throw std::runtime_error("The Pogget archive has been removed or replaced.");
        if (encoded != committed_[i]) {
            const auto disk = ReadBytes(path);
            if (!disk || *disk != committed_[i])
                throw std::runtime_error("The Pogget archive changed in another process.");
            Save(path, data, &*disk);
            committed_[i] = encoded;
        }
        RecordBaseline(document, storage.GetRoots());
    }
};

inline Session Active;

inline fs::path ContentRoot(const fs::path& local) {
    return Active.Active() ? Active.Root() / L"config" : local;
}

inline fs::path ResolutionRoot(const fs::path& local) {
    return ResolutionRoot(local, Active.Active() ? Active.Id() : std::wstring{});
}
} // namespace PoggetCore::ArchiveStorage
