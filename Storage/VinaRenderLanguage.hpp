#pragma once

// Vina's render dialect is compiled independently from its data-storage dialect.
// A Program owns immutable syntax/bytecode; Instances only own values and dirty
// bits. Neither parsing, name lookup, nor allocation is needed for an idle frame.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace Vina::Render {
using Id = std::uint32_t;
inline constexpr Id InvalidId = (std::numeric_limits<Id>::max)();
using Value = std::variant<std::monostate, double, bool, std::string>;

struct Limits {
    std::size_t sourceBytes = 2 * 1024 * 1024;
    std::size_t nodes = 8192;
    std::size_t properties = 65536;
    std::size_t depth = 64;
    std::size_t expressionBytes = 8192;
    std::size_t expressionInstructions = 2048;
    std::size_t totalInstructions = 262144;
};

class Error final : public std::runtime_error {
public:
    Error(std::string message, std::size_t offset, std::string_view source)
        : std::runtime_error(Describe(message, offset, source)), offset(offset) {}
    std::size_t offset;
private:
    static std::string Describe(const std::string& message, std::size_t offset, std::string_view source) {
        offset = (std::min)(offset, source.size());
        std::size_t line = 1, column = 1;
        for (std::size_t i = 0; i < offset; ++i) {
            if (source[i] == '\n') { ++line; column = 1; }
            else ++column;
        }
        return message + " at " + std::to_string(line) + ":" + std::to_string(column);
    }
};

inline double Number(const Value& value) {
    if (const auto number = std::get_if<double>(&value)) return *number;
    if (const auto boolean = std::get_if<bool>(&value)) return *boolean ? 1.0 : 0.0;
    throw std::runtime_error("expected a number");
}
inline bool Boolean(const Value& value) {
    if (const auto boolean = std::get_if<bool>(&value)) return *boolean;
    if (const auto number = std::get_if<double>(&value)) return *number != 0;
    throw std::runtime_error("expected a boolean or number");
}
inline bool Finite(const Value& value) {
    const auto number = std::get_if<double>(&value);
    return !number || std::isfinite(*number);
}
inline std::string Text(const Value& value) {
    if (const auto string = std::get_if<std::string>(&value)) return *string;
    if (const auto boolean = std::get_if<bool>(&value)) return *boolean ? "true" : "false";
    if (const auto number = std::get_if<double>(&value)) {
        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), *number == 0 ? 0.0 : *number);
        if (result.ec == std::errc{}) return {buffer, result.ptr};
    }
    throw std::runtime_error("expected a value");
}

namespace Detail {
inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline bool NameStart(char c) {
    const auto byte = static_cast<unsigned char>(c);
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || byte >= 128;
}
inline bool NameChar(char c) { return NameStart(c) || (c >= '0' && c <= '9') || c == '-'; }
inline std::string_view Trim(std::string_view s) {
    while (!s.empty() && Space(s.front())) s.remove_prefix(1);
    while (!s.empty() && Space(s.back())) s.remove_suffix(1);
    return s;
}
inline bool ValidUtf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i++]);
        if (first == 0) return false;
        if (first < 0x80) continue;
        std::uint32_t code = 0, minimum = 0;
        unsigned remaining = 0;
        if (first >= 0xc2 && first <= 0xdf) { code = first & 31; minimum = 0x80; remaining = 1; }
        else if (first >= 0xe0 && first <= 0xef) { code = first & 15; minimum = 0x800; remaining = 2; }
        else if (first >= 0xf0 && first <= 0xf4) { code = first & 7; minimum = 0x10000; remaining = 3; }
        else return false;
        while (remaining--) {
            if (i == text.size()) return false;
            const auto byte = static_cast<unsigned char>(text[i++]);
            if ((byte & 0xc0) != 0x80) return false;
            code = (code << 6) | (byte & 63);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return false;
    }
    return true;
}
inline void AppendUtf8(std::string& out, std::uint32_t code) {
    if (code <= 0x7f) out += static_cast<char>(code);
    else if (code <= 0x7ff) {
        out += static_cast<char>(0xc0 | (code >> 6)); out += static_cast<char>(0x80 | (code & 63));
    } else if (code <= 0xffff) {
        out += static_cast<char>(0xe0 | (code >> 12)); out += static_cast<char>(0x80 | ((code >> 6) & 63));
        out += static_cast<char>(0x80 | (code & 63));
    } else {
        out += static_cast<char>(0xf0 | (code >> 18)); out += static_cast<char>(0x80 | ((code >> 12) & 63));
        out += static_cast<char>(0x80 | ((code >> 6) & 63)); out += static_cast<char>(0x80 | (code & 63));
    }
}
enum class Op : std::uint8_t {
    Constant, Property, Input, Negate, Not, Add, Subtract, Multiply, Divide, Modulo, Power,
    Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual, ToBoolean,
    Jump, JumpFalse, JumpTrue, Min, Max, Clamp, Abs, Floor, Ceil, Round, Lerp, Rgb
};
struct Instruction {
    Op op;
    Id argument = 0;
};
}

