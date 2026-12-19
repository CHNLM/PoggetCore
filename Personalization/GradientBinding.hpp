#pragma once
#include "VinaStyle.hpp"
#include "PaintProperties.hpp"

namespace PoggetCore::Personalization {
// Bind once, evaluate only when a dependency changes. Both paint destinations
// and hover use this implementation; geometry/alpha changes reuse stop data.
class GradientBinding {
    struct Field { std::size_t base = std::wstring::npos, hover = std::wstring::npos; };
    Field type_, enabled_;
    std::array<Field, 8> geometry_{};
    std::array<std::array<Field, 3>, Gradient::MaxStops> stops_{};
    std::size_t count_ = 0;
    mutable std::shared_ptr<const Gradient> cached_;
    static Field Bind(const Document& document, const Block& block, const Block* hover, std::wstring_view key) {
        return {document.Find(block.path + L"." + std::wstring(key)),
            hover ? document.Find(hover->path + L"." + std::wstring(key)) : std::wstring::npos};
    }
    static Value Get(Instance& values, std::size_t index, Value fallback) {
        return index == std::wstring::npos ? std::move(fallback) : values.Require(index, std::move(fallback));
    }
    static double Checked(const Value& value, double low, double high) {
        if (!std::holds_alternative<double>(value)) throw std::runtime_error("gradient value must be numeric");
        const auto n = Number(value);
        if (!std::isfinite(n) || n < low || n > high) throw std::runtime_error("gradient value out of range");
        return n;
    }
    static double Read(Instance& values, Field field, double fallback, double low, double high, double hover) {
        const auto base = Checked(Get(values, field.base, fallback), low, high);
        const auto hot = field.hover == std::wstring::npos ? base : Checked(values.Require(field.hover), low, high);
        return base + (hot - base) * hover;
    }
    static std::uint32_t Color(Instance& values, Field field, double hover) {
        const auto check = [&](std::size_t index) {
            const auto n = Checked(Get(values, index, 0.0), 0, 0xffffff);
            if (std::floor(n) != n) throw std::runtime_error("gradient color must be a COLORREF integer");
            return static_cast<std::uint32_t>(n);
        };
        const auto base = check(field.base), hot = field.hover == std::wstring::npos ? base : check(field.hover);
        std::uint32_t result = 0;
        for (unsigned shift = 0; shift < 24; shift += 8) {
            const double from = (base >> shift) & 255, to = (hot >> shift) & 255;
            result |= static_cast<std::uint32_t>(from + (to - from) * hover) << shift;
        }
        return result;
    }
    static void CheckFields(const Block& block, const Document& document, bool stop) {
        for (const auto index : block.properties) {
            const auto& path = document.properties[index].path;
            const auto key = std::wstring_view(path).substr(block.path.size() + 1);
            const bool valid = stop ? key == L"position" || key == L"color" || key == L"opacity" :
                key == L"type" || key == L"enabled" || key == L"startX" || key == L"startY" || key == L"endX" || key == L"endY" ||
                key == L"centerX" || key == L"centerY" || key == L"radiusX" || key == L"radiusY";
            if (!valid) throw std::runtime_error("unknown gradient property");
        }
        for (const auto& child : block.children)
            if (stop || child.name != L"stops") throw std::runtime_error("unknown gradient block");
    }
public:
    GradientBinding(const Document& document, const Block& block, const Block* hover) {
        CheckFields(block, document, false);
        if (hover) CheckFields(*hover, document, false);
        type_ = Bind(document, block, hover, L"type"); enabled_ = Bind(document, block, hover, L"enabled");
        constexpr std::wstring_view keys[]{L"startX", L"startY", L"endX", L"endY", L"centerX", L"centerY", L"radiusX", L"radiusY"};
        for (std::size_t i = 0; i < geometry_.size(); ++i) geometry_[i] = Bind(document, block, hover, keys[i]);
        const auto stops = block.Find(L"stops"), hotStops = hover ? hover->Find(L"stops") : nullptr;
        if (!stops || !stops->properties.empty() || stops->children.size() < 2 || stops->children.size() > Gradient::MaxStops)
            throw std::runtime_error("gradient requires 2..16 named stops");
        count_ = stops->children.size();
        if (hotStops) {
            if (!hotStops->properties.empty()) throw std::runtime_error("hover gradient stops must be blocks");
            for (const auto& hot : hotStops->children) if (!stops->Find(hot.name)) throw std::runtime_error("hover cannot add gradient stops");
        }
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& stop = stops->children[i]; const auto hot = hotStops ? hotStops->Find(stop.name) : nullptr;
            CheckFields(stop, document, true); if (hot) CheckFields(*hot, document, true);
            stops_[i] = {Bind(document, stop, hot, L"position"), Bind(document, stop, hot, L"color"), Bind(document, stop, hot, L"opacity")};
            if (stops_[i][0].base == std::wstring::npos || stops_[i][1].base == std::wstring::npos)
                throw std::runtime_error("gradient stops require position and color");
        }
    }
    bool Changed(const Instance& values, std::uint64_t revision) const {
        const auto changed = [&](Field field) {
            return (field.base != std::wstring::npos && values.PropertyRevision(field.base) > revision) ||
                (field.hover != std::wstring::npos && values.PropertyRevision(field.hover) > revision);
        };
        if (changed(type_) || changed(enabled_)) return true;
        for (const auto field : geometry_) if (changed(field)) return true;
        for (std::size_t i = 0; i < count_; ++i) for (const auto field : stops_[i]) if (changed(field)) return true;
        return false;
    }
    std::shared_ptr<const Gradient> Resolve(Instance& values, double hover) const {
        const auto type = Get(values, type_.base, std::wstring(L"linear"));
        const auto hotType = Get(values, type_.hover, type);
        const auto validType = [](const Value& value) { return value == Value(std::wstring(L"linear")) || value == Value(std::wstring(L"radial")); };
        if (!validType(type) || !validType(hotType)) throw std::runtime_error("gradient type must be linear or radial");
        const auto enabled = Get(values, enabled_.base, true), hotEnabled = Get(values, enabled_.hover, enabled);
        if (!std::holds_alternative<bool>(enabled) || !std::holds_alternative<bool>(hotEnabled)) throw std::runtime_error("gradient enabled must be boolean");
        Gradient gradient; gradient.count = count_; gradient.radial = Text(hover >= .5 ? hotType : type) == L"radial";
        std::array<float, 8> geometry{};
        constexpr double defaults[]{0, 0, 1, 0, .5, .5, .5, .5};
        for (std::size_t i = 0; i < geometry.size(); ++i)
            geometry[i] = static_cast<float>(Read(values, geometry_[i], defaults[i], i >= 6 ? .0001 : -8, 8, hover));
        const auto offset = gradient.radial ? 4u : 0u;
        gradient.x1 = geometry[offset]; gradient.y1 = geometry[offset + 1]; gradient.x2 = geometry[offset + 2]; gradient.y2 = geometry[offset + 3];
        if (!gradient.radial && gradient.x1 == gradient.x2 && gradient.y1 == gradient.y2)
            throw std::runtime_error("linear gradient endpoints must differ");
        for (std::size_t i = 0; i < count_; ++i) {
            auto& stop = gradient.stops[i];
            stop.position = static_cast<float>(Read(values, stops_[i][0], 0, 0, 1, hover));
            stop.color = Color(values, stops_[i][1], hover);
            stop.opacity = static_cast<float>(Read(values, stops_[i][2], 1, 0, 1, hover));
            if (i && stop.position < gradient.stops[i - 1].position) throw std::runtime_error("gradient stops must be in ascending order");
        }
        if (!std::get<bool>(hover >= .5 ? hotEnabled : enabled)) return {};
        if (!cached_ || *cached_ != gradient) cached_ = std::make_shared<const Gradient>(gradient);
        return cached_;
    }
};
}
