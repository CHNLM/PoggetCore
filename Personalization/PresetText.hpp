#pragma once
#include <string>
#include <string_view>
#include <stdexcept>
#ifdef _WIN32
#include <Windows.h>
#else
#include <codecvt>
#include <locale>
#endif

namespace PoggetCore::Personalization {
inline std::string Encode(std::wstring_view source) {
#ifdef _WIN32
    if (source.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source.data(), static_cast<int>(source.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) throw std::runtime_error("invalid UTF-16 preset");
    std::string bytes(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source.data(), static_cast<int>(source.size()), bytes.data(), size, nullptr, nullptr);
    return bytes;
#else
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.to_bytes(source.data(), source.data() + source.size());
#endif
}
inline std::wstring Decode(std::string_view source) {
#ifdef _WIN32
    if (source.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source.data(), static_cast<int>(source.size()), nullptr, 0);
    if (size <= 0) throw std::runtime_error("invalid UTF-8 preset");
    std::wstring text(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source.data(), static_cast<int>(source.size()), text.data(), size);
    return text;
#else
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.from_bytes(source.data(), source.data() + source.size());
#endif
}
} // namespace PoggetCore::Personalization
