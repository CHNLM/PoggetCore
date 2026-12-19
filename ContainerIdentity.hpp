#pragma once

#include <string_view>

namespace PoggetCore {

    // A new ID also names a managed sync directory on Windows. Keep it a
    // portable single path component; existing/restored IDs are unaffected.
    template<class Char>
    constexpr bool IsValidNewContainerId(std::basic_string_view<Char> id) noexcept {
        if (id.empty() || id.size() > 64) return false;
        const auto upper = [](Char ch) {
            return ch >= 'a' && ch <= 'z' ? static_cast<Char>(ch - 'a' + 'A') : ch;
        };
        for (const auto ch : id)
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
        const auto equals = [&](std::string_view reserved) {
            if (id.size() != reserved.size()) return false;
            for (std::size_t i = 0; i < id.size(); ++i)
                if (upper(id[i]) != reserved[i]) return false;
            return true;
        };
        if (equals("NULL") || equals("CON") || equals("PRN") || equals("AUX") || equals("NUL") ||
            equals("CLIPBOARD") || equals("PASTEBOARD"))
            return false;
        return !(id.size() == 4 && id[3] >= '1' && id[3] <= '9' &&
            ((upper(id[0]) == 'C' && upper(id[1]) == 'O' && upper(id[2]) == 'M') ||
             (upper(id[0]) == 'L' && upper(id[1]) == 'P' && upper(id[2]) == 'T')));
    }
}
