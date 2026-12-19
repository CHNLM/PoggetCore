// Compatibility adapter for the older semantic-descriptor test and extension
// API. Production containers use PresetRepository + VinaStyle directly; this
// header remains source-compatible for clients that consume Preset::Groups()
// and Preset::Views(), while sharing the same on-disk path and safety rules.
#pragma once
#include "PersonalizationPreset.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#ifdef _WIN32
#include <Windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace PoggetCore::Personalization {
struct LoadResult {
    std::shared_ptr<const Preset> preset;
    std::string error;
    bool lastGood = false;
    explicit operator bool() const noexcept { return static_cast<bool>(preset); }
};

// Call on open, selection, save or an external-file notification, never from a
// paint callback. Cache entries are weak, so unused presets release all bytecode.
class PresetStore final {
public:
    explicit PresetStore(std::filesystem::path userData)
        : directory_(std::move(userData) / L"Presets" / L"Personalization") {}
    const std::filesystem::path& Directory() const noexcept { return directory_; }
    static bool ValidName(std::wstring_view name) {
        if (name.empty() || name.size() > 100 || name.back() == L'.' || name.back() == L' ' || name.front() == L' ') return false;
        for (const auto c : name) if (c < 32 || std::wstring_view(L"<>:\"/\\|?*").find(c) != std::wstring_view::npos) return false;
        std::wstring stem(name.substr(0, name.find(L'.')));
        for (auto& c : stem) if (c >= L'a' && c <= L'z') c -= L'a' - L'A';
        if (stem == L"CON" || stem == L"PRN" || stem == L"AUX" || stem == L"NUL" || stem == L"CONIN$" || stem == L"CONOUT$") return false;
        if (stem.size() == 4 && (stem.starts_with(L"COM") || stem.starts_with(L"LPT")) &&
            ((stem[3] >= L'1' && stem[3] <= L'9') || stem[3] == L'¹' || stem[3] == L'²' || stem[3] == L'³')) return false;
        return name != L"." && name != L"..";
    }
    std::filesystem::path Path(std::wstring_view name) const {
        if (!ValidName(name)) throw std::invalid_argument("invalid personalization preset name");
        return directory_ / (std::wstring(name) + L".vina");
    }
    std::vector<std::wstring> Names() const {
        std::vector<std::wstring> names;
        std::error_code error;
        if (!std::filesystem::exists(directory_, error)) {
            if (error) throw std::filesystem::filesystem_error("inspect preset directory", directory_, error);
            return names;
        }
        for (const auto& entry : std::filesystem::directory_iterator(directory_)) {
            const auto extension = entry.path().extension().wstring();
            if (entry.is_regular_file() && !entry.is_symlink() && Same(extension, L".vina")) {
                auto name = entry.path().stem().wstring();
                if (ValidName(name)) names.push_back(std::move(name));
            }
        }
        std::sort(names.begin(), names.end(), Less{});
        names.erase(std::unique(names.begin(), names.end(), Same), names.end());
        // The standard preset is always the first menu entry.
        const auto standard = std::find_if(names.begin(), names.end(), [](const auto& name) { return Same(name, L"Pogget_Std"); });
        if (standard != names.end()) std::rotate(names.begin(), standard, standard + 1);
        return names;
    }
    bool EnsureStandard(std::string source, std::string* error = nullptr) {
        if (error) error->clear();
        try {
            const auto path = Path(L"Pogget_Std");
            if (std::filesystem::exists(path)) return true;
            return Save(L"Pogget_Std", std::move(source), true, error);
        } catch (const std::exception& failure) { if (error) *error = failure.what(); return false; }
    }
    LoadResult Load(std::wstring_view name, bool forceRead = false) {
        std::scoped_lock lock(mutex_);
        LoadResult result;
        std::wstring key(name);
        try {
            const auto path = Path(name);
            auto& entry = cache_[key]; result.preset = entry.preset.lock();
            RejectLink(path);
            const auto size = std::filesystem::file_size(path);
            const auto modified = std::filesystem::last_write_time(path);
            if (!forceRead && result.preset && entry.size == size && entry.modified == modified) return result;
            auto source = Read(path, size);
            if (std::filesystem::file_size(path) != size || std::filesystem::last_write_time(path) != modified)
                throw std::runtime_error("preset changed while reading; retry");
            if (result.preset && source == result.preset->SharedProgram()->Source()) {
                entry.size = size; entry.modified = modified; return result;
            }
            auto compiled = Preset::Compile(std::move(source));
            entry = {compiled, modified, size}; result.preset = std::move(compiled);
            Prune();
        } catch (const std::exception& failure) { result.error = failure.what(); result.lastGood = static_cast<bool>(result.preset); }
        return result;
    }
    bool Save(std::wstring_view name, std::string source, bool createOnly = false, std::string* error = nullptr) {
        if (error) error->clear();
        try {
            const auto path = Path(name);
            // Compile before touching any file or replacing the shared object.
            const auto compiled = Preset::Compile(std::move(source));
            std::scoped_lock lock(mutex_);
            std::filesystem::create_directories(directory_);
            RejectLink(path);
            AtomicWrite(path, compiled->SharedProgram()->Source(), createOnly);
            cache_[std::wstring(name)] = {compiled, std::filesystem::last_write_time(path), std::filesystem::file_size(path)};
            Prune(); return true;
        } catch (const std::exception& failure) { if (error) *error = failure.what(); return false; }
    }
    bool Create(std::wstring_view name, std::wstring_view copyFrom, std::string* error = nullptr) {
        const auto source = Load(copyFrom, true);
        if (!source || !source.error.empty()) { if (error) *error = source.error; return false; }
        return Save(name, source.preset->SharedProgram()->Source(), true, error);
    }
private:
    struct Less {
        bool operator()(std::wstring_view a, std::wstring_view b) const {
#ifdef _WIN32
            return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_LESS_THAN;
#else
            return a < b;
#endif
        }
    };
    static bool Same(std::wstring_view a, std::wstring_view b) { return !Less{}(a, b) && !Less{}(b, a); }
    struct Entry {
        std::weak_ptr<const Preset> preset;
        std::filesystem::file_time_type modified{};
        std::uintmax_t size = 0;
    };
    std::filesystem::path directory_;
    std::mutex mutex_;
    std::map<std::wstring, Entry, Less> cache_;
    void Prune() {
        for (auto it = cache_.begin(); it != cache_.end();) {
            if (it->second.preset.expired()) it = cache_.erase(it); else ++it;
        }
    }
    static void RejectLink(const std::filesystem::path& path) {
        std::error_code error;
        const auto status = std::filesystem::symlink_status(path, error);
        if (error && error != std::errc::no_such_file_or_directory)
            throw std::filesystem::filesystem_error("inspect preset", path, error);
        if (std::filesystem::is_symlink(status)) throw std::runtime_error("preset must be a regular file");
    }
    static std::string Read(const std::filesystem::path& path, std::uintmax_t size) {
        if (size > Vina::Render::Limits{}.sourceBytes) throw std::runtime_error("preset source size limit exceeded");
        std::ifstream file(path, std::ios::binary);
        if (!file) throw std::runtime_error("cannot open personalization preset");
        std::string source(static_cast<std::size_t>(size), '\0');
        if (!file.read(source.data(), static_cast<std::streamsize>(size)) || file.peek() != std::char_traits<char>::eof())
            throw std::runtime_error("preset changed while reading; retry");
        return source;
    }
    static void AtomicWrite(const std::filesystem::path& path, const std::string& source, bool createOnly) {
        // Exclusive temporary creation also makes two processes saving a preset
        // safe. Failed writes leave the previous file in place and remove temp.
        static std::atomic<std::uint64_t> sequence{0};
        std::filesystem::path temporary;
#ifdef _WIN32
        HANDLE file = INVALID_HANDLE_VALUE;
        for (int attempt = 0; attempt < 32 && file == INVALID_HANDLE_VALUE; ++attempt) {
            temporary = path; temporary += L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++sequence);
            file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_EXISTS) throw std::runtime_error("cannot create preset temporary file");
        }
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot reserve preset temporary file");
        struct Cleanup {
            HANDLE file; std::filesystem::path path;
            ~Cleanup() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); DeleteFileW(path.c_str()); }
        } cleanup{file, temporary};
        DWORD written = 0;
        if (!WriteFile(file, source.data(), static_cast<DWORD>(source.size()), &written, nullptr) ||
            written != source.size() || !FlushFileBuffers(file)) throw std::runtime_error("cannot flush personalization preset");
        CloseHandle(file); cleanup.file = INVALID_HANDLE_VALUE;
        const auto flags = MOVEFILE_WRITE_THROUGH | (createOnly ? 0 : MOVEFILE_REPLACE_EXISTING);
        if (!MoveFileExW(temporary.c_str(), path.c_str(), flags)) throw std::runtime_error(createOnly ? "preset already exists or cannot be created" : "cannot replace personalization preset");
#else
        temporary = path; temporary += ".tmp-" + std::to_string(getpid()) + "-" + std::to_string(++sequence);
        const auto file = ::open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (file < 0) throw std::runtime_error("cannot create preset temporary file");
        struct Cleanup {
            int file; std::filesystem::path path;
            ~Cleanup() { if (file >= 0) ::close(file); std::error_code error; std::filesystem::remove(path, error); }
        } cleanup{file, temporary};
        std::size_t offset = 0;
        while (offset < source.size()) {
            const auto count = ::write(file, source.data() + offset, source.size() - offset);
            if (count <= 0) throw std::runtime_error("cannot write personalization preset");
            offset += static_cast<std::size_t>(count);
        }
        if (::fsync(file)) throw std::runtime_error("cannot flush personalization preset");
        ::close(file); cleanup.file = -1;
        if (createOnly) {
            if (::link(temporary.c_str(), path.c_str())) throw std::runtime_error("preset already exists or cannot be created");
        } else std::filesystem::rename(temporary, path);
#endif
    }
};
} // namespace PoggetCore::Personalization
