#pragma once
#include "VinaStyle.hpp"

namespace PoggetCore::Personalization {
struct FileTooltipContext {
    std::wstring_view path, name, sizeText, modifiedText;
    double alpha = 0, iconX = 0, iconY = 0, iconWidth = 64, iconHeight = 64;
    double viewportWidth = 480, viewportHeight = 360, mouseX = 0, mouseY = 0, anchorX = 0, anchorY = 0;
    double nameWidth = 0, sizeWidth = 0, modifiedWidth = 0, wrappedLines = 1;
    bool hasMouse = false, special = false;
};
inline void SetFileTooltipContext(Instance& values, const FileTooltipContext& context) {
    values.SetText(L"pogget.tooltip.path",context.path); values.SetText(L"pogget.tooltip.name",context.name);
    values.SetText(L"pogget.tooltip.sizeText",context.sizeText); values.SetText(L"pogget.tooltip.modifiedText",context.modifiedText);
#define POGGET_TOOLTIP_FACT(name) values.Set(L"pogget.tooltip." L###name,context.name)
    POGGET_TOOLTIP_FACT(alpha); POGGET_TOOLTIP_FACT(iconX); POGGET_TOOLTIP_FACT(iconY); POGGET_TOOLTIP_FACT(iconWidth); POGGET_TOOLTIP_FACT(iconHeight);
    POGGET_TOOLTIP_FACT(viewportWidth); POGGET_TOOLTIP_FACT(viewportHeight); POGGET_TOOLTIP_FACT(mouseX); POGGET_TOOLTIP_FACT(mouseY);
    POGGET_TOOLTIP_FACT(anchorX); POGGET_TOOLTIP_FACT(anchorY); POGGET_TOOLTIP_FACT(nameWidth); POGGET_TOOLTIP_FACT(sizeWidth);
    POGGET_TOOLTIP_FACT(modifiedWidth); POGGET_TOOLTIP_FACT(wrappedLines); POGGET_TOOLTIP_FACT(hasMouse); POGGET_TOOLTIP_FACT(special);
#undef POGGET_TOOLTIP_FACT
}
struct FileTooltipSettings {
    bool enabled = true, showSpecial = false, pointerAnchor = false, followPointer = false, showMetadata = true, paintEnabled = true;
    double delay = .6, fadeIn = .2, fadeOut = .2, dragFadeOut = .15, textSize = 12, textWidth = 1;
    std::wstring font = L"Segoe UI";
};
class FileTooltipBinding {
    std::array<std::size_t,13> fields_{};
public:
    FileTooltipBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"enabled",L"showSpecial",L"pointerAnchor",L"followPointer",L"showMetadata",
            L"delay",L"fadeIn",L"fadeOut",L"dragFadeOut",L"textSize",L"textWidth",L"font",L"paintEnabled"};
        for (std::size_t i=0;i<fields_.size();++i) fields_[i]=document.Find(path+L".tooltip."+names[i]);
    }
    std::optional<FileTooltipSettings> Read(Instance& values) const {
        try {
            const auto boolean = [&](std::size_t i,bool fallback) {
                const auto value=values.Require(fields_[i],fallback); const auto result=std::get_if<bool>(&value);
                if (!result) throw std::runtime_error("tooltip flags must be boolean"); return *result;
            };
            const auto number = [&](std::size_t i,double fallback,double low,double high) {
                const auto value=Number(values.Require(fields_[i],fallback));
                if (!std::isfinite(value) || value<low || value>high) throw std::runtime_error("tooltip policy out of range"); return value;
            };
            FileTooltipSettings result;
            result.enabled=boolean(0,true); result.showSpecial=boolean(1,false); result.pointerAnchor=boolean(2,false);
            result.followPointer=boolean(3,false); result.showMetadata=boolean(4,true);
            result.paintEnabled=boolean(12,true);
            result.delay=number(5,.6,0,10); result.fadeIn=number(6,.2,0,10); result.fadeOut=number(7,.2,0,10); result.dragFadeOut=number(8,.15,0,10);
            result.textSize=number(9,12,1,256); result.textWidth=number(10,1,1,32768);
            const auto font=values.Require(fields_[11],std::wstring(L"Segoe UI")); const auto text=std::get_if<std::wstring>(&font);
            if (!text || text->empty() || text->size()>128) throw std::runtime_error("invalid tooltip font");
            result.font=*text; return result;
        } catch (const std::exception&) { return std::nullopt; }
    }
};
}
