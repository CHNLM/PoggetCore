#pragma once
#include "PresetComposition.hpp"
#include "PresetText.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace PoggetCore::Personalization {
struct Preset {
    std::wstring name, displayName, source;
    std::shared_ptr<const Document> document;
    std::uint64_t revision = 0;
    // A live instance uses this immutable stamp for cheap external-edit
    // detection.  It is intentionally metadata only; the source remains the
    // authoritative last-good snapshot until a replacement compiles.
    std::uintmax_t fileSize = 0;
    std::filesystem::file_time_type modified{};
    bool hasFileStamp = false;
    std::shared_ptr<const Preset> dependency;
    std::wstring resolvedSource;
    bool disableParentPreset = false;
    PathMap<bool> childControls, parentValueFields, localImageSources;
    std::filesystem::path resourceDirectory;
    std::shared_ptr<const Document> syntax;
    std::vector<std::shared_ptr<const Preset>> layers; // Highest priority first; empty for a disk preset.
    PathMap<std::wstring> valueOwners;
    bool ShowsControl(std::wstring_view path) const {
        return !disableParentPreset || childControls.contains(path);
    }
    bool HasParentValue(std::wstring_view path) const { return parentValueFields.contains(path); }
    const std::wstring& ValueOwner(std::wstring_view path) const {
        const auto found = valueOwners.find(path); return found == valueOwners.end() ? name : found->second;
    }
    std::wstring ResolveImagePath(std::wstring_view property, std::wstring_view imageSource) const {
        if (imageSource.empty()) return {};
        for (const auto& layer : layers)
            if (layer->localImageSources.contains(property)) return layer->ResolveImagePath(property, imageSource);
        if (dependency && !localImageSources.contains(property)) return dependency->ResolveImagePath(property, imageSource);
        const std::filesystem::path path(imageSource);
        if (imageSource.find(L'\0') != std::wstring_view::npos || path.has_root_name() != path.has_root_directory()) return {};
        return (path.is_absolute() ? path : resourceDirectory / path).lexically_normal().wstring();
    }
    const std::wstring& EffectiveSource() const noexcept {
        return dependency ? (resolvedSource.empty() ? dependency->source : resolvedSource) : source;
    }
};
struct PresetMenuEntry {
    std::wstring name, displayName, dependency, error;
};
class PresetRepository {
    std::filesystem::path directory_;
    std::wstring standard_;
    std::mutex mutex_;
    std::unordered_map<std::wstring, std::weak_ptr<const Preset>> cache_;
    std::unordered_map<std::wstring, std::weak_ptr<const Preset>> combinations_;
    struct Declaration {
        PresetMenuEntry entry;
        std::uintmax_t size = 0;
        std::filesystem::file_time_type modified{};
    };
    std::unordered_map<std::wstring, Declaration> declarations_;
    std::uint64_t revision_ = 0;
    inline static std::atomic<std::uint64_t> serial_{0};
    static std::wstring Key(std::wstring name) {
        std::replace(name.begin(), name.end(), L'\\', L'/');
#ifdef _WIN32
        if (!name.empty()) {
            std::wstring normalized(name.size(), L'\0');
            if (!LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, name.data(), static_cast<int>(name.size()),
                normalized.data(), static_cast<int>(normalized.size()), nullptr, nullptr, 0))
                throw std::runtime_error("cannot normalize preset name");
            return normalized;
        }
#else
        for (auto& c : name) c = static_cast<wchar_t>(towlower(c));
#endif
        return name;
    }
    void Prune() {
        for (auto it = cache_.begin(); it != cache_.end();)
            if (it->second.expired()) it = cache_.erase(it); else ++it;
        for (auto it = combinations_.begin(); it != combinations_.end();)
            if (it->second.expired()) it = combinations_.erase(it); else ++it;
    }
    void Publish(const std::shared_ptr<const Preset>& preset) {
        Prune();
        // The selected preset keeps its base alive; other variants can reuse
        // that same compiled base even when no container selects it directly.
        if (preset->dependency) cache_[Key(preset->dependency->name)] = preset->dependency;
        cache_[Key(preset->name)] = preset;
    }
    static void RejectLink(const std::filesystem::path& path) {
        std::error_code error;
        const auto status = std::filesystem::symlink_status(path, error);
        if (error == std::errc::no_such_file_or_directory) return;
        if (error) throw std::filesystem::filesystem_error("inspect preset", path, error);
        if (!std::filesystem::exists(status)) return;
        if (!std::filesystem::is_regular_file(status)) throw std::runtime_error("preset must be a regular file");
#ifdef _WIN32
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("preset cannot be a reparse point");
#endif
    }
    std::shared_ptr<const Preset> Cached(const std::wstring& name) const {
        const auto it = cache_.find(Key(name));
        return it == cache_.end() ? nullptr : it->second.lock();
    }
    std::shared_ptr<Preset> Build(const std::wstring& name, std::wstring source,
        const std::shared_ptr<const Preset>& previous = {}, bool allowDependency = true,
        const std::shared_ptr<const Preset>& fixedBase = {}) {
        if (source.find(L'\0') != std::wstring::npos) throw std::runtime_error("preset cannot contain NUL characters");
        if (previous && source == previous->source && !previous->dependency)
            return std::make_shared<Preset>(*previous);
        Compiler parser(source);
        auto parsed = previous && previous->source == source && previous->syntax ? nullptr : parser.Parse();
        std::shared_ptr<const Document> syntax = parsed ? parsed : previous->syntax;
        const auto dependencyName = PresetComposition::Dependency(*syntax);
        const auto settings = PresetComposition::Options(*syntax);
        std::shared_ptr<const Preset> dependency;
        std::wstring resolved;
        std::shared_ptr<const Document> document;
        if (!dependencyName.empty()) {
            if (!allowDependency) throw std::runtime_error("only one dependency layer is supported");
            Path(dependencyName);
            if (Key(dependencyName) == Key(name)) throw std::runtime_error("preset cannot depend on itself");
            if (Key(dependencyName) == L"pogget_std") EnsureStandard(dependencyName);
            auto oldBase = Cached(dependencyName);
            if (!oldBase && previous && previous->dependency && Key(previous->dependency->name) == Key(dependencyName)) oldBase = previous->dependency;
            // Read the actual base file. A stale cache must never validate a save.
            dependency = fixedBase && Key(fixedBase->name) == Key(dependencyName)
                ? fixedBase : Read(dependencyName, oldBase, false);
            if (dependency->dependency) throw std::runtime_error("only one dependency layer is supported");
            PresetComposition::ValidateParentValues(*dependency->document, settings);
            if (previous && source == previous->source && previous->dependency &&
                previous->dependency->document == dependency->document) {
                auto refreshed = std::make_shared<Preset>(*previous);
                refreshed->dependency = std::move(dependency); return refreshed;
            }
            if (syntax->components.size() == 1 && settings.parentValues.empty()) document = dependency->document;
            else {
                resolved = PresetComposition::Compose(dependency->source, *dependency->document, source, *syntax);
                try { document = Compiler(resolved).Compile(); }
                catch (const Error& error) { throw std::runtime_error(std::string("composed preset: ") + error.what()); }
            }
        } else document = parser.Compile(std::move(parsed));
        auto result = std::make_shared<Preset>();
        result->name = name; result->displayName = settings.displayName.empty() ? name : settings.displayName;
        result->source = std::move(source); result->document = std::move(document);
        std::replace(result->name.begin(), result->name.end(), L'\\', L'/');
        result->revision = ++revision_; result->dependency = std::move(dependency); result->resolvedSource = std::move(resolved);
        result->disableParentPreset = settings.disableParentPreset;
        result->resourceDirectory = name.empty() ? directory_ : Path(name).parent_path();
        result->syntax = std::move(syntax);
        for (const auto& [path, value] : settings.parentValues) { (void)value; result->parentValueFields.emplace(path, true); }
        if (result->disableParentPreset) for (const auto& component : result->syntax->components) if (const auto ui = component.Find(L"ui"))
            for (const auto& field : ui->children) result->childControls.emplace(field.path, true);
        if (result->dependency) for (const auto& property : result->syntax->properties)
            if (property.path.ends_with(L".source") || property.path.ends_with(L".src")) result->localImageSources.emplace(property.path, true);
        return result;
    }
    std::shared_ptr<const Preset> Read(const std::wstring& name,
        const std::shared_ptr<const Preset>& previous = {}, bool allowDependency = true,
        const std::shared_ptr<const Preset>& fixedBase = {}) {
        const auto path = Path(name);
        std::error_code error;
        const auto expectedSize = std::filesystem::file_size(path, error);
        const auto expectedModified = std::filesystem::last_write_time(path, error);
        if (error) throw std::filesystem::filesystem_error("inspect preset", path, error);
        auto source = ReadSource(path);
        if (std::filesystem::file_size(path, error) != expectedSize ||
            std::filesystem::last_write_time(path, error) != expectedModified || error)
            throw std::runtime_error("preset changed while reading; retry");
        auto preset = Build(name, std::move(source), previous, allowDependency, fixedBase);
        if (previous && previous->document == preset->document && previous->source == preset->source &&
            previous->dependency == preset->dependency && previous->hasFileStamp &&
            previous->fileSize == expectedSize && previous->modified == expectedModified) return previous;
        preset->fileSize = expectedSize; preset->modified = expectedModified; preset->hasFileStamp = true;
        return preset;
    }
    void VerifySnapshot(const std::shared_ptr<const Preset>& expected) const {
        if (!expected || ReadSource(Path(expected->name)) != expected->source ||
            (expected->dependency && ReadSource(Path(expected->dependency->name)) != expected->dependency->source))
            throw std::runtime_error("preset or dependency changed externally; reload before saving");
    }
    void Stamp(Preset& preset) const {
        const auto path = Path(preset.name);
        preset.fileSize = std::filesystem::file_size(path);
        preset.modified = std::filesystem::last_write_time(path); preset.hasFileStamp = true;
    }
    void AtomicWritePath(const std::filesystem::path& path, std::wstring_view source, bool replace) {
        std::filesystem::create_directories(path.parent_path());
        RejectLink(path);
        auto temporary = path;
#ifdef _WIN32
        temporary += L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(++serial_);
#else
        temporary += L".tmp." + std::to_wstring(++serial_);
#endif
        bool ownsTemporary = false;
        struct Cleanup {
            std::filesystem::path path; bool& owned;
            ~Cleanup() { if (owned) { std::error_code ec; std::filesystem::remove(path, ec); } }
        } cleanup{temporary, ownsTemporary};
        const auto bytes = Encode(source);
#ifdef _WIN32
        HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot create preset temporary file");
        ownsTemporary = true;
        DWORD written = 0;
        const bool saved = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
            written == bytes.size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (!saved) throw std::runtime_error("cannot flush preset file");
        const bool exists = std::filesystem::exists(path);
        const auto backup = std::filesystem::path(path.wstring() + L".bak");
        const bool replaced = replace && exists;
        if (!(replaced ? ReplaceFileW(path.c_str(), temporary.c_str(), backup.c_str(), 0, nullptr, nullptr)
            : MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)))
            throw std::runtime_error("cannot commit preset (file may already exist)");
        if (replaced) DeleteFileW(backup.c_str());
