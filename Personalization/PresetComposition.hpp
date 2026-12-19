#pragma once
#include "PersonalizationInputs.hpp"
#include <span>

namespace PoggetCore::Personalization {
// Reuse the presentation parser, including its syntax/resource limits. Partial
// overrides are linked only after composition, so references may target the base.
class PresetComposition final {
public:
    struct Layer { std::wstring_view source; const Document* syntax; };
    struct Settings {
        bool disableParentPreset = false;
        std::wstring displayName;
        PathMap<Value> parentValues;
    };
    static Value Literal(const Property& property) {
        if (property.constants.size() == 1 && property.code.size() == 1 && property.code.front().op == Op::constant)
            return property.constants.front();
        if (property.constants.size() == 1 && property.code.size() == 2 && property.code[0].op == Op::constant &&
            property.code[1].op == Op::negate && std::holds_alternative<double>(property.constants.front()))
            return -std::get<double>(property.constants.front());
        throw std::runtime_error("Preset metadata requires literal values");
    }
    static Settings Options(const Document& syntax) {
        Settings result;
        const auto* metadata = syntax.FindBlock(L"Preset");
        if (!metadata) return result;
        for (const auto id : metadata->properties) {
            const auto& property = syntax.properties[id];
            if (property.path == L"Preset.dependsOn") continue;
            if (property.path == L"Preset.display_name" || property.path == L"Preset.displayName") {
                const auto value = Literal(property);
                const auto text = std::get_if<std::wstring>(&value);
                if (!text || text->empty()) throw std::runtime_error("Preset.display_name must be a nonempty string");
                result.displayName = *text;
                continue;
            }
            if (property.path != L"Preset.disableParentPreset") throw std::runtime_error("unknown Preset option");
            const auto value = Literal(property);
            const auto boolean = std::get_if<bool>(&value);
            if (!boolean) throw std::runtime_error("Preset.disableParentPreset must be boolean");
            result.disableParentPreset = *boolean;
        }
        for (const auto& block : metadata->children) {
            if (block.name != L"parentValues" || !block.children.empty()) throw std::runtime_error("unknown Preset metadata block");
            for (const auto id : block.properties) {
                const auto& property = syntax.properties[id];
                result.parentValues.emplace(property.path.substr(block.path.size() + 1), Literal(property));
            }
        }
        return result;
    }
    static void ValidateParentValues(const Document& base, const Settings& settings) {
        if (settings.parentValues.empty()) return;
        PathMap<const Block*> fields;
        for (const auto& component : base.components) if (const auto ui = component.Find(L"ui"))
            for (const auto& field : ui->children) fields.emplace(field.path, &field);
        Instance defaults(std::shared_ptr<const Document>(&base, [](const Document*) {}), [](std::wstring_view name)->std::optional<Value> {
            if (name.starts_with(L"pogget.theme.")) return 0.0;
            return PresentationInputDefault(name);
        });
        for (const auto& [path, value] : settings.parentValues) {
            if (!fields.contains(path) || base.Find(path + L".default") == std::wstring::npos)
                throw std::runtime_error("Preset.parentValues must target an existing parent UI field");
            if (defaults.Require(path + L".default").index() != value.index())
                throw std::runtime_error("Preset.parentValues field type mismatch");
            if (const auto number = std::get_if<double>(&value)) {
                const auto kind = defaults.GetText(path + L".control", L"slider");
                const auto low = defaults.GetNumber(path + L".min", 0);
                const auto high = defaults.GetNumber(path + L".max", kind == L"color" ? 16777215 : 1);
                const bool automaticBlur = defaults.GetText(path + L".bind") == L"TitleBlurRadius" && *number == -1;
                if (!std::isfinite(*number) || (!automaticBlur && (*number < low || *number > high)))
                    throw std::runtime_error("Preset.parentValues field is outside its range");
                if ((kind == L"choice" || kind == L"select" || kind == L"color") && std::floor(*number) != *number)
                    throw std::runtime_error("Preset.parentValues option/color must be an integer");
            }
        }
    }
    static std::wstring Dependency(const Document& syntax) {
        const auto* metadata = syntax.FindBlock(L"Preset");
        if (!metadata) return {};
        Options(syntax);
        const auto id = syntax.Find(L"Preset.dependsOn");
        if (id == std::wstring::npos) return {};
        const auto& property = syntax.properties[id];
        if (property.path != L"Preset.dependsOn" || property.code.size() != 1 ||
            property.code.front().op != Op::constant || property.constants.size() != 1)
            throw std::runtime_error("Preset.dependsOn must be a literal preset name");
        const auto* name = std::get_if<std::wstring>(&property.constants.front());
        if (!name || name->empty()) throw std::runtime_error("Preset.dependsOn cannot be empty");
        return *name;
    }
    static std::wstring Quote(std::wstring_view value) {
        std::wstring result = L"\"";
        for (const auto c : value) {
            if (c == L'\\' || c == L'\"') result += L'\\';
            result += c;
        }
        return result + L"\"";
    }
    static std::wstring Compose(std::wstring_view baseSource, const Document& base,
        std::wstring_view patchSource, const Document& patch) {
        const auto settings = Options(patch);
        std::wstring result;
        const auto append = [&](std::wstring_view text) {
            if (text.size() > 1024 * 1024 - result.size())
                throw std::runtime_error("composed preset exceeds 1M character limit");
            result.append(text);
        };
        const auto property = [&](const Document& document, const Block& owner, std::size_t id, std::wstring_view source) {
            const auto& p = document.properties[id];
            append(std::wstring_view(p.path).substr(owner.path.size() + 1)); append(L": ");
            const auto suffix = p.path.ends_with(L".default") ? 8u : p.path.ends_with(L".value") ? 6u : 0u;
            const auto initial = suffix ? settings.parentValues.find(p.path.substr(0, p.path.size() - suffix)) : settings.parentValues.end();
            if (&document == &base && initial != settings.parentValues.end()) {
                const auto replacementId = patch.Find(L"Preset.parentValues." + initial->first);
                const auto& replacement = patch.properties[replacementId];
                append(patchSource.substr(replacement.sourceBegin, replacement.sourceEnd - replacement.sourceBegin));
            } else append(source.substr(p.sourceBegin, p.sourceEnd - p.sourceBegin));
            // A newline terminates any trailing // comment before the separator.
            append(L"\n,\n");
        };
        const auto emit = [&](const auto& recurse, const Block* original, const Block* overlay) -> void {
            const auto& block = overlay ? *overlay : *original;
            append(block.name); append(L" {\n");
            if (original) {
                for (const auto id : original->properties) {
                    const auto& p = base.properties[id];
                    const auto key = std::wstring_view(p.path).substr(original->path.size() + 1);
                    if (overlay && overlay->Find(key)) throw std::runtime_error("override cannot replace a property with a block");
                    const auto replacement = overlay ? patch.Find(p.path) : std::wstring::npos;
                    if (replacement != std::wstring::npos) property(patch, *overlay, replacement, patchSource);
                    else property(base, *original, id, baseSource);
                }
            }
            if (overlay) for (const auto id : overlay->properties) {
                const auto& p = patch.properties[id];
                const auto key = std::wstring_view(p.path).substr(overlay->path.size() + 1);
                if (original && original->Find(key)) throw std::runtime_error("override cannot replace a block with a property");
                const auto old = base.Find(p.path);
                if (!original || old == std::wstring::npos || base.properties[old].path != p.path)
                    property(patch, *overlay, id, patchSource);
            }
            if (original) for (const auto& child : original->children)
                recurse(recurse, &child, overlay ? overlay->Find(child.name) : nullptr);
            if (overlay) for (const auto& child : overlay->children)
                if (!original || !original->Find(child.name)) recurse(recurse, nullptr, &child);
            append(L"},\n");
        };
        for (const auto& component : base.components)
            emit(emit, &component, patch.FindBlock(component.name));
        for (const auto& component : patch.components)
            if (component.name != L"Preset" && !base.FindBlock(component.name)) emit(emit, nullptr, &component);
        return result;
    }
    // All deltas are already parsed and validated against the same base. Merge
    // their syntax once, then link/compile only the final source. Highest first.
    static std::wstring ComposeMany(std::wstring_view baseSource, const Document& base,
        std::span<const Layer> layers) {
        struct Part {
            std::wstring name;
            const Property* property = nullptr;
            std::wstring_view source;
            std::vector<std::unique_ptr<Part>> children;
            PathMap<Part*> index;
        } root;
        PathMap<Part*> properties;
        std::size_t parts = 0;
        const auto entry = [&](Part& owner, const std::wstring& name) -> Part& {
            if (const auto it = owner.index.find(name); it != owner.index.end()) return *it->second;
            if (++parts > 4096 + 32768) throw std::runtime_error("composed preset exceeds syntax resource limit");
            auto child = std::make_unique<Part>(); child->name = name;
            auto* pointer = child.get(); owner.children.push_back(std::move(child));
            owner.index.emplace(name, pointer); return *pointer;
        };
        const auto merge = [&](const auto& recurse, Part& owner, const Block& block,
            const Document& document, std::wstring_view source) -> void {
            auto& target = entry(owner, block.name);
            if (target.property) { target.property = nullptr; target.children.clear(); target.index.clear(); }
            for (const auto id : block.properties) {
                const auto& property = document.properties[id];
                auto& value = entry(target, property.path.substr(block.path.size() + 1));
                value.children.clear(); value.index.clear();
                value.property = &property; value.source = source;
                properties[property.path] = &value;
            }
            for (const auto& child : block.children) recurse(recurse, target, child, document, source);
        };
        for (const auto& block : base.components) merge(merge, root, block, base, baseSource);
        for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
            const auto settings = Options(*it->syntax);
            for (const auto& [path, unused] : settings.parentValues) {
                (void)unused;
                const auto& property = it->syntax->properties[it->syntax->Find(L"Preset.parentValues." + path)];
                for (const auto suffix : {L".default", L".value"}) {
                    if (const auto found = properties.find(path + suffix); found != properties.end()) {
                        found->second->children.clear(); found->second->index.clear();
                        found->second->property = &property; found->second->source = it->source;
                    }
                }
            }
            for (const auto& block : it->syntax->components)
                if (block.name != L"Preset") merge(merge, root, block, *it->syntax, it->source);
        }
        std::wstring result;
        const auto append = [&](std::wstring_view text) {
            if (text.size() > 1024 * 1024 - result.size()) throw std::runtime_error("composed preset exceeds 1M character limit");
            result.append(text);
        };
        const auto emit = [&](const auto& recurse, const Part& part) -> void {
            append(part.name);
            if (part.property) {
                append(L": "); append(part.source.substr(part.property->sourceBegin,
                    part.property->sourceEnd - part.property->sourceBegin)); append(L"\n,\n");
            } else {
                append(L" {\n"); for (const auto& child : part.children) recurse(recurse, *child); append(L"},\n");
            }
        };
        for (const auto& part : root.children) emit(emit, *part);
        return result;
    }
};
} // namespace PoggetCore::Personalization