struct Node {
    std::string name, path;
    Id parent = InvalidId;
    std::vector<Id> children, properties;
};
struct Property {
    std::string name, path;
    Id node = InvalidId;
    std::size_t offset = 0;
    std::vector<Detail::Instruction> code;
    std::vector<Id> dependencies, dependents;
    bool synthetic = false;
};

class Compiler;
class Instance;
class Program final {
public:
    static std::shared_ptr<const Program> Compile(std::string source, Limits limits = {});
    const std::string& Source() const noexcept { return source_; }
    const std::vector<Node>& Nodes() const noexcept { return nodes_; }
    const std::vector<Id>& Roots() const noexcept { return roots_; }
    const std::vector<Property>& Properties() const noexcept { return properties_; }
    const std::vector<std::string>& Inputs() const noexcept { return inputs_; }
    Id FindNode(std::string_view path) const { return Find(nodePaths_, path); }
    Id FindProperty(std::string_view path) const { return Find(propertyPaths_, path); }
    Id FindInput(std::string_view path) const { return Find(inputPaths_, path); }
    const Value* Literal(Id property) const noexcept {
        if (property >= properties_.size()) return nullptr;
        const auto& code = properties_[property].code;
        return code.size() == 1 && code[0].op == Detail::Op::Constant ? &constants_[code[0].argument] : nullptr;
    }
private:
    friend class Compiler;
    friend class Instance;
    // Transparent lookup avoids constructing strings in event/render adapters.
    struct Hash {
        using is_transparent = void;
        std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
    };
    using Index = std::unordered_map<std::string, Id, Hash, std::equal_to<>>;
    static Id Find(const Index& index, std::string_view path) {
        const auto it = index.find(path); return it == index.end() ? InvalidId : it->second;
    }
    std::string source_;
    Limits limits_;
    std::vector<Node> nodes_;
    std::vector<Id> roots_, order_;
    std::vector<Property> properties_;
    std::vector<Value> constants_;
    std::vector<std::string> inputs_;
    std::vector<std::vector<Id>> inputConsumers_;
    Index nodePaths_, propertyPaths_, inputPaths_;
};

