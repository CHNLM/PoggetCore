#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace PoggetCore::Flow::References {
    struct Span {
        std::size_t start = 0;
        std::size_t length = 0;
        std::size_t End() const noexcept { return start + length; }
    };

    // Preserve source offsets: layout, hit testing and editing use the same spans.
    template<class Character>
    std::vector<Span> Parse(std::basic_string_view<Character> text) {
        std::vector<Span> spans;
        for (std::size_t i = 0; i + 1 < text.size(); ++i) {
            if (text[i] != '$' || text[i + 1] != '{') continue;
            const auto start = i;
            for (i += 2; i < text.size(); ++i) {
                if (text[i] == '}') {
                    spans.push_back({ start, i - start + 1 });
                    break;
                }
                if (text[i] == '$' || text[i] == '{' || text[i] == '\r' || text[i] == '\n') {
                    --i;
                    break;
                }
            }
        }
        return spans;
    }

    // Treat references as one unit for arrow navigation, including Shift/Ctrl.
    // Mouse/vertical navigation may leave the caret inside a reference; moving
    // horizontally then exits through the corresponding boundary.
    inline std::size_t ArrowPosition(std::wstring_view text, std::size_t from,
        std::size_t target) {
        from = (std::min)(from, text.size());
        target = (std::min)(target, text.size());
        if (from == target) return target;
        const bool right = target > from;
        const auto spans = Parse(text);
        for (const auto& span : spans) {
            if ((right && from >= span.start && from < span.End()) ||
                (!right && from > span.start && from <= span.End()))
                return right ? span.End() : span.start;
        }
        for (const auto& span : spans) {
            if (target > span.start && target < span.End())
                return right ? span.End() : span.start;
        }
        return target;
    }

    inline Span EditRange(std::wstring_view text, std::size_t start,
        std::size_t length, std::wstring_view replacement) {
        start = (std::min)(start, text.size());
        auto end = start + (std::min)(length, text.size() - start);
        const auto originalStart = start;
        const auto originalEnd = end;
        for (const auto& span : Parse(text)) {
            const bool touchesMarker = length != 0 &&
                ((originalStart < span.start + 2 && originalEnd > span.start) ||
                 (originalStart < span.End() && originalEnd > span.End() - 1));
            const bool splitsOpening = length == 0 && originalStart == span.start + 1;
            const bool invalidContent = originalStart > span.start && originalStart < span.End() &&
                replacement.find_first_of(L"${}\r\n") != std::wstring_view::npos;
            if (touchesMarker || splitsOpening || invalidContent) {
                start = (std::min)(start, span.start);
                end = (std::max)(end, span.End());
            }
        }
        return { start, end - start };
    }
}
