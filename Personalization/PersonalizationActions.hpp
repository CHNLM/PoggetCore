#pragma once
#include <array>
#include <string_view>

namespace PoggetCore::Personalization {
// One capability catalog for the renderer, editor and MCP authoring validator.
// These IDs only dispatch existing native behavior; they never name functions.
inline constexpr std::array NativeActions{
    std::wstring_view{L"pogget.action.view.toggle"},
    std::wstring_view{L"pogget.action.view.list"},
    std::wstring_view{L"pogget.action.view.grid"},
    std::wstring_view{L"pogget.action.listViewMenu"},
    std::wstring_view{L"pogget.action.iconViewMenu"},
    std::wstring_view{L"pogget.action.container.lock"},
    std::wstring_view{L"pogget.action.container.personalization"},
    std::wstring_view{L"pogget.action.container.collapse"},
    std::wstring_view{L"pogget.action.container.expand"},
    std::wstring_view{L"pogget.action.container.toggleCollapse"},
    std::wstring_view{L"pogget.action.container.menu"},
    std::wstring_view{L"pogget.action.container.tagMenu"},
    std::wstring_view{L"pogget.action.container.searchMenu"},
    std::wstring_view{L"pogget.action.container.inlineBack"},
    std::wstring_view{L"pogget.action.container.exitInlineSearch"},
    std::wstring_view{L"pogget.action.container.inlineHome"},
    std::wstring_view{L"pogget.action.container.inlineSave"},
    std::wstring_view{L"pogget.action.container.inlineOpen"},
    std::wstring_view{L"pogget.action.container.toggleInlineSearch"},
    std::wstring_view{L"pogget.action.container.hoverCollapse"},
    std::wstring_view{L"pogget.action.container.pin"},
    std::wstring_view{L"pogget.action.container.endTemporarySession"},
#define POGGET_MENU_ACTION(name) std::wstring_view{L"pogget.action." L###name},
#include "PersonalizationMenuActions.inl"
#undef POGGET_MENU_ACTION
};
inline bool IsNativeAction(std::wstring_view action) noexcept {
    for (const auto registered : NativeActions) if (registered == action) return true;
    return false;
}
} // namespace PoggetCore::Personalization