#else
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        ownsTemporary = static_cast<bool>(file);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())); file.flush();
        if (!file) throw std::runtime_error("cannot write preset");
        file.close();
        if (!replace && std::filesystem::exists(path)) throw std::runtime_error("preset already exists");
        std::filesystem::rename(temporary, path);
#endif
    }
    void AtomicWrite(const std::wstring& name, std::wstring_view source, bool replace) {
        AtomicWritePath(Path(name), source, replace);
    }
#ifdef _WIN32
    static bool RenameLockedFile(HANDLE file, const std::filesystem::path& destination) {
        const auto name = std::filesystem::absolute(destination).wstring();
        const auto bytes = name.size() * sizeof(wchar_t);
        std::vector<unsigned char> storage(sizeof(FILE_RENAME_INFO) + bytes);
        auto* info = reinterpret_cast<FILE_RENAME_INFO*>(storage.data());
        info->ReplaceIfExists = FALSE; info->RootDirectory = nullptr; info->FileNameLength = static_cast<DWORD>(bytes);
        std::copy(name.begin(), name.end(), info->FileName);
        return SetFileInformationByHandle(file, FileRenameInfo, info, static_cast<DWORD>(storage.size())) != FALSE;
    }
#endif
    bool UpgradeStandard(const std::filesystem::path& path, const std::filesystem::path& baseline, std::wstring_view expected) {
#ifdef _WIN32
        // Deny writes and replacement while comparing the actual bytes. Rename
        // this same open file to a permanent backup, then install with NO replace.
        // An external save that creates the old name in between wins safely.
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | DELETE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        struct Close { HANDLE file; ~Close() { CloseHandle(file); } } close{file};
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 4 * 1024 * 1024) return false;
        std::string bytes(static_cast<std::size_t>(size.QuadPart), '\0'); DWORD count = 0;
        if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr) || count != bytes.size() || bytes != Encode(expected)) return false;
        Compiler(standard_).Compile(); // Do not move a working source for a bad candidate.
        const auto suffix = std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(++serial_);
        const auto staged = std::filesystem::path(path.wstring() + L".upgrade." + suffix);
        const auto backup = std::filesystem::path(path.wstring() + L".previous." + suffix);
        struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code error; std::filesystem::remove(path, error); } } cleanup{staged};
        AtomicWritePath(staged, standard_, false);
        if (!RenameLockedFile(file, backup)) return false;
        if (!MoveFileExW(staged.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) {
            RenameLockedFile(file, path); // Never replaces an external editor's new file.
            return false;
        }
        try { AtomicWritePath(baseline, standard_, true); } catch (...) { /* A stale marker only prevents a later upgrade. */ }
        return true;
#else
        (void)path; (void)baseline; (void)expected;
        return false; // Unrecognized platforms keep the existing source untouched.
#endif
    }
    void EnsureStandard(const std::wstring& name) {
        const auto path = Path(name), baseline = std::filesystem::path(path.wstring() + L".shipped");
        if (!std::filesystem::exists(path)) {
            AtomicWrite(name, standard_, false);
            try { AtomicWritePath(baseline, standard_, true); } catch (...) {}
            return;
        }
        const auto source = ReadSource(path);
        if (source == standard_) {
            // Only record a baseline when this is the known current source.
            // Existing custom/unknown files never become an upgrade baseline.
            if (!std::filesystem::exists(baseline)) try { AtomicWritePath(baseline, standard_, false); } catch (...) {}
        } else if (std::filesystem::exists(baseline)) {
            try { if (ReadSource(baseline) == source) UpgradeStandard(path, baseline, source); } catch (...) {}
        }
    }
