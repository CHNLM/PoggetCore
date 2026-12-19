#pragma once
#include "../Storage/VinaRenderLanguage.hpp"

namespace PoggetCore::Personalization {
using Vina::Render::Id;
using Vina::Render::InvalidId;
using Vina::Render::Value;
using Vina::Render::Program;
using Vina::Render::Instance;

enum class ControlKind { Slider, Number, Switch, Select, Button, Color, Text, Font };
enum class ViewKind { Rectangle, Button, Text, Icon, Container, Title, Tag, Image, Group };
struct Choice {
    Id node = InvalidId, label = InvalidId, value = InvalidId;
};
struct Control {
    Id node = InvalidId, label = InvalidId, description = InvalidId, value = InvalidId;
    Id minimum = InvalidId, maximum = InvalidId, step = InvalidId, display = InvalidId;
    Id visible = InvalidId, enabled = InvalidId, action = InvalidId;
    ControlKind kind = ControlKind::Slider;
    std::string binding;
    std::vector<Choice> choices;
};
struct Group {
    Id node = InvalidId, title = InvalidId, description = InvalidId, icon = InvalidId, visible = InvalidId;
    std::vector<Control> controls;
};
struct View {
    Id node = InvalidId, parent = InvalidId, hover = InvalidId, z = InvalidId, transition = InvalidId;
    ViewKind kind = ViewKind::Rectangle;
};

// Semantic descriptors contain IDs into the same immutable Program used by the
// panel and container. There is no second parser or independent style format.
class Preset final {
public:
    static std::shared_ptr<const Preset> Compile(std::string source) {
        auto preset = std::shared_ptr<Preset>(new Preset);
        preset->program_ = Program::Compile(std::move(source));
        preset->Build(); return preset;
    }
    const std::shared_ptr<const Program>& SharedProgram() const noexcept { return program_; }
    const std::vector<Group>& Groups() const noexcept { return groups_; }
    const std::vector<View>& Views() const noexcept { return views_; }
    Id Property(Id node, std::string_view name) const {
        if (node == InvalidId) return InvalidId;
        for (const auto property : program_->Nodes().at(node).properties)
            if (program_->Properties()[property].name == name) return property;
        return InvalidId;
    }
    Id Child(Id node, std::string_view name) const {
        if (node == InvalidId) return InvalidId;
        for (const auto child : program_->Nodes().at(node).children)
            if (program_->Nodes()[child].name == name) return child;
        return InvalidId;
    }
    std::string LiteralText(Id property, std::string fallback = {}) const {
        if (property == InvalidId) return fallback;
        const auto value = program_->Literal(property);
        if (!value || !std::holds_alternative<std::string>(*value)) Fail(property, "expected literal text");
        return std::get<std::string>(*value);
    }
    // Control validation is centralized for mouse, keyboard, restored values,
    // and future automation adapters. Host actions only receive normalized data.
    Value Normalize(const Control& control, const Instance& instance, Value value) const {
        if (control.kind == ControlKind::Slider || control.kind == ControlKind::Number) {
            const auto get = [&](Id property, double fallback) {
                return property == InvalidId ? fallback : Vina::Render::Number(instance.Get(property));
            };
            const auto low = get(control.minimum, 0), high = get(control.maximum, 100), step = get(control.step, 1);
            const auto number = Vina::Render::Number(value);
            if (!std::isfinite(number) || !std::isfinite(low) || !std::isfinite(high) || !std::isfinite(step) || low > high || step <= 0)
                throw std::runtime_error("invalid numeric control bounds or value");
            const auto clamped = (std::clamp)(number, low, high);
            const auto increments = (clamped - low) / step;
            if (!std::isfinite(increments)) throw std::runtime_error("numeric control range exceeds precision limits");
            return (std::clamp)(low + std::round(increments) * step, low, high);
        }
        if (control.kind == ControlKind::Switch) return Vina::Render::Boolean(value);
        if (control.kind == ControlKind::Select) {
            for (const auto& choice : control.choices)
                if (instance.Get(choice.value) == value) return value;
            throw std::runtime_error("value is not a declared select option");
        }
        if (control.kind == ControlKind::Text || control.kind == ControlKind::Font) {
            if (!std::holds_alternative<std::string>(value)) throw std::runtime_error("text control requires text");
            return value;
        }
        if (control.kind == ControlKind::Color) {
            const auto number = Vina::Render::Number(value);
            if (!std::isfinite(number) || number < 0 || number > 0xffffff || std::floor(number) != number)
                throw std::runtime_error("color control requires a COLORREF");
            return number;
        }
        throw std::runtime_error("button controls invoke actions rather than store values");
    }
private:
    std::shared_ptr<const Program> program_;
    std::vector<Group> groups_;
    std::vector<View> views_;
    [[noreturn]] void Fail(Id property, const std::string& message) const {
        const auto offset = property == InvalidId ? 0 : program_->Properties()[property].offset;
        throw Vina::Render::Error(message, offset, program_->Source());
    }
    Control BuildControl(Id node) const {
        Control control;
        control.node = node; control.label = Property(node, "label"); control.description = Property(node, "description");
        control.value = Property(node, "value"); control.minimum = Property(node, "min"); control.maximum = Property(node, "max");
        control.step = Property(node, "step"); control.display = Property(node, "display");
        control.visible = Property(node, "visible"); control.enabled = Property(node, "enabled"); control.action = Property(node, "action");
        const auto binding = Property(node, "bind");
        control.binding = LiteralText(binding);
        const auto type = LiteralText(Property(node, "type"), "number");
        const auto kindProperty = Property(node, "control");
        const auto kind = LiteralText(kindProperty, type == "number" ? "slider" : type == "boolean" ? "switch" : type);
        if (kind == "slider") control.kind = ControlKind::Slider;
        else if (kind == "number") control.kind = ControlKind::Number;
        else if (kind == "switch" || kind == "checkbox") control.kind = ControlKind::Switch;
        else if (kind == "select" || kind == "dropdown") control.kind = ControlKind::Select;
        else if (kind == "button") control.kind = ControlKind::Button;
        else if (kind == "color") control.kind = ControlKind::Color;
        else if (kind == "text" || kind == "edit") control.kind = ControlKind::Text;
        else if (kind == "font") control.kind = ControlKind::Font;
        else Fail(kindProperty, "unknown UI control '" + kind + "'");
        if (control.kind != ControlKind::Button && control.value == InvalidId)
            Fail(Property(node, "type"), "UI control requires a default, value or bind");
        if (control.kind == ControlKind::Select) {
            const auto options = Child(node, "options");
            if (options != InvalidId) {
                for (const auto option : program_->Nodes()[options].children) {
                    const auto label = Property(option, "label"), value = Property(option, "value");
                    if (label == InvalidId || value == InvalidId) Fail(kindProperty, "select options require label and value");
                    control.choices.push_back({option, label, value});
                }
            }
            if (control.choices.empty()) Fail(kindProperty, "select control requires options");
        }
        if (control.kind == ControlKind::Slider || control.kind == ControlKind::Number) {
            const auto literalNumber = [&](Id property, double fallback) {
                if (property == InvalidId) return std::optional<double>{fallback};
                const auto literal = program_->Literal(property);
                if (!literal) return std::optional<double>{}; // Dynamic ranges are checked by Normalize.
                try { return std::optional<double>{Vina::Render::Number(*literal)}; }
                catch (const std::exception&) { Fail(property, "numeric bound must be a number"); }
            };
            const auto low = literalNumber(control.minimum, 0), high = literalNumber(control.maximum, 100), step = literalNumber(control.step, 1);
            if (low && high && *low > *high) Fail(control.minimum, "min exceeds max");
            if (step && *step <= 0) Fail(control.step, "step must be positive");
        }
        return control;
    }
    ViewKind Kind(Id node) const {
        const auto& name = program_->Nodes()[node].name;
        const auto kindProperty = Property(node, "type");
        const auto kind = LiteralText(kindProperty, name == "VinaIcon" ? "icon" : "rect");
        if (kind == "rect" || kind == "rectangle") return ViewKind::Rectangle;
        if (kind == "button" || kind == "VinaButton") return ViewKind::Button;
        if (kind == "text" || kind == "VinaText") return ViewKind::Text;
        if (kind == "icon" || kind == "VinaIcon") return ViewKind::Icon;
        if (kind == "container") return ViewKind::Container;
        if (kind == "title") return ViewKind::Title;
        if (kind == "tag") return ViewKind::Tag;
        if (kind == "image") return ViewKind::Image;
        if (kind == "group") return ViewKind::Group;
        Fail(kindProperty, "unknown view type '" + kind + "'");
    }
    void AddView(Id node, Id parent) {
        const auto index = static_cast<Id>(views_.size());
        views_.push_back({node, parent, Child(node, "hover"), Property(node, "z"), Property(node, "transition"), Kind(node)});
        for (const auto child : program_->Nodes()[node].children) {
            const auto& name = program_->Nodes()[child].name;
            if (name == "hover" || name == "shadow" || name == "border" || name == "background" || name == "variants") continue;
            AddView(child, index);
        }
    }
    void Build() {
        for (const auto root : program_->Roots()) {
            const auto ui = Child(root, "ui");
            if (ui != InvalidId) {
                Group group;
                group.node = root; group.title = Property(root, "label"); group.description = Property(root, "description");
                group.icon = Property(root, "icon"); group.visible = Property(root, "visible");
                for (const auto child : program_->Nodes()[ui].children) group.controls.push_back(BuildControl(child));
                groups_.push_back(std::move(group));
            }
            const auto view = Child(root, "view");
            if (view != InvalidId) AddView(view, InvalidId);
        }
    }
};
} // namespace PoggetCore::Personalization