// Single-use compiler. Raw expressions and temporary dependency data disappear
// after compilation; shared Programs never retain parser or window objects.
class Compiler final {
public:
    Compiler(std::string source, Limits limits) : program_(new Program) {
        program_->source_ = std::move(source); program_->limits_ = limits;
        if (program_->source_.size() > limits.sourceBytes) Fail("source size limit exceeded", 0);
        if (!Detail::ValidUtf8(program_->source_)) Fail("source must be valid UTF-8 without NUL characters", 0);
    }
    std::shared_ptr<const Program> Run() {
        if (program_->source_.starts_with("\xef\xbb\xbf")) position_ = 3;
        ParseMembers(InvalidId, 0);
        if (program_->nodes_.empty()) Fail("expected a Vina object", 0);
        AddControlValues();
        for (Id i = 0; i < program_->properties_.size(); ++i) {
            Expression parser(*this, i, raw_[i]); parser.Run();
        }
        Order();
        return std::move(program_);
    }
private:
    std::shared_ptr<Program> program_;
    std::vector<std::string> raw_;
    std::size_t position_ = 0, instructionCount_ = 0;
    [[noreturn]] void Fail(const std::string& message, std::size_t at) const {
        throw Error(message, at, program_->source_);
    }
    char Peek() const { return position_ < program_->source_.size() ? program_->source_[position_] : '\0'; }
    void Space() {
        for (;;) {
            while (Detail::Space(Peek())) ++position_;
            const auto rest = std::string_view(program_->source_).substr(position_);
            if (rest.starts_with("//")) {
                while (Peek() && Peek() != '\n') ++position_;
            } else if (rest.starts_with("/*")) {
                const auto end = program_->source_.find("*/", position_ + 2);
                if (end == std::string::npos) Fail("unterminated comment", position_);
                position_ = end + 2;
            } else return;
        }
    }
    std::string Name() {
        Space();
        const auto start = position_;
        if (!Detail::NameStart(Peek())) Fail("expected a member name", position_);
        while (Detail::NameChar(Peek())) ++position_;
        return program_->source_.substr(start, position_ - start);
    }
    void ParseMembers(Id parent, std::size_t depth) {
        if (depth > program_->limits_.depth) Fail("object nesting limit exceeded", position_);
        for (;;) {
            Space();
            if (Peek() == ',' || Peek() == ';') { ++position_; Space(); }
            if (!Peek()) {
                if (parent != InvalidId) Fail("expected closing brace", position_);
                return;
            }
            if (Peek() == '}') {
                if (parent == InvalidId) Fail("unexpected closing brace", position_);
                ++position_; return;
            }
            const auto offset = position_;
            auto name = Name(); Space();
            const auto path = parent == InvalidId ? name : program_->nodes_[parent].path + "." + name;
            if (program_->nodePaths_.contains(path) || program_->propertyPaths_.contains(path))
                Fail("duplicate member '" + path + "'", offset);
            if (Peek() == '{') {
                ++position_;
                if (program_->nodes_.size() >= program_->limits_.nodes) Fail("object count limit exceeded", offset);
                const auto id = static_cast<Id>(program_->nodes_.size());
                program_->nodes_.push_back({std::move(name), path, parent, {}, {}});
                program_->nodePaths_.emplace(path, id);
                if (parent == InvalidId) program_->roots_.push_back(id);
                else program_->nodes_[parent].children.push_back(id);
                ParseMembers(id, depth + 1);
            } else {
                if (parent == InvalidId || Peek() != ':') Fail("expected '{' or ':'", position_);
                ++position_; const auto start = position_;
                ScanValue();
                const auto expression = Detail::Trim(std::string_view(program_->source_).substr(start, position_ - start));
                if (expression.empty()) Fail("expected a property value", start);
                if (expression.size() > program_->limits_.expressionBytes) Fail("expression size limit exceeded", start);
                AddProperty(parent, std::move(name), std::string(expression), start);
            }
        }
    }
    void ScanValue() {
        std::size_t parentheses = 0;
        bool quoted = false, escaped = false, reference = false;
        for (; position_ < program_->source_.size(); ++position_) {
            const auto ch = Peek();
            if (quoted) {
                if (escaped) escaped = false;
                else if (ch == '\\') escaped = true;
                else if (ch == '"') quoted = false;
                else if (ch == '\n' || ch == '\r') Fail("newline in string literal", position_);
            } else if (reference) {
                if (ch == '}') reference = false;
                else if (ch == '{' || ch == '\n') Fail("invalid variable reference", position_);
            } else if (ch == '"') quoted = true;
            else if (ch == '$' && position_ + 1 < program_->source_.size() && program_->source_[position_ + 1] == '{') {
                reference = true; ++position_;
            } else if (ch == '(') ++parentheses;
            else if (ch == ')') {
                if (!parentheses) Fail("unexpected closing parenthesis", position_);
                --parentheses;
            } else if (ch == '}' || ((ch == ',' || ch == ';' || ch == '\n' || ch == '\r') && !parentheses)) break;
            else if (ch == '/' && position_ + 1 < program_->source_.size() &&
                (program_->source_[position_ + 1] == '/' || program_->source_[position_ + 1] == '*') && !parentheses) break;
        }
        if (quoted || reference || parentheses) Fail("unterminated property expression", position_);
    }
    Id AddProperty(Id node, std::string name, std::string raw, std::size_t offset, bool synthetic = false) {
        if (program_->properties_.size() >= program_->limits_.properties) Fail("property count limit exceeded", offset);
        const auto id = static_cast<Id>(program_->properties_.size());
        const auto path = program_->nodes_[node].path + "." + name;
        program_->properties_.push_back({std::move(name), path, node, offset, {}, {}, {}, synthetic});
        program_->nodes_[node].properties.push_back(id);
        program_->propertyPaths_.emplace(path, id); raw_.push_back(std::move(raw));
        return id;
    }
    void AddControlValues() {
        for (Id node = 0; node < program_->nodes_.size(); ++node) {
            const auto& entry = program_->nodes_[node];
            if (entry.parent == InvalidId || program_->nodes_[entry.parent].name != "ui") continue;
            if (program_->FindProperty(entry.path + ".value") != InvalidId) continue;
            if (program_->FindNode(entry.path + ".value") != InvalidId)
                Fail("control value must be a property", 0);
            const auto initial = program_->FindProperty(entry.path + ".default");
            const auto binding = program_->FindProperty(entry.path + ".bind");
            if (initial == InvalidId && binding == InvalidId) continue;
            // Symbolic bindings read host inputs. Quoted storage-field names
            // retain the default until the host restores them via Override.
            auto raw = initial != InvalidId ? "${" + entry.path + ".default}" : "0";
            if (binding != InvalidId) {
                const auto symbol = Detail::Trim(raw_[binding]);
                if (symbol.starts_with("pogget.setting.")) raw = "${" + std::string(symbol) + "}";
                else if (symbol.size() < 2 || symbol.front() != '"' || symbol.back() != '"')
                    Fail("bind must name a pogget.setting or a quoted storage field", program_->properties_[binding].offset);
            }
            AddProperty(node, "value", std::move(raw), initial != InvalidId ? program_->properties_[initial].offset : 0, true);
        }
    }
    Id Resolve(std::string key, Id property) {
        const auto& entry = program_->properties_[property];
        const auto find = [&](const std::string& path) {
            auto id = program_->FindProperty(path);
            if (id == InvalidId && path.ends_with(".value")) id = program_->FindProperty(std::string_view(path).substr(0, path.size() - 6));
            return id;
        };
        if (key.starts_with("self.")) {
            auto node = entry.node;
            if (program_->nodes_[node].name == "hover") node = program_->nodes_[node].parent;
            if (node != InvalidId) return find(program_->nodes_[node].path + key.substr(4));
            return InvalidId;
        }
        if (key.starts_with("ui.") || key.starts_with("vars.") || key.starts_with("variables.")) {
            for (auto node = entry.node; node != InvalidId; node = program_->nodes_[node].parent) {
                const auto id = find(program_->nodes_[node].path + "." + key);
                if (id != InvalidId) return id;
            }
        }
        return find(key);
    }
    Id Input(const std::string& key, Id consumer) {
        auto id = program_->FindInput(key);
        if (id == InvalidId) {
            id = static_cast<Id>(program_->inputs_.size());
            program_->inputs_.push_back(key); program_->inputPaths_.emplace(key, id);
            program_->inputConsumers_.emplace_back();
        }
        auto& consumers = program_->inputConsumers_[id];
        if (std::find(consumers.begin(), consumers.end(), consumer) == consumers.end()) consumers.push_back(consumer);
        return id;
    }
    void Order() {
        std::vector<std::size_t> remaining(program_->properties_.size());
        for (Id i = 0; i < program_->properties_.size(); ++i) {
            const auto& deps = program_->properties_[i].dependencies; remaining[i] = deps.size();
            for (const auto dependency : deps) program_->properties_[dependency].dependents.push_back(i);
            if (deps.empty()) program_->order_.push_back(i);
        }
        for (std::size_t i = 0; i < program_->order_.size(); ++i) {
            for (const auto dependent : program_->properties_[program_->order_[i]].dependents)
                if (--remaining[dependent] == 0) program_->order_.push_back(dependent);
        }
        if (program_->order_.size() != program_->properties_.size()) {
            for (Id i = 0; i < remaining.size(); ++i)
                if (remaining[i]) Fail("cyclic reference involving '" + program_->properties_[i].path + "'", program_->properties_[i].offset);
        }
    }

