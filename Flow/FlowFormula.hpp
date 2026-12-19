#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace PoggetCore::Flow {

    // Deliberately a numeric parser, never a script engine. References are
    // resolved as numbers so text values cannot inject operators or functions.
    class FlowFormula final {
    public:
        using Resolver = std::function<double(std::string_view)>;

        static double Evaluate(std::string_view source, Resolver resolver = {}) {
            if (source.empty() || source.size() > 4096)
                throw std::runtime_error("formula must contain 1 to 4096 bytes");
            FlowFormula parser(source, std::move(resolver));
            const auto value = parser.Expression();
            parser.Space();
            if (parser.position_ != source.size()) parser.Fail("unexpected formula token");
            return Finite(value);
        }

        static double Number(std::string_view text) {
            while (!text.empty() && IsSpace(text.front())) text.remove_prefix(1);
            while (!text.empty() && IsSpace(text.back())) text.remove_suffix(1);
            if (!text.empty() && text.front() == '+') text.remove_prefix(1);
            double value = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            if (text.empty() || result.ec != std::errc{} || result.ptr != text.data() + text.size())
                throw std::runtime_error("variable must contain a finite number");
            return Finite(value);
        }

        static std::string Format(double value) {
            value = Finite(value);
            if (value == 0) value = 0; // Normalize negative zero.
            char buffer[64];
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
            if (result.ec != std::errc{}) throw std::runtime_error("number formatting failed");
            return { buffer, result.ptr };
        }

    private:
        FlowFormula(std::string_view source, Resolver resolver)
            : source_(source), resolver_(std::move(resolver)) {}
        static bool IsSpace(char ch) { return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'; }
        static double Finite(double value) {
            if (!std::isfinite(value)) throw std::runtime_error("formula result is not finite");
            return value;
        }
        [[noreturn]] void Fail(const char* message) const {
            throw std::runtime_error(std::string(message) + " at byte " + std::to_string(position_ + 1));
        }
        void Space() { while (position_ < source_.size() && IsSpace(source_[position_])) ++position_; }
        bool Take(char ch) {
            Space();
            if (position_ == source_.size() || source_[position_] != ch) return false;
            ++position_;
            return true;
        }
        struct Depth {
            explicit Depth(FlowFormula& parser) : parser(parser) {
                if (++parser.depth_ > 64) parser.Fail("formula nesting limit exceeded");
            }
            ~Depth() { --parser.depth_; }
            FlowFormula& parser;
        };
        double Expression() {
            auto value = Product();
            for (;;) {
                if (Take('+')) value = Finite(value + Product());
                else if (Take('-')) value = Finite(value - Product());
                else return value;
            }
        }
        double Product() {
            auto value = Unary();
            for (;;) {
                if (Take('*')) value = Finite(value * Unary());
                else if (Take('/')) {
                    const auto divisor = Unary();
                    if (divisor == 0) Fail("division by zero");
                    value = Finite(value / divisor);
                }
                else if (Take('%')) {
                    const auto divisor = Unary();
                    if (divisor == 0) Fail("remainder by zero");
                    value = Finite(std::fmod(value, divisor));
                }
                else return value;
            }
        }
        double Unary() {
            Depth guard(*this);
            if (Take('+')) return Unary();
            if (Take('-')) return -Unary();
            auto value = Primary();
            if (Take('^')) value = Finite(std::pow(value, Unary()));
            return value;
        }
        double Primary() {
            Space();
            if (Take('(')) {
                const auto value = Expression();
                if (!Take(')')) Fail("expected closing parenthesis");
                return value;
            }
            if (source_.substr(position_, 2) == "${") {
                const auto start = position_ + 2;
                const auto end = source_.find('}', start);
                if (end == std::string_view::npos || end == start) Fail("invalid variable reference");
                const auto key = source_.substr(start, end - start);
                position_ = end + 1;
                if (!resolver_) Fail("variable resolver is unavailable");
                return Finite(resolver_(key));
            }
            const auto start = position_;
            while (position_ < source_.size() &&
                ((source_[position_] >= 'a' && source_[position_] <= 'z') || source_[position_] == '_')) ++position_;
            if (position_ != start) {
                const auto name = source_.substr(start, position_ - start);
                if (name == "pi") return std::acos(-1.0);
                if (name == "e") return std::exp(1.0);
                if (!Take('(')) Fail("expected function arguments");
                std::vector<double> arguments;
                do {
                    if (arguments.size() == 16) Fail("too many function arguments");
                    arguments.push_back(Expression());
                } while (Take(','));
                if (!Take(')')) Fail("expected closing parenthesis");
                const auto count = arguments.size();
                const auto a = arguments.front();
                if (count == 1) {
                    if (name == "abs") return std::abs(a);
                    if (name == "round") return std::round(a);
                    if (name == "floor") return std::floor(a);
                    if (name == "ceil") return std::ceil(a);
                    if (name == "sqrt") return Finite(std::sqrt(a));
                    if (name == "sin") return std::sin(a);
                    if (name == "cos") return std::cos(a);
                    if (name == "log") return Finite(std::log(a));
                }
                if (count >= 2 && name == "min") return *std::min_element(arguments.begin(), arguments.end());
                if (count >= 2 && name == "max") return *std::max_element(arguments.begin(), arguments.end());
                if (count == 2 && name == "pow") return Finite(std::pow(a, arguments[1]));
                if (count == 3 && name == "clamp") {
                    if (arguments[1] > arguments[2]) Fail("clamp bounds are reversed");
                    return (std::clamp)(a, arguments[1], arguments[2]);
                }
                Fail("unknown function or invalid argument count");
            }
            double value = 0;
            const auto result = std::from_chars(source_.data() + position_, source_.data() + source_.size(), value);
            if (result.ec != std::errc{} || result.ptr == source_.data() + position_) Fail("expected a number");
            position_ = static_cast<std::size_t>(result.ptr - source_.data());
            return Finite(value);
        }
        std::string_view source_;
        Resolver resolver_;
        std::size_t position_ = 0;
        unsigned depth_ = 0;
    };
}
