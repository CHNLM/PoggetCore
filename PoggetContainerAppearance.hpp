#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../VinaCompositionTypes.hpp"

namespace PoggetCore {
inline constexpr int NativeFlyoutRenderMode = 5;
inline constexpr float DefaultNativeFlyoutCornerRadius = VinaComposition::DefaultCornerRadius;
inline constexpr float MaxNativeFlyoutCornerRadius = 24.f;
inline constexpr float DefaultBorderGlowIntensity = .35f;
struct ContainerLightEffect {
    float opacity = 0.f, glow = 0.f;
    float x = -9999.f, y = -9999.f, spotlight = 0.f;
    bool enabled = false;
};

inline float NormalizeContainerOpacity(float opacity, float fallback = 1.f) {
    return std::isfinite(opacity) ? (std::clamp)(opacity, 0.f, 1.f) : fallback;
}

inline constexpr bool UsesD3D11Container(int mode) { return mode == 3 || mode == 4; }
inline constexpr bool UsesCanvasBorder(int mode, int frame) { return UsesD3D11Container(mode) && frame == 1; }
inline constexpr bool SupportsContainerFrameHighlight(int mode, int frame) {
    return UsesCanvasBorder(mode, frame) || (mode >= 0 && mode <= 2) || mode == NativeFlyoutRenderMode;
}
// Mode 4 remains an internal shadow-padded D3D11 backend. Persist one
// transparent selection and an independent shadow preference in new profiles.
template<class Node> bool MigrateContainerAppearance(Node node) {
    bool changed = false;
    if (node[L"CompatibleLayer"].template get<int>(0) == 4) {
        node[L"EnableShadow"] = node[L"EnableShadow"].template get<bool>(true);
        node[L"CompatibleLayer"] = 3;
        changed = true;
    }
    if (node[L"TransparentFrameMode"].template get<int>(0) == 3) {
        node[L"AmbientLightEnabled"] = node[L"AmbientLightEnabled"].template get<bool>(true);
        node[L"TransparentFrameMode"] = UsesD3D11Container(node[L"CompatibleLayer"].template get<int>(0)) ? 1 : 0;
        changed = true;
    }
    if (node[L"CompatibleLayer"].template get<int>(0) == 3 &&
        node[L"EnableShadow"].template get<bool>(false) && node[L"TransparentFrameMode"].template get<int>(0) == 2) {
        node[L"TransparentFrameMode"] = 1;
        changed = true;
    }
    return changed;
}
inline int ResolveTransparentRenderMode(int mode, bool shadow) {
    return mode == 3 || mode == 4 ? (shadow ? 4 : 3) : mode;
}
inline float AmbientCornerRadius(int mode, int corner, int frame, float radius) {
    if (mode >= 0 && mode <= 2) return corner == 0 ? 4.f : 8.f;
    if (mode == 3 && frame == 2) return 8.f;
    return (std::max)(0.f, radius);
}
inline float NormalizeNativeFlyoutCornerRadius(float radius) {
    return std::isfinite(radius) ? (std::clamp)(radius, 0.f, MaxNativeFlyoutCornerRadius)
        : DefaultNativeFlyoutCornerRadius;
}
inline bool MigrateNativeFlyoutSelection(int& mode, int& corner) {
    if (mode >= 0 && mode <= 2 && corner == 2) {
        mode = NativeFlyoutRenderMode;
        corner = 1;
        return true;
    }
    return false;
}
enum class TitleBarColorSource : int { Theme = 0, Tag = 1, Custom = 2 };
// Transparent / extended targets can sample the wallpaper bitmap painted by
// the static material layer before the title is composed.
inline bool CanRenderTitleBlur(int mode, bool staticMaterialLayer) {
    return (mode >= 0 && mode <= 2) || mode == NativeFlyoutRenderMode ||
        ((mode == 3 || mode == 4) && staticMaterialLayer);
}
inline bool UsesCustomContainerCorners(int mode, int frame) {
    return mode == NativeFlyoutRenderMode || mode == 4 || (mode == 3 && frame != 2);
}
inline float InsetTitleCornerRadius(int mode, float radius, float inset, float fallback) {
    if (mode == NativeFlyoutRenderMode) return (std::max)(0.f, NormalizeNativeFlyoutCornerRadius(radius) - inset);
    return mode == 3 || mode == 4 ? (std::max)(6.f, radius - inset) : fallback;
}
inline float DefaultTitleBlurRadius(int mode) { return mode >= 2 ? 5.0f : 14.0f; }
inline constexpr float MaxTitleBlurRadius = VinaComposition::MaxBackdropBlurRadius;
// COLORREF byte order. Theme colors are resolved at paint time so theme changes
// never overwrite a saved custom color.
struct ContainerColorStyle {
    bool customBackground = false;
    bool customBorder = false;
    std::uint32_t background = 0x00282828;
    std::uint32_t border = 0x00808080;
    float borderOpacity = 1.0f;
    float borderGlowIntensity = DefaultBorderGlowIntensity;
    bool ambientLightEnabled = false;
    bool enableShadow = false;
    bool HasVisibleAmbientLight() const noexcept {
        return ambientLightEnabled && (borderOpacity > 0.f || borderGlowIntensity > 0.f);
    }
    float nativeFlyoutCornerRadius = DefaultNativeFlyoutCornerRadius;
    TitleBarColorSource titleSource = TitleBarColorSource::Theme;
    std::uint32_t title = 0x00282828;
    // An absent setting retains the existing software / D3D11 defaults.
    float titleBlurRadius = -1.0f;