    class Expression final {
    public:
        Expression(Compiler& owner, Id property, std::string_view text) : owner_(owner), property_(property), text_(text) {}
        void Run() {
            Conditional(); Space();
            if (position_ != text_.size()) Fail("unexpected expression token");
        }
    private:
        Compiler& owner_;
        Id property_;
        std::string_view text_;
        std::size_t position_ = 0, depth_ = 0;
        using Op = Detail::Op;
        auto& Code() { return owner_.program_->properties_[property_].code; }
        [[noreturn]] void Fail(const std::string& message) const {
            owner_.Fail(message, owner_.program_->properties_[property_].offset + position_);
        }
        struct Depth {
            Expression& parser;
            explicit Depth(Expression& parser) : parser(parser) {
                if (++parser.depth_ > parser.owner_.program_->limits_.depth) parser.Fail("expression nesting limit exceeded");
            }
            ~Depth() { --parser.depth_; }
        };
        void Space() { while (position_ < text_.size() && Detail::Space(text_[position_])) ++position_; }
        bool Take(std::string_view token) {
            Space(); if (text_.substr(position_, token.size()) != token) return false;
            position_ += token.size(); return true;
        }
        Id Emit(Op op, Id argument = 0) {
            auto& code = Code();
            if (code.size() >= owner_.program_->limits_.expressionInstructions ||
                ++owner_.instructionCount_ > owner_.program_->limits_.totalInstructions) Fail("instruction count limit exceeded");
            const auto id = static_cast<Id>(code.size()); code.push_back({op, argument}); return id;
        }
        void Constant(Value value) {
            const auto id = static_cast<Id>(owner_.program_->constants_.size());
            owner_.program_->constants_.push_back(std::move(value)); Emit(Op::Constant, id);
        }
        void Reference(const std::string& key) {
            const auto dependency = owner_.Resolve(key, property_);
            if (dependency != InvalidId) {
                auto& deps = owner_.program_->properties_[property_].dependencies;
                if (std::find(deps.begin(), deps.end(), dependency) == deps.end()) deps.push_back(dependency);
                Emit(Op::Property, dependency);
            } else if (key.starts_with("pogget.") || key.starts_with("container.") ||
                key.starts_with("parent.") || key.starts_with("panel.") || key.starts_with("theme.")) {
                if (key.starts_with("pogget.action.")) Constant(key);
                else Emit(Op::Input, owner_.Input(key, property_));
            } else Fail("unknown reference '" + key + "'");
        }
        void Conditional() {
            Depth guard(*this); Or();
            if (Take("?")) {
                const auto alternate = Emit(Op::JumpFalse); Conditional();
                if (!Take(":")) Fail("expected ':' in conditional");
                const auto end = Emit(Op::Jump); Code()[alternate].argument = static_cast<Id>(Code().size());
                Conditional(); Code()[end].argument = static_cast<Id>(Code().size());
            }
        }
        void Or() {
            And();
            while (Take("||")) {
                const auto yes = Emit(Op::JumpTrue); And(); Emit(Op::ToBoolean);
                const auto end = Emit(Op::Jump); Code()[yes].argument = static_cast<Id>(Code().size());
                Constant(true); Code()[end].argument = static_cast<Id>(Code().size());
            }
        }
        void And() {
            Compare();
            while (Take("&&")) {
                const auto no = Emit(Op::JumpFalse); Compare(); Emit(Op::ToBoolean);
                const auto end = Emit(Op::Jump); Code()[no].argument = static_cast<Id>(Code().size());
                Constant(false); Code()[end].argument = static_cast<Id>(Code().size());
            }
        }
        void Compare() {
            Sum();
            for (;;) {
                if (Take("==")) { Sum(); Emit(Op::Equal); }
                else if (Take("!=")) { Sum(); Emit(Op::NotEqual); }
                else if (Take("<=")) { Sum(); Emit(Op::LessEqual); }
                else if (Take(">=")) { Sum(); Emit(Op::GreaterEqual); }
                else if (Take("<")) { Sum(); Emit(Op::Less); }
                else if (Take(">")) { Sum(); Emit(Op::Greater); }
                else return;
            }
        }
        void Sum() {
            Product();
            for (;;) {
                if (Take("+")) { Product(); Emit(Op::Add); }
                else if (Take("-")) { Product(); Emit(Op::Subtract); }
                else return;
            }
        }
        void Product() {
            Unary();
            for (;;) {
                if (Take("*")) { Unary(); Emit(Op::Multiply); }
                else if (Take("/")) { Unary(); Emit(Op::Divide); }
                else if (Take("%")) { Unary(); Emit(Op::Modulo); }
                else return;
            }
        }
        void Unary() {
            Depth guard(*this);
            if (Take("+")) Unary();
            else if (Take("-")) { Unary(); Emit(Op::Negate); }
            else if (Take("!")) { Unary(); Emit(Op::Not); }
            else { Primary(); if (Take("^")) { Unary(); Emit(Op::Power); } }
        }
        unsigned Hex4() {
            unsigned result = 0;
            for (int i = 0; i < 4; ++i) {
                if (position_ == text_.size()) Fail("incomplete Unicode escape");
                const char c = text_[position_++];
                const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                    c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                if (digit < 0) Fail("invalid Unicode escape");
                result = result * 16 + static_cast<unsigned>(digit);
            }
            return result;
        }
        std::string String() {
            std::string result;
            while (position_ < text_.size()) {
                const char c = text_[position_++];
                if (c == '"') return result;
                if (static_cast<unsigned char>(c) < 32) Fail("control character in string");
                if (c != '\\') { result += c; continue; }
                if (position_ == text_.size()) break;
                const auto escaped = text_[position_++];
                switch (escaped) {
                case '"': case '\\': case '/': result += escaped; break;
                case 'n': result += '\n'; break;
                case 'r': result += '\r'; break;
                case 't': result += '\t'; break;
                case 'u': {
                    auto code = Hex4();
                    if (code >= 0xd800 && code <= 0xdbff) {
                        if (text_.substr(position_, 2) != "\\u") Fail("missing low surrogate");
                        position_ += 2;
                        const auto low = Hex4();
                        if (low < 0xdc00 || low > 0xdfff) Fail("invalid low surrogate");
                        code = 0x10000 + (code - 0xd800) * 1024 + low - 0xdc00;
                    } else if (code >= 0xdc00 && code <= 0xdfff) Fail("unexpected low surrogate");
                    Detail::AppendUtf8(result, code); break;
                }
                default: Fail("invalid string escape");
                }
            }
            Fail("unterminated string");
        }
        void Function(const std::string& name) {
            std::size_t arguments = 0;
            if (!Take(")")) {
                do { Conditional(); ++arguments; } while (Take(","));
                if (!Take(")")) Fail("expected closing parenthesis");
            }
            const auto emit = [&](Op op, std::size_t required) {
                if (arguments != required) Fail("wrong argument count for '" + name + "'");
                Emit(op);
            };
            if (name == "min") emit(Op::Min, 2);
            else if (name == "max") emit(Op::Max, 2);
            else if (name == "clamp") emit(Op::Clamp, 3);
            else if (name == "abs") emit(Op::Abs, 1);
            else if (name == "floor") emit(Op::Floor, 1);
            else if (name == "ceil") emit(Op::Ceil, 1);
            else if (name == "round") emit(Op::Round, 1);
            else if (name == "lerp") emit(Op::Lerp, 3);
            else if (name == "rgb") emit(Op::Rgb, 3);
            else Fail("unknown function '" + name + "'");
        }
        void Primary() {
            Space();
            if (Take("(")) { Conditional(); if (!Take(")")) Fail("expected closing parenthesis"); return; }
            if (Take("\"")) { Constant(String()); return; }
            if (Take("${")) {
                const auto end = text_.find('}', position_);
                if (end == std::string_view::npos) Fail("unterminated reference");
                const auto key = Detail::Trim(text_.substr(position_, end - position_));
                if (key.empty()) Fail("empty reference");
                position_ = end + 1; Reference(std::string(key)); return;
            }
            if (position_ == text_.size()) Fail("expected an expression");
            const auto first = text_[position_];
            if ((first >= '0' && first <= '9') || first == '.') {
                double value = 0;
                const auto begin = text_.data() + position_;
                const auto result = std::from_chars(begin, text_.data() + text_.size(), value);
                if (result.ec != std::errc{} || result.ptr == begin || !std::isfinite(value)) Fail("invalid finite number");
                position_ = static_cast<std::size_t>(result.ptr - text_.data());
                if (text_.substr(position_, 2) == "ms") { position_ += 2; value /= 1000.0; }
                Constant(value); return;
            }
            if (!Detail::NameStart(first)) Fail("expected an expression");
            const auto start = position_;
            // Dashes are allowed in object names, but subtraction in an
            // expression must not be swallowed as part of an identifier.
            while (position_ < text_.size() && (Detail::NameStart(text_[position_]) ||
                (text_[position_] >= '0' && text_[position_] <= '9') || text_[position_] == '.')) ++position_;
            const std::string name(text_.substr(start, position_ - start));
            if (Take("(")) Function(name);
            else if (name == "true" || name == "false") Constant(name == "true");
            else if (name.starts_with("pogget.label.")) Reference(name);
            else Constant(name);
        }
    };
};