public:
    static std::wstring StandaloneSource(const Preset& original) {
        auto source = original.EffectiveSource();
        const auto syntax = Compiler(source).Parse();
        // Rebase only WIC file literals. Shell identifiers and named host
        // resources must survive a standalone copy unchanged.
        std::vector<std::pair<std::size_t, std::pair<std::size_t, std::wstring>>> edits;
        Instance values(original.document);
        for (const auto& property : syntax->properties) {
            if (!property.path.ends_with(L".source") && !property.path.ends_with(L".src")) continue;
            const auto owner = property.path.substr(0, property.path.rfind(L'.'));
            if (values.GetText(owner + L".type") != L"image" || values.GetText(owner + L".imageRenderer", L"wic") != L"wic") continue;
            if (property.code.size() != 1 || property.code.front().op != Op::constant || property.constants.size() != 1) continue;
            const auto text = std::get_if<std::wstring>(&property.constants.front());
            if (!text || text->empty() || std::filesystem::path(*text).is_absolute()) continue;
            edits.push_back({property.sourceBegin, {property.sourceEnd, PresetComposition::Quote(original.ResolveImagePath(property.path, *text))}});
        }
        for (auto it = edits.rbegin(); it != edits.rend(); ++it) source.replace(it->first, it->second.first - it->first, it->second.second);
        return source;
    }
    PresetRepository(std::filesystem::path userData, std::wstring standard)
        : directory_(std::filesystem::absolute(std::move(userData) / L"Presets" / L"Personalization").lexically_normal()), standard_(std::move(standard)) {}
    const std::filesystem::path& Directory() const noexcept { return directory_; }
    static std::wstring NameKey(const std::wstring& name) { return Key(name); }
    static bool SameName(const std::wstring& left, const std::wstring& right) { return Key(left) == Key(right); }
    static constexpr std::size_t MaximumSelection = 64;
    static std::vector<std::wstring> SelectionNames(const Preset& preset) {
        if (preset.layers.empty()) return {preset.name};
        std::vector<std::wstring> names; names.reserve(preset.layers.size());
        for (const auto& layer : preset.layers) names.push_back(layer->name);
        return names;
    }
    static std::vector<std::wstring> ToggleSelection(const Preset& current, const Preset& chosen) {
        if (!chosen.dependency || !current.dependency || !SameName(chosen.dependency->name, current.dependency->name))
            return {chosen.name};
        auto names = SelectionNames(current);
        const auto found = std::find_if(names.begin(), names.end(), [&](const auto& name) { return SameName(name, chosen.name); });
        if (found != names.end()) names.erase(found);
        else {
            if (names.size() >= MaximumSelection) throw std::runtime_error("too many selected presets");
            names.push_back(chosen.name);
        }
        return names.empty() ? std::vector<std::wstring>{chosen.dependency->name} : names;
    }
    // Validation/automation uses exactly the same dependency resolution as disk
    // loading, without committing a file or publishing a cache entry.
    std::shared_ptr<const Document> CompileSource(std::wstring source, const std::wstring& name = {}) {
        std::lock_guard lock(mutex_);
        if (!name.empty()) Path(name);
        return Build(name,std::move(source))->document;
    }
    static bool ValidName(std::wstring_view name) {
        if (name.empty() || name.size() > 100 || name.front() == L'.' || name.front() == L' ' || name.back() == L'.' || name.back() == L' ') return false;
        if (name.find_first_of(L"<>:\"/\\|?*\r\n\t") != std::wstring_view::npos) return false;
        for (std::size_t i = 0; i < name.size(); ++i) {
            const auto c = name[i];
            if (c < 32 || (c >= 0xDC00 && c <= 0xDFFF)) return false;
            if (c >= 0xD800 && c <= 0xDBFF && (++i == name.size() || name[i] < 0xDC00 || name[i] > 0xDFFF)) return false;
        }
        auto stem = Key(std::wstring(name.substr(0, name.find(L'.'))));
        if (stem == L"con" || stem == L"prn" || stem == L"aux" || stem == L"nul" || stem == L"conin$" || stem == L"conout$") return false;
        if (stem.size() == 4 && (stem.starts_with(L"com") || stem.starts_with(L"lpt")) &&
            ((stem[3] >= L'1' && stem[3] <= L'9') || stem[3] == L'¹' || stem[3] == L'²' || stem[3] == L'³')) return false;
        return true;
    }
    std::filesystem::path Path(const std::wstring& name) const {
        const auto split = name.find_first_of(L"/\\");
        if (split == std::wstring::npos) {
            if (!ValidName(name)) throw std::runtime_error("invalid preset name");
            return directory_ / (name + L".vina");
        }
        if (!ValidName(std::wstring_view(name).substr(0, split)) || !ValidName(std::wstring_view(name).substr(split + 1)))
            throw std::runtime_error("preset names allow at most one subdirectory");
        const auto folder = directory_ / name.substr(0, split);
        std::error_code error;
        const auto status = std::filesystem::symlink_status(folder, error);
        if (error && error != std::errc::no_such_file_or_directory) throw std::filesystem::filesystem_error("inspect preset directory", folder, error);
        if (!error && std::filesystem::exists(status)) {
            if (!std::filesystem::is_directory(status)) throw std::runtime_error("preset directory cannot be a link");
#ifdef _WIN32
            const auto attributes = GetFileAttributesW(folder.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
                throw std::runtime_error("preset directory cannot be a reparse point");
#endif
        }
        return folder / (name.substr(split + 1) + L".vina");
    }
    static std::wstring ReadSource(const std::filesystem::path& path) {
        RejectLink(path);
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("cannot open preset");
        const auto length = file.tellg();
        if (length < 0 || length > 4 * 1024 * 1024) throw std::runtime_error("preset exceeds file size limit");
        std::string bytes(static_cast<std::size_t>(length), '\0'); file.seekg(0);
        if (!bytes.empty() && !file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) throw std::runtime_error("cannot read preset");
        if (bytes.find('\0') != std::string::npos) throw std::runtime_error("preset cannot contain NUL characters");
        if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);
        return Decode(bytes);
    }
    // Ordinary cache hits avoid stat(), parsing, and filesystem access. The
    // standard preset is the deliberate exception so a deleted shipped file
    // can be restored from the live immutable source.
    std::shared_ptr<const Preset> Load(const std::wstring& name) {
        std::lock_guard lock(mutex_);
        return LoadLocked(name);
    }
