#pragma once

#include <cwchar>
#include <string_view>

inline bool VinaPathStartsWithInsensitive(std::wstring_view value, std::wstring_view prefix) {
    return !prefix.empty() && value.size() >= prefix.size() &&
        _wcsnicmp(value.data(), prefix.data(), prefix.size()) == 0;
}

inline bool VinaIsVirtualShellItemPath(std::wstring_view path) {
    return VinaPathStartsWithInsensitive(path, L"shell:") || path.starts_with(L"::{");
}
