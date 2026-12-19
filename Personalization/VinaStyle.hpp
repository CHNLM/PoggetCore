#pragma once
// Vina's presentation dialect. Storage documents deliberately keep their older,
// literal-only grammar. Compile once; instances contain values, never UI objects.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cwctype>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>
#include "../Storage/VinaRandom.hpp"
#include "TextPattern.hpp"

namespace PoggetCore::Personalization {
struct PathHash {
    using is_transparent = void;
    std::size_t operator()(std::wstring_view value) const noexcept { return std::hash<std::wstring_view>{}(value); }
};
template<class T> using PathMap = std::unordered_map<std::wstring, T, PathHash, std::equal_to<>>;
using Value = std::variant<double, bool, std::wstring>;
inline double Number(const Value& v) {
    if (const auto n = std::get_if<double>(&v)) return *n;
    if (const auto b = std::get_if<bool>(&v)) return *b ? 1.0 : 0.0;
    throw std::runtime_error("numeric value required");
}
inline bool Truth(const Value& v) {
    if (const auto s = std::get_if<std::wstring>(&v)) return !s->empty();
    return Number(v) != 0;
}
inline std::wstring Text(const Value& v) {
    if (const auto s = std::get_if<std::wstring>(&v)) return *s;
    if (const auto b = std::get_if<bool>(&v)) return *b ? L"true" : L"false";
    auto s = std::to_wstring(std::get<double>(v));
    while (!s.empty() && s.back() == L'0') s.pop_back();
    if (!s.empty() && s.back() == L'.') s.pop_back();
    return s;
}
struct Error : std::runtime_error {
    std::size_t offset;
    Error(std::size_t at, const char* message) : std::runtime_error(message), offset(at) {}
    Error(std::size_t at, const char* message, std::wstring_view source)
        : std::runtime_error([&] {
            std::size_t line = 1, column = 1;
            for (std::size_t i = 0; i < at && i < source.size(); ++i) {
                if (source[i] == L'\n') { ++line; column = 1; }
                else ++column;
            }
            return std::string(message) + " at " + std::to_string(line) + ":" + std::to_string(column);
        }()), offset(at) {}
};
enum class Op : std::uint8_t {
    constant, reference, negate, logicalNot, add, subtract, multiply, divide, modulo,
    power, equal, unequal, less, greater, lessEqual, greaterEqual, logicalAnd, logicalOr,
    select, minimum, maximum, clamp, rgb, fadeColor, red, green, blue, colorAverage,
    hypot, absolute, floor, ceil, round, sqrt, truncate, float32, random, matches
};
// Each expression is limited to 512 instructions/constants/references.
struct Instruction { Op op; std::uint16_t argument = 0; };
static_assert(sizeof(Instruction) == 4);
struct Property {
    std::wstring path;
    // Original expression span, used only when flattening a dependent preset.
    std::size_t sourceBegin = 0, sourceEnd = 0;
    std::vector<Instruction> code;
    std::vector<Value> constants;
    std::vector<std::wstring> references;
    std::vector<std::size_t> targets;
    std::uint16_t stackSize = 0;
    bool stateVariable = false;
    bool implicitRandom = false;
    std::uint64_t randomKey = 0;
};
struct Block {
    std::wstring name, path;
    std::vector<std::size_t> properties;
    std::vector<Block> children;
    const Block* Find(std::wstring_view nameValue) const noexcept {
        for (const auto& child : children) if (child.name == nameValue) return &child;
        return nullptr;
    }
};
inline bool IsViewMetadata(std::wstring_view name) {
    return name == L"hover" || name == L"pressed" || name == L"shadow" || name == L"border" ||
        name == L"background" || name == L"variants" || name == L"animation" || name == L"motion" || name == L"repeat" ||
        name == L"editor" || name == L"textLayout" || name == L"gridLayout" || name == L"previewLayout" || name == L"hostLayout" || name == L"hoverRegion" ||
        name == L"backgroundGradient" || name == L"borderGradient" || name == L"tooltip";
}
inline int RepeatInput(std::wstring_view name) noexcept {
    if (name == L"pogget.repeat.index" || name == L"item.index") return 0;
    if (name == L"item.column") return 1;
    if (name == L"item.row") return 2;
    if (name == L"item.x") return 3;
    if (name == L"item.y") return 4;
    return -1;
}
class Document;
class Compiler {
    std::wstring_view source_;
    std::size_t at_ = 0, expressionDepth_ = 0, blockCount_ = 0;
    std::shared_ptr<Document> document_;
    std::uint16_t Pattern(std::wstring source, bool insensitive);
    [[noreturn]] void Fail(const char* message) const { throw Error(at_, message, source_); }
    void Space() {
        for (;;) {
            while (at_ < source_.size() && iswspace(source_[at_])) ++at_;
            if (source_.substr(at_, 2) == L"//") {
                while (at_ < source_.size() && source_[at_] != L'\n') ++at_;
            } else if (source_.substr(at_, 2) == L"/*") {
                const auto end = source_.find(L"*/", at_ + 2);
                if (end == std::wstring_view::npos) Fail("unterminated comment");
                at_ = end + 2;
            } else break;
        }
    }
    bool Take(std::wstring_view token) {
        Space();
        if (source_.substr(at_, token.size()) != token) return false;
        at_ += token.size(); return true;
    }
    void Require(std::wstring_view token) { if (!Take(token)) Fail("unexpected token"); }
    std::wstring Identifier() {
        Space(); const auto start = at_;
        if (at_ == source_.size() || !(iswalpha(source_[at_]) || source_[at_] == L'_'))
            Fail("identifier required");
        ++at_;
        while (at_ < source_.size() && (iswalnum(source_[at_]) || source_[at_] == L'_' || source_[at_] == L'.')) ++at_;
        return std::wstring(source_.substr(start, at_ - start));
    }
    std::wstring String() {
        Space(); const wchar_t quote = source_[at_++]; std::wstring result;
        while (at_ < source_.size()) {
            auto c = source_[at_++];
            if (c == quote) return result;
            if (c == L'\\') {
                if (at_ == source_.size()) Fail("unterminated string escape");
                c = source_[at_++];
                if (c == L'n') c = L'\n'; else if (c == L'r') c = L'\r'; else if (c == L't') c = L'\t';
                else if (c == L'u') {
                    unsigned value = 0;
                    for (int i = 0; i != 4; ++i) {
                        if (at_ == source_.size()) Fail("invalid Unicode escape");
                        const auto hex = source_[at_++];
                        const int digit = hex >= L'0' && hex <= L'9' ? hex - L'0' :
                            hex >= L'a' && hex <= L'f' ? hex - L'a' + 10 : hex >= L'A' && hex <= L'F' ? hex - L'A' + 10 : -1;
                        if (digit < 0) Fail("invalid Unicode escape");
                        value = value * 16 + static_cast<unsigned>(digit);
                    }
                    c = static_cast<wchar_t>(value);
                } else if (c != L'\\' && c != L'"' && c != L'\'') Fail("unknown string escape");
            }
            result += c;
        }
        Fail("unterminated string");
    }
    void Emit(Property& p, Op op, std::uint16_t arg = 0) {
        if (p.code.size() >= 512) Fail("expression instruction limit exceeded");
        p.code.push_back({op, arg});
    }
    void Constant(Property& p, Value value) {
        p.constants.push_back(std::move(value)); Emit(p, Op::constant, static_cast<std::uint16_t>(p.constants.size() - 1));
    }
    void Atom(Property& p) {
        Space();
        if (++expressionDepth_ > 64) Fail("expression nesting limit exceeded");
        if (Take(L"(")) { Expression(p); Require(L")"); }
        else if (Take(L"${")) {
            const auto start = at_; const auto end = source_.find(L'}', at_);
            if (end == std::wstring_view::npos || end == start) Fail("invalid reference");
            auto reference = std::wstring(source_.substr(start, end - start));
            if (reference.find_first_of(L" \t\r\n${") != std::wstring::npos) Fail("invalid reference");
            at_ = end + 1;
            p.references.push_back(std::move(reference));
            Emit(p, Op::reference, static_cast<std::uint16_t>(p.references.size() - 1));
        } else if (at_ < source_.size() && (source_[at_] == L'"' || source_[at_] == L'\'')) Constant(p, String());
        else if (at_ < source_.size() && (iswdigit(source_[at_]) || source_[at_] == L'.')) {
            const auto start = at_;
            while (at_ < source_.size() && (iswdigit(source_[at_]) || source_[at_] == L'.')) ++at_;
            if (at_ < source_.size() && (source_[at_] == L'e' || source_[at_] == L'E')) {
                ++at_; if (at_ < source_.size() && (source_[at_] == L'+' || source_[at_] == L'-')) ++at_;
                while (at_ < source_.size() && iswdigit(source_[at_])) ++at_;
            }
            const auto token = source_.substr(start, at_ - start);
            std::string ascii; ascii.reserve(token.size());
            for (const auto c : token) ascii += static_cast<char>(c);
            double value = 0; const auto parsed = std::from_chars(ascii.data(), ascii.data() + ascii.size(), value);
            if (parsed.ec != std::errc{} || parsed.ptr != ascii.data() + ascii.size() || !std::isfinite(value)) Fail("invalid finite number");
            if (source_.substr(at_, 2) == L"ms") { at_ += 2; value /= 1000.0; }
            Constant(p, value);
        } else {
            auto name = Identifier();
            if (name == L"true" || name == L"false") Constant(p, name == L"true");
            else if (name == L"pi") Constant(p, 3.14159265358979323846);
            else if (Take(L"(")) {
                if (name == L"matches") {
                    Expression(p); Require(L","); Space();
                    if (at_ == source_.size() || (source_[at_] != L'"' && source_[at_] != L'\'')) Fail("matches pattern must be a string literal");
                    auto pattern = String(); bool insensitive = false;
                    if (Take(L",")) {
                        Space(); if (at_ == source_.size() || (source_[at_] != L'"' && source_[at_] != L'\'')) Fail("matches flags must be a string literal");
                        const auto flags = String(); if (flags != L"" && flags != L"i") Fail("matches supports only the i flag");
                        insensitive = flags == L"i";
                    }
                    Require(L")"); Emit(p, Op::matches, Pattern(std::move(pattern),insensitive));
                    --expressionDepth_; return;
                }
                if (name == L"random") {
                    unsigned args = 0;
                    if (!Take(L")")) {
                        do { if (++args > 3) Fail("random accepts 0, 1, 2 or 3 arguments"); Expression(p); } while (Take(L","));
                        Require(L")");
                    }
                    p.implicitRandom = p.implicitRandom || args == 0 || args == 2;
                    Emit(p, Op::random, static_cast<std::uint16_t>(args));
                    --expressionDepth_; return;
                }
                Op op; unsigned args;
                if (name == L"min") { op = Op::minimum; args = 2; }
                else if (name == L"max") { op = Op::maximum; args = 2; }
                else if (name == L"clamp") { op = Op::clamp; args = 3; }
                else if (name == L"abs") { op = Op::absolute; args = 1; }
                else if (name == L"floor") { op = Op::floor; args = 1; }
                else if (name == L"trunc") { op = Op::truncate; args = 1; }
                else if (name == L"f32") { op = Op::float32; args = 1; }
                else if (name == L"ceil") { op = Op::ceil; args = 1; }
                else if (name == L"round") { op = Op::round; args = 1; }
                else if (name == L"sqrt") { op = Op::sqrt; args = 1; }
                else if (name == L"pow") { op = Op::power; args = 2; }
                else if (name == L"hypot") { op = Op::hypot; args = 2; }
                else if (name == L"rgb") { op = Op::rgb; args = 3; }
                else if (name == L"fade") { op = Op::fadeColor; args = 2; }
                else if (name == L"red") { op = Op::red; args = 1; }
                else if (name == L"green") { op = Op::green; args = 1; }
                else if (name == L"blue") { op = Op::blue; args = 1; }
                else if (name == L"average") { op = Op::colorAverage; args = 1; }
                else Fail("unknown function");
                for (unsigned i = 0; i < args; ++i) { if (i) Require(L","); Expression(p); }
                Require(L")"); Emit(p, op);
            } else Constant(p, std::move(name)); // pogget.label/action identifiers are inert symbols.
        }
        --expressionDepth_;
    }
    void Unary(Property& p) {
        if (++expressionDepth_ > 64) Fail("expression nesting limit exceeded");
        if (Take(L"-")) { Unary(p); Emit(p, Op::negate); }
        else if (Take(L"+")) Unary(p);
        else if (Take(L"!")) { Unary(p); Emit(p, Op::logicalNot); }
        else Atom(p);
        --expressionDepth_;
    }
    void Product(Property& p) {
        Unary(p);
        for (;;) {
            if (Take(L"*")) { Unary(p); Emit(p, Op::multiply); }
            else if (Take(L"/")) { Unary(p); Emit(p, Op::divide); }
            else if (Take(L"%")) { Unary(p); Emit(p, Op::modulo); }
            else break;
        }
    }
    void Sum(Property& p) {
        Product(p);
        for (;;) {
            if (Take(L"+")) { Product(p); Emit(p, Op::add); }
            else if (Take(L"-")) { Product(p); Emit(p, Op::subtract); }
            else break;
        }
    }
    void Compare(Property& p) {
        Sum(p);
        for (;;) {
            Op op;
            if (Take(L"==")) op = Op::equal; else if (Take(L"!=")) op = Op::unequal;
            else if (Take(L"<=")) op = Op::lessEqual; else if (Take(L">=")) op = Op::greaterEqual;
            else if (Take(L"<")) op = Op::less; else if (Take(L">")) op = Op::greater;
            else break;
            Sum(p); Emit(p, op);
        }
    }
    void And(Property& p) { Compare(p); while (Take(L"&&")) { Compare(p); Emit(p, Op::logicalAnd); } }
    void Expression(Property& p) {
        if (++expressionDepth_ > 64) Fail("expression nesting limit exceeded");
        And(p); while (Take(L"||")) { And(p); Emit(p, Op::logicalOr); }
        if (Take(L"?")) { Expression(p); Require(L":"); Expression(p); Emit(p, Op::select); }
        --expressionDepth_;
    }
    Block ReadBlock(std::wstring name, std::wstring parent, unsigned depth);
public:
    explicit Compiler(std::wstring_view source) : source_(source) {}
    std::shared_ptr<Document> Parse();
    std::shared_ptr<const Document> Compile(std::shared_ptr<Document> syntax = {});
};
class Document {
    friend class Compiler;
    PathMap<std::size_t> index_;
public:
    std::vector<Block> components;
    std::vector<Property> properties;
    std::vector<TextPattern> patterns;
    std::vector<std::vector<std::size_t>> dependents;
    PathMap<std::vector<std::size_t>> inputDependents;
    // Mutable state belongs to an Instance. Documents keep only typed defaults.
    std::vector<std::size_t> stateVariables;
    PathMap<Value> interactionInputs;
    std::vector<std::size_t> implicitRandomProperties;
    std::wstring StatePath(std::wstring_view owner, std::wstring_view target) const {
        if (target.starts_with(L"state.")) return std::wstring(owner.substr(0, owner.find(L'.'))) + L"." + std::wstring(target);
        return std::wstring(target);
    }
    bool IsState(std::size_t id) const noexcept {
        return id < properties.size() && properties[id].stateVariable;
    }
    std::size_t Find(std::wstring_view path) const {
        const auto it = index_.find(path);
        return it == index_.end() ? std::wstring::npos : it->second;
    }
    const Block* FindBlock(std::wstring_view name) const {
        for (const auto& b : components) if (b.name == name) return &b;
        return nullptr;
    }
};
inline std::uint16_t Compiler::Pattern(std::wstring source, bool insensitive) {
    for (std::size_t i = 0; i < document_->patterns.size(); ++i)
        if (document_->patterns[i].Same(source,insensitive)) return static_cast<std::uint16_t>(i);
    if (document_->patterns.size() >= 128) Fail("matches pattern limit exceeded");
    try { document_->patterns.emplace_back(std::move(source),insensitive); }
    catch (const std::runtime_error& error) { Fail(error.what()); }
    return static_cast<std::uint16_t>(document_->patterns.size()-1);
}
inline Block Compiler::ReadBlock(std::wstring name, std::wstring parent, unsigned depth) {
    if (depth > 32 || ++blockCount_ > 4096) Fail("block limit exceeded");
    Block block; block.name = std::move(name); block.path = parent.empty() ? block.name : parent + L"." + block.name;
    Require(L"{"); std::unordered_map<std::wstring, bool> names;
    // Members are comma-separated. A trailing comma keeps generated presets readable
    // while still rejecting ambiguous whitespace-only member boundaries.
    Space();
    if (Take(L"}")) return block;
    for (;;) {
        if (at_ == source_.size()) Fail("unterminated block");
        auto key = Identifier();
        if (!names.emplace(key, true).second) Fail("duplicate member");
        Space();
        if (source_.substr(at_, 1) == L"{") block.children.push_back(ReadBlock(std::move(key), block.path, depth + 1));
        else {
            Require(L":"); Property property; property.path = block.path + L"." + key;
            Space(); property.sourceBegin = at_;
            Expression(property);
            property.sourceEnd = at_;
            if (document_->properties.size() >= 32768) Fail("property limit exceeded");
            const auto id = document_->properties.size();
            document_->index_.emplace(property.path, id);
            document_->properties.push_back(std::move(property)); block.properties.push_back(id);
        }
        Space();
        if (Take(L"}")) break;
        Require(L",");
        Space();
        if (Take(L"}")) break; // trailing comma is valid and keeps generated files readable.
    }
    return block;
}
inline std::shared_ptr<Document> Compiler::Parse() {
    if (source_.size() > 1024 * 1024) Fail("preset exceeds 1M character limit");
    at_ = expressionDepth_ = blockCount_ = 0;
    document_ = std::make_shared<Document>();
    if (!source_.empty() && source_[0] == 0xfeff) ++at_;
    while (true) {
        Space(); if (at_ == source_.size()) break;
        if (Take(L",") || Take(L";")) continue;
        auto name = Identifier();
        if (document_->FindBlock(name)) Fail("duplicate component");
        document_->components.push_back(ReadBlock(std::move(name), {}, 0));
    }
    return std::move(document_);
}
inline std::shared_ptr<const Document> Compiler::Compile(std::shared_ptr<Document> syntax) {
    document_ = syntax ? std::move(syntax) : Parse();
    PathMap<bool> viewPaths;
    std::vector<std::wstring> repeatPaths;
    for (const auto& component : document_->components) {
        if (const auto state = component.Find(L"state")) {
            if (!state->children.empty()) Fail("state contains literal variables only");
            for (const auto id : state->properties) {
                auto& p = document_->properties[id];
                if (p.code.size() == 2 && p.code[0].op == Op::constant && p.code[1].op == Op::negate && std::holds_alternative<double>(p.constants.front())) {
                    p.constants.front() = -std::get<double>(p.constants.front()); p.code.pop_back();
                }
                if (p.code.size() != 1 || p.code.front().op != Op::constant)
                    Fail("state defaults must be boolean, finite number or text literals");
                document_->stateVariables.push_back(id);
                p.stateVariable = true;
            }
        }
        if (const auto view = component.Find(L"view")) {
            const auto inputs = [&](const auto& recurse, const Block& block) -> void {
                viewPaths.emplace(block.path, true);
                if (block.Find(L"repeat")) repeatPaths.push_back(block.path);
                if (document_->Find(block.path + L".hovered") != std::wstring::npos || document_->Find(block.path + L".hoverProgress") != std::wstring::npos)
                    Fail("hovered and hoverProgress are read-only interaction inputs");
                for (const auto& child : block.children) if (!IsViewMetadata(child.name)) recurse(recurse, child);
            };
            inputs(inputs, *view);
        }
    }
    // ui.foo.value is a per-instance value whose initial value comes from default.
    for (const auto& p : document_->properties) {
        const auto ui = p.path.find(L".ui.");
        if (ui != std::wstring::npos && p.path.ends_with(L".default")) {
            auto alias = p.path.substr(0, p.path.size() - 7) + L"value";
            document_->index_.emplace(std::move(alias), document_->Find(p.path));
        }
    }
    for (auto& p : document_->properties) {
        p.randomKey = Vina::Random::Name(p.path);
        // Stack capacity depends on simultaneous operands, not code length.
        // Long left-associative formulas normally need only two slots.
        std::size_t stack = 0, peak = 0;
        for (const auto instruction : p.code) {
            const auto op = instruction.op;
            const std::size_t operands = op == Op::random ? instruction.argument : op == Op::constant || op == Op::reference ? 0 :
                op == Op::select || op == Op::clamp || op == Op::rgb ? 3 :
                op == Op::negate || op == Op::logicalNot || op >= Op::absolute ||
                (op >= Op::red && op <= Op::colorAverage) ? 1 : 2;
            if (stack < operands) Fail("invalid expression stack");
            stack = stack - operands + 1; peak = (std::max)(peak, stack);
        }
        if (stack != 1 || peak > 512) Fail("invalid expression stack");
        p.stackSize = static_cast<std::uint16_t>(peak);
        const auto componentEnd = p.path.find(L'.');
        const auto component = p.path.substr(0, componentEnd);
        auto block = p.path.substr(0, p.path.rfind(L'.'));
        if (block.ends_with(L".hover")) block.resize(block.size() - 6);
        for (auto& reference : p.references) {
            if (reference.starts_with(L"item.")) {
                if (RepeatInput(reference) < 0) Fail("unknown repeat item field");
                const auto scoped = std::any_of(repeatPaths.begin(), repeatPaths.end(), [&](const auto& path) {
                    return p.path.starts_with(path + L".") && !p.path.starts_with(path + L".repeat.");
                });
                if (!scoped) Fail("item fields require an enclosing repeated view");
            }
            if (reference.starts_with(L"self.")) {
                reference = block + L"." + reference.substr(5);
                if (reference.ends_with(L".value")) reference.resize(reference.size() - 6);
            } else if (reference.starts_with(L"parent.")) {
                const auto dot = block.rfind(L'.');
                if (dot == std::wstring::npos) Fail("parent reference unavailable");
                reference = block.substr(0, dot) + L"." + reference.substr(7);
                if (reference.ends_with(L".value")) reference.resize(reference.size() - 6);
            } else if (reference.starts_with(L"view.")) {
                reference = block + L"." + reference.substr(5);
                if (reference.ends_with(L".value")) reference.resize(reference.size() - 6);
            } else if (reference.starts_with(L"ui.") || reference.starts_with(L"vars.") || reference.starts_with(L"state.")) reference = component + L"." + reference;
            const auto id = document_->Find(reference);
            const auto dot = reference.rfind(L'.');
            if (dot != std::wstring::npos && viewPaths.contains(std::wstring_view(reference).substr(0, dot))) {
                const auto key = std::wstring_view(reference).substr(dot + 1);
                if (key == L"hovered") document_->interactionInputs.emplace(reference, false);
                else if (key == L"hoverProgress") document_->interactionInputs.emplace(reference, 0.0);
            }
            if (id == std::wstring::npos && RepeatInput(reference) < 0 && !reference.starts_with(L"pogget.") && !document_->interactionInputs.contains(reference)) Fail("unknown reference");
            if (id != std::wstring::npos && document_->interactionInputs.contains(reference)) Fail("hovered and hoverProgress are read-only interaction inputs");
            p.targets.push_back(id);
        }
    }
    document_->dependents.resize(document_->properties.size());
    for (std::size_t id = 0; id < document_->properties.size(); ++id) {
        const auto& property = document_->properties[id];
        if (property.implicitRandom) document_->implicitRandomProperties.push_back(id);
        for (std::size_t ref = 0; ref < property.references.size(); ++ref) {
            document_->inputDependents[property.references[ref]].push_back(id);
            if (property.targets[ref] != std::wstring::npos)
                document_->dependents[property.targets[ref]].push_back(id);
        }
    }
    std::vector<std::uint8_t> states(document_->properties.size());
    const auto visit = [&](const auto& recurse, std::size_t id, unsigned depth) -> void {
        if (states[id] == 1) Fail("cyclic reference");
        if (states[id] == 2) return;
        if (depth > 64) Fail("reference depth limit exceeded");
        states[id] = 1;
        for (const auto target : document_->properties[id].targets)
            if (target != std::wstring::npos) recurse(recurse, target, depth + 1);
        states[id] = 2;
    };
    for (std::size_t i = 0; i < states.size(); ++i) visit(visit, i, 0);
    return std::move(document_);
}

// UI-thread confined. Compiled Documents are immutable and shared by all boxes.
class Instance {
public:
    using Resolver = std::function<std::optional<Value>(std::wstring_view)>;
    struct RepeatItem {
        std::array<double, 5> values{}; // index, column, row, x, y in group-local DIP
        std::uint64_t key = 0;
    };
private:
    std::shared_ptr<const Document> document_;
    Resolver resolver_;
    std::vector<std::optional<Value>> cache_;
    PathMap<Value> overrides_;
    // Indexed reads normally have no property override. Avoid hashing the
    // full path on that hot path; flags also remain valid when copying an Instance.
    std::vector<bool> propertyOverrides_;
    std::vector<std::size_t> invalidation_;
    std::vector<std::uint64_t> propertyRevisions_;
    // Only unusually wide expressions use scratch storage. Depth isolates
    // recursive evaluations; growing the outer vector preserves inner buffers.
    std::vector<std::vector<Value>> expressionStacks_;
    std::uint64_t evaluations_ = 0;
    std::uint64_t revision_ = 1;
    std::uint64_t stateRevision_ = 1;
    std::uint64_t randomSeed_ = Vina::Random::NewSeed();
    RepeatItem repeatItem_;
    void MarkPropertyOverride(std::wstring_view name, bool present) {
        const auto id = document_->Find(name);
        // A ui.*.value alias resolves to a .default property but overrides
        // the alias alone. Reading .default must still return its declaration.
        if (id != std::wstring::npos && document_->properties[id].path == name) propertyOverrides_[id] = present;
    }
    void InvalidateInput(std::wstring_view name) {
        invalidation_.clear();
        const auto enqueue = [&](std::size_t id) {
            if (id != std::wstring::npos && propertyRevisions_[id] != revision_ + 1) {
                cache_[id].reset(); propertyRevisions_[id] = revision_ + 1; invalidation_.push_back(id);
            }
        };
        enqueue(document_->Find(name));
        const auto direct = document_->inputDependents.find(name);
        if (direct != document_->inputDependents.end()) for (const auto id : direct->second) enqueue(id);
        for (std::size_t next = 0; next < invalidation_.size(); ++next)
            for (const auto id : document_->dependents[invalidation_[next]]) enqueue(id);
    }
    Value Evaluate(std::size_t id, unsigned depth) {
        if (depth > 64) throw std::runtime_error("reference depth exceeded");
        if (cache_[id]) return *cache_[id];
        ++evaluations_;
        const auto& p = document_->properties[id];
        if (p.code.size() == 1 && p.code[0].op == Op::constant) {
            cache_[id] = p.constants[p.code[0].argument];
            return *cache_[id];
        }
        // Most properties are one literal/reference. A 512-Value array in every
        // recursive evaluation frame exhausted the Windows UI thread's stack
        // on otherwise legal reference chains. Keep ordinary evaluation inline
        // and reuse only larger expression stacks on the heap.
        std::array<Value, 8> inlineStack{};
        auto* stack = inlineStack.data();
        auto capacity = inlineStack.size();
        if (p.stackSize > capacity) {
            if (expressionStacks_.size() <= depth) expressionStacks_.resize(depth + 1);
            auto& scratch = expressionStacks_[depth];
            if (scratch.size() < p.stackSize) scratch.resize(p.stackSize);
            stack = scratch.data(); capacity = scratch.size();
        }
        std::size_t size = 0;
        std::uint64_t randomCall = 0;
        const auto pop = [&]() { if (!size) throw std::runtime_error("invalid expression stack"); return std::move(stack[--size]); };
        for (const auto instruction : p.code) {
            if (size > capacity || ((instruction.op == Op::constant || instruction.op == Op::reference) && size == capacity))
                throw std::runtime_error("expression stack limit exceeded");
            if (instruction.op == Op::constant) { stack[size++] = p.constants[instruction.argument]; continue; }
            if (instruction.op == Op::reference) {
                const auto& reference = p.references[instruction.argument];
                if (const auto field = RepeatInput(reference); field >= 0) {
                    stack[size++] = repeatItem_.values[static_cast<std::size_t>(field)]; continue;
                }
                const auto value = overrides_.find(reference);
                if (value != overrides_.end()) stack[size++] = value->second;
                else if (const auto input = document_->interactionInputs.find(reference); input != document_->interactionInputs.end()) stack[size++] = input->second;
                else if (resolver_) {
                    auto external = resolver_(reference);
                    if (external) stack[size++] = std::move(*external);
                    else if (p.targets[instruction.argument] != std::wstring::npos) stack[size++] = Evaluate(p.targets[instruction.argument], depth + 1);
                    else throw std::runtime_error("external reference unavailable");
                } else if (p.targets[instruction.argument] != std::wstring::npos) stack[size++] = Evaluate(p.targets[instruction.argument], depth + 1);
                else throw std::runtime_error("external reference unavailable");
                continue;
            }
            if (instruction.op == Op::random) {
                const auto args = instruction.argument;
                auto seed = args == 1 || args == 3 ? Vina::Random::Seed(Number(pop())) :
                    Vina::Random::Mix(randomSeed_ ^ repeatItem_.key ^ p.randomKey);
                // The instruction's bytecode position distinguishes calls in
                // one property without consuming shared random state.
                seed = args == 1 || args == 3 ? seed : Vina::Random::Mix(seed ^ randomCall++);
                if (args >= 2) { const auto high = Number(pop()), low = Number(pop()); stack[size++] = Vina::Random::Range(low, high, seed); }
                else stack[size++] = Vina::Random::Unit(seed);
                continue;
            }
            if (instruction.op == Op::select) {
                auto no = pop(); auto yes = pop(); const auto condition = Truth(pop());
                stack[size++] = condition ? std::move(yes) : std::move(no); continue;
            }
            if (instruction.op == Op::matches) {
                const auto value = pop(); const auto text = std::get_if<std::wstring>(&value);
                if (!text) throw std::runtime_error("matches requires text as its first argument");
                stack[size++] = document_->patterns.at(instruction.argument).Search(*text); continue;
            }
            if (instruction.op == Op::logicalNot) { auto v = pop(); stack[size++] = !Truth(v); continue; }
            if (instruction.op == Op::rgb) {
                const auto channel = [](const Value& value) {
                    const auto number = Number(value);
                    if (!std::isfinite(number)) throw std::runtime_error("non-finite color channel");
                    return static_cast<std::uint32_t>((std::clamp)(number, 0.0, 255.0));
                };
                const auto blue = channel(pop()), green = channel(pop()), red = channel(pop());
                stack[size++] = static_cast<double>(red | (green << 8) | (blue << 16)); continue;
            }
            if (instruction.op >= Op::red && instruction.op <= Op::colorAverage) {
                const auto number = Number(pop());
                if (!std::isfinite(number) || number < 0 || number > 0xffffff || std::floor(number) != number)
                    throw std::runtime_error("color requires a COLORREF integer");
                const auto color = static_cast<std::uint32_t>(number);
                const auto red = color & 255, green = (color >> 8) & 255, blue = (color >> 16) & 255;
                stack[size++] = static_cast<double>(instruction.op == Op::red ? red : instruction.op == Op::green ? green :
                    instruction.op == Op::blue ? blue : (red + green + blue) / 3); continue;
            }
            if (instruction.op >= Op::absolute || instruction.op == Op::negate) {
                auto n = Number(pop());
                switch (instruction.op) {
                case Op::absolute: n = std::abs(n); break; case Op::floor: n = std::floor(n); break;
                case Op::ceil: n = std::ceil(n); break; case Op::round: n = std::round(n); break;
                case Op::truncate: n = std::trunc(n); break;
                case Op::float32: n = static_cast<double>(static_cast<float>(n)); break;
                case Op::sqrt: n = std::sqrt(n); break; default: n = -n; break;
                }
                if (!std::isfinite(n)) throw std::runtime_error("non-finite expression result");
                stack[size++] = n; continue;
            }
            auto b = pop(); auto a = pop();
            if (instruction.op == Op::equal || instruction.op == Op::unequal) {
                const bool equal = a == b;
                stack[size++] = instruction.op == Op::equal ? equal : !equal; continue;
            }
            if (instruction.op == Op::logicalAnd || instruction.op == Op::logicalOr) {
                stack[size++] = instruction.op == Op::logicalAnd ? Truth(a) && Truth(b) : Truth(a) || Truth(b); continue;
            }
            if (instruction.op == Op::add && (std::holds_alternative<std::wstring>(a) || std::holds_alternative<std::wstring>(b))) {
                stack[size++] = Text(a) + Text(b); continue;
            }
            const auto x = Number(a), y = Number(b); double result = 0;
            switch (instruction.op) {
            case Op::add: result = x + y; break; case Op::subtract: result = x - y; break;
            case Op::multiply: result = x * y; break;
            case Op::divide: if (y == 0) throw std::runtime_error("division by zero"); result = x / y; break;
            case Op::modulo: if (y == 0) throw std::runtime_error("division by zero"); result = std::fmod(x, y); break;
            case Op::power: result = std::pow(x, y); break;
            case Op::hypot: result = std::hypot(x, y); break;
            case Op::less: stack[size++] = x < y; continue; case Op::greater: stack[size++] = x > y; continue;
            case Op::lessEqual: stack[size++] = x <= y; continue; case Op::greaterEqual: stack[size++] = x >= y; continue;
            case Op::minimum: result = (std::min)(x, y); break; case Op::maximum: result = (std::max)(x, y); break;
            case Op::clamp: { const auto value = Number(pop()); if (x > y) throw std::runtime_error("invalid clamp range"); result = (std::clamp)(value, x, y); break; }
            case Op::fadeColor: {
                if (x < 0 || x > 0xffffff || std::floor(x) != x || !std::isfinite(y) || std::abs(y) > 255)
                    throw std::runtime_error("invalid color or fade amount");
                const auto color = static_cast<std::uint32_t>(x);
                const auto red = color & 255, green = (color >> 8) & 255, blue = (color >> 16) & 255;
                const auto delta = static_cast<int>(y) * ((red + green + blue) / 3 > 128 ? -1 : 1);
                const auto channel = [delta](std::uint32_t value) { return static_cast<std::uint32_t>((std::clamp)(static_cast<int>(value) + delta, 0, 255)); };
                result = static_cast<double>(channel(red) | (channel(green) << 8) | (channel(blue) << 16)); break;
            }
            default: throw std::runtime_error("invalid expression instruction");
            }
            if (!std::isfinite(result)) throw std::runtime_error("non-finite expression result");
            stack[size++] = result;
        }
        if (size != 1) throw std::runtime_error("invalid expression stack");
        cache_[id] = std::move(stack[0]); return *cache_[id];
    }
public:
    explicit Instance(std::shared_ptr<const Document> document, Resolver resolver = {})
        : document_(std::move(document)), resolver_(std::move(resolver)), cache_(document_->properties.size()),
          propertyOverrides_(document_->properties.size()), propertyRevisions_(document_->properties.size(), 1) {
        invalidation_.reserve(cache_.size());
    }
    const std::shared_ptr<const Document>& Schema() const noexcept { return document_; }
    const RepeatItem& CurrentRepeatItem() const noexcept { return repeatItem_; }
    void SetRepeatItem(const RepeatItem& item) {
        constexpr std::array<std::wstring_view, 6> names{L"pogget.repeat.index", L"item.index", L"item.column", L"item.row", L"item.x", L"item.y"};
        bool changed = false;
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto field = i ? i - 1 : 0;
            if (repeatItem_.values[field] != item.values[field]) { InvalidateInput(names[i]); changed = true; }
        }
        if (repeatItem_.key != item.key) {
            // A synthetic input has no authored spelling and cannot be spoofed.
            for (const auto id : document_->implicitRandomProperties) InvalidateInput(document_->properties[id].path);
            changed = true;
        }
        repeatItem_ = item;
        if (changed) ++revision_;
    }
    class RepeatScope {
        Instance& instance_; RepeatItem saved_;
    public:
        explicit RepeatScope(Instance& instance) : instance_(instance), saved_(instance.CurrentRepeatItem()) {}
        RepeatScope(const RepeatScope&) = delete;
        RepeatScope& operator=(const RepeatScope&) = delete;
        ~RepeatScope() { instance_.SetRepeatItem(saved_); }
    };
    void CopyHostInputsFrom(const Instance& source) {
        randomSeed_ = source.randomSeed_;
        for (const auto id : document_->implicitRandomProperties) InvalidateInput(document_->properties[id].path);
        if (!document_->implicitRandomProperties.empty()) ++revision_;
        for (const auto& [name, value] : source.overrides_) if (name.starts_with(L"pogget.")) Set(name, value);
    }
    void CopyStateFrom(const Instance& source) {
        for (const auto id : document_->stateVariables) {
            const auto& p = document_->properties[id];
            const auto found = source.overrides_.find(p.path);
            if (found != source.overrides_.end() && found->second.index() == p.constants.front().index()) Set(p.path, found->second);
        }
        // Reload can change inherited defaults without changing the delta
        // source fingerprint. Invalidate outstanding state transactions too.
        stateRevision_ = source.stateRevision_ + 1;
    }
    void SetState(std::wstring_view path, Value value) {
        const auto id = document_->Find(path);
        if (!document_->IsState(id)) throw std::runtime_error("unknown state variable");
        if (value.index() != document_->properties[id].constants.front().index()) throw std::runtime_error("state variable type mismatch");
        if (const auto text = std::get_if<std::wstring>(&value); text && text->size() > 16384) throw std::runtime_error("state text exceeds 16384 characters");
        if (Require(path) == value) return;
        Set(path, std::move(value)); ++stateRevision_;
    }
    std::uint64_t StateRevision() const noexcept { return stateRevision_; }
    void ResetState(std::wstring_view path) {
        const auto id = document_->Find(path);
        if (!document_->IsState(id)) throw std::runtime_error("unknown state variable");
        const auto before = Require(path);
        Clear(path);
        if (Require(path) != before) ++stateRevision_;
    }
    void ToggleState(std::wstring_view path) {
        const auto value = Require(path);
        if (!std::holds_alternative<bool>(value)) throw std::runtime_error("toggle requires a declared boolean state variable");
        SetState(path, !std::get<bool>(value));
    }
    Value Input(std::wstring_view name, Value fallback = 0.0) const {
        if (const auto field = RepeatInput(name); field >= 0) return repeatItem_.values[static_cast<std::size_t>(field)];
        if (const auto found = overrides_.find(name); found != overrides_.end()) return found->second;
        if (resolver_) if (const auto value = resolver_(name)) return *value;
        return fallback;
    }
    std::uint64_t Evaluations() const noexcept { return evaluations_; }
    std::uint64_t Revision() const noexcept { return revision_; }
    std::uint64_t PropertyRevision(std::size_t id) const noexcept { return propertyRevisions_[id]; }
    void Invalidate() { for (auto& v : cache_) v.reset(); ++revision_; std::fill(propertyRevisions_.begin(), propertyRevisions_.end(), revision_); }
    void Set(std::wstring_view name, Value value) {
        if (const auto number = std::get_if<double>(&value); number && !std::isfinite(*number))
            throw std::runtime_error("non-finite input value");
        const auto it = overrides_.find(name);
        if (it != overrides_.end() && it->second == value) return;
        InvalidateInput(name);
        if (it != overrides_.end()) it->second = std::move(value);
        else overrides_.emplace(std::wstring(name), std::move(value));
        MarkPropertyOverride(name, true);
        ++revision_;
    }
    void Set(std::wstring_view name, const std::wstring& value) {
        if (const auto it = overrides_.find(name); it != overrides_.end())
            if (const auto text = std::get_if<std::wstring>(&it->second); text && *text == value) return;
        Set(name, Value(value));
    }
    void SetText(std::wstring_view name, std::wstring_view value) {
        if (const auto found = overrides_.find(name); found != overrides_.end())
            if (auto* current = std::get_if<std::wstring>(&found->second)) {
                if (*current == value) return;
                InvalidateInput(name); current->assign(value); ++revision_; return;
            }
        Set(name, Value(std::wstring(value)));
    }
    void Clear(std::wstring_view name) {
        const auto it = overrides_.find(name); if (it == overrides_.end()) return;
        InvalidateInput(name); MarkPropertyOverride(name, false); overrides_.erase(it); ++revision_;
    }
    // Rendering can stage a complete node before issuing any drawing calls.
    // Unlike Get, this strict accessor does not turn expression errors into a
    // partially rendered fallback. The caller retains its last valid snapshot.
    Value Require(std::wstring_view path, Value fallback = 0.0) {
        if (const auto field = RepeatInput(path); field >= 0) return repeatItem_.values[static_cast<std::size_t>(field)];
        if (const auto it = overrides_.find(path); it != overrides_.end()) return it->second;
        if (const auto it = document_->interactionInputs.find(path); it != document_->interactionInputs.end()) return it->second;
        const auto id = document_->Find(path);
        return id == std::wstring::npos ? std::move(fallback) : Evaluate(id, 0);
    }
    Value Require(std::size_t id, Value fallback = 0.0) {
        if (id == std::wstring::npos) return fallback;
        const auto& property = document_->properties.at(id);
        if (!propertyOverrides_[id]) return Evaluate(id, 0);
        const auto it = overrides_.find(property.path);
        return it == overrides_.end() ? Evaluate(id, 0) : it->second;
    }
    Value Get(std::wstring_view path, Value fallback = 0.0) {
        if (const auto field = RepeatInput(path); field >= 0) return repeatItem_.values[static_cast<std::size_t>(field)];
        if (const auto it = overrides_.find(path); it != overrides_.end()) return it->second;
        if (const auto it = document_->interactionInputs.find(path); it != document_->interactionInputs.end()) return it->second;
        const auto id = document_->Find(path);
        if (id == std::wstring::npos) return fallback;
        try { return Evaluate(id, 0); } catch (const std::exception&) { return fallback; }
    }
    double GetNumber(std::wstring_view path, double fallback = 0) {
        try { return Number(Get(path, fallback)); } catch (const std::exception&) { return fallback; }
    }
    std::wstring GetText(std::wstring_view path, std::wstring fallback = {}) { return Text(Get(path, std::move(fallback))); }
    // Strict transaction validation, including external inputs. Painting uses Get.
    void Validate() { for (std::size_t i = 0; i < cache_.size(); ++i) Evaluate(i, 0); }
};
} // namespace PoggetCore::Personalization
