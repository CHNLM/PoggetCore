#pragma once

#include "ManagedContainerDirectory.hpp"
#include <map>
#include <thread>
#include <utility>

namespace PoggetCore::ContainerFolderProfiles {
namespace folder = ManagedContainerDirectory;
namespace fs = std::filesystem;
using Map = VinaStorageObjectMap;
using Object = std::shared_ptr<VinaStorageNestedObject>;

inline constexpr wchar_t FileName[] = L"Container.vina";
inline constexpr wchar_t LocalViews[] = L"FolderViews";
inline constexpr wchar_t LocalProfiles[] = L"FolderProfiles";
inline constexpr wchar_t EnvelopeRoot[] = L"PoggetContainerProfile";
inline constexpr DWORD MaxFileBytes = 4 * 1024 * 1024;

// Shared with ResMem's merge. A display-specific edit must never update the
// directory profile or schedule a publication.
inline constexpr const wchar_t* ResolutionScopedFields[] = {
    L"x", L"y", L"cx", L"cy", L"base_w", L"base_h", L"isMinimized", L"IntegratedPos",
    L"CompatibleLayer", L"IsListView", L"IsLocked", L"IsPositionLocked", L"isLocked",
    L"IconSpacingMode", L"IconSpacingType", L"IsEmbeddedLayer", L"IsUpwardExpand", L"CollapseDirection",
    L"IsHoverMinimized", L"CustomIconSpacing", L"CustomBackgroundColor", L"CustomBorderColor",
    L"BackgroundColor", L"BorderColor", L"BorderOpacity", L"TitleBarColorSource", L"TitleBarColor",
    L"TitleBlurRadius", L"bgAlpha", L"titleAlpha", L"ShowDefaultFolderIcon", L"ShowTextPreview",
    L"ShowMediaPreview", L"HideFileExtension", L"TextRenderMode", L"FileNameColorMode", L"TitleType",
    L"TransparentFrameMode", L"AutoHideTitleBar", L"QuickExpandCollapse", L"SwipeUpSearchEnabled",
    L"AutoFade", L"FolderOpenMode", L"SortMode", L"IconSizeLevel", L"z", L"TagStyle", L"fontFamily",
    L"tagAlpha", L"tagTextAlpha", L"tagFontFamily", L"cornerRad", L"shadowBlur", L"shadowAlpha",
    L"shadowOffsetX", L"shadowOffsetY", L"ListDetailType", L"textSize", L"TextOmitOffset",
    L"AllowTextWrapOverflow", L"base_dpi", L"adaptive_anchor_version", L"adaptive_anchor_x",
    L"adaptive_anchor_y", L"adaptive_offset_x", L"adaptive_offset_y", L"adaptive_size_x",
    L"adaptive_size_y", L"adaptive_ref_w", L"adaptive_ref_h", L"adaptive_ref_dpi"
};

inline bool IsLocalResolutionField(std::wstring_view key) {
    return std::find(std::begin(ResolutionScopedFields), std::end(ResolutionScopedFields), key) !=
        std::end(ResolutionScopedFields) || key == L"FreeGridPreviousIconSpacingMode";
}

// Portable settings are deliberately enumerated. An imported folder can only
// set these fields and the order/aliases of its own immediate children.
inline constexpr const wchar_t* Fields[] = {
    L"CompatibleLayer", L"clrtag", L"SortMode", L"IsListView", L"IconSizeLevel",
    L"IconSpacingMode", L"IconSpacingType", L"FreeGridPreviousIconSpacingMode",
    L"ShowDefaultFolderIcon", L"ShowTextPreview", L"ShowMediaPreview",
    L"HideFileExtension", L"TextRenderMode", L"FileNameColorMode", L"TitleType",
    L"TagStyle", L"ListDetailType", L"fontFamily", L"tagFontFamily",
    L"tagAlpha", L"tagTextAlpha", L"textSize", L"TextOmitOffset",
    L"AllowTextWrapOverflow", L"bgAlpha", L"titleAlpha", L"cornerRad",
    L"shadowBlur", L"shadowAlpha", L"shadowOffsetX", L"shadowOffsetY",
    L"CustomBackgroundColor", L"CustomBorderColor", L"BackgroundColor", L"BorderColor",
    L"BorderOpacity", L"BorderGlowIntensity", L"AmbientLightEnabled", L"EnableShadow",
    L"NativeFlyoutCornerRadius", L"TitleBarColorSource", L"TitleBarColor", L"TitleBlurRadius",
    L"CustomIconSpacing", L"TransparentFrameMode", L"AutoHideTitleBar",
    L"QuickExpandCollapse", L"AutoFade", L"AutoFadeLocalOverride", L"FadeOutSwitch",
    L"FolderOpenMode", L"SwipeUpSearchEnabled", L"DisableLayoutAnimations",
    L"EnableInlineFolderView", L"CollapseDirection", L"DwmCornerPreference",
    L"EnableStaticMaterialLayerForD3D11", L"EnableDynamicMaterialLayerForD3D11",
    L"WallpaperRefractionEnabled"
};

template<class T>
inline T Value(const Map& map, const wchar_t* key, T fallback = {}) {
    const auto found = map.find(key);
    if (found == map.end()) return fallback;
    const auto* value = std::get_if<T>(&found->second);
    return value ? *value : fallback;
}

inline const Map& Nested(const Map& map, const std::wstring& key) {
    const auto found = map.find(key);
    if (found != map.end()) {
        if (const auto* object = std::get_if<Object>(&found->second); object && *object)
            return (*object)->data;
    }
    static const Map empty;
    return empty;
}

inline Object Box(Map map = {}) {
    return std::make_shared<VinaStorageNestedObject>(VinaStorageNestedObject{std::move(map)});
}

inline bool Equal(const Map& left, const Map& right) {
    if (left.size() != right.size()) return false;
    for (const auto& [key, value] : left) {
        const auto item = right.find(key);
        if (item == right.end()) return false;
        if (const auto* object = std::get_if<Object>(&value); object && *object) {
            const auto* other = std::get_if<Object>(&item->second);
            if (!other || !*other || !Equal((*object)->data, (*other)->data)) return false;
        } else if (value != item->second) {
            return false;
        }
    }
    return true;
}

inline bool IsComponent(const Map& box) {
    return Value<bool>(box, L"UseTargetFolder") && !Value<bool>(box, L"IsMergedHost") &&
        !Value<bool>(box, L"IsPasteBoard") && !Value<std::wstring>(box, L"id").empty() &&
        fs::path(Value<std::wstring>(box, L"TargetFolder")).is_absolute();
}

inline bool IsLeaf(std::wstring_view value) {
    return !value.empty() && value.size() <= 255 && value.back() != L'.' &&
        value.back() != L' ' && value.find_first_of(L"\\/:<>|\"?*") == value.npos &&
        std::none_of(value.begin(), value.end(), [](wchar_t ch) { return ch < 32; }) &&
        !folder::IsDeviceName(value) && !folder::SameName(value, FileName);
}

inline Map Style(const Map& source) {
    Map result;
    for (const auto* field : Fields) {
        const auto item = source.find(field);
        if (item == source.end()) continue;
        if (std::wstring_view(field) == L"CustomIconSpacing") {
            Map spacing;
            for (const auto* mode : {L"Fixed", L"Dynamic"}) {
                const auto& row = Nested(source, field);
                const auto& settings = Nested(row, mode);
                Map safe;
                for (const auto* key : {L"FlowMode", L"MaxColumns", L"MaxRows"}) {
                    const auto found = settings.find(key);
                    if (found != settings.end() && std::holds_alternative<int>(found->second))
                        safe[key] = found->second;
                }
                if (!safe.empty()) spacing[mode] = Box(std::move(safe));
            }
            if (!spacing.empty()) result[field] = Box(std::move(spacing));
            continue;
        }
        if (!std::holds_alternative<Object>(item->second)) result[field] = item->second;
    }
    return result;
}

inline bool ForEachRow(const Map& rows, auto&& action) {
    int index = 0;
    for (const auto& [key, row] : rows) {
        if (key != L"iconID_" + std::to_wstring(index)) return false;
        const auto* object = std::get_if<Object>(&row);
        if (!object || !*object || !action((*object)->data, index)) return false;
        ++index;
    }
    return true;
}

inline Map Capture(const Map& component) {
    auto portable = Style(component);
    const fs::path directory(Value<std::wstring>(component, L"TargetFolder"));
    Map rows;
    ForEachRow(Nested(component, L"Icons"), [&](const Map& icon, int) {
        const auto path = Value<std::wstring>(icon, L"path");
        const fs::path item(path);
        const auto filename = item.filename().wstring();
        Map row;
        if (path == L"vui!BLANK") {
            row[L"Blank"] = true;
        } else if (IsLeaf(filename) && item.is_absolute() &&
            folder::SameName(item.parent_path().lexically_normal().wstring(),
                directory.lexically_normal().wstring())) {
            row[L"Name"] = filename;
            row[L"Alias"] = Value<std::wstring>(icon, L"alias", L"vui!NULL");
        } else {
            return true;
        }
        rows[L"iconID_" + std::to_wstring(rows.size())] = Box(std::move(row));
        return true;
    });
    if (!rows.empty()) portable[L"Items"] = Box(std::move(rows));
    return portable;
}

inline Map SafeProfile(const Map& source) {
    auto profile = Style(source);
    std::vector<std::wstring> invalid;
    for (const auto& [key, value] : profile) {
        if (const auto* text = std::get_if<std::wstring>(&value)) {
            if (key == L"clrtag") {
                if (text->size() != 7 || text->front() != L'#' ||
                    text->find_first_not_of(L"0123456789abcdefABCDEF", 1) != text->npos)
                    invalid.push_back(key);
            } else if ((key != L"fontFamily" && key != L"tagFontFamily") || text->size() > 128) {
                invalid.push_back(key);
            }
        } else if (const auto* number = std::get_if<int>(&value)) {
            if ((key == L"IconSizeLevel" && (*number < 1 || *number > 7)) ||
                (key == L"CompatibleLayer" && (*number < -1 || *number > 5)) ||
                *number < -4096 || *number > 0xFFFFFF) invalid.push_back(key);
        } else if (const auto* number = std::get_if<double>(&value)) {
            if (!std::isfinite(*number) || std::abs(*number) > 4096) invalid.push_back(key);
        }
    }
    for (const auto& key : invalid) profile.erase(key);
    Map rows;
    if (ForEachRow(Nested(source, L"Items"), [&](const Map& item, int index) {
        Map row;
        if (Value<bool>(item, L"Blank")) row[L"Blank"] = true;
        else {
            const auto name = Value<std::wstring>(item, L"Name");
            if (!IsLeaf(name)) return false;
            row[L"Name"] = name;
            const auto alias = Value<std::wstring>(item, L"Alias", L"vui!NULL");
            row[L"Alias"] = alias.size() <= 1024 ? alias : std::wstring(L"vui!NULL");
        }
        rows[L"iconID_" + std::to_wstring(index)] = Box(std::move(row));
        return true;
    }) && !rows.empty()) profile[L"Items"] = Box(std::move(rows));
    return profile;
}

struct Envelope {
    std::wstring revision;
    Map profile;
};

inline std::wstring RevisionToken(std::wstring_view revision, std::string_view bytes) {
    std::uint64_t fingerprint = 14695981039346656037ULL;
    for (const auto byte : bytes)
        fingerprint = (fingerprint ^ static_cast<unsigned char>(byte)) * 1099511628211ULL;
    return std::wstring(revision) + L"-" + folder::Hex(&fingerprint, sizeof(fingerprint));
}

inline std::optional<Envelope> Read(HANDLE file) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file, &info) || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow > MaxFileBytes) return {};
    std::string bytes(info.nFileSizeLow, '\0');
    DWORD read = 0;
    if (!ReadFile(file, bytes.data(), info.nFileSizeLow, &read, nullptr) ||
        read != info.nFileSizeLow) return {};
    auto roots = VinaStorage::ParseSnapshot(bytes);
    if (!roots || roots->size() != 2) return {};
    const auto marker = roots->find(EnvelopeRoot);
    const auto settings = roots->find(L"Profile");
    if (marker == roots->end() || settings == roots->end() ||
        Value<std::wstring>(marker->second, L"Format") != L"Pogget.Container.Portable" ||
        Value<int>(marker->second, L"Version") != 1) return {};
    const auto revision = Value<std::wstring>(marker->second, L"Revision");
    if (revision.size() != 16 || revision.find_first_not_of(L"0123456789abcdef") != revision.npos)
        return {};
    return Envelope{RevisionToken(revision, bytes), SafeProfile(settings->second)};
}

