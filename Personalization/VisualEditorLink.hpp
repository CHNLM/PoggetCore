#pragma once
#include "PresetText.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <shellapi.h>
#include <shlwapi.h>
#include <objbase.h>
#pragma comment(lib, "shlwapi.lib")
#endif

namespace PoggetCore::Personalization {
inline constexpr std::size_t VisualEditorUrlLimit = 2 * 1024 * 1024;
inline constexpr std::wstring_view VisualEditorUrlPrefix =
    L"https://vilinkodesign.github.io/custom-vina-design/index.html#c=";

// The fragment is unpadded base64url of the exact UTF-8 source, never a
// reserialized document. Count the complete ASCII URL, including its prefix.
inline std::wstring VisualEditorUrl(std::wstring_view source) {
    if (source.size() >= VisualEditorUrlLimit) throw std::length_error("visual editor URL exceeds limit");
    const auto bytes = Encode(source);
    const auto encodedSize = bytes.size() / 3 * 4 + (bytes.size() % 3 ? bytes.size() % 3 + 1 : 0);
    if (encodedSize >= VisualEditorUrlLimit - VisualEditorUrlPrefix.size())
        throw std::length_error("visual editor URL exceeds limit");
    constexpr std::wstring_view alphabet = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::wstring url(VisualEditorUrlPrefix);
    url.reserve(url.size() + encodedSize);
    unsigned int bits = 0, count = 0;
    for (const unsigned char byte : bytes) {
        bits = (bits << 8) | byte;
        count += 8;
        while (count >= 6) { count -= 6; url += alphabet[(bits >> count) & 63]; }
    }
    if (count) url += alphabet[(bits << (6 - count)) & 63];
    return url;
}

#ifdef _WIN32
inline void OpenVisualEditorUrl(HWND owner, const std::wstring& url, const std::filesystem::path& cache) {
    if (!url.starts_with(VisualEditorUrlPrefix) || url.size() >= VisualEditorUrlLimit ||
        url.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_", VisualEditorUrlPrefix.size()) != std::wstring::npos)
        throw std::runtime_error("invalid visual editor URL");
    // Windows shell/browser command lines are much shorter than a browser's
    // URL limit. Pass long fragments through a local redirect, not argv/DDE.
    if (url.size() < 1800) {
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(owner,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL)) <= 32)
            throw std::runtime_error("cannot open visual editor in the default browser");
        return;
    }
    std::filesystem::create_directories(cache);
    std::error_code error;
    const auto cutoff = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24);
    for (std::filesystem::directory_iterator it(cache,error), end; !error && it != end; it.increment(error)) {
        const auto& entry = *it;
        if (entry.path().filename().wstring().starts_with(L"vina-editor-") && entry.path().extension() == L".html" &&
            entry.is_regular_file(error) && !error && !entry.is_symlink(error) && !error &&
            entry.last_write_time(error) < cutoff && !error) std::filesystem::remove(entry.path(),error);
    }
    // Resolve the HTTPS browser explicitly: .html may be associated with a
    // source editor instead of the user's default web browser.
    DWORD count = 0;
    AssocQueryStringW(ASSOCF_IS_PROTOCOL,ASSOCSTR_EXECUTABLE,L"https",L"open",nullptr,&count);
    if (!count) throw std::runtime_error("cannot locate the default HTTPS browser");
    std::wstring browser(count,L'\0');
    if (FAILED(AssocQueryStringW(ASSOCF_IS_PROTOCOL,ASSOCSTR_EXECUTABLE,L"https",L"open",browser.data(),&count)))
        throw std::runtime_error("cannot locate the default HTTPS browser");
    browser.resize(wcslen(browser.c_str()));
    GUID id{}; wchar_t unique[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,unique,40))
        throw std::runtime_error("cannot create visual editor launch file");
    const auto path = cache / (std::wstring(L"vina-editor-") + unique + L".html");
    try {
        // The URL alphabet above contains no HTML/JavaScript delimiters.
        const auto ascii = Encode(url);
        std::ofstream file(path,std::ios::binary | std::ios::trunc);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file << "<!doctype html><meta charset=\"utf-8\"><meta name=\"referrer\" content=\"no-referrer\">"
             << "<title>Vina Editor</title><script>location.replace(\"" << ascii << "\")</script>";
        file.close();
        const auto argument = L"\"" + path.wstring() + L"\"";
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(owner,L"open",browser.c_str(),argument.c_str(),nullptr,SW_SHOWNORMAL)) <= 32)
            throw std::runtime_error("cannot open visual editor in the default browser");
    } catch (...) {
        std::filesystem::remove(path,error);
        throw;
    }
}
#endif
} // namespace PoggetCore::Personalization