inline std::shared_ptr<const Program> Program::Compile(std::string source, Limits limits) {
    return Compiler(std::move(source), limits).Run();
}

class Instance final {
public:
    explicit Instance(std::shared_ptr<const Program> program) : program_(std::move(program)) {
        if (!program_) throw std::invalid_argument("Vina Instance requires a Program");
        const auto size = program_->properties_.size();
        values_.resize(size); staged_.resize(size); overrides_.resize(size);
        overridden_.resize(size); dirty_.assign(size, true); dirtyCount_ = size;
        inputs_.resize(program_->inputs_.size()); queue_.reserve(size);
    }
    const std::shared_ptr<const Program>& SharedProgram() const noexcept { return program_; }
    const Value& Get(Id property) const { return values_.at(property); }
    const Value& Get(std::string_view path) const { return Get(program_->FindProperty(path)); }
    std::uint64_t Revision() const noexcept { return revision_; }
    std::uint64_t Evaluations() const noexcept { return evaluations_; }
    bool SetInput(Id input, Value value) {
        if (input >= inputs_.size()) throw std::out_of_range("unknown Vina input");
        Validate(value);
        if (inputs_[input] == value) return false;
        inputs_[input] = std::move(value);
        for (const auto consumer : program_->inputConsumers_[input]) Invalidate(consumer);
        return true;
    }
    bool SetInput(std::string_view path, Value value) { return SetInput(program_->FindInput(path), std::move(value)); }
    bool Override(Id property, Value value) {
        if (property >= values_.size()) throw std::out_of_range("unknown Vina property");
        Validate(value);
        if (overridden_[property] && overrides_[property] == value) return false;
        overrides_[property] = std::move(value); overridden_[property] = true; Invalidate(property); return true;
    }
    void ClearOverride(Id property) {
        if (property >= values_.size()) throw std::out_of_range("unknown Vina property");
        if (overridden_[property]) { overridden_[property] = false; overrides_[property] = {}; Invalidate(property); }
    }
    // Strong transaction boundary: a typo, missing input, invalid type or divide
    // by zero leaves every last-good output intact. The host keeps rendering it.
    bool Evaluate(std::string* error = nullptr) {
        if (error) error->clear();
        if (!dirtyCount_) return true;
        Id current = InvalidId;
        try {
            for (const auto property : program_->order_) {
                if (!dirty_[property]) continue;
                current = property;
                staged_[property] = overridden_[property] ? overrides_[property] : Execute(program_->properties_[property]);
                Validate(staged_[property]); ++evaluations_;
            }
        } catch (const std::exception& failure) {
            if (error) *error = (current == InvalidId ? std::string{} : program_->properties_[current].path + ": ") + failure.what();
            return false;
        }
        bool changed = false;
        for (const auto property : program_->order_) {
            if (!dirty_[property]) continue;
            if (values_[property] != staged_[property]) { values_[property].swap(staged_[property]); changed = true; }
            dirty_[property] = false;
        }
        dirtyCount_ = 0;
        if (changed) ++revision_;
        return true;
    }
private:
    std::shared_ptr<const Program> program_;
    std::vector<Value> values_, staged_, inputs_, overrides_;
    std::vector<std::uint8_t> dirty_, overridden_;
    std::vector<Id> queue_;
    std::size_t dirtyCount_ = 0;
    std::uint64_t revision_ = 0, evaluations_ = 0;
    static void Validate(const Value& value) {
        if (!Finite(value)) throw std::runtime_error("non-finite Vina value");
        if (const auto text = std::get_if<std::string>(&value); text && text->size() > 1024 * 1024)
            throw std::runtime_error("Vina text size limit exceeded");
    }
    void Invalidate(Id property) {
        if (dirty_[property]) return;
        queue_.clear(); queue_.push_back(property); dirty_[property] = true; ++dirtyCount_;
        for (std::size_t i = 0; i < queue_.size(); ++i) {
            for (const auto dependent : program_->properties_[queue_[i]].dependents) {
                if (!dirty_[dependent]) { dirty_[dependent] = true; ++dirtyCount_; queue_.push_back(dependent); }
            }
        }
    }
    Value Execute(const Property& property) const {
        using Op = Detail::Op;
        std::array<Value, 128> stack;
        std::size_t size = 0;
        const auto push = [&](Value value) {
            if (size == stack.size()) throw std::runtime_error("expression stack limit exceeded");
            Validate(value); stack[size++] = std::move(value);
        };
        const auto pop = [&]() -> Value {
            if (!size) throw std::runtime_error("invalid expression stack");
            return std::move(stack[--size]);
        };
        const auto number = [&]() { return Number(pop()); };
        for (std::size_t pc = 0; pc < property.code.size(); ++pc) {
            const auto instruction = property.code[pc];
            const auto op = instruction.op;
            switch (op) {
            case Op::Constant: push(program_->constants_[instruction.argument]); break;
            case Op::Property: push(dirty_[instruction.argument] ? staged_[instruction.argument] : values_[instruction.argument]); break;
            case Op::Input:
                if (std::holds_alternative<std::monostate>(inputs_[instruction.argument]))
                    throw std::runtime_error("missing input '" + program_->inputs_[instruction.argument] + "'");
                push(inputs_[instruction.argument]); break;
            case Op::Negate: push(-number()); break;
            case Op::Not: push(!Boolean(pop())); break;
            case Op::ToBoolean: push(Boolean(pop())); break;
            case Op::Jump: pc = instruction.argument - 1; break;
            case Op::JumpFalse: if (!Boolean(pop())) pc = instruction.argument - 1; break;
            case Op::JumpTrue: if (Boolean(pop())) pc = instruction.argument - 1; break;
            case Op::Abs: push(std::abs(number())); break;
            case Op::Floor: push(std::floor(number())); break;
            case Op::Ceil: push(std::ceil(number())); break;
            case Op::Round: push(std::round(number())); break;
            case Op::Add: {
                auto right = pop(), left = pop();
                if (std::holds_alternative<std::string>(left) || std::holds_alternative<std::string>(right)) push(Text(left) + Text(right));
                else push(Number(left) + Number(right)); break;
            }
            case Op::Equal: case Op::NotEqual: {
                auto right = pop(), left = pop();
                const bool equal = left == right || (!std::holds_alternative<std::string>(left) &&
                    !std::holds_alternative<std::string>(right) && Number(left) == Number(right));
                push(op == Op::Equal ? equal : !equal); break;
            }
            case Op::Clamp: case Op::Lerp: case Op::Rgb: {
                const auto c = number(), b = number(), a = number();
                if (op == Op::Clamp) {
                    if (b > c) throw std::runtime_error("clamp lower bound exceeds upper bound");
                    push((std::clamp)(a, b, c));
                } else if (op == Op::Lerp) push(a + (b - a) * c);
                else {
                    const auto channel = [](double v) { return static_cast<std::uint32_t>(std::round((std::clamp)(v, 0.0, 255.0))); };
                    push(static_cast<double>(channel(a) | (channel(b) << 8) | (channel(c) << 16)));
                }
                break;
            }
            default: {
                const auto b = number(), a = number();
                switch (op) {
                case Op::Subtract: push(a - b); break;
                case Op::Multiply: push(a * b); break;
                case Op::Divide: if (b == 0) throw std::runtime_error("division by zero"); push(a / b); break;
                case Op::Modulo: if (b == 0) throw std::runtime_error("remainder by zero"); push(std::fmod(a, b)); break;
                case Op::Power: push(std::pow(a, b)); break;
                case Op::Less: push(a < b); break;
                case Op::LessEqual: push(a <= b); break;
                case Op::Greater: push(a > b); break;
                case Op::GreaterEqual: push(a >= b); break;
                case Op::Min: push((std::min)(a, b)); break;
                case Op::Max: push((std::max)(a, b)); break;
                default: throw std::runtime_error("invalid Vina instruction");
                }
            }
            }
        }
        if (size != 1) throw std::runtime_error("invalid expression result");
        return pop();
    }
};
} // namespace Vina::Render
