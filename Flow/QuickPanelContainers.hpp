#pragma once

#include "../Storage/VinaStorage.hpp"
#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace PoggetCore::Flow {
    inline constexpr std::wstring_view HiddenContainerPrefix = L"quickpanel:";

    struct HiddenContainerSection {
        std::wstring id, boxId, title, targetFolder;
        bool physical = false;
    };

    inline bool IsHiddenContainerReference(std::wstring_view id) noexcept {
        return id.starts_with(HiddenContainerPrefix);
    }

    inline std::wstring HiddenContainerId(std::wstring_view boxId, bool physical) {
        return std::wstring(HiddenContainerPrefix) + std::wstring(boxId) +
            (physical ? L":storage" : L":shortcuts");
    }

    inline std::shared_ptr<VinaStorageNestedObject> HiddenStorageObject(
        const VinaStorageObjectMap& map, const std::wstring& key) {
        const auto found = map.find(key);
        if (found == map.end()) return {};
        const auto object = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(&found->second);
        return object ? *object : nullptr;
    }

    inline std::wstring HiddenStorageText(const VinaStorageObjectMap& map,
        const std::wstring& key) {
        const auto found = map.find(key);
        if (found == map.end()) return {};
        const auto value = std::get_if<std::wstring>(&found->second);
        return value ? *value : std::wstring{};
    }

    // Read persisted identities, never QuickPanel's reusable presentation HWNDs.
    // This also works before the panel has been opened in this session.
    inline std::vector<HiddenContainerSection> ReadHiddenContainerSections(VinaStorage& storage) {
        std::vector<HiddenContainerSection> result;
        for (const auto& [id, value] : storage.GetRootObjectMap(L"TempList")) {
            if (id.empty() || id.size() > 220 || id.find_first_not_of(
                L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::wstring::npos) continue;
            const auto object = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(&value);
            if (!object || !*object) continue;
            const auto title = HiddenStorageText((*object)->data, L"title");
            const auto folder = HiddenStorageText((*object)->data, L"TargetFolder");
            for (const bool physical : {false, true})
                result.push_back({HiddenContainerId(id, physical), id, title, folder, physical});
        }
        return result;
    }

    inline std::optional<HiddenContainerSection> FindHiddenContainerSection(
        VinaStorage& storage, std::wstring_view id) {
        if (!IsHiddenContainerReference(id)) return {};
        for (auto& section : ReadHiddenContainerSections(storage))
            if (section.id == id) return std::move(section);
        return {};
    }

    using HiddenContainerEntries = std::vector<std::shared_ptr<VinaStorageNestedObject>>;

    inline HiddenContainerEntries ReadHiddenContainerEntries(VinaStorage& storage,
        const HiddenContainerSection& section) {
        HiddenContainerEntries result;
        const auto object = HiddenStorageObject(storage.GetRootObjectMap(
            section.physical ? L"TempPhysIcons" : L"TempIcons"), section.boxId);
        if (!object) return result;
        std::vector<std::pair<std::size_t, std::shared_ptr<VinaStorageNestedObject>>> ordered;
        for (const auto& [key, value] : object->data) {
            if (key.empty() || key.size() > 10 || key.find_first_not_of(L"0123456789") != std::wstring::npos) continue;
            std::size_t index = 0;
            for (const wchar_t digit : key) index = index * 10 + (digit - L'0');
            const auto entry = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(&value);
            if (entry && *entry) ordered.emplace_back(index, *entry);
        }
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (auto& entry : ordered) result.push_back(std::move(entry.second));
        return result;
    }

    inline void WriteHiddenContainerEntries(VinaStorage& storage,
        const HiddenContainerSection& section, const HiddenContainerEntries& entries) {
        const auto root = section.physical ? L"TempPhysIcons" : L"TempIcons";
        storage[root][section.boxId].remove();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            for (const auto& [key, value] : entries[i]->data) {
                std::visit([&](const auto& scalar) {
                    if constexpr (!std::is_same_v<std::decay_t<decltype(scalar)>,
                        std::shared_ptr<VinaStorageNestedObject>>)
                        storage[root][section.boxId][std::to_wstring(i)][key] = scalar;
                }, value);
            }
        }
    }

    // Return a user-facing failure without exposing partially changed in-memory
    // storage to later QuickPanel saves. VinaStorage commits the file atomically.
    inline std::wstring MapHiddenContainerShortcut(VinaStorage& storage,
        const HiddenContainerSection& section, const std::filesystem::path& source,
        bool atBeginning) {
        if (section.physical) return L"mapping requires the hidden shortcuts section";
        if (!FindHiddenContainerSection(storage, section.id)) return L"hidden container section was not found";
        if (!storage.IsWritable()) return L"hidden container storage is read-only";
        std::error_code error;
        if (!source.is_absolute() || std::filesystem::symlink_status(source, error).type() !=
            std::filesystem::file_type::regular || error) return L"source is not an absolute regular file";
        const auto identity = [](const std::wstring& path) {
            auto normalized = std::filesystem::path(path).lexically_normal().wstring();
            std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
            return normalized;
        };
        const auto previous = ReadHiddenContainerEntries(storage, section);
        const auto normalized = identity(source.wstring());
        for (const auto& entry : previous)
            if (identity(HiddenStorageText(entry->data, L"path")) == normalized)
                return L"file is already mapped to this hidden container";
        auto updated = previous;
        auto added = std::make_shared<VinaStorageNestedObject>();
        added->data[L"path"] = source.lexically_normal().wstring();
        added->data[L"alias"] = std::wstring(L"vui!NULL");
        added->data[L"originalPath"] = source.lexically_normal().wstring();
        updated.insert(atBeginning ? updated.begin() : updated.end(), std::move(added));
        try {
            WriteHiddenContainerEntries(storage, section, updated);
            storage.Save();
        } catch (...) {
            WriteHiddenContainerEntries(storage, section, previous);
            return L"hidden container mapping could not be persisted";
        }
        return {};
    }
}