    float ResolveCornerRadius(int mode, float legacyRadius) const {
        return mode == NativeFlyoutRenderMode ? NormalizeNativeFlyoutCornerRadius(nativeFlyoutCornerRadius) : legacyRadius;
    }

    float ResolveTitleBlurRadius(int mode) const {
        return std::isfinite(titleBlurRadius) && titleBlurRadius >= 0.0f
            ? (std::clamp)(titleBlurRadius, 0.0f, MaxTitleBlurRadius) : DefaultTitleBlurRadius(mode);
    }

    std::uint32_t ResolveTitleBackground(std::uint32_t theme, std::uint32_t tag) const {
        if (titleSource == TitleBarColorSource::Tag) return tag & 0x00FFFFFF;
        if (titleSource == TitleBarColorSource::Custom) return title;
        return theme & 0x00FFFFFF;
    }

    std::uint32_t ResolveTitleForeground(std::uint32_t titleBackground,
        std::uint32_t themeText, std::uint32_t darkText) const {
        if (titleSource == TitleBarColorSource::Theme) return themeText;
        const unsigned brightness = (titleBackground & 0xFF) * 299 +
            ((titleBackground >> 8) & 0xFF) * 587 + ((titleBackground >> 16) & 0xFF) * 114;
        return brightness >= 128000 ? darkText : 0x00FFFFFF;
    }

    template<class Node>
    static ContainerColorStyle Load(Node node, std::uint32_t themeBackground,
        std::uint32_t themeBorder) {
        ContainerColorStyle style;
        style.customBackground = node[L"CustomBackgroundColor"].template get<bool>(false);
        style.customBorder = node[L"CustomBorderColor"].template get<bool>(false);
        style.background = node[L"BackgroundColor"].template get<std::uint32_t>(themeBackground) & 0x00FFFFFF;
        style.border = node[L"BorderColor"].template get<std::uint32_t>(themeBorder) & 0x00FFFFFF;
        style.borderOpacity = NormalizeContainerOpacity(node[L"BorderOpacity"].template get<float>(1.0f));
        style.borderGlowIntensity = NormalizeContainerOpacity(
            node[L"BorderGlowIntensity"].template get<float>(DefaultBorderGlowIntensity), DefaultBorderGlowIntensity);
        const bool legacyGlow = node[L"TransparentFrameMode"].template get<int>(0) == 3;
        style.ambientLightEnabled = node[L"AmbientLightEnabled"].template get<bool>(legacyGlow);
        style.enableShadow = node[L"EnableShadow"].template get<bool>(node[L"CompatibleLayer"].template get<int>(0) == 4);
        style.nativeFlyoutCornerRadius = NormalizeNativeFlyoutCornerRadius(
            node[L"NativeFlyoutCornerRadius"].template get<float>(DefaultNativeFlyoutCornerRadius));
        // Old TagStyle 3 combined plain tag content with a tag-colored title.
        // An explicit source takes precedence, including Theme + plain content.
        const int legacySource = node[L"TagStyle"].template get<int>(0) == 3 ? 1 : 0;
        const int titleSource = node[L"TitleBarColorSource"].template get<int>(legacySource);
        style.titleSource = titleSource >= 0 && titleSource <= 2
            ? static_cast<TitleBarColorSource>(titleSource) : TitleBarColorSource::Theme;
        style.title = node[L"TitleBarColor"].template get<std::uint32_t>(themeBackground) & 0x00FFFFFF;
        const float blur = node[L"TitleBlurRadius"].template get<float>(-1.0f);
        style.titleBlurRadius = std::isfinite(blur) && blur >= 0.0f
            ? (std::min)(blur, MaxTitleBlurRadius) : -1.0f;
        return style;
    }

    template<class Node>
    void Save(Node node) const {
        node[L"CustomBackgroundColor"] = customBackground;
        node[L"CustomBorderColor"] = customBorder;
        node[L"BackgroundColor"] = static_cast<int>(background & 0x00FFFFFF);
        node[L"BorderColor"] = static_cast<int>(border & 0x00FFFFFF);
        node[L"BorderOpacity"] = static_cast<double>(borderOpacity);
        node[L"BorderGlowIntensity"] = static_cast<double>(borderGlowIntensity);
        node[L"AmbientLightEnabled"] = ambientLightEnabled;
        node[L"EnableShadow"] = enableShadow;
        node[L"NativeFlyoutCornerRadius"] = static_cast<double>(NormalizeNativeFlyoutCornerRadius(nativeFlyoutCornerRadius));
        node[L"TitleBarColorSource"] = static_cast<int>(titleSource);
        node[L"TitleBarColor"] = static_cast<int>(title & 0x00FFFFFF);
        if (std::isfinite(titleBlurRadius) && titleBlurRadius >= 0.0f)
            node[L"TitleBlurRadius"] = static_cast<double>((std::min)(titleBlurRadius, MaxTitleBlurRadius));
    }
};
} // namespace PoggetCore
