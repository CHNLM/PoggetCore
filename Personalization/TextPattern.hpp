#pragma once
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace PoggetCore::Personalization {
// Thompson NFA: bounded storage and O(text length * states), without recursive
// backtracking. Compiled once into the shared immutable presentation document.
class TextPattern {
    static constexpr int Limit = 512;
    enum class Kind : std::uint8_t { character, any, ranges, split, jump, begin, end, boundary, accept };
    struct State { Kind kind; int next = -1, other = -1; wchar_t character = 0; bool negate = false; std::vector<std::pair<wchar_t,wchar_t>> ranges; };
    struct Patch { int state; bool other; };
    struct Fragment { int start; std::vector<Patch> exits; };
    std::wstring source_;
    bool insensitive_ = false;
    std::vector<State> states_;
    int start_ = -1;
    std::size_t at_ = 0;
    [[noreturn]] static void Fail() { throw std::runtime_error("invalid or unsupported matches pattern"); }
    static bool Word(wchar_t c) noexcept { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_'; }
    wchar_t Fold(wchar_t c) const noexcept { return insensitive_ && c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a'-L'A')) : c; }
    int Add(Kind kind) {
        if (states_.size() >= Limit) throw std::runtime_error("matches pattern exceeds 512 states");
        states_.push_back(State{kind}); return static_cast<int>(states_.size()-1);
    }
    void Connect(const std::vector<Patch>& exits, int target) {
        for (const auto patch : exits) (patch.other ? states_[patch.state].other : states_[patch.state].next) = target;
    }
    wchar_t Escape(State* ranges = nullptr) {
        if (at_ == source_.size()) Fail();
        const auto c = source_[at_++];
        if (c == L'n') return L'\n'; if (c == L'r') return L'\r'; if (c == L't') return L'\t';
        if (c == L'd' || c == L'w' || c == L's') {
            if (!ranges) Fail();
            if (c == L'd' || c == L'w') ranges->ranges.emplace_back(L'0',L'9');
            if (c == L'w') { ranges->ranges.emplace_back(L'a',L'z'); ranges->ranges.emplace_back(L'A',L'Z'); ranges->ranges.emplace_back(L'_',L'_'); }
            if (c == L's') { ranges->ranges.emplace_back(L'\t',L'\r'); ranges->ranges.emplace_back(L' ',L' '); }
            return 0;
        }
        if (Word(c)) Fail(); // No backreferences or silently ignored escapes.
        return c;
    }
    Fragment Atom(unsigned depth) {
        if (depth > 32 || at_ == source_.size()) Fail();
        const auto c = source_[at_++];
        if (c == L'(') {
            if (at_ < source_.size() && source_[at_] == L'?') Fail();
            auto part = Alternate(depth+1);
            if (at_ == source_.size() || source_[at_++] != L')') Fail();
            return part;
        }
        if (c == L')' || c == L'|' || c == L'*' || c == L'+' || c == L'?' || c == L'{' || c == L'}') Fail();
        const auto id = Add(c == L'.' ? Kind::any : c == L'^' ? Kind::begin : c == L'$' ? Kind::end : Kind::character);
        auto& state = states_[id]; state.character = c;
        if (c == L'[') {
            state.kind = Kind::ranges;
            if (at_ < source_.size() && source_[at_] == L'^') { state.negate = true; ++at_; }
            while (at_ < source_.size() && source_[at_] != L']') {
                auto low = source_[at_++];
                if (low == L'\\') {
                    const auto count = state.ranges.size(); low = Escape(&state);
                    if (state.ranges.size() != count) continue;
                }
                auto high = low;
                if (at_+1 < source_.size() && source_[at_] == L'-' && source_[at_+1] != L']') {
                    ++at_; high = source_[at_++]; if (high == L'\\') high = Escape();
                    if (low > high) Fail();
                }
                state.ranges.emplace_back(low,high);
            }
            if (state.ranges.empty() || at_ == source_.size() || source_[at_++] != L']') Fail();
        } else if (c == L'\\') {
            if (at_ < source_.size() && source_[at_] == L'b') { ++at_; state.kind = Kind::boundary; }
            else { state.kind = Kind::ranges; state.character = Escape(&state); if (state.ranges.empty()) state.kind = Kind::character; }
        }
        return {id,{{id,false}}};
    }
    Fragment Sequence(unsigned depth) {
        auto first = Add(Kind::jump); Fragment result{first,{{first,false}}};
        while (at_ < source_.size() && source_[at_] != L')' && source_[at_] != L'|') {
            auto part = Atom(depth);
            if (at_ < source_.size() && (source_[at_] == L'*' || source_[at_] == L'+' || source_[at_] == L'?')) {
                const auto quantifier = source_[at_++]; const auto split = Add(Kind::split); states_[split].next = part.start;
                if (quantifier == L'?') { part.exits.push_back({split,true}); part.start = split; }
                else { Connect(part.exits,split); part.exits = {{split,true}}; if (quantifier == L'*') part.start = split; }
            }
            Connect(result.exits,part.start); result.exits = std::move(part.exits);
        }
        return result;
    }
    Fragment Alternate(unsigned depth) {
        auto result = Sequence(depth);
        while (at_ < source_.size() && source_[at_] == L'|') {
            ++at_; auto right = Sequence(depth); const auto split = Add(Kind::split);
            states_[split].next = result.start; states_[split].other = right.start; result.start = split;
            result.exits.insert(result.exits.end(),right.exits.begin(),right.exits.end());
        }
        return result;
    }
    struct Set { std::array<int,Limit> states; std::bitset<Limit> seen; int size = 0; bool accepted = false; };
    void Closure(Set& set, int seed, std::wstring_view text, std::size_t pos) const noexcept {
        std::array<int,Limit> pending; int count = 0;
        const auto push = [&](int id) { if (id >= 0 && !set.seen.test(id)) { set.seen.set(id); pending[count++] = id; } };
        push(seed);
        while (count) {
            const auto id = pending[--count]; const auto& state = states_[id];
            switch (state.kind) {
            case Kind::split: push(state.other); [[fallthrough]];
            case Kind::jump: push(state.next); break;
            case Kind::begin: if (!pos) push(state.next); break;
            case Kind::end: if (pos == text.size()) push(state.next); break;
            case Kind::boundary: if ((pos && Word(text[pos-1])) != (pos < text.size() && Word(text[pos]))) push(state.next); break;
            case Kind::accept: set.accepted = true; break;
            default: set.states[set.size++] = id; break;
            }
        }
    }
public:
    TextPattern(std::wstring source, bool insensitive) : source_(std::move(source)), insensitive_(insensitive) {
        if (source_.size() > 512) throw std::runtime_error("matches pattern exceeds 512 characters");
        states_.reserve((std::min)(std::size_t(Limit),source_.size()*2+2));
        auto fragment = Alternate(0); if (at_ != source_.size()) Fail();
        const auto accept = Add(Kind::accept); Connect(fragment.exits,accept); start_ = fragment.start;
    }
    bool Same(std::wstring_view source, bool insensitive) const noexcept { return source_ == source && insensitive_ == insensitive; }
    bool Search(std::wstring_view text) const {
        if (text.size() > 32768) throw std::runtime_error("matches text exceeds 32768 characters");
        Set first,second; auto* current=&first; auto* next=&second;
        for (std::size_t pos = 0;; ++pos) {
            Closure(*current,start_,text,pos); if (current->accepted) return true;
            if (pos == text.size()) return false;
            next->seen.reset(); next->size=0; next->accepted=false; const auto c = text[pos];
            for (int i = 0; i < current->size; ++i) {
                const auto& state = states_[current->states[i]]; bool matched = false;
                if (state.kind == Kind::any) matched = c != L'\r' && c != L'\n';
                else if (state.kind == Kind::character) matched = Fold(c) == Fold(state.character);
                else {
                    const auto lower=Fold(c); const auto upper=insensitive_ && lower>=L'a' && lower<=L'z'?static_cast<wchar_t>(lower-32):lower;
                    for (const auto [low,high] : state.ranges) if ((c>=low && c<=high) || (insensitive_ && ((lower>=low && lower<=high) || (upper>=low && upper<=high)))) { matched = true; break; }
                    matched = matched != state.negate;
                }
                if (matched) Closure(*next,state.next,text,pos+1);
            }
            std::swap(current,next);
        }
    }
};
}