private:
    std::shared_ptr<const Preset> LoadLocked(const std::wstring& name) {
        const auto key = Key(name);
        if (const auto it = cache_.find(key); it != cache_.end()) if (auto preset = it->second.lock()) {
            if (key == L"pogget_std") {
                std::error_code error;
                if (!std::filesystem::exists(Path(name), error) && !error) {
                    try { AtomicWrite(name, preset->source, false); } catch (...) {}
                }
            }
            return preset;
        }
        if (key == L"pogget_std") EnsureStandard(name);
        auto preset = Read(name); Publish(preset); return preset;
    }
public:
    std::shared_ptr<const Preset> LoadSelection(const std::vector<std::wstring>& names, bool reload = false) {
        if (names.empty() || names.size() > MaximumSelection) throw std::runtime_error("invalid preset selection size");
        std::lock_guard lock(mutex_);
        std::wstring key;
        PathMap<bool> seen;
        std::vector<std::shared_ptr<const Preset>> layers; layers.reserve(names.size());
        std::shared_ptr<const Preset> base;
        for (const auto& name : names) {
            const auto normalized = Key(name);
            if (!seen.emplace(normalized, true).second) throw std::runtime_error("duplicate selected preset");
            key += normalized; key += L'\n';
            auto layer = reload ? Read(name, Cached(name), true, base) : LoadLocked(name);
            if (names.size() == 1) { if (reload) Publish(layer); return layer; }
            if (!layer->dependency) throw std::runtime_error("multiple presets must share one independent dependency");
            if (!base) { base = reload ? layer->dependency : Cached(layer->dependency->name); if (!base) base = layer->dependency; }
            else if (!SameName(base->name, layer->dependency->name)) throw std::runtime_error("cannot select presets across dependencies");
            if (base->dependency) throw std::runtime_error("only one dependency layer is supported");
            if (layer->dependency->document != base->document) {
                auto rebased = Build(name, layer->source, layer, true, base);
                rebased->fileSize = layer->fileSize; rebased->modified = layer->modified; rebased->hasFileStamp = layer->hasFileStamp;
                layer = std::move(rebased);
            }
            layers.push_back(std::move(layer));
        }
        std::shared_ptr<const Preset> cached;
        if (const auto found = combinations_.find(key); found != combinations_.end()) cached = found->second.lock();
        if (cached && cached->layers == layers && cached->dependency == base) return cached;
        const bool unchanged = cached && cached->dependency->document == base->document &&
            cached->layers.size() == layers.size() && std::equal(layers.begin(),layers.end(),cached->layers.begin(),
                [](const auto& left, const auto& right) { return left->source == right->source && left->document == right->document; });
        std::vector<PresetComposition::Layer> sources; sources.reserve(layers.size());
        for (const auto& layer : layers) {
            if (!layer->syntax) throw std::runtime_error("selected preset has no syntax snapshot");
            sources.push_back({layer->source, layer->syntax.get()});
        }
        auto combined = std::make_shared<Preset>(unchanged ? *cached : *layers.front());
        if (!unchanged) {
            combined->resolvedSource = PresetComposition::ComposeMany(base->source, *base->document, sources);
            combined->document = Compiler(combined->resolvedSource).Compile();
        }
        combined->revision = ++revision_; combined->dependency = std::move(base); combined->layers = std::move(layers);
        combined->disableParentPreset = false;
        for (const auto& layer : combined->layers) if (layer->syntax->Find(L"Preset.disableParentPreset") != std::wstring::npos) {
            combined->disableParentPreset = layer->disableParentPreset; break;
        }
        combined->childControls.clear(); combined->parentValueFields.clear(); combined->localImageSources.clear(); combined->valueOwners.clear();
        for (const auto& layer : combined->layers) {
            combined->parentValueFields.insert(layer->parentValueFields.begin(), layer->parentValueFields.end());
            for (const auto& [path, unused] : layer->parentValueFields) { (void)unused; combined->valueOwners.emplace(path,layer->name); }
            for (const auto& component : layer->syntax->components) if (const auto ui = component.Find(L"ui")) for (const auto& field : ui->children) {
                if (combined->disableParentPreset) combined->childControls.emplace(field.path, true);
                if (layer->syntax->Find(field.path + L".default") != std::wstring::npos || layer->syntax->Find(field.path + L".value") != std::wstring::npos)
                    combined->valueOwners.emplace(field.path,layer->name);
            }
        }
        // Publish only after the whole selection compiles. Failed combinations
        // leave every live immutable selection and its cache entry intact.
        Prune();
        cache_[Key(combined->dependency->name)] = combined->dependency;
        for (const auto& layer : combined->layers) cache_[Key(layer->name)] = layer;
        combinations_[std::move(key)] = combined;
        return combined;
    }
    std::shared_ptr<const Preset> Reload(const std::wstring& name) {
        std::lock_guard lock(mutex_);
        auto preset = Read(name, Cached(name)); // Failed edits leave the last working object alive.
        Publish(preset); return preset;
    }
    // Cheap polling primitive used by the UI thread.  It performs only a
    // metadata query and never parses source.  A missing file deliberately
    // reports false so an interrupted external save cannot discard a live
    // last-good preset; the next explicit reload can surface the diagnostic.
    bool Changed(const Preset& preset) const {
        try {
            if (preset.dependency && Changed(*preset.dependency)) return true;
            if (!preset.layers.empty()) {
                for (const auto& layer : preset.layers) if (FileChanged(*layer)) return true;
                return false;
            }
            return FileChanged(preset);
        } catch (...) { return false; }
    }
