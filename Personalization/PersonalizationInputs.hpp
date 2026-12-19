#pragma once
#include "VinaStyle.hpp"
#include "../PoggetContainerAppearance.hpp"

namespace PoggetCore::Personalization {
// Neutral, typed preview inputs also make a newly-created scene valid before
// its first native state snapshot. Unknown references still fail validation.
inline std::optional<Value> PresentationInputDefault(std::wstring_view name) {
    if (name == L"pogget.date.year") return 2000.0;
    if (name == L"pogget.date.month" || name == L"pogget.date.day") return 1.0;
    if (name == L"pogget.hoveredIcon.path" || name == L"pogget.selectedIcon.path") return std::wstring{};
    if (name.starts_with(L"pogget.tooltip.")) {
        const auto key=name.substr(15);
        if (key==L"path" || key==L"name" || key==L"sizeText" || key==L"modifiedText") return std::wstring{};
        if (key==L"hasMouse" || key==L"special") return false;
        if (key==L"viewportWidth") return 480.0;
        if (key==L"viewportHeight") return 360.0;
        if (key==L"iconWidth" || key==L"iconHeight") return 64.0;
        if (key==L"wrappedLines") return 1.0;
        for (const auto field : {L"alpha",L"iconX",L"iconY",L"mouseX",L"mouseY",L"anchorX",L"anchorY",L"nameWidth",L"sizeWidth",L"modifiedWidth"})
            if (key==field) return 0.0;
    }
    if (name.starts_with(L"pogget.containerFrame.")) {
        const auto key = name.substr(22);
        if (key == L"widthPixels") return 480.0;
        if (key == L"heightPixels") return 360.0;
        if (key == L"scale" || key == L"borderOpacity") return 1.0;
        if (key == L"glowIntensity") return static_cast<double>(DefaultBorderGlowIntensity);
        if (key == L"nativeRadius" || key == L"ambientRadius") return 16.0;
        if (key == L"pointerX" || key == L"pointerY") return -9999.0;
        if (key == L"customBorder" || key == L"tag" || key == L"upward" || key == L"ambientLight" ||
            key == L"highlight" || key == L"nativeBorder") return false;
        if (key == L"mode" || key == L"frame" || key == L"background" || key == L"borderColor" || key == L"spotlight" || key == L"tagColor") return 0.0;
    }
    if (name.starts_with(L"pogget.markdownEditor.")) {
        const auto key = name.substr(22);
        if (key == L"wrap") return false;
        if (key == L"width") return 480.0;
        if (key == L"height") return 360.0;
        if (key == L"zoom" || key == L"layoutZoom" || key == L"layoutScale" || key == L"scale" || key == L"masterAlpha") return 1.0;
        if (key == L"drawX" || key == L"drawY") return 0.0;
        if (key == L"nativeMargin") return 10.0;
        if (key == L"nativeTextSize") return 15.0;
        if (key == L"textWidth" || key == L"textHeight") return 0.0;
        if (key == L"placeholder") return std::wstring{};
        if (key == L"staticText" || key == L"editing" || key == L"selected" || key == L"hasLayout" ||
            key == L"verticalHover" || key == L"horizontalHover" || key == L"verticalDrag" || key == L"horizontalDrag" || key == L"zoomEnabled") return false;
        if (key == L"nativeRadius") return 8.0;
        if (key == L"nativeBorder" || key == L"nativeBgAlpha" || key == L"nativeBorderAlpha") return 1.0;
        if (key == L"textColor") return 16777215.0;
        if (key == L"caretHeight") return 15.0;
        if (key == L"x" || key == L"y" || key == L"background" || key == L"borderColor" || key == L"scrollX" || key == L"scrollY" ||
            key == L"caretX" || key == L"caretY" || key == L"caretOpacity" || key == L"selectionX" || key == L"selectionY" ||
            key == L"selectionWidth" || key == L"selectionHeight" || key == L"hintOpacity") return 0.0;
    }
    if (name.starts_with(L"pogget.inlineContent.")) {
        const auto key = name.substr(21);
        if (key == L"visible" || key == L"exiting" || key == L"switching" || key == L"exitSnapshot" || key == L"switchSnapshot" || key == L"search" || key == L"searchChrome" || key == L"upward") return false;
        if (key == L"searchExtraY" || key == L"scrollDepth") return 0.0;
        if (key == L"width") return 480.0;
        if (key == L"height") return 360.0;
        if (key == L"startWidth" || key == L"startHeight") return 64.0;
        if (key == L"titleOffset") return 60.0;
        if (key == L"startX" || key == L"startY" || key == L"progress" || key == L"switchProgress" || key == L"color" || key == L"compatible") return 0.0;
    }
    if (name.starts_with(L"pogget.pageIndicator.")) {
        const auto key = name.substr(21);
        if (key == L"visible" || key == L"vertical") return false;
        if (key == L"count") return 1.0;
        if (key == L"width") return 480.0;
        if (key == L"height") return 360.0;
        if (key == L"position" || key == L"index") return 0.0;
    }
    if (name.starts_with(L"pogget.fileIcon.")) {
        const auto key = name.substr(16);
        if (key == L"path" || key == L"folder0" || key == L"folder1" || key == L"folder2" || key == L"folder3" || key == L"title" || key == L"detail" || key == L"drawTitle" || key == L"previewText" || key == L"previewTitle") return std::wstring{};
        if (key == L"font") return std::wstring(L"Segoe UI");
        if (key == L"draggedCount") return 1.0;
        if (key == L"thumbnailVisible") return true;
        if (key == L"x" || key == L"drawX" || key == L"inputX") return 20.0;
        if (key == L"y" || key == L"drawY" || key == L"inputY") return 70.0;
        if (key == L"size" || key == L"height" || key == L"clipRight") return 64.0;
        if (key == L"viewportWidth") return 480.0;
        if (key == L"customWidth") return -1.0;
        if (key == L"textSize") return 10.0;
        if (key == L"searchMaxHeight") return 14.0;
        if (key == L"clipBottom") return 84.0;
        if (key == L"alpha" || key == L"globalAlpha") return 1.0;
        for (const auto field : {L"list", L"textPreview", L"wrap", L"clip", L"selected", L"hovered", L"dimmed", L"folder", L"thumbnail", L"inlineView", L"gridWrap", L"searchActive", L"searchExpanded", L"searchLayout", L"markdown", L"ghost", L"network"})
            if (key == field) return false;
        for (const auto field : {L"padding", L"spacing", L"wrapOverflow", L"clipLeft", L"clipTop", L"hover", L"previewMode", L"dragX", L"dragY", L"media", L"detailType", L"colorMode", L"renderMode", L"omitOffset", L"detailMeasuredWidth", L"gridMeasuredHeight", L"hitX", L"hitY", L"hitWidth", L"hitHeight", L"push", L"deform", L"deformAxis", L"cursorX", L"pressX", L"previewTitleMeasuredHeight"})
            if (key == field) return 0.0;
    }
    if (name == L"pogget.inlineNavigation" || name == L"pogget.inlineEditing") return false;
    if (name == L"pogget.inlineNavigationOffset") return 0.0;
    for (const auto slot : {std::wstring_view{L"inlineNavigationBack"}, std::wstring_view{L"inlineNavigationHome"},
        std::wstring_view{L"inlineNavigationSave"}, std::wstring_view{L"inlineNavigationOpen"}, std::wstring_view{L"inlineNavigationSearch"}})
        if (name.starts_with(L"pogget.") && name.substr(7).starts_with(slot) && name.substr(7 + slot.size()) == L".hover") return 0.0;
    if (name == L"pogget.inlineSearch" || name == L"pogget.inlinePendingExit") return false;
    if (name == L"pogget.inlineAvailable") return true;
    if (name == L"pogget.inlineAlpha") return 1.0;
    if (name == L"pogget.inlineColor") return 0.0;
    if (name == L"pogget.inlineSearchBack.hover" || name == L"pogget.inlineSearchCancel.hover") return 0.0;
    if (name.starts_with(L"pogget.editor.")) {
        const auto key = name.substr(14);
        if (key == L"text") return std::wstring{};
        if (key == L"placeholder") return std::wstring(L"Search");
        if (key == L"focused" || key == L"selection") return false;
        if (key == L"width") return 440.0;
        if (key == L"height") return 35.0;
        if (key == L"x") return 20.0;
        if (key == L"y") return 55.0;
        for (const auto field : {L"cursor", L"textWidth", L"selectionStart", L"selectionEnd", L"scroll", L"caretAlpha"})
            if (key == field) return 0.0;
    }
    if (name.starts_with(L"pogget.tab.")) {
        const auto key = name.substr(11);
        if (key == L"text") return std::wstring(L"Collection!");
        if (key == L"count" || key == L"totalWeight") return 1.0;
        if (key == L"accent") return 13697024.0;
        if (key == L"textColor") return 16777215.0;
        if (key == L"selected" || key == L"drawIsland" || key == L"dragging" || key == L"pressed") return false;
        for (const auto field : {L"index", L"cursor", L"x", L"y", L"width", L"height", L"hover", L"selection", L"displayUnits"})
            if (key == field) return 0.0;
    }
    if (name == L"pogget.width") return 480.0;
    if (name == L"pogget.height") return 360.0;
    if (name == L"pogget.title") return std::wstring(L"Collection!");
    if (name == L"pogget.cornerRadius") return 16.0;
    if (name == L"pogget.collapsedHeight" || name == L"pogget.titleHeight") return 40.0;
    if (name == L"pogget.titleProgress") return 1.0;
    if (name == L"pogget.ambientLight") return false;
    if (name == L"pogget.ambientBorderOpacity" || name == L"pogget.ambientGlowOpacity" ||
        name == L"pogget.ambientGlow" || name == L"pogget.lightSpotlight") return 0.0;
    if (name == L"pogget.lightPointerX" || name == L"pogget.lightPointerY") return -9999.0;
    if (name == L"pogget.buttonColor") return 16777215.0;
    if (name == L"pogget.titleTextWidth") return 62.0;
    if (name == L"pogget.nativeCornerRadius") return 16.0;
    if (name == L"pogget.tag.text" || name == L"pogget.tag.oldText") return std::wstring(L"Collection!");
    if (name == L"pogget.tag.color") return 13697024.0;
    if (name == L"pogget.tag.active") return true;
    if (name == L"pogget.tag.textProgress") return 1.0;
    if (name == L"pogget.tag.measuredWidth") return 50.0;
    if (name == L"pogget.tag.hover" || name == L"pogget.tag.push" || name == L"pogget.tag.direction") return 0.0;
    for (const auto key : {L"pogget.isListView", L"pogget.staticMaterial", L"pogget.locked", L"pogget.collapsed",
        L"pogget.upward", L"pogget.layoutHidden", L"pogget.titleHidden", L"pogget.searching", L"pogget.titleTransitioning",
        L"pogget.hoverCollapsed", L"pogget.hoverExpanded", L"pogget.hoverExpandingAnimation", L"pogget.temporaryTopmost", L"pogget.titleCustomColor", L"pogget.shadowPadding", L"pogget.tag.emphasized"})
        if (name == key) return false;
    for (const auto key : {L"pogget.mode", L"pogget.frame", L"pogget.titleY", L"pogget.titleExtension", L"pogget.titleVariant",
        L"pogget.titleColor", L"pogget.titleBorderColor", L"pogget.titleFluidX", L"pogget.titleFluidY", L"pogget.titleFluidWidth",
        L"pogget.titleFluidHeight", L"pogget.titleFluidRadius", L"pogget.titleFluidShadowY", L"pogget.titleFluidShadowAlpha", L"pogget.titleFluidBorderAlpha", L"pogget.pinProgress", L"pogget.titleOffsetAnim", L"pogget.searchExpand"})
        if (name == key) return 0.0;
    for (const auto prefix : {std::wstring_view{L"pogget.titleCollapse."}, std::wstring_view{L"pogget.titleMore."}, std::wstring_view{L"pogget.titlePin."}, std::wstring_view{L"pogget.titleSearchOptions."}}) {
        if (!name.starts_with(prefix)) continue;
        const auto key = name.substr(prefix.size());
        if (key == L"hover" || key == L"holdY") return 0.0;
        if (key == L"pressScale" || key == L"holdScale" || key == L"opacity") return 1.0;
    }
    return std::nullopt;
}
} // namespace PoggetCore::Personalization