inline std::optional<Envelope> Read(const fs::path& path) {
    const folder::Handle file(CreateFileW(folder::hfs::FileSystemAccessPath(path).c_str(),
        GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    return file ? Read(file.get()) : std::nullopt;
}

inline bool IsMetadata(const fs::path& path) noexcept {
    try {
        const auto leaf = path.filename().wstring();
        if (!folder::SameName(leaf, FileName) &&
            !std::wstring_view(leaf).starts_with(L".Pogget-Container-")) return false;
        return Read(path).has_value();
    } catch (...) {
        return false;
    }
}

inline std::wstring NewRevision() {
    const auto random = Vina::Random::NewSeed();
    return folder::Hex(&random, sizeof(random));
}

inline void MarkForDeletion(HANDLE file) noexcept {
    FILE_DISPOSITION_INFO disposition{TRUE};
    SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition));
}

inline void RemoveProfileFromOtherwiseEmptyFolder(const fs::path& directory) {
    const folder::Handle parent(CreateFileW(folder::hfs::FileSystemAccessPath(directory).c_str(),
        FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!parent || !folder::IsLocalDirectory(parent.get())) return;
    std::error_code error;
    fs::directory_iterator item(directory, error), end;
    if (error || item == end || !folder::SameName(item->path().filename().wstring(), FileName)) return;
    const auto path = folder::hfs::FileSystemAccessPath(item->path());
    item.increment(error);
    if (error || item != end) return;
    const folder::Handle profile(CreateFileW(path.c_str(), GENERIC_READ | DELETE, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (profile && Read(profile.get())) MarkForDeletion(profile.get());
}

// The handle reserves the original object. Both renames refuse replacement,
// including when another process creates a same-named file during publication.
inline std::wstring Publish(const fs::path& directory, std::wstring_view expected, const Map& profile) {
    const folder::Handle parent(CreateFileW(folder::hfs::FileSystemAccessPath(directory).c_str(),
        FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!parent || !folder::IsLocalDirectory(parent.get())) return {};
    const auto path = directory / FileName;
    const folder::Handle previous(CreateFileW(folder::hfs::FileSystemAccessPath(path).c_str(),
        GENERIC_READ | DELETE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (previous) {
        const auto current = Read(previous.get());
        if (!current) return {};
        if (Equal(current->profile, profile)) return current->revision;
        if (current->revision != expected) return {};
    } else if (!folder::IsMissing(GetLastError())) {
        return {};
    }

    const auto revision = NewRevision();
    VinaStorageRootMap roots;
    roots[EnvelopeRoot][L"Format"] = std::wstring(L"Pogget.Container.Portable");
    roots[EnvelopeRoot][L"Version"] = 1;
    roots[EnvelopeRoot][L"Revision"] = revision;
    roots[L"Profile"] = profile;
    const auto bytes = VinaStorage::EncodeSnapshot(roots);
    if (bytes.empty() || bytes.size() > MaxFileBytes) return {};

    const auto temp = directory / (L".Pogget-Container-" + revision + L".new");
    const auto old = directory / (L".Pogget-Container-" + revision + L".previous");
    const folder::Handle staged(CreateFileW(folder::hfs::FileSystemAccessPath(temp).c_str(),
        GENERIC_WRITE | DELETE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_HIDDEN, nullptr));
    if (!staged) return {};
    DWORD written = 0;
    if (!WriteFile(staged.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) ||
        written != bytes.size() || !FlushFileBuffers(staged.get()) ||
        (previous && !folder::Rename(previous.get(), old))) {
        MarkForDeletion(staged.get());
        return {};
    }
    if (!folder::Rename(staged.get(), path)) {
        if (previous) folder::Rename(previous.get(), path);
        MarkForDeletion(staged.get());
        return {};
    }
    if (previous) MarkForDeletion(previous.get());
    return RevisionToken(revision, bytes);
}

inline void Import(Map& component, const fs::path& directory, const Map& profile) {
    for (const auto& [key, value] : Style(profile)) component[key] = value;
    Map icons;
    std::vector<std::wstring> names;
    ForEachRow(Nested(profile, L"Items"), [&](const Map& row, int) {
        Map icon;
        if (Value<bool>(row, L"Blank")) {
            icon[L"path"] = std::wstring(L"vui!BLANK");
            icon[L"alias"] = std::wstring(L"vui!BLANK");
        } else {
            const auto name = Value<std::wstring>(row, L"Name");
            if (!IsLeaf(name)) return false;
            const auto path = directory / name;
            const auto attributes = folder::Attributes(path);
            if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                IsMetadata(path) ||
                std::any_of(names.begin(), names.end(), [&](const auto& item) {
                    return folder::SameName(item, name);
                })) return true;
            names.push_back(name);
            icon[L"path"] = path.wstring();
            icon[L"alias"] = Value<std::wstring>(row, L"Alias", L"vui!NULL");
        }
        icons[L"iconID_" + std::to_wstring(icons.size())] = Box(std::move(icon));
        return true;
    });
    if (!icons.empty()) component[L"Icons"] = Box(std::move(icons));
}

inline Map& Root(VinaStorage& storage, const wchar_t* root) {
    return *const_cast<Map*>(storage[root].GetMapPtr());
}

inline const Map& Settings(const VinaStorage& storage, const wchar_t* root) {
    return storage.GetRootObjectMap(root);
}

inline bool PreserveLegacyConfiguration(const VinaStorage& storage, const fs::path& source) noexcept {
    try {
        if (!storage.IsLoaded() || storage.GetRoots().count(LocalProfiles)) return true;
        const auto& components = Settings(storage, L"Components");
        if (std::none_of(components.begin(), components.end(), [](const auto& entry) {
            const auto* value = std::get_if<Object>(&entry.second);
            return value && *value && IsComponent((*value)->data);
        })) return true;

        const auto contents = VinaStorage::EncodeSnapshot(storage.GetRoots());
        const auto backupDirectory = source.parent_path() / L"Backups" / L"FolderProfileMigration";
        std::error_code error;
        fs::create_directories(backupDirectory, error);
        if (error) return false;
        const auto backup = backupDirectory /
            (L"DesktopContainer" + RevisionToken(L"", contents) + L".vina");
        if (fs::is_regular_file(backup, error) && !error) return true;
        const auto staging = backupDirectory / (L".Migration-" + NewRevision() + L".tmp");
        const auto sourceAccess = folder::hfs::FileSystemAccessPath(source);
        const auto stagingAccess = folder::hfs::FileSystemAccessPath(staging);
        const auto backupAccess = folder::hfs::FileSystemAccessPath(backup);
        if (!CopyFileW(sourceAccess.c_str(), stagingAccess.c_str(), TRUE)) return false;
        bool flushed = false;
        {
            const folder::Handle file(CreateFileW(stagingAccess.c_str(), GENERIC_WRITE,
                FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, nullptr));
            flushed = file && FlushFileBuffers(file.get());
        }
        if (flushed && MoveFileExW(stagingAccess.c_str(), backupAccess.c_str(), MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileW(stagingAccess.c_str());
        return false;
    } catch (...) {
        return false;
    }
}

inline Map LocalView(const Map& component) {
    Map view;
    for (const auto* key : Fields) {
        if (const auto item = component.find(key); item != component.end()) view[key] = item->second;
    }
    if (const auto icons = component.find(L"Icons"); icons != component.end())
        view[L"Icons"] = icons->second;
    return view;
}

inline void RestoreViews(VinaStorage& storage) {
    const auto& views = Settings(storage, LocalViews);
    if (!views.empty()) {
        for (auto& [key, value] : Root(storage, L"Components")) {
            auto* component = std::get_if<Object>(&value);
            if (!component || !*component || !IsComponent((*component)->data)) continue;
            for (const auto& [name, field] : Nested(views, key)) (*component)->data[name] = field;
        }
    }
    storage.RemoveRootObject(LocalViews);
}

inline void PrimeProfiles(VinaStorage& storage, bool perResolution = false) {
    const auto& components = Settings(storage, L"Components");
    auto& profiles = Root(storage, LocalProfiles);
    for (const auto& [key, entry] : components) {
        const auto* component = std::get_if<Object>(&entry);
        if (!component || !*component || !IsComponent((*component)->data) || profiles.count(key)) continue;
        Map state;
        auto portable = Capture((*component)->data);
        if (perResolution) {
            for (const auto* name : ResolutionScopedFields) portable.erase(name);
            portable.erase(L"FreeGridPreviousIconSpacingMode");
        }
        state[L"Portable"] = Box(std::move(portable));
        state[L"ProfileDirectory"] = Value<std::wstring>((*component)->data, L"TargetFolder");
        profiles[key] = Box(std::move(state));
    }
}

inline VinaStorageRootMap Project(VinaStorage& storage) {
    auto snapshot = storage.GetRoots();
    auto components = snapshot.find(L"Components");
    if (components == snapshot.end()) return snapshot;
    Map views;
    for (auto item = components.value().begin(); item != components.value().end(); ++item) {
        const auto* component = std::get_if<Object>(&item->second);
        if (!component || !*component || !IsComponent((*component)->data)) continue;
        auto view = LocalView((*component)->data);
        auto index = (*component)->data;
        for (const auto& [name, setting] : view) index.erase(name);
        item.value() = Box(std::move(index));
        views[item->first] = Box(std::move(view));
    }
    if (!views.empty()) snapshot[LocalViews] = std::move(views);
    return snapshot;
}

class Store {
    struct Job {
        std::wstring key;
        fs::path directory;
        std::wstring expected;
        Map profile;
        std::wstring published;
    };
    struct Publication {
        std::mutex mutex;
        bool running = false;
        bool cancelled = false;
        std::vector<Job> finished;
    };

    std::map<std::wstring, Map> loadedViews_;
    std::map<std::wstring, ULONGLONG> nextRetry_;
    std::shared_ptr<Publication> publication_;

    static void RunJobs(const std::shared_ptr<Publication>& state, std::vector<Job> jobs) {
        for (auto& job : jobs) {
            {
                std::lock_guard lock(state->mutex);
                if (state->cancelled) break;
            }
            try { job.published = Publish(job.directory, job.expected, job.profile); }
            catch (...) {}
        }
        std::lock_guard lock(state->mutex);
        state->finished = std::move(jobs);
        state->running = false;
    }

    void CancelJobs() {
        if (!publication_) return;
        {
            std::lock_guard lock(publication_->mutex);
            publication_->cancelled = true;
        }
        publication_.reset();
    }

public:
    ~Store() { CancelJobs(); }

    void Initialize(VinaStorage& storage, bool perResolution = false) {
        CancelJobs();
        RestoreViews(storage);
        PrimeProfiles(storage, perResolution);
        loadedViews_.clear();
        nextRetry_.clear();
        for (const auto& [key, value] : Settings(storage, L"Components")) {
            const auto* component = std::get_if<Object>(&value);
            if (component && *component && IsComponent((*component)->data))
                loadedViews_[key] = Capture((*component)->data);
        }
    }

    void Save(VinaStorage& storage, bool publish = true, bool background = false,
        bool perResolution = false) {
        if (!storage.IsWritable()) throw std::runtime_error("Desktop container storage is read-only.");
        PrimeProfiles(storage, perResolution);
        const auto& components = Settings(storage, L"Components");
        auto& localProfiles = Root(storage, LocalProfiles);
        auto profiles = localProfiles;
        std::map<std::wstring, Map> views;
        for (const auto& [key, value] : components) {
            const auto* component = std::get_if<Object>(&value);
            if (!component || !*component || !IsComponent((*component)->data)) continue;
            const auto& data = (*component)->data;
            auto current = Capture(data);
            const auto directory = Value<std::wstring>(data, L"TargetFolder");
            auto state = Nested(profiles, key);
            const bool rebound = !folder::SameName(directory, Value<std::wstring>(state, L"ProfileDirectory"));
            if (rebound) {
                state[L"ProfileDirectory"] = directory;
                state.erase(L"Revision");
                state.erase(L"Published");
                nextRetry_.erase(key);
            }
            const auto previous = loadedViews_.find(key);
            if (previous != loadedViews_.end() && !Equal(previous->second, current)) {
                const auto& savedProfile = Nested(state, L"Portable");
                auto portable = savedProfile;
                for (const auto& [name, old] : previous->second) {
                    if (perResolution && IsLocalResolutionField(name)) continue;
                    if (!current.count(name)) portable.erase(name);
                }
                for (const auto& [name, setting] : current) {
                    if (perResolution && IsLocalResolutionField(name)) continue;
                    const auto old = previous->second.find(name);
                    if (old == previous->second.end() ||
                        !Equal(Map{{name, setting}}, Map{{name, old->second}})) portable[name] = setting;
                }
                if (!Equal(savedProfile, portable)) {
                    state[L"Portable"] = Box(std::move(portable));
                    state.erase(L"Published");
                    nextRetry_.erase(key);
                }
            }
            profiles[key] = Box(std::move(state));
            views.emplace(key, std::move(current));
        }
        std::vector<std::wstring> obsolete;
        for (const auto& [key, state] : profiles) {
            const auto path = Value<std::wstring>(Nested(components, key), L"TargetFolder");
            if (!views.count(key) && !folder::IsUnavailablePath(path)) obsolete.push_back(key);
        }
        for (const auto& key : obsolete) { profiles.erase(key); nextRetry_.erase(key); }

        // Commit the complete local recovery state before attempting any write
        // to user-owned, offline, or independently synchronized directories.
        auto snapshot = Project(storage);
        snapshot[LocalProfiles] = profiles;
        storage.SaveSnapshot(snapshot);
        localProfiles = std::move(profiles);
        loadedViews_ = std::move(views);
        // The local commit already succeeded. A directory write can be
        // retried without rolling back the user's settings.
        if (publish) Retry(storage, background);
    }

    void Retry(VinaStorage& storage, bool background) noexcept {
        try {
            if (!storage.IsWritable()) return;
            if (!publication_) publication_ = std::make_shared<Publication>();
            auto& profiles = Root(storage, LocalProfiles);
            const auto consume = [&] {
                std::vector<Job> finished;
                {
                    std::lock_guard lock(publication_->mutex);
                    if (publication_->running) return false;
                    finished.swap(publication_->finished);
                }
                auto updated = profiles;
                bool changed = false;
                for (const auto& job : finished) {
                    if (job.published.empty() || !updated.count(job.key)) continue;
                    auto state = Nested(updated, job.key);
                    if (!folder::SameName(job.directory.wstring(),
                            Value<std::wstring>(state, L"ProfileDirectory")) ||
                        job.expected != Value<std::wstring>(state, L"Revision")) continue;
                    state[L"Revision"] = job.published;
                    state[L"Published"] = Equal(Nested(state, L"Portable"), job.profile);
                    updated[job.key] = Box(std::move(state));
                    changed = true;
                }
                if (changed && !background) {
                    auto snapshot = Project(storage);
                    snapshot[LocalProfiles] = updated;
                    try {
                        storage.SaveSnapshot(snapshot);
                        profiles = std::move(updated);
                    } catch (...) {
                        std::lock_guard lock(publication_->mutex);
                        publication_->finished = std::move(finished);
                        return false;
                    }
                } else if (changed) profiles = std::move(updated);
                return true;
            };
            if (!consume()) return;
            const auto now = GetTickCount64();
            std::vector<Job> jobs;
            const auto& components = Settings(storage, L"Components");
            for (const auto& [key, state] : profiles) {
                const auto& value = Nested(profiles, key);
                if (!IsComponent(Nested(components, key)) || Value<bool>(value, L"Published")) continue;
                const auto directory = Value<std::wstring>(value, L"ProfileDirectory");
                if (directory.empty() || !folder::SameName(directory,
                    Value<std::wstring>(Nested(components, key), L"TargetFolder"))) continue;
                const auto retry = nextRetry_.find(key);
                if (retry != nextRetry_.end() && now < retry->second) continue;
                nextRetry_[key] = now + 30000;
                if (std::count_if(profiles.begin(), profiles.end(), [&](const auto& other) {
                    return folder::SameName(directory,
                        Value<std::wstring>(Nested(profiles, other.first), L"ProfileDirectory"));
                }) != 1) continue;
                jobs.push_back({key, directory, Value<std::wstring>(value, L"Revision"),
                    Nested(value, L"Portable"), {}});
            }
            if (jobs.empty()) return;
            {
                std::lock_guard lock(publication_->mutex);
                publication_->running = true;
            }
            if (background) {
                try { std::thread(RunJobs, publication_, std::move(jobs)).detach(); }
                catch (...) {
                    std::lock_guard lock(publication_->mutex);
                    publication_->running = false;
                }
            } else {
                RunJobs(publication_, std::move(jobs));
                consume();
            }
        } catch (...) {}
    }
};
} // namespace PoggetCore::ContainerFolderProfiles