private:
    bool FileChanged(const Preset& preset) const {
        try {
            const auto path = Path(preset.name);
            std::error_code error;
            if (!std::filesystem::exists(path, error) || error) return false;
            const auto size = std::filesystem::file_size(path, error);
            if (error) return false;
            const auto modified = std::filesystem::last_write_time(path, error);
            if (error) return false;
            return !preset.hasFileStamp || size != preset.fileSize || modified != preset.modified;
        } catch (...) { return false; }
    }
public:
    std::shared_ptr<const Preset> Save(const std::wstring& name, std::wstring source, std::shared_ptr<const Preset> expected = {}) {
        std::lock_guard lock(mutex_);
        Path(name);
        if (expected) VerifySnapshot(expected);
        auto preset = Build(name, std::move(source));
        AtomicWrite(name, preset->source, true); Stamp(*preset);
        Publish(preset); return preset;
    }
    // Automation authors a complete validated candidate before committing a new
    // name. Never create an unedited copy and subsequently overwrite it: a
    // failure between those steps would leave a misleading partial artifact.
    std::shared_ptr<const Preset> CreateSource(const std::wstring& name, std::wstring source,
        const std::shared_ptr<const Preset>& original) {
        Path(name);
        std::lock_guard lock(mutex_);
        VerifySnapshot(original);
        auto preset = Build(name, std::move(source));
        if (std::filesystem::exists(Path(name))) throw std::runtime_error("preset already exists");
        AtomicWrite(name, preset->source, false); Stamp(*preset);
        Publish(preset); return preset;
    }
    std::shared_ptr<const Preset> Create(const std::wstring& name, const std::wstring& copy, bool dependent = false) {
        Path(name); // Validate the destination before reading or creating files.
        const auto original = Reload(copy);
        std::lock_guard lock(mutex_);
        VerifySnapshot(original);
        // Windows file names are case insensitive. Check disk as well as cache.
        if (std::filesystem::exists(Path(name))) throw std::runtime_error("preset already exists");
        if (dependent && original->dependency) throw std::runtime_error("only one dependency layer is supported");
        auto preset = std::make_shared<Preset>(); preset->name = name; preset->revision = ++revision_;
        std::replace(preset->name.begin(), preset->name.end(), L'\\', L'/');
        if (dependent) {
            preset->source = L"// Override matching properties and append new blocks below.\nPreset { dependsOn: " +
                PresetComposition::Quote(original->name) + L" }\n";
            preset->dependency = original;
        } else preset->source = StandaloneSource(*original);
        preset->syntax = Compiler(preset->source).Parse();
        preset->document = original->document;
        preset->resourceDirectory = Path(name).parent_path();
        if (!dependent) preset->localImageSources = original->localImageSources;
        if (!dependent && preset->source != original->EffectiveSource()) preset = Build(name, std::move(preset->source));
        AtomicWrite(name, preset->source, false); Stamp(*preset);
        Publish(preset); return preset;
    }
    std::vector<std::wstring> Names() {
        try { Load(L"Pogget_Std"); }
        catch (const std::exception&) {
            // A broken standard source must not hide valid custom presets.
            if (!std::filesystem::is_directory(directory_)) throw;
        }
        std::vector<std::wstring> names; std::error_code ec;
        const auto enumerate = [&](const auto& self, const std::filesystem::path& folder, const std::wstring& prefix) -> void {
        std::error_code scanError;
        for (std::filesystem::directory_iterator it(folder, scanError), end; !scanError && it != end; it.increment(scanError)) {
            std::error_code statusError;
            const auto status = it->symlink_status(statusError);
            if (statusError || std::filesystem::is_symlink(status)) continue;
#ifdef _WIN32
            const auto attributes = GetFileAttributesW(it->path().c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
#endif
            if (prefix.empty() && std::filesystem::is_directory(status)) {
                const auto name = it->path().filename().wstring();
                if (ValidName(name)) self(self, it->path(), name + L"/");
            } else if (std::filesystem::is_regular_file(status) && Key(it->path().extension().wstring()) == L".vina") {
                auto name = it->path().stem().wstring(); if (ValidName(name)) names.push_back(prefix + name);
            }
        }
        if (scanError && prefix.empty()) ec = scanError;
        };
        enumerate(enumerate, directory_, {});
        if (ec) throw std::filesystem::filesystem_error("enumerate presets", directory_, ec);
        std::sort(names.begin(), names.end(), [](const auto& a, const auto& b) {
            if (Key(a) == L"pogget_std") return Key(b) != L"pogget_std";
            if (Key(b) == L"pogget_std") return false;
            return Key(a) < Key(b);
        });
        names.erase(std::unique(names.begin(), names.end(), [](const auto& a, const auto& b) {
            return Key(a) == Key(b);
        }), names.end());
        return names;
    }
    // Read declarations only when opening the menu, never compile every preset.
    // One malformed external file must not hide the remaining menu entries.
    std::vector<PresetMenuEntry> MenuEntries() {
        const auto names = Names();
        std::lock_guard lock(mutex_);
        std::vector<PresetMenuEntry> entries;
        entries.reserve(names.size());
        std::unordered_map<std::wstring, Declaration> next;
        next.reserve(names.size());
        for (const auto& name : names) {
            PresetMenuEntry entry{name, name, {}, {}};
            try {
                const auto path = Path(name);
                const auto key = Key(name);
                const auto size = std::filesystem::file_size(path);
                const auto modified = std::filesystem::last_write_time(path);
                if (const auto it = declarations_.find(key); it != declarations_.end() &&
                    it->second.size == size && it->second.modified == modified) {
                    entry = it->second.entry; entry.name = name;
                    next.emplace(key,it->second); entries.push_back(std::move(entry)); continue;
                }
                const auto source = ReadSource(path);
                const auto syntax = Compiler(source).Parse();
                const auto settings = PresetComposition::Options(*syntax);
                entry.displayName = settings.displayName.empty() ? name : settings.displayName;
                entry.dependency = PresetComposition::Dependency(*syntax);
                if (!entry.dependency.empty()) Path(entry.dependency);
                if (std::filesystem::file_size(path) != size || std::filesystem::last_write_time(path) != modified)
                    throw std::runtime_error("preset changed while reading; reopen the menu");
                next.emplace(key,Declaration{entry,size,modified});
            } catch (const std::exception& error) {
                try { entry.error = Decode(error.what()); } catch (...) { entry.error = L"Cannot inspect preset"; }
            }
            entries.push_back(std::move(entry));
        }
        declarations_.swap(next); // Metadata only; removed presets release their entries.
        return entries;
    }
};
} // namespace PoggetCore::Personalization
