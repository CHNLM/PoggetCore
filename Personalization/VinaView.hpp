#pragma once
#include "VinaStyle.hpp"
#include "../PoggetContainerAppearance.hpp"
#include "VectorPath.hpp"
#include "GradientBinding.hpp"
#include "RepeatBinding.hpp"
#include "FileTooltip.hpp"
#include <array>
#include "../../VinaMarkdownGeometry.hpp"

namespace PoggetCore::Personalization {
// Backend-independent presentation. Native widgets and user components consume
// this same tree. A slot selects a paint phase, never a hard-coded style.
enum class PaintKind { Group, Solid, Rectangle, Text, Icon, Image, Glass, Content, Path };
struct ViewBounds {
    double x = 0, y = 0, width = 0, height = 0;
    bool Contains(double px, double py) const noexcept {
        return width > 0 && height > 0 && px >= x && py >= y && px < x + width && py < y + height;
    }
};
struct PaintView {
    std::shared_ptr<const Gradient> backgroundGradient, borderGradient;
    BlendMode blendMode = BlendMode::Normal;
    std::shared_ptr<const std::vector<VectorPoint>> pathPoints;
    double pathWidth=100,pathHeight=100,pathTension=.25;
    bool pathClosed=true,pathSmooth=false;
    PaintKind kind = PaintKind::Group;
    ViewBounds bounds, clip;
    bool clipped = false, clipLayer = false, visible = true, enabled = true, background = false, emphasized = false, glassActive = false;
    bool textured = false, borderOnly = false, borderDashed = false, textShadowOnly = false, snapshotBlur = false, imageCrop = false, preferThumbnail = false;
    bool localClipped = false, localClipLayer = false, clipAliased = false, textClip = false, textNoWrap = false, textFloatPosition = false, textColorFont = false, textAppFonts = false, textLiteral = false;
    double clipRadius = 0, textOmitUnits = 0, contentScale = 1;
    ViewBounds imageSource;
    double imageScaleX = 1, imageScaleY = 1, imagePivotX = 0, imagePivotY = 0;
    double innerShadowOpacity = 0, innerShadowInset = .5, innerShadowDepth = 2, innerShadowLowerOpacity = 0;
    double opacity = 1, radius = 0, fillOpacity = 1, border = 0, borderOpacity = 1;
    double blur = 0, shadowOpacity = 0, shadowX = 0, shadowY = 4, shadowBlur = 16;
    double shadowQuality = 4, texture = 0, textSize = 14, textX = 0, textY = 0, z = 0;
    double glassOpacity = 1, glassBorder = 1, hitPaddingX = 0, hitPaddingY = 0, holdDelay = 0.4;
    double glassGlowIntensity = 1, glassGlowOpacity = -1;
    bool lightEffect = false, liquidGlass = false, glassExplicitPointer = false, glassTintEnabled = false, glassCustomEdge = false;
    bool glassBrightRim = false;
    double glassPointerX = -9999, glassPointerY = -9999, glassTintAmount = 0;
    std::uint32_t glassTintColor = 0;
    double transition = 0.2, unhoverTransition = 0.2, pressDuration = 0.15, releaseDuration = 0.3, pressScale = 0.85;
    double holdDuration = 0.3, holdScale = 0.9, holdOffset = 5;
    double textShadowOpacity = 0, textShadowX = 0, textShadowY = 1, textShadowBlur = 2, textShadowQuality = 3, textShadowRingOpacity = 1;
    double textShadowScaleX = 1, textShadowScaleY = 1;
    std::uint32_t color = 0xffffff, fill = 0, borderColor = 0xffffff, shadowColor = 0, textShadowColor = 0;
    std::wstring text, font = L"Segoe UI", align = L"center", source, action, holdAction, slot, interaction, textRenderer;
    std::size_t toggle = std::wstring::npos;
    std::wstring imageRenderer = L"wic", imageFit = L"stretch";
    bool HasPaintArea() const noexcept {
        // DirectWrite can lay out overflowing text in a zero-width rectangle.
        // Preserve the requested layout; the enclosing group owns clipping.
        return (bounds.width > 0 && bounds.height > 0) || (textRenderer == L"direct" && !text.empty());
    }
    bool Hit(double x, double y) const noexcept {
        const ViewBounds hit{bounds.x - hitPaddingX, bounds.y - hitPaddingY,
            bounds.width + hitPaddingX * 2, bounds.height + hitPaddingY * 2};
        return visible && enabled && opacity > 0.001 && hit.Contains(x, y) && (!clipped || clip.Contains(x, y));
    }
};
// The host supplies facts only; frame geometry, tint and appearance live in Vina.
struct ContainerFrameContext {
    double widthPixels = 480, heightPixels = 360, scale = 1, mode = 0, frame = 0, nativeRadius = 16;
    double background = 0, borderColor = 0, borderOpacity = 1, pointerX = -9999, pointerY = -9999, spotlight = 0, tagColor = 0;
    bool customBorder = false, tag = false, upward = false;
    bool ambientLight = false, nativeBorder = false;
    double ambientRadius = 16, glowIntensity = DefaultBorderGlowIntensity;
};
inline void SetContainerFrameContext(Instance& values, const ContainerFrameContext& context) {
#define POGGET_FRAME_FACT(name) values.Set(L"pogget.containerFrame." L###name, context.name)
    POGGET_FRAME_FACT(widthPixels); POGGET_FRAME_FACT(heightPixels); POGGET_FRAME_FACT(scale);
    POGGET_FRAME_FACT(mode); POGGET_FRAME_FACT(frame); POGGET_FRAME_FACT(nativeRadius);
    POGGET_FRAME_FACT(background); POGGET_FRAME_FACT(borderColor); POGGET_FRAME_FACT(borderOpacity);
    POGGET_FRAME_FACT(pointerX); POGGET_FRAME_FACT(pointerY); POGGET_FRAME_FACT(spotlight);
    POGGET_FRAME_FACT(tagColor); POGGET_FRAME_FACT(customBorder); POGGET_FRAME_FACT(tag); POGGET_FRAME_FACT(upward);
    POGGET_FRAME_FACT(ambientLight); POGGET_FRAME_FACT(ambientRadius);
    POGGET_FRAME_FACT(nativeBorder); POGGET_FRAME_FACT(glowIntensity);
    values.Set(L"pogget.containerFrame.highlight", context.ambientLight &&
        SupportsContainerFrameHighlight(static_cast<int>(context.mode), static_cast<int>(context.frame)));
#undef POGGET_FRAME_FACT
}
// Repeated file-icon facts. Resource loading, measurement and interaction stay
// with the native controller; presentation formulas consume only this snapshot.
struct FileIconSurfaceContext {
    double x = 20, y = 70, drawX = 20, drawY = 70, size = 64, height = 64;
    double viewportWidth = 480, padding = 0, customWidth = -1, textSize = 10, spacing = 0;
    double wrapOverflow = 0, clipLeft = 0, clipTop = 0, clipRight = 64, clipBottom = 84;
    double hover = 0, alpha = 1, globalAlpha = 1, previewMode = 0;
    bool list = false, textPreview = false, wrap = false, clip = false, ghost = false, network = false;
    bool selected = false, hovered = false, dimmed = false;
};
inline void SetFileIconSurfaceContext(Instance& values, const FileIconSurfaceContext& context) {
#define POGGET_FILE_ICON_FACT(name) values.Set(L"pogget.fileIcon." L###name, context.name)
    POGGET_FILE_ICON_FACT(x); POGGET_FILE_ICON_FACT(y); POGGET_FILE_ICON_FACT(drawX); POGGET_FILE_ICON_FACT(drawY);
    POGGET_FILE_ICON_FACT(size); POGGET_FILE_ICON_FACT(height); POGGET_FILE_ICON_FACT(viewportWidth); POGGET_FILE_ICON_FACT(padding);
    POGGET_FILE_ICON_FACT(customWidth); POGGET_FILE_ICON_FACT(textSize); POGGET_FILE_ICON_FACT(spacing); POGGET_FILE_ICON_FACT(wrapOverflow);
    POGGET_FILE_ICON_FACT(clipLeft); POGGET_FILE_ICON_FACT(clipTop); POGGET_FILE_ICON_FACT(clipRight); POGGET_FILE_ICON_FACT(clipBottom);
    POGGET_FILE_ICON_FACT(hover); POGGET_FILE_ICON_FACT(alpha); POGGET_FILE_ICON_FACT(globalAlpha); POGGET_FILE_ICON_FACT(previewMode);
    POGGET_FILE_ICON_FACT(list); POGGET_FILE_ICON_FACT(textPreview); POGGET_FILE_ICON_FACT(wrap); POGGET_FILE_ICON_FACT(clip);
    POGGET_FILE_ICON_FACT(ghost); POGGET_FILE_ICON_FACT(network);
    POGGET_FILE_ICON_FACT(selected); POGGET_FILE_ICON_FACT(hovered); POGGET_FILE_ICON_FACT(dimmed);
#undef POGGET_FILE_ICON_FACT
}
struct FileIconMotionContext {
    double inputX = 20, inputY = 70, push = 0, deform = 0, deformAxis = 0, cursorX = 0, pressX = 0;
};
inline void SetFileIconMotionContext(Instance& values, const FileIconMotionContext& context) {
#define POGGET_FILE_MOTION_FACT(name) values.Set(L"pogget.fileIcon." L###name, context.name)
    POGGET_FILE_MOTION_FACT(inputX); POGGET_FILE_MOTION_FACT(inputY); POGGET_FILE_MOTION_FACT(push);
    POGGET_FILE_MOTION_FACT(deform); POGGET_FILE_MOTION_FACT(deformAxis); POGGET_FILE_MOTION_FACT(cursorX); POGGET_FILE_MOTION_FACT(pressX);
#undef POGGET_FILE_MOTION_FACT
}
struct FileIconContentContext {
    std::wstring_view path;
    std::array<std::wstring_view, 4> folderPaths{};
    double dragX = 0, dragY = 0, draggedCount = 1, media = 0;
    bool folder = false, thumbnail = false, thumbnailVisible = true;
};
inline void SetFileIconContentContext(Instance& values, const FileIconContentContext& context) {
    values.SetText(L"pogget.fileIcon.path", context.path);
    constexpr std::array<std::wstring_view, 4> names{L"pogget.fileIcon.folder0", L"pogget.fileIcon.folder1", L"pogget.fileIcon.folder2", L"pogget.fileIcon.folder3"};
    for (std::size_t i = 0; i < names.size(); ++i) values.SetText(names[i], context.folderPaths[i]);
    values.Set(L"pogget.fileIcon.dragX", context.dragX); values.Set(L"pogget.fileIcon.dragY", context.dragY);
    values.Set(L"pogget.fileIcon.draggedCount", context.draggedCount); values.Set(L"pogget.fileIcon.media", context.media);
    values.Set(L"pogget.fileIcon.folder", context.folder); values.Set(L"pogget.fileIcon.thumbnail", context.thumbnail);
    values.Set(L"pogget.fileIcon.thumbnailVisible", context.thumbnailVisible);
}
struct FileIconTextContext {
    std::wstring_view title, detail, font;
    double detailType = 0, colorMode = 0, renderMode = 0, omitOffset = 0, media = 0;
    bool inlineView = false, gridWrap = false, searchActive = false, searchExpanded = false, searchLayout = false;
    double searchMaxHeight = 14;
};
inline void SetFileIconTextContext(Instance& values, const FileIconTextContext& context) {
    values.SetText(L"pogget.fileIcon.title", context.title); values.SetText(L"pogget.fileIcon.detail", context.detail);
    values.SetText(L"pogget.fileIcon.font", context.font.empty() ? std::wstring_view(L"Segoe UI") : context.font);
    values.Set(L"pogget.fileIcon.detailType", context.detailType); values.Set(L"pogget.fileIcon.colorMode", context.colorMode);
    values.Set(L"pogget.fileIcon.renderMode", context.renderMode); values.Set(L"pogget.fileIcon.omitOffset", context.omitOffset);
    values.Set(L"pogget.fileIcon.inlineView", context.inlineView);
    values.Set(L"pogget.fileIcon.gridWrap", context.gridWrap); values.Set(L"pogget.fileIcon.media", context.media);
    values.Set(L"pogget.fileIcon.searchActive", context.searchActive); values.Set(L"pogget.fileIcon.searchExpanded", context.searchExpanded);
    values.Set(L"pogget.fileIcon.searchLayout", context.searchLayout); values.Set(L"pogget.fileIcon.searchMaxHeight", context.searchMaxHeight);
}
class ViewTree {
public:
    // The compiler allows at most 32 nested blocks. Keep clip traversal on the
    // stack; neither an animation frame nor nested clipping allocates storage.
    struct ClipChain { std::array<std::size_t, 33> nodes{}; std::size_t count = 0; };
    static constexpr std::size_t Missing = std::wstring::npos;
    static constexpr std::size_t PresentationFlag = std::size_t{1} << (sizeof(std::size_t) * 8 - 1);
    static constexpr std::size_t MaxPresentations = 32768, MaxRepeatPasses = 16384;
    struct Node {
        const Block* block = nullptr;
        std::size_t parent = Missing;
        std::vector<std::size_t> children;
        PathMap<std::size_t> fields, hover;
        std::size_t toggle = Missing;
        mutable std::wstring pathSource;
        mutable std::shared_ptr<const std::vector<VectorPoint>> pathPoints;
        std::unique_ptr<GradientBinding> backgroundGradient, borderGradient;
        std::unique_ptr<RepeatBinding> repeat;
        std::size_t repeatOwner = Missing;
        bool nativeBackground = false;
        std::uint64_t repeatKey = 0;
    };
private:
    std::shared_ptr<const Document> document_;
    std::vector<Node> nodes_;
    std::vector<std::size_t> roots_;
    std::vector<PaintView> frame_, staging_;
    std::vector<double> hover_;
    std::vector<bool> hoverChanged_, changed_;
    std::vector<std::size_t> order_, stagingOrder_;
    std::vector<std::vector<std::size_t>> sortedSiblings_;
    std::uint64_t revision_ = 0;
    std::uint64_t publishedRevision_ = 0, resolutions_ = 0;
    Value defaultFill_ = 0.0, defaultColor_ = 16777215.0;
    bool hoverDirty_ = true;
    std::wstring diagnostic_;
    struct Presentation {
        PaintView view;
        std::size_t source = Missing, parent = Missing;
        std::uint64_t key = 0;
        bool repeated = false;
    };
    struct RepeatLimit final : std::runtime_error { using std::runtime_error::runtime_error; };
    std::vector<Presentation> presentations_, stagingPresentations_;
    std::vector<std::size_t> paintOrder_, paintSort_, firstChild_, nextSibling_;
    std::wstring repeatDiagnostic_;
    std::uint64_t presentationGeneration_ = 1;
    bool hasRepeats_ = false;
    static bool Metadata(std::wstring_view name) {
        return IsViewMetadata(name);
    }
    std::size_t Append(const Block& block, std::size_t parent, bool nativeBackground = false) {
        const auto id = nodes_.size(); nodes_.emplace_back();
        nodes_[id].block = &block; nodes_[id].parent = parent;
        nodes_[id].repeatKey = Vina::Random::Name(block.path);
        nodes_[id].nativeBackground = nativeBackground;
        nodes_[id].repeatOwner = parent == Missing ? Missing : nodes_[parent].repeatOwner;
        if (const auto repeat = block.Find(L"repeat")) {
            // This historic surface drives separate dot/active slots in the
            // native host. Keep its single-pass template completely intact.
            const auto slot = document_->Find(block.path + L".slot");
            const auto legacy = slot != Missing && document_->properties[slot].code.size() == 1 &&
                document_->properties[slot].code.front().op == Op::constant &&
                document_->properties[slot].constants.front() == Value(std::wstring(L"pageIndicatorSurface"));
            if (!legacy) {
                nodes_[id].repeat = std::make_unique<RepeatBinding>(*document_, *repeat);
                nodes_[id].repeatOwner = id; hasRepeats_ = true;
            }
        }
        for (const auto property : block.properties) {
            const auto& path = document_->properties[property].path;
            nodes_[id].fields.emplace(path.substr(block.path.size() + 1), property);
        }
        if (const auto state = block.Find(L"hover")) for (const auto property : state->properties) {
            const auto& path = document_->properties[property].path;
            nodes_[id].hover.emplace(path.substr(state->path.size() + 1), property);
        }
        const auto bindGradient = [&](std::wstring_view name) -> std::unique_ptr<GradientBinding> {
            const auto gradient = block.Find(name), state = block.Find(L"hover");
            const auto hot = state ? state->Find(name) : nullptr;
            if (hot && !gradient) throw std::runtime_error("hover gradient requires a base declaration");
            return gradient ? std::make_unique<GradientBinding>(*document_, *gradient, hot) : nullptr;
        };
        nodes_[id].backgroundGradient = bindGradient(L"backgroundGradient");
        nodes_[id].borderGradient = bindGradient(L"borderGradient");
        if (const auto toggle = nodes_[id].fields.find(L"toggle"); toggle != nodes_[id].fields.end()) {
            const auto& declaration = document_->properties[toggle->second];
            if (declaration.code.size() != 1 || declaration.code.front().op != Op::constant || !std::holds_alternative<std::wstring>(declaration.constants.front()))
                throw std::runtime_error("toggle requires a literal state variable path");
            const auto target = document_->Find(document_->StatePath(block.path, Text(declaration.constants.front())));
            if (!document_->IsState(target) || !std::holds_alternative<bool>(document_->properties[target].constants.front()))
                throw std::runtime_error("toggle requires a declared boolean state variable");
            nodes_[id].toggle = target;
        }
        for (const auto& child : block.children) if (!Metadata(child.name)) {
            const auto next = Append(child, id); nodes_[id].children.push_back(next);
        }
        return id;
    }
    PaintView Resolve(std::size_t id, Instance& values, const PaintView* parentView = nullptr) const {
        const auto& node = nodes_[id];
        if (!parentView && node.parent != Missing) parentView = &staging_[node.parent];
        const auto get = [&](std::wstring_view key, Value fallback) {
            const auto found = node.fields.find(key);
            return found == node.fields.end() ? fallback : values.Require(found->second, std::move(fallback));
        };
        const auto number = [&](std::wstring_view key, double fallback) {
            const auto base = Number(get(key, fallback));
            const auto hot = node.hover.find(key);
            const auto result = hot == node.hover.end() || hover_[id] == 0 ? base :
                base + (Number(values.Require(hot->second)) - base) * hover_[id];
            if (!std::isfinite(result)) throw std::runtime_error("non-finite view property");
            return result;
        };
        const auto bounded = [&](std::wstring_view key, double fallback, double low, double high) {
            const auto result = number(key, fallback);
            if (result < low || result > high) throw std::runtime_error("view property out of range");
            return result;
        };
        const auto color = [&](std::wstring_view key, std::uint32_t fallback) {
            const auto checked = [](const Value& value) {
                const auto result = Number(value);
                if (!std::isfinite(result) || result < 0 || result > 0xffffff || std::floor(result) != result)
                    throw std::runtime_error("color must be a COLORREF integer");
                return static_cast<std::uint32_t>(result);
            };
            const auto base = checked(get(key, static_cast<double>(fallback)));
            const auto hot = node.hover.find(key);
            if (hot == node.hover.end() || hover_[id] == 0) return base;
            const auto target = checked(values.Require(hot->second));
            std::uint32_t result = 0;
            for (unsigned shift = 0; shift < 24; shift += 8) {
                const auto from = static_cast<double>((base >> shift) & 255), to = static_cast<double>((target >> shift) & 255);
                result |= static_cast<std::uint32_t>(from + (to - from) * hover_[id]) << shift;
            }
            return result;
        };
        const auto text = [&](std::wstring_view key, std::wstring fallback = {}) { return Text(get(key, std::move(fallback))); };
        PaintView view;
        const auto type = text(L"type", node.children.empty() ? L"text" : L"group");
        if (type == L"group" || node.nativeBackground) view.kind = PaintKind::Group;
        else if (type == L"solid") view.kind = PaintKind::Solid;
        else if (type == L"rect" || type == L"rectangle" || type == L"button" || type == L"container") view.kind = PaintKind::Rectangle;
        else if (type == L"text") view.kind = PaintKind::Text;
        else if (type == L"icon") view.kind = PaintKind::Icon;
        else if (type == L"image") view.kind = PaintKind::Image;
        else if (type == L"glass") view.kind = PaintKind::Glass;
        else if (type == L"content") view.kind = PaintKind::Content;
        else if (type == L"path") view.kind = PaintKind::Path;
        else throw std::runtime_error("unsupported view primitive");
        view.bounds = {bounded(L"x", 0, -32768, 32768), bounded(L"y", 0, -32768, 32768),
            bounded(L"width", number(L"w", node.nativeBackground ? Number(values.Input(L"pogget.width", 480.0)) : 40), 0, 32768),
            bounded(L"height", number(L"h", node.nativeBackground ? Number(values.Input(L"pogget.height", 360.0)) : 40), 0, 32768)};
        view.visible = Truth(get(L"visible", true)); view.enabled = Truth(get(L"enabled", true));
        view.opacity = bounded(L"opacity", 1, 0, 1);
        view.fillOpacity = bounded(L"fillOpacity", 1, 0, 1);
        view.radius = bounded(L"radius", number(L"cornerRadius", 0), 0, 32768);
        view.blur = bounded(L"blur", 0, 0, 64);
        const auto blurRenderer = text(L"blurRenderer", L"title");
        if (blurRenderer != L"title" && blurRenderer != L"snapshot") throw std::runtime_error("unsupported blur renderer");
        view.snapshotBlur = blurRenderer == L"snapshot";
        view.imageCrop = Truth(get(L"imageCrop", false));
        const auto thumbnailPreference = get(L"preferThumbnail", false);
        if (!std::holds_alternative<bool>(thumbnailPreference)) throw std::runtime_error("preferThumbnail must be boolean");
        view.preferThumbnail = std::get<bool>(thumbnailPreference);
        view.imageSource = {bounded(L"imageSourceX", 0, 0, 32768), bounded(L"imageSourceY", 0, 0, 32768),
            bounded(L"imageSourceWidth", 0, 0, 32768), bounded(L"imageSourceHeight", 0, 0, 32768)};
        view.imageScaleX = bounded(L"imageScaleX", 1, .001, 8); view.imageScaleY = bounded(L"imageScaleY", 1, .001, 8);
        view.imagePivotX = bounded(L"imagePivotX", 0, -32768, 32768); view.imagePivotY = bounded(L"imagePivotY", 0, -32768, 32768);
        view.border = bounded(L"border", 0, 0, 64); view.borderOpacity = bounded(L"borderOpacity", 1, 0, 1);
        view.shadowOpacity = bounded(L"shadowOpacity", 0, 0, 1);
        view.shadowX = bounded(L"shadowX", 0, -256, 256); view.shadowY = bounded(L"shadowY", 4, -256, 256);
        view.shadowBlur = bounded(L"shadowBlur", 16, 0, 128); view.shadowQuality = bounded(L"shadowQuality", 4, 1, 32);
        view.contentScale = bounded(L"contentScale", 1, .001, 256);
        view.textSize = bounded(L"textSize", 14, .001, 256);
        view.textX = bounded(L"textX", 0, -32768, 32768);
        view.textY = bounded(L"textY", (view.bounds.height - view.textSize) * 0.5, -32768, 32768);
        view.hitPaddingX = bounded(L"hitPaddingX", 0, 0, 256); view.hitPaddingY = bounded(L"hitPaddingY", 0, 0, 256);
        view.holdDelay = bounded(L"holdDelay", 0.4, 0, 10);
        view.transition = bounded(L"transition", 0.2, 0, 10);
        view.unhoverTransition = bounded(L"unhoverTransition", view.transition, 0, 10);
        view.pressDuration = bounded(L"pressDuration", 0.15, 0, 10); view.releaseDuration = bounded(L"releaseDuration", 0.3, 0, 10);
        view.pressScale = bounded(L"pressScale", 0.85, 0, 8);
        view.holdDuration = bounded(L"holdDuration", 0.3, 0, 10); view.holdScale = bounded(L"holdScale", 0.9, 0, 8);
        view.holdOffset = bounded(L"holdOffset", 5, -256, 256);
        view.textShadowOpacity = bounded(L"textShadowOpacity", 0, 0, 1);
        view.textShadowScaleX = bounded(L"textShadowScaleX", 1, 0, 8); view.textShadowScaleY = bounded(L"textShadowScaleY", 1, 0, 8);
        view.textShadowRingOpacity = bounded(L"textShadowRingOpacity", 1, 0, 1);
        view.textShadowOnly = Truth(get(L"textShadowOnly", false));
        view.textFloatPosition = Truth(get(L"textFloatPosition", false));
        view.textOmitUnits = bounded(L"textOmitUnits", 0, 0, 32768);
        view.textColorFont = Truth(get(L"textColorFont", false));
        view.textAppFonts = Truth(get(L"textAppFonts", false));
        view.textLiteral = Truth(get(L"textLiteral", false));
        view.textNoWrap = Truth(get(L"textNoWrap", false));
        view.textClip = Truth(get(L"textClip", false));
        view.innerShadowOpacity = bounded(L"innerShadowOpacity", 0, 0, 1);
        view.innerShadowInset = bounded(L"innerShadowInset", .5, 0, 256);
        view.innerShadowDepth = bounded(L"innerShadowDepth", 2, 0, 256);
        view.innerShadowLowerOpacity = bounded(L"innerShadowLowerOpacity", 0, 0, 1);
        view.clipRadius = bounded(L"clipRadius", 0, 0, 32768);
        view.localClipped = Truth(get(L"clip", false));
        view.localClipLayer = Truth(get(L"clipLayer", false)) || view.clipRadius > 0;
        const auto clipAntialias = text(L"clipAntialias", L"perPrimitive");
        if (clipAntialias != L"perPrimitive" && clipAntialias != L"aliased") throw std::runtime_error("unsupported clip antialias mode");
        view.clipAliased = clipAntialias == L"aliased";
        view.textShadowX = bounded(L"textShadowX", 0, -256, 256); view.textShadowY = bounded(L"textShadowY", 1, -256, 256);
        view.textShadowBlur = bounded(L"textShadowBlur", 2, 0, 128); view.textShadowQuality = bounded(L"textShadowQuality", 3, 1, 32);
        view.glassOpacity = bounded(L"glassOpacity", 1, 0, 1); view.glassBorder = bounded(L"glassBorder", 1, 0, 64);
        view.glassGlowIntensity = bounded(L"glassGlowIntensity", 1, 0, 1);
        if (view.kind == PaintKind::Glass) {
            const auto renderer = text(L"glassRenderer", L"standard");
            if (renderer != L"standard" && renderer != L"lightEffect" && renderer != L"liquidGlass")
                throw std::runtime_error("unsupported glass renderer");
            view.lightEffect = renderer == L"lightEffect";
            view.liquidGlass = renderer == L"liquidGlass";
            view.glassBrightRim = view.liquidGlass && Truth(get(L"glassBrightRim", false));
            if (view.liquidGlass && node.fields.contains(L"glassGlowOpacity"))
                view.glassGlowOpacity = bounded(L"glassGlowOpacity", 0, 0, 1);
            const bool pointerX = node.fields.contains(L"glassPointerX"), pointerY = node.fields.contains(L"glassPointerY");
            if (pointerX != pointerY) throw std::runtime_error("glass pointer requires both coordinates");
            view.glassExplicitPointer = pointerX;
            view.glassPointerX = bounded(L"glassPointerX", 0, -32768, 32768);
            view.glassPointerY = bounded(L"glassPointerY", 0, -32768, 32768);
            view.glassTintColor = color(L"glassTintColor", 0);
            view.glassTintEnabled = Truth(get(L"glassTintEnabled", node.fields.contains(L"glassTintColor")));
            view.glassTintAmount = bounded(L"glassTintAmount", 0, 0, 1);
            view.glassCustomEdge = Truth(get(L"glassCustomEdge", false));
        }
        // Presence enables the existing relief fill, including numeric zero.
        // Boolean false switches it off without changing the primitive type.
        const auto texture = get(L"texture", false);
        view.textured = node.fields.contains(L"texture") &&
            (!std::holds_alternative<bool>(texture) || std::get<bool>(texture));
        view.texture = std::holds_alternative<bool>(texture) ? 0 : bounded(L"texture", 0, 0, 64);
        view.z = bounded(L"z", 0, -32768, 32768);
        const auto themeColor = [&](std::wstring_view key, std::wstring_view legacy, std::uint32_t fallback) {
            const auto value = Number(values.Input(key, values.Input(legacy, static_cast<double>(fallback))));
            if (!std::isfinite(value) || value < 0 || value > 0xffffff) throw std::runtime_error("invalid theme color");
            return static_cast<std::uint32_t>(value);
        };
        view.fill = color(L"background", themeColor(L"pogget.theme.bgSubtle", L"pogget.theme.midnight", 0));
        view.color = color(L"color", themeColor(L"pogget.theme.text", L"pogget.theme.white", 0xffffff));
        view.borderColor = color(L"borderColor", themeColor(L"pogget.theme.text", L"pogget.theme.white", 0xffffff)); view.shadowColor = color(L"shadowColor", 0);
        view.textShadowColor = color(L"textShadowColor", 0);
        if (node.backgroundGradient) view.backgroundGradient = node.backgroundGradient->Resolve(values, hover_[id]);
        if (node.borderGradient) view.borderGradient = node.borderGradient->Resolve(values, hover_[id]);
        if (view.backgroundGradient && view.textured) throw std::runtime_error("background gradient and texture are mutually exclusive");
        if (view.kind == PaintKind::Glass && (view.backgroundGradient || view.borderGradient))
            throw std::runtime_error("glass uses its material brushes; put gradients on a separate surface");
        const auto readBlend = [&](const Value& value, BlendMode fallback) {
            const auto* blend = std::get_if<std::wstring>(&value);
            if (!blend) throw std::runtime_error("blendMode must be a string");
            if (*blend == L"normal") return BlendMode::Normal;
            if (*blend == L"multiply") return BlendMode::Multiply;
            if (*blend == L"linearDodge") return BlendMode::LinearDodge;
            if (blend->empty()) return fallback;
            throw std::runtime_error("unsupported blendMode");
        };
        view.blendMode = readBlend(get(L"blendMode", std::wstring()), parentView ? parentView->blendMode : BlendMode::Normal);
        if (const auto hot = node.hover.find(L"blendMode"); hot != node.hover.end()) {
            const auto mode = readBlend(values.Require(hot->second), view.blendMode);
            if (hover_[id] >= .5) view.blendMode = mode;
        }
        view.borderOnly = Truth(get(L"borderOnly", view.kind==PaintKind::Path && !node.fields.contains(L"background") && !view.backgroundGradient));
        if(view.kind==PaintKind::Path){
            const auto source=text(L"points");
            if(!node.pathPoints || node.pathSource!=source){auto parsed=ParseVectorPoints(source);node.pathSource=source;node.pathPoints=std::move(parsed);}
            view.pathPoints=node.pathPoints;
            view.pathWidth=bounded(L"pathWidth",100,.001,32768);view.pathHeight=bounded(L"pathHeight",100,.001,32768);
            view.pathTension=bounded(L"tension",.25,0,1);
            view.pathClosed=Truth(get(L"closed",true));view.pathSmooth=Truth(get(L"smooth",false));
            if(view.pathClosed && view.pathPoints->size()<3)throw std::runtime_error("closed path requires at least three points");
            for(const auto& point:*view.pathPoints)if(std::abs(point.x/view.pathWidth*view.bounds.width)>1048576 || std::abs(point.y/view.pathHeight*view.bounds.height)>1048576)
                throw std::runtime_error("scaled path coordinates exceed 1048576 DIP");
        }
        const auto borderStyle = text(L"borderStyle", L"solid");
        if (borderStyle != L"solid" && borderStyle != L"dash") throw std::runtime_error("unsupported border style");
        view.borderDashed = borderStyle == L"dash";
        view.background = view.kind != PaintKind::Glass && view.kind != PaintKind::Path && (node.fields.contains(L"background") || view.backgroundGradient ||
            view.kind == PaintKind::Rectangle || view.kind == PaintKind::Solid);
        view.text = text(L"icon", text(L"label")); view.font = text(L"font", L"Segoe UI"); view.align = text(L"align", L"center");
        view.source = text(L"source", text(L"src")); view.action = text(L"action"); view.holdAction = text(L"holdAction");
        view.toggle = node.toggle;
        view.imageRenderer = text(L"imageRenderer", L"wic"); view.imageFit = text(L"imageFit", L"stretch");
        if (view.imageRenderer != L"wic" && view.imageRenderer != L"shell" && view.imageRenderer != L"resource")
            throw std::runtime_error("unsupported image renderer");
        if (view.imageFit != L"stretch" && view.imageFit != L"contain") throw std::runtime_error("unsupported image fit");
        view.slot = text(L"slot", node.nativeBackground ? L"containerBackground" : L""); view.interaction = text(L"interaction", text(L"role"));
        // The native component's background role is a settings adapter, not
        // an implicit interaction declaration for its decoration children.
        if (node.nativeBackground) view.interaction.clear();
        view.emphasized = Truth(get(L"emphasized", false));
        view.glassActive = Truth(get(L"glassActive", view.liquidGlass)); view.textRenderer = text(L"textRenderer");
        if (!view.textRenderer.empty() && view.textRenderer != L"glyph" && view.textRenderer != L"direct" && view.textRenderer != L"dwrite2" && view.textRenderer != L"dwrite3" && view.textRenderer != L"resource")
            throw std::runtime_error("unsupported text renderer");
        if (parentView) {
            const auto& parent = *parentView;
            view.bounds.x += parent.bounds.x; view.bounds.y += parent.bounds.y;
            view.opacity *= parent.opacity; view.visible = view.visible && parent.visible; view.enabled = view.enabled && parent.enabled;
            view.slot = view.slot.empty() ? parent.slot : std::move(view.slot);
            view.interaction = view.interaction.empty() ? parent.interaction : std::move(view.interaction);
            view.clip = parent.clip; view.clipped = parent.clipped; view.clipLayer = parent.clipLayer;
        }
        if (view.localClipped) {
            view.clipLayer = view.clipLayer || view.localClipLayer;
            if (view.clipped) {
                const auto right = (std::min)(view.clip.x + view.clip.width, view.bounds.x + view.bounds.width);
                const auto bottom = (std::min)(view.clip.y + view.clip.height, view.bounds.y + view.bounds.height);
                view.clip.x = (std::max)(view.clip.x, view.bounds.x); view.clip.y = (std::max)(view.clip.y, view.bounds.y);
                view.clip.width = (std::max)(0.0, right - view.clip.x); view.clip.height = (std::max)(0.0, bottom - view.clip.y);
            } else { view.clip = view.bounds; view.clipped = true; }
        }
        return view;
    }
    void BuildPresentations(Instance& values) {
        stagingPresentations_.clear(); repeatDiagnostic_.clear();
        std::size_t passes = 0;
        std::size_t repeatedRecords = 0;
        const auto ordinaryRecords = static_cast<std::size_t>(std::count_if(nodes_.begin(), nodes_.end(), [](const auto& node) { return node.repeatOwner == Missing; }));
        const auto emit = [&](const auto& recurse, std::size_t source, std::size_t parent, bool repeated, std::uint64_t key, bool expand) -> void {
            const auto& node = nodes_[source];
            if (expand && node.repeat) {
                const auto begin = stagingPresentations_.size(), savedPasses = passes, savedRecords = repeatedRecords;
                Instance::RepeatScope scope(values);
                try {
                    const auto plan = node.repeat->Read(values);
                    if (plan.count > MaxRepeatPasses - passes) throw RepeatLimit("scene exceeds 16384 repeat passes");
                    passes += plan.count;
                    for (std::size_t item = 0; item < plan.count; ++item) {
                        const auto itemKey = Vina::Random::Mix(key ^ node.repeatKey ^ Vina::Random::Mix(item));
                        values.SetRepeatItem(plan.Item(item, itemKey));
                        recurse(recurse, source, parent, true, itemKey, false);
                    }
                } catch (const std::exception& error) {
                    stagingPresentations_.resize(begin); passes = savedPasses; repeatedRecords = savedRecords;
                    // A global budget cannot leave only the first outer rows.
                    // Unwind to the outermost repeated layer before skipping.
                    if (repeated && dynamic_cast<const RepeatLimit*>(&error)) throw;
                    if (repeatDiagnostic_.empty()) repeatDiagnostic_ = node.block->path + L": " +
                        std::wstring(error.what(), error.what() + std::char_traits<char>::length(error.what()));
                }
                return;
            }
            if (repeated && repeatedRecords >= MaxPresentations - ordinaryRecords) throw RepeatLimit("scene exceeds 32768 presentation records");
            auto view = repeated ? Resolve(source, values, parent == Missing ? nullptr : &stagingPresentations_[parent].view) : staging_[source];
            if (repeated) ++resolutions_;
            const auto id = stagingPresentations_.size();
            stagingPresentations_.push_back({std::move(view), source, parent, key, repeated});
            if (repeated) ++repeatedRecords;
            for (const auto child : node.children) recurse(recurse, child, id, repeated, key, true);
        };
        for (const auto root : roots_) emit(emit, root, Missing, false, 0, true);
        // Publish representative source views only after every pass in a layer
        // succeeds. Empty/invalid layers have no paint or input representation.
        for (std::size_t id = 0; id < nodes_.size(); ++id) if (nodes_[id].repeatOwner != Missing) staging_[id].visible = false;
        std::vector<bool> represented(nodes_.size());
        for (const auto& entry : stagingPresentations_) if (entry.repeated && !represented[entry.source]) {
            staging_[entry.source] = entry.view; represented[entry.source] = true;
        }
        bool topologyChanged = presentations_.size() != stagingPresentations_.size();
        if (!topologyChanged) for (std::size_t i = 0; i < presentations_.size(); ++i) {
            const auto& a = presentations_[i]; const auto& b = stagingPresentations_[i];
            if (a.source != b.source || a.parent != b.parent || a.key != b.key) { topologyChanged = true; break; }
        }
        presentations_.swap(stagingPresentations_);
        if (topologyChanged) ++presentationGeneration_;
    }
    void SortPresentations() {
        const auto size = presentations_.size();
        paintSort_.resize(size); firstChild_.assign(size + 1, Missing); nextSibling_.resize(size);
        for (std::size_t i = 0; i < size; ++i) paintSort_[i] = i;
        std::sort(paintSort_.begin(), paintSort_.end(), [&](auto a, auto b) {
            const auto& x = presentations_[a]; const auto& y = presentations_[b];
            if (x.parent != y.parent) return x.parent < y.parent;
            return x.view.z == y.view.z ? a < b : x.view.z < y.view.z;
        });
        for (auto at = paintSort_.rbegin(); at != paintSort_.rend(); ++at) {
            const auto parent = presentations_[*at].parent == Missing ? size : presentations_[*at].parent;
            nextSibling_[*at] = firstChild_[parent]; firstChild_[parent] = *at;
        }
        paintOrder_.clear(); paintOrder_.reserve(size);
        const auto visit = [&](const auto& recurse, std::size_t parent) -> void {
            for (auto id = firstChild_[parent]; id != Missing; id = nextSibling_[id]) { paintOrder_.push_back(id | PresentationFlag); recurse(recurse, id); }
        };
        visit(visit, size);
    }
public:
    explicit ViewTree(std::shared_ptr<const Document> document) : document_(std::move(document)) {
        Instance literals(document_);
        for (const auto& component : document_->components) if (const auto view = component.Find(L"view")) {
            const auto type = literals.GetText(view->path + L".type");
            if (!type.starts_with(L"pogget.native.")) roots_.push_back(Append(*view, Missing));
            else if (type == L"pogget.native.Background" && std::any_of(view->children.begin(), view->children.end(), [](const auto& child) { return !Metadata(child.name); }))
                roots_.push_back(Append(*view, Missing, true));
        }
        frame_.resize(nodes_.size()); staging_.resize(nodes_.size()); hover_.resize(nodes_.size());
        hoverChanged_.resize(nodes_.size(), true); changed_.resize(nodes_.size());
        for (auto& view : frame_) view.visible = false;
        order_.reserve(nodes_.size()); stagingOrder_.reserve(nodes_.size());
        sortedSiblings_.reserve(nodes_.size() + 1);
        for (const auto& node : nodes_) sortedSiblings_.push_back(node.children);
        sortedSiblings_.push_back(roots_);
        if (hasRepeats_) {
            // Sorting/publication must not allocate after a newly staged
            // layer replaces the old one. These bounded index arrays are
            // shared by every layer, never multiplied by template size.
            paintOrder_.reserve(MaxPresentations); paintSort_.reserve(MaxPresentations);
            firstChild_.reserve(MaxPresentations + 1); nextSibling_.reserve(MaxPresentations);
        }
    }
    const auto& Nodes() const noexcept { return nodes_; }
    const auto& Frame() const noexcept { return frame_; }
    const auto& Order() const noexcept { return order_; }
    const auto& PaintOrder() const noexcept { return hasRepeats_ ? paintOrder_ : order_; }
    const auto& RepeatDiagnostic() const noexcept { return repeatDiagnostic_; }
    std::uint64_t PresentationGeneration() const noexcept { return presentationGeneration_; }
    bool IsPresentation(std::size_t id) const noexcept { return id != Missing && (id & PresentationFlag) != 0; }
    std::size_t Source(std::size_t id) const noexcept { return IsPresentation(id) ? presentations_[id & ~PresentationFlag].source : id; }
    std::size_t Parent(std::size_t id) const noexcept {
        if (!IsPresentation(id)) return nodes_[id].parent;
        const auto parent = presentations_[id & ~PresentationFlag].parent;
        return parent == Missing ? Missing : parent | PresentationFlag;
    }
    const PaintView& View(std::size_t id) const noexcept { return IsPresentation(id) ? presentations_[id & ~PresentationFlag].view : frame_[id]; }
    bool Repeated(std::size_t id) const noexcept { return IsPresentation(id) && presentations_[id & ~PresentationFlag].repeated; }
    const auto& Diagnostic() const noexcept { return diagnostic_; }
    ClipChain Clips(std::size_t id) const noexcept {
        ClipChain result;
        for (; id != Missing; id = Parent(id))
            if (View(id).localClipped) result.nodes[result.count++] = id;
        std::reverse(result.nodes.begin(), result.nodes.begin() + result.count);
        return result;
    }
    bool ClipHit(std::size_t id, double x, double y) const noexcept {
        for (; id != Missing; id = Parent(id)) {
            const auto& view = View(id);
            if (!view.localClipped) continue;
            const auto& box = view.bounds;
            if (!box.Contains(x, y)) return false;
            const auto rx = (std::min)(view.clipRadius, box.width * 0.5);
            const auto ry = (std::min)(view.clipRadius, box.height * 0.5);
            if (rx <= 0 || ry <= 0) continue;
            const auto dx = (x - (std::clamp)(x, box.x + rx, box.x + box.width - rx)) / rx;
            const auto dy = (y - (std::clamp)(y, box.y + ry, box.y + box.height - ry)) / ry;
            if (dx * dx + dy * dy > 1) return false;
        }
        return true;
    }
    std::uint64_t Resolutions() const noexcept { return resolutions_; }
    void Hover(std::size_t id, double value) {
        id = Source(id);
        if (id >= hover_.size() || !std::isfinite(value)) return;
        value = (std::clamp)(value, 0.0, 1.0);
        if (hover_[id] != value) { hover_[id] = value; hoverDirty_ = true; hoverChanged_[id] = true; }
    }
    bool Update(Instance& values) {
        // A rejected state transaction may return to an older Instance copy.
        // Revision numbers belong to that instance, not to the shared tree.
        if (publishedRevision_ > values.Revision()) { revision_ = publishedRevision_ = 0; hoverDirty_ = true; }
        if (revision_ == values.Revision() && !hoverDirty_) return diagnostic_.empty();
        try {
            // Resolve the entire frame before publishing. A malformed live
            // expression leaves geometry, painting and hit testing on the same
            // last-good frame, including when several properties changed.
            const auto defaultFill = values.Input(L"pogget.theme.bgSubtle", values.Input(L"pogget.theme.midnight", 0.0)),
                defaultColor = values.Input(L"pogget.theme.text", values.Input(L"pogget.theme.white", 16777215.0));
            const bool defaultsChanged = defaultFill != defaultFill_ || defaultColor != defaultColor_;
            bool orderChanged = publishedRevision_ == 0;
            bool repeatChanged = hasRepeats_ && publishedRevision_ == 0;
            bool ordinaryChanged = false;
            for (std::size_t id = 0; id < nodes_.size(); ++id) {
                const auto& node = nodes_[id];
                bool changed = defaultsChanged || hoverChanged_[id] || (node.parent != Missing && changed_[node.parent]);
                if (node.nativeBackground) changed = changed ||
                    (!node.fields.contains(L"width") && Number(values.Input(L"pogget.width", 480.0)) != frame_[id].bounds.width) ||
                    (!node.fields.contains(L"height") && Number(values.Input(L"pogget.height", 360.0)) != frame_[id].bounds.height);
                const auto dirty = [&](const auto& fields) {
                    return std::any_of(fields.begin(), fields.end(), [&](const auto& field) { return values.PropertyRevision(field.second) > publishedRevision_; });
                };
                changed = changed || dirty(node.fields) || dirty(node.hover) ||
                    (node.backgroundGradient && node.backgroundGradient->Changed(values, publishedRevision_)) ||
                    (node.borderGradient && node.borderGradient->Changed(values, publishedRevision_));
                changed_[id] = changed;
                repeatChanged = repeatChanged || (node.repeat && node.repeat->Changed(values, publishedRevision_)) || (node.repeatOwner != Missing && changed);
                if (changed && node.repeatOwner == Missing) {
                    ordinaryChanged = true;
                    staging_[id] = Resolve(id, values); ++resolutions_;
                    orderChanged = orderChanged || staging_[id].z != frame_[id].z;
                }
                else staging_[id] = frame_[id];
            }
            if (hasRepeats_) {
                if (repeatChanged) BuildPresentations(values);
                else if (ordinaryChanged) for (auto& entry : presentations_)
                    if (!entry.repeated && changed_[entry.source]) entry.view = staging_[entry.source];
                if (repeatChanged || orderChanged) SortPresentations();
            }
            // Geometry/opacity/hover animation does not change stacking order.
            // Topology is immutable for the lifetime of this tree.
            if (orderChanged) {
                stagingOrder_.clear();
                const auto append = [&](const auto& recurse, std::size_t parent) -> void {
                    auto& siblings = sortedSiblings_[parent];
                    std::sort(siblings.begin(), siblings.end(), [&](auto a, auto b) {
                        return staging_[a].z == staging_[b].z ? a < b : staging_[a].z < staging_[b].z;
                    });
                    // Sibling z order defines stacking contexts. Children cannot
                    // escape their group and jump over another group's controls.
                    for (const auto id : siblings) { stagingOrder_.push_back(id); recurse(recurse, id); }
                };
                append(append, nodes_.size());
                order_.swap(stagingOrder_);
            }
            frame_.swap(staging_); diagnostic_.clear();
            publishedRevision_ = values.Revision(); defaultFill_ = defaultFill; defaultColor_ = defaultColor;
            std::fill(hoverChanged_.begin(), hoverChanged_.end(), false);
        } catch (const std::exception& error) { diagnostic_ = std::wstring(error.what(), error.what() + std::char_traits<char>::length(error.what())); }
        revision_ = values.Revision(); hoverDirty_ = false;
        return diagnostic_.empty();
    }
    std::size_t Hit(double x, double y, std::wstring_view slot = {}) const noexcept {
        const auto& paint = PaintOrder();
        for (auto at = paint.rbegin(); at != paint.rend(); ++at) {
            const auto& view = View(*at);
            if (view.slot == slot && (!view.action.empty() || !view.holdAction.empty() || view.toggle != Missing) && view.Hit(x, y) && ClipHit(*at, x, y)) return *at;
        }
        return Missing;
    }
};
// Optional world-coordinate enter/retain regions. The larger retained region
// keeps an expanding control open while the pointer moves to its children.
class PointerHoverRegion {
    std::array<std::size_t, 9> fields_{};
public:
    PointerHoverRegion(const Document& document, std::wstring_view path) {
        constexpr std::array<std::wstring_view, 9> keys{L"x", L"y", L"width", L"height", L"retainX", L"retainY", L"retainWidth", L"retainHeight", L"enabled"};
        for (std::size_t i = 0; i < keys.size(); ++i) fields_[i] = document.Find(std::wstring(path) + L".hoverRegion." + std::wstring(keys[i]));
    }
    bool Hit(Instance& values, const PaintView& view, bool retained, double x, double y) const {
        if (!view.visible || !view.enabled || view.opacity <= 0.001 || !Truth(values.Require(fields_[8], true))) return false;
        const auto read = [&](std::size_t i, double fallback, bool size) {
            const auto n = Number(values.Require(fields_[i], fallback));
            if (!std::isfinite(n) || std::abs(n) > 32768 || (size && n < 0)) throw std::runtime_error("invalid hover region bounds");
            return n;
        };
        ViewBounds enter{read(0, view.bounds.x, false), read(1, view.bounds.y, false), read(2, view.bounds.width, true), read(3, view.bounds.height, true)};
        ViewBounds keep{read(4, enter.x, false), read(5, enter.y, false), read(6, enter.width, true), read(7, enter.height, true)};
        const auto& box = retained ? keep : enter;
        return box.width > 0 && box.height > 0 && x >= box.x && x <= box.x + box.width && y >= box.y && y <= box.y + box.height;
    }
};
// Shared by source validation and the runtime's atomic external reload path.
// A slot-free older skin keeps its native viewport scope.
inline bool ValidMarkdownEditorViewport(const ViewTree& tree) noexcept {
    bool declared=false;std::size_t resources=0;
    for(const auto& view:tree.Frame()) if(view.slot==L"markdownEditorViewport") {
        declared=true;
        if(view.source==L"markdownEditorViewport") {
            if(view.kind!=PaintKind::Content || ++resources>1) return false;
        }
    }
    return !declared || resources==1;
}
struct MotionTarget {
    double x = 0, y = 0, width = 0, height = 0, radius = 0, shadowY = 0, shadowAlpha = 0, borderAlpha = 0;
};
struct TitleMotionSettings {
    double collapseDuration = 0.4, transitionDuration = 0.4, searchDuration = 0.4;
    double searchFrom = -4, searchTo = 0;
};
struct TabMotionSettings {
    double hoverDuration = 0.22, unhoverDuration = 0.16, selectionDuration = 0.24, deselectionDuration = 0.18, layoutDuration = 0.18;
};
struct TabPresentationContext {
    double index = 0, count = 1, cursor = 0, totalWeight = 1;
    bool selected = false, drawIsland = false;
    std::uint32_t accent = 0, textColor = 0;
};
inline void SetTabContext(Instance& values, const TabPresentationContext& state) {
    values.Set(L"pogget.tab.index", state.index); values.Set(L"pogget.tab.count", state.count);
    values.Set(L"pogget.tab.cursor", state.cursor); values.Set(L"pogget.tab.totalWeight", state.totalWeight);
    values.Set(L"pogget.tab.selected", state.selected); values.Set(L"pogget.tab.drawIsland", state.drawIsland);
    values.Set(L"pogget.tab.accent", static_cast<double>(state.accent)); values.Set(L"pogget.tab.textColor", static_cast<double>(state.textColor));
}
struct TabPresentationLayout {
    ViewBounds bounds, island;
    double nextX = 0, stripX = 0, stripWidth = 0, islandRadius = 0;
    TabMotionSettings motion;
    bool active = true;
};
struct TabStripMetrics { double reserve = 0, titleExtension = 0, minimumHeight = 0, collapsedGap = 0; };
struct InlineSearchLayout {
    double backSurfaceX = 20, cancelSurfaceX = 0, surfaceY = 0, surfaceWidth = 38;
    double backButtonX = 24, cancelButtonX = 0, buttonY = 0;
    double searchX = 20, searchY = 0, searchWidth = 1, resultsExtraY = 0;
    bool usesSecondRow = false;
};
class InlineSearchLayoutBinding {
    std::array<std::size_t, 12> fields_{};
    std::optional<InlineSearchLayout> lastGood_;
public:
    InlineSearchLayoutBinding(const Document& document, const std::wstring& path) {
        const wchar_t* names[] = {L"backSurfaceX",L"cancelSurfaceX",L"surfaceY",L"surfaceWidth",L"backButtonX",L"cancelButtonX",L"buttonY",
            L"searchX",L"searchY",L"searchWidth",L"resultsExtraY",L"usesSecondRow"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".motion." + names[i]);
    }
    std::optional<InlineSearchLayout> Read(Instance& values) {
        try {
            const auto number = [&](std::size_t i, double low, double high) {
                if (fields_[i] == ViewTree::Missing) throw std::runtime_error("missing inline search layout property");
                const auto n = Number(values.Require(fields_[i]));
                if (!std::isfinite(n) || n < low || n > high) throw std::runtime_error("inline search layout out of range");
                return n;
            };
            if (fields_[11] == ViewTree::Missing) throw std::runtime_error("missing inline search row policy");
            InlineSearchLayout next{number(0,-32768,32768),number(1,-32768,32768),number(2,-32768,32768),number(3,0,32768),
                number(4,-32768,32768),number(5,-32768,32768),number(6,-32768,32768),number(7,-32768,32768),number(8,-32768,32768),
                number(9,0,32768),number(10,0,32768),Truth(values.Require(fields_[11], false))};
            lastGood_ = next; return next;
        } catch (const std::exception&) { return std::nullopt; }
    }
    const auto& LastGood() const noexcept { return lastGood_; }
};
struct InlineContentContext {
    double width = 480, height = 360, startX = 0, startY = 0, startWidth = 64, startHeight = 64;
    double progress = 0, switchProgress = 0, titleOffset = 60, color = 0, compatible = 0;
    bool visible = false, exiting = false, switching = false, exitSnapshot = false, switchSnapshot = false;
    double searchExtraY = 0, scrollDepth = 0;
    bool search = false, searchChrome = false, upward = false;
};
inline void SetInlineContentContext(Instance& values, const InlineContentContext& context) {
#define POGGET_INLINE_CONTENT_FACT(name) values.Set(L"pogget.inlineContent." L###name, context.name)
    POGGET_INLINE_CONTENT_FACT(width); POGGET_INLINE_CONTENT_FACT(height);
    POGGET_INLINE_CONTENT_FACT(startX); POGGET_INLINE_CONTENT_FACT(startY); POGGET_INLINE_CONTENT_FACT(startWidth); POGGET_INLINE_CONTENT_FACT(startHeight);
    POGGET_INLINE_CONTENT_FACT(progress); POGGET_INLINE_CONTENT_FACT(switchProgress); POGGET_INLINE_CONTENT_FACT(titleOffset);
    POGGET_INLINE_CONTENT_FACT(color); POGGET_INLINE_CONTENT_FACT(compatible); POGGET_INLINE_CONTENT_FACT(visible);
    POGGET_INLINE_CONTENT_FACT(exiting); POGGET_INLINE_CONTENT_FACT(switching); POGGET_INLINE_CONTENT_FACT(exitSnapshot); POGGET_INLINE_CONTENT_FACT(switchSnapshot);
    POGGET_INLINE_CONTENT_FACT(searchExtraY); POGGET_INLINE_CONTENT_FACT(scrollDepth);
    POGGET_INLINE_CONTENT_FACT(search); POGGET_INLINE_CONTENT_FACT(searchChrome); POGGET_INLINE_CONTENT_FACT(upward);
#undef POGGET_INLINE_CONTENT_FACT
}
struct InlineContentAnimationContext {
    double progress = 0, switchProgress = 0;
    bool editing = false, visible = false, exiting = false, switching = false;
};
struct InlineContentTransition { double duration, x1, y1, x2, y2; };
struct InlineContentAnimationSettings {
    InlineContentTransition enter{.42f, .2f, .8f, .25f, 1.0f};
    InlineContentTransition exit{.32f, .22, .8, .25, 1.0};
    InlineContentTransition layerSwitch{.25f, .33f, 1.0f, .68f, 1.0f};
};
class InlineContentAnimationBinding {
    std::array<std::size_t, 15> fields_{};
    std::array<std::uint64_t, 15> revisions_{};
    std::optional<InlineContentAnimationSettings> cached_;
public:
    InlineContentAnimationBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"enterDuration", L"enterX1", L"enterY1", L"enterX2", L"enterY2",
            L"exitDuration", L"exitX1", L"exitY1", L"exitX2", L"exitY2",
            L"switchDuration", L"switchX1", L"switchY1", L"switchX2", L"switchY2"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".animation." + names[i]);
    }
    const InlineContentAnimationSettings* Read(Instance& values) {
        try {
            std::array<std::uint64_t, 15> revisions{};
            for (std::size_t i = 0; i < fields_.size(); ++i) {
                if (fields_[i] == ViewTree::Missing) return nullptr;
                revisions[i] = values.PropertyRevision(fields_[i]);
            }
            if (cached_ && revisions == revisions_) return &*cached_;
            const auto number = [&](std::size_t i) {
                const auto value = Number(values.Require(fields_[i]));
                if (!std::isfinite(value) || value < 0 || value > (i % 5 == 0 ? 10.0 : 1.0))
                    throw std::runtime_error("invalid inline content animation policy");
                return value;
            };
            const auto transition = [&](std::size_t i) {
                return InlineContentTransition{number(i),number(i+1),number(i+2),number(i+3),number(i+4)};
            };
            cached_ = InlineContentAnimationSettings{transition(0),transition(5),transition(10)};
            revisions_ = revisions; return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};

inline void SetMarkdownEditorContext(Instance& values, const VinaMarkdownPresentation::Context& context) {
#define POGGET_MARKDOWN_FACT(name) values.Set(L"pogget.markdownEditor." L###name, context.name)
    POGGET_MARKDOWN_FACT(width); POGGET_MARKDOWN_FACT(height); POGGET_MARKDOWN_FACT(zoom); POGGET_MARKDOWN_FACT(layoutZoom);
    POGGET_MARKDOWN_FACT(textWidth); POGGET_MARKDOWN_FACT(textHeight); POGGET_MARKDOWN_FACT(nativeMargin); POGGET_MARKDOWN_FACT(nativeTextSize);
    POGGET_MARKDOWN_FACT(wrap);
    POGGET_MARKDOWN_FACT(layoutScale);
#undef POGGET_MARKDOWN_FACT
}
inline void SetMarkdownEditorPaintContext(Instance& values, const VinaMarkdownPresentation::PaintContext& context) {
    SetMarkdownEditorContext(values, context);
#define POGGET_MARKDOWN_PAINT_FACT(name) values.Set(L"pogget.markdownEditor." L###name, context.name)
    POGGET_MARKDOWN_PAINT_FACT(x); POGGET_MARKDOWN_PAINT_FACT(y); POGGET_MARKDOWN_PAINT_FACT(nativeRadius);
    POGGET_MARKDOWN_PAINT_FACT(nativeBorder); POGGET_MARKDOWN_PAINT_FACT(nativeBgAlpha); POGGET_MARKDOWN_PAINT_FACT(nativeBorderAlpha);
    POGGET_MARKDOWN_PAINT_FACT(background); POGGET_MARKDOWN_PAINT_FACT(textColor); POGGET_MARKDOWN_PAINT_FACT(borderColor);
    POGGET_MARKDOWN_PAINT_FACT(scrollX); POGGET_MARKDOWN_PAINT_FACT(scrollY); POGGET_MARKDOWN_PAINT_FACT(caretX);
    POGGET_MARKDOWN_PAINT_FACT(caretY); POGGET_MARKDOWN_PAINT_FACT(caretHeight); POGGET_MARKDOWN_PAINT_FACT(caretOpacity);
    POGGET_MARKDOWN_PAINT_FACT(selectionX); POGGET_MARKDOWN_PAINT_FACT(selectionY); POGGET_MARKDOWN_PAINT_FACT(selectionWidth);
    POGGET_MARKDOWN_PAINT_FACT(selectionHeight); POGGET_MARKDOWN_PAINT_FACT(hintOpacity); POGGET_MARKDOWN_PAINT_FACT(staticText);
    POGGET_MARKDOWN_PAINT_FACT(editing); POGGET_MARKDOWN_PAINT_FACT(selected); POGGET_MARKDOWN_PAINT_FACT(hasLayout);
    POGGET_MARKDOWN_PAINT_FACT(verticalHover); POGGET_MARKDOWN_PAINT_FACT(horizontalHover);
    POGGET_MARKDOWN_PAINT_FACT(verticalDrag); POGGET_MARKDOWN_PAINT_FACT(horizontalDrag); POGGET_MARKDOWN_PAINT_FACT(zoomEnabled);
    POGGET_MARKDOWN_PAINT_FACT(drawX); POGGET_MARKDOWN_PAINT_FACT(drawY); POGGET_MARKDOWN_PAINT_FACT(scale); POGGET_MARKDOWN_PAINT_FACT(masterAlpha);
#undef POGGET_MARKDOWN_PAINT_FACT
    values.SetText(L"pogget.markdownEditor.placeholder", context.placeholder);
}
class MarkdownEditorGeometryBinding {
    std::array<std::size_t, VinaMarkdownPresentation::Fields.size()> fields_{};
    std::array<std::uint64_t, VinaMarkdownPresentation::Fields.size() + 1> revisions_{};
    std::size_t font_ = ViewTree::Missing;
    std::optional<VinaMarkdownPresentation::Geometry> cached_;
public:
    MarkdownEditorGeometryBinding(const Document& document, const std::wstring& path) {
        for (std::size_t i=0; i<fields_.size(); ++i)
            fields_[i] = document.Find(path + L".editor." + std::wstring(VinaMarkdownPresentation::Fields[i].name));
        font_ = document.Find(path + L".editor.font");
    }
    const VinaMarkdownPresentation::Geometry* Read(Instance& values) {
        try {
            std::array<std::uint64_t, VinaMarkdownPresentation::Fields.size() + 1> revisions{};
            if (font_ == ViewTree::Missing) return nullptr;
            revisions.back() = values.PropertyRevision(font_);
            for(std::size_t i=0; i<fields_.size(); ++i) {
                if(fields_[i] == ViewTree::Missing) return nullptr;
                revisions[i] = values.PropertyRevision(fields_[i]);
            }
            if(cached_ && revisions == revisions_) return &*cached_;
            VinaMarkdownPresentation::Geometry next;
            for(std::size_t i=0; i<fields_.size(); ++i) {
                const auto value = Number(values.Require(fields_[i]));
                const auto& spec = VinaMarkdownPresentation::Fields[i];
                if(!std::isfinite(value) || value < spec.minimum || value > spec.maximum)
                    throw std::runtime_error("invalid Markdown editor geometry or timing");
                next.*(spec.member) = value;
            }
            next.font = Text(values.Require(font_));
            if(next.font.empty() || next.font.size()>256 || next.verticalThumb>next.verticalTrack || next.horizontalThumb>next.horizontalTrack)
                throw std::runtime_error("invalid Markdown editor font or scrollbar range");
            cached_ = std::move(next); revisions_ = revisions; return &*cached_;
        } catch(const std::exception&) { return nullptr; }
    }
};

struct InlineContentLayout {
    double editorX = 0, editorY = 0, editorWidth = 0, editorHeight = 0;
    double iconsX = 0, iconsY = 0, layoutWidth = 0, viewportWidth = 0, viewportHeight = 0;
    double iconsAlpha = 0, viewTop = 0, viewBottom = 0, cullMargin = 0, expansionMargin = 0;
};
// Host geometry also feeds native measurement, input rectangles and resource
// culling. Metadata has no independent paint or hit nodes.
class InlineContentLayoutBinding {
    std::array<std::size_t, 14> fields_{};
    std::array<std::uint64_t, 14> revisions_{};
    std::optional<InlineContentLayout> cached_;
public:
    InlineContentLayoutBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"editorX", L"editorY", L"editorWidth", L"editorHeight", L"iconsX", L"iconsY",
            L"layoutWidth", L"viewportWidth", L"viewportHeight", L"iconsAlpha", L"viewTop", L"viewBottom", L"cullMargin", L"expansionMargin"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".hostLayout." + names[i]);
    }
    const InlineContentLayout* Read(Instance& values) {
        try {
            std::array<std::uint64_t, 14> revisions{};
            for (std::size_t i = 0; i < fields_.size(); ++i) {
                if (fields_[i] == ViewTree::Missing) return nullptr;
                revisions[i] = values.PropertyRevision(fields_[i]);
            }
            if (cached_ && revisions == revisions_) return &*cached_;
            const auto number = [&](std::size_t i, double low, double high) {
                const auto value = Number(values.Require(fields_[i]));
                if (!std::isfinite(value) || value < low || value > high) throw std::runtime_error("invalid inline content host layout");
                return value;
            };
            const InlineContentLayout next{number(0,-32768,32768),number(1,-32768,32768),number(2,0,32768),number(3,0,32768),
                number(4,-32768,32768),number(5,-1073741823,1073741823),number(6,0,32768),number(7,0,32768),number(8,0,32768),
                number(9,0,1),number(10,-32768,32768),number(11,-32768,32768),number(12,0,32768),number(13,0,32768)};
            cached_ = next; revisions_ = revisions; return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
struct PageIndicatorContext {
    double width = 480, height = 360, count = 1, position = 0;
    bool visible = false, vertical = false;
};
inline void SetPageIndicatorContext(Instance& values, const PageIndicatorContext& context) {
    values.Set(L"pogget.pageIndicator.width", context.width); values.Set(L"pogget.pageIndicator.height", context.height);
    values.Set(L"pogget.pageIndicator.count", context.count); values.Set(L"pogget.pageIndicator.position", context.position);
    values.Set(L"pogget.pageIndicator.visible", context.visible); values.Set(L"pogget.pageIndicator.vertical", context.vertical);
    values.Set(L"pogget.pageIndicator.index", 0.0);
}
// Native repetition submits a declared primitive; it never computes its
// geometry, chooses a style, or installs input nodes for the repeated item.
class PageIndicatorBinding {
    std::size_t count_;
    std::uint64_t revision_ = 0;
    std::optional<int> cached_;
public:
    PageIndicatorBinding(const Document& document, const std::wstring& path) : count_(document.Find(path + L".repeat.count")) {}
    std::optional<int> ReadCount(Instance& values) {
        if (count_ == ViewTree::Missing) return std::nullopt;
        const auto revision = values.PropertyRevision(count_);
        if (cached_ && revision == revision_) return cached_;
        try {
            const auto number = Number(values.Require(count_));
            if (!std::isfinite(number) || number < 0 || number > 256 || std::floor(number) != number) return std::nullopt;
            cached_ = static_cast<int>(number); revision_ = revision;
            return cached_;
        } catch (const std::exception&) { return std::nullopt; }
    }
};
struct InlineNavigationMotion {
    double hideOffset = -50, showOffset = 0, duration = .35;
    double scrollDelta = 1, pointerArea = 100, topThreshold = 5;
};
class InlineNavigationBinding {
    std::array<std::size_t, 6> fields_{};
    std::array<std::uint64_t, 6> revisions_{};
    std::optional<InlineNavigationMotion> cached_;
public:
    InlineNavigationBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"hideOffset", L"showOffset", L"duration", L"scrollDelta", L"pointerArea", L"topThreshold"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".motion." + names[i]);
    }
    const InlineNavigationMotion* Read(Instance& values) {
        std::array<std::uint64_t, 6> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            if (fields_[i] == ViewTree::Missing) return nullptr;
            revisions[i] = values.PropertyRevision(fields_[i]);
        }
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double minimum, double maximum) {
                const auto value = Number(values.Require(fields_[i]));
                if (!std::isfinite(value) || value < minimum || value > maximum) throw std::runtime_error("invalid inline navigation motion");
                return value;
            };
            const InlineNavigationMotion next{number(0, -32768, 32768), number(1, -32768, 32768), number(2, 0, 10),
                number(3, 0, 32768), number(4, 0, 32768), number(5, 0, 32768)};
            cached_ = next; revisions_ = revisions;
            return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
struct EditorPresentationSettings {
    double padding = 10, textSize = 15, caretDuration = static_cast<double>(.6f);
    std::wstring font = L"Segoe UI";
};
// Metadata supplies the native editor's measurement and animation policy.
// Painting remains ordinary view primitives, including selection and caret.
struct FileIconTextSettings {
    double titleWidth = 0, titleSize = 14, detailSize = 14, omitOffset = 0, omitScale = 1;
    bool measureDetail = false;
    std::wstring font = L"Segoe UI";
};
class FileIconTextBinding {
    std::array<std::size_t, 7> fields_{};
    std::array<std::uint64_t, 7> revisions_{};
    std::optional<FileIconTextSettings> cached_;
public:
    FileIconTextBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"titleWidth", L"titleSize", L"detailSize", L"omitOffset", L"measureDetail", L"font", L"omitScale"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".textLayout." + names[i]);
    }
    const FileIconTextSettings* Read(Instance& values) {
        std::array<std::uint64_t, 7> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i) revisions[i] = fields_[i] == ViewTree::Missing ? 0 : values.PropertyRevision(fields_[i]);
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double fallback, double low, double high) {
                const auto n = Number(values.Require(fields_[i], fallback));
                if (!std::isfinite(n) || n < low || n > high) throw std::runtime_error("file text measurement property out of range");
                return n;
            };
            const auto width = number(0, 0, 0, 32768), titleSize = number(1, 14, 1, 256), detailSize = number(2, 14, 1, 256);
            const auto omit = number(3, 0, -32768, 32768);
            const auto omitScale = number(6, 1, .001, 256);
            const auto measure = Truth(values.Require(fields_[4], false));
            std::optional<std::wstring> font;
            if (!cached_ || revisions[5] != revisions_[5]) {
                font = Text(values.Require(fields_[5], std::wstring(L"Segoe UI")));
                if (font->empty() || font->size() > 256) throw std::runtime_error("invalid file text font");
            }
            if (!cached_) cached_.emplace();
            cached_->titleWidth = width; cached_->titleSize = titleSize; cached_->detailSize = detailSize;
            cached_->omitOffset = omit; cached_->omitScale = omitScale; cached_->measureDetail = measure;
            if (font) cached_->font = std::move(*font);
            revisions_ = revisions; return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
struct FileGridTextSettings {
    double width = 0, textSize = 10, interactionWidth = 0, interactionTextSize = 10, searchHeight = 14;
    bool wrap = false, centered = true;
    std::wstring font = L"Segoe UI";
};
class FileGridTextBinding {
    std::array<std::size_t, 8> fields_{};
    std::array<std::uint64_t, 8> revisions_{};
    std::optional<FileGridTextSettings> cached_;
public:
    FileGridTextBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"width", L"textSize", L"wrap", L"centered", L"font", L"interactionWidth", L"interactionTextSize", L"searchHeight"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".gridLayout." + names[i]);
    }
    const FileGridTextSettings* Read(Instance& values) {
        std::array<std::uint64_t, 8> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i) revisions[i] = fields_[i] == ViewTree::Missing ? 0 : values.PropertyRevision(fields_[i]);
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double fallback, double low, double high) {
                const auto n = Number(values.Require(fields_[i], fallback));
                if (!std::isfinite(n) || n < low || n > high) throw std::runtime_error("invalid grid text measurement geometry");
                return n;
            };
            const auto width = number(0, 0, 0, 32768), size = number(1, 10, 1, 256);
            const auto interactionWidth = number(5, width, 0, 32768), interactionSize = number(6, size, 1, 256);
            const auto searchHeight = number(7, 14, 0, 32768);
            const auto wrap = Truth(values.Require(fields_[2], false)), centered = Truth(values.Require(fields_[3], true));
            std::optional<std::wstring> font;
            if (!cached_ || revisions[4] != revisions_[4]) {
                font = Text(values.Require(fields_[4], std::wstring(L"Segoe UI")));
                if (font->empty() || font->size() > 256) throw std::runtime_error("invalid grid text font");
            }
            if (!cached_) cached_.emplace();
            cached_->width = width; cached_->textSize = size; cached_->wrap = wrap; cached_->centered = centered;
            cached_->interactionWidth = interactionWidth; cached_->interactionTextSize = interactionSize;
            cached_->searchHeight = searchHeight;
            if (font) cached_->font = std::move(*font);
            revisions_ = revisions; return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
// Whole-widget motion is read per icon; invalid repeated rows never reuse the
// previous icon's transform. Cache unchanged declarations by property revision.
struct FileIconMotionSettings {
    double x = 20, y = 70, scaleX = 1, scaleY = 1, pivotX = 0, pivotY = 0;
    bool active = false;
};
class FileIconMotionBinding {
    std::array<std::size_t, 7> fields_{};
    std::array<std::uint64_t, 7> revisions_{};
    std::optional<FileIconMotionSettings> cached_;
public:
    FileIconMotionBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"x", L"y", L"scaleX", L"scaleY", L"pivotX", L"pivotY", L"active"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".motion." + names[i]);
    }
    const FileIconMotionSettings* Read(Instance& values) {
        std::array<std::uint64_t, 7> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            if (fields_[i] == ViewTree::Missing) return nullptr;
            revisions[i] = values.PropertyRevision(fields_[i]);
        }
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double low, double high) {
                const auto value = Number(values.Require(fields_[i]));
                if (!std::isfinite(value) || value < low || value > high) throw std::runtime_error("invalid file motion property");
                return value;
            };
            const FileIconMotionSettings next{number(0, -32768, 32768), number(1, -32768, 32768),
                number(2, .001, 8), number(3, .001, 8), number(4, -32768, 32768), number(5, -32768, 32768),
                Truth(values.Require(fields_[6]))};
            cached_ = next; revisions_ = revisions;
            return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
struct FileIconAnimationSettings {
    double hoverDuration = .25, unhoverDuration = .25, pressDuration = .15, releaseDuration = .25;
    double rightPressDuration = .1, rightReleaseDuration = .2, rightPush = .6;
};
class FileIconAnimationBinding {
    std::array<std::size_t, 7> fields_{};
    std::array<std::uint64_t, 7> revisions_{};
    std::optional<FileIconAnimationSettings> cached_;
public:
    FileIconAnimationBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"hoverDuration", L"unhoverDuration", L"pressDuration", L"releaseDuration",
            L"rightPressDuration", L"rightReleaseDuration", L"rightPush"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".animation." + names[i]);
    }
    const FileIconAnimationSettings* Read(Instance& values) {
        std::array<std::uint64_t, 7> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            if (fields_[i] == ViewTree::Missing) return nullptr;
            revisions[i] = values.PropertyRevision(fields_[i]);
        }
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double maximum) {
                const auto value = Number(values.Require(fields_[i]));
                if (!std::isfinite(value) || value < 0 || value > maximum) throw std::runtime_error("invalid file animation policy");
                return value;
            };
            const FileIconAnimationSettings next{number(0, 10), number(1, 10), number(2, 10), number(3, 10),
                number(4, 10), number(5, 10), number(6, 1)};
            cached_ = next; revisions_ = revisions;
            return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
// Native text preparation consumes an excerpt budget and optional title
// measurement policy; layout and paint remain ordinary Vina view nodes.
struct FilePreviewSettings {
    int excerptUnits = 18;
    double titleWidth = 0, titleSize = 10;
    bool titleWrap = false;
    std::wstring titleFont = L"Segoe UI";
};
class FilePreviewBinding {
    std::array<std::size_t, 5> fields_{};
    std::array<std::uint64_t, 5> revisions_{};
    std::optional<FilePreviewSettings> cached_;
public:
    FilePreviewBinding(const Document& document, const std::wstring& path) {
        constexpr const wchar_t* names[] = {L"excerptUnits", L"titleWidth", L"titleSize", L"titleWrap", L"titleFont"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".previewLayout." + names[i]);
    }
    const FilePreviewSettings* Read(Instance& values) {
        if (fields_[0] == ViewTree::Missing) return nullptr;
        std::array<std::uint64_t, 5> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i)
            revisions[i] = fields_[i] == ViewTree::Missing ? 0 : values.PropertyRevision(fields_[i]);
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double fallback, double low, double high) {
                const auto value = Number(values.Require(fields_[i], fallback));
                if (!std::isfinite(value) || value < low || value > high) throw std::runtime_error("invalid preview measurement policy");
                return value;
            };
            const auto units = number(0, 18, 1, 32768), width = number(1, 0, 0, 32768), size = number(2, 10, .001, 256);
            if (std::floor(units) != units) return nullptr;
            const bool wrap = Truth(values.Require(fields_[3], false));
            std::optional<std::wstring> font;
            if (!cached_ || revisions[4] != revisions_[4]) {
                font = Text(values.Require(fields_[4], std::wstring(L"Segoe UI")));
                if (font->empty() || font->size() > 256) return nullptr;
            }
            if (!cached_) cached_.emplace();
            cached_->excerptUnits = static_cast<int>(units);
            cached_->titleWidth = width; cached_->titleSize = size; cached_->titleWrap = wrap;
            if (font) cached_->titleFont = std::move(*font);
            revisions_ = revisions;
            return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
class EditorPresentationBinding {
    std::array<std::size_t, 4> fields_{};
    std::array<std::uint64_t, 4> revisions_{};
    std::optional<EditorPresentationSettings> cached_;
public:
    EditorPresentationBinding(const Document& document, const std::wstring& path) {
        const wchar_t* names[] = {L"padding", L"textSize", L"caretDuration", L"font"};
        for (std::size_t i = 0; i < fields_.size(); ++i) fields_[i] = document.Find(path + L".editor." + names[i]);
    }
    const EditorPresentationSettings* LastGood() const noexcept { return cached_ ? &*cached_ : nullptr; }
    const EditorPresentationSettings* Read(Instance& values) {
        std::array<std::uint64_t, 4> revisions{};
        for (std::size_t i = 0; i < fields_.size(); ++i)
            revisions[i] = fields_[i] == ViewTree::Missing ? 0 : values.PropertyRevision(fields_[i]);
        if (cached_ && revisions == revisions_) return &*cached_;
        try {
            const auto number = [&](std::size_t i, double fallback, double low, double high) {
                const auto n = Number(values.Require(fields_[i], fallback));
                if (!std::isfinite(n) || n < low || n > high) throw std::runtime_error("editor presentation property out of range");
                return n;
            };
            EditorPresentationSettings next;
            next.padding = number(0, 10, 0, 32768); next.textSize = number(1, 15, 1, 256);
            next.caretDuration = number(2, static_cast<double>(.6f), .001, 10);
            next.font = Text(values.Require(fields_[3], std::wstring(L"Segoe UI")));
            if (next.font.empty() || next.font.size() > 256) throw std::runtime_error("invalid editor font");
            cached_ = std::move(next); revisions_ = revisions;
            return &*cached_;
        } catch (const std::exception&) { return nullptr; }
    }
};
// Resolve property indexes once per runtime, including after source replacement.
// Repeated rows never join paths or allocate lookup keys on the paint thread.
class TabPresentationBinding {
    enum Field : std::size_t { X, Y, Width, Height, IslandX, IslandY, IslandWidth, IslandHeight,
        NextX, StripX, StripWidth, IslandRadius, Hover, Unhover, Select, Deselect, Layout,
        Reserve, Extension, MinimumHeight, CollapsedGap, WeightField, Count };
    std::array<std::size_t, Count> fields_{};
    double Read(Instance& values, Field field, double fallback = 0) const { return Number(values.Require(fields_[field], fallback)); }
    double Checked(Instance& values, Field field, double low, double high, double fallback = 0) const {
        const auto value = Read(values, field, fallback);
        if (!std::isfinite(value) || value < low || value > high) throw std::runtime_error("tab presentation property out of range");
        return value;
    }
public:
    TabPresentationBinding(const Document& document, const std::wstring& viewPath) {
        static constexpr const wchar_t* names[Count] = {L"x",L"y",L"width",L"height",L"islandX",L"islandY",L"islandWidth",L"islandHeight",
            L"nextX",L"stripX",L"stripWidth",L"islandRadius",L"hoverDuration",L"unhoverDuration",L"selectionDuration",L"deselectionDuration",L"layoutDuration",
            L"contentReserve",L"titleExtension",L"minimumHeight",L"collapsedGap",L"weight"};
        for (std::size_t i = 0; i < Count; ++i) fields_[i] = document.Find(viewPath + L".motion." + names[i]);
    }
    std::optional<TabMotionSettings> Motion(Instance& values) const {
        try {
            return TabMotionSettings{Checked(values, Hover, 0, 10, .22), Checked(values, Unhover, 0, 10, .16),
                Checked(values, Select, 0, 10, .24), Checked(values, Deselect, 0, 10, .18), Checked(values, Layout, 0, 10, .18)};
        } catch (const std::exception&) { return std::nullopt; }
    }
    std::optional<TabStripMetrics> Metrics(Instance& values) const {
        try { return TabStripMetrics{Checked(values, Reserve, 0, 32768), Checked(values, Extension, 0, 32768),
            Checked(values, MinimumHeight, 0, 32768), Checked(values, CollapsedGap, 0, 32768)}; }
        catch (const std::exception&) { return std::nullopt; }
    }
    std::optional<TabPresentationLayout> Presentation(Instance& values) const {
        try {
            const auto motion = Motion(values); if (!motion) return std::nullopt;
            TabPresentationLayout result;
            result.bounds = {Checked(values, X, -32768, 32768), Checked(values, Y, -32768, 32768), Checked(values, Width, 0, 32768), Checked(values, Height, 0, 32768)};
            result.island = {Checked(values, IslandX, -32768, 32768), Checked(values, IslandY, -32768, 32768), Checked(values, IslandWidth, 0, 32768), Checked(values, IslandHeight, 0, 32768)};
            result.nextX = Checked(values, NextX, -32768, 32768); result.stripX = Checked(values, StripX, -32768, 32768);
            result.stripWidth = Checked(values, StripWidth, 0, 32768); result.islandRadius = Checked(values, IslandRadius, 0, 32768);
            result.motion = *motion; return result;
        } catch (const std::exception&) { return std::nullopt; }
    }
    float Weight(Instance& values) const {
        try { const auto weight = Checked(values, WeightField, 0, 32768); return weight > 0 ? static_cast<float>(weight) : 0; }
        catch (const std::exception&) { return 0; }
    }
};
inline std::optional<TabMotionSettings> ReadTabMotionSettings(Instance& values, const std::wstring& viewPath) {
    return TabPresentationBinding(*values.Schema(), viewPath).Motion(values);
}
inline std::optional<TabStripMetrics> ReadTabStripMetrics(Instance& values, const std::wstring& viewPath) {
    return TabPresentationBinding(*values.Schema(), viewPath).Metrics(values);
}
inline std::optional<TabPresentationLayout> ReadTabPresentationLayout(Instance& values, const std::wstring& viewPath) {
    return TabPresentationBinding(*values.Schema(), viewPath).Presentation(values);
}
inline std::optional<TitleMotionSettings> ReadTitleMotionSettings(Instance& values, const std::wstring& prefix) {
    try {
        const auto read = [&](const wchar_t* key, double fallback, double low, double high) {
            const auto value = Number(values.Require(prefix + L".motion." + key, fallback));
            if (!std::isfinite(value) || value < low || value > high) throw std::runtime_error("motion setting out of range");
            return value;
        };
        return TitleMotionSettings{read(L"duration", 0.4, 0, 10), read(L"transitionDuration", 0.4, 0, 10),
            read(L"searchDuration", 0.4, 0, 10), read(L"searchFrom", -4, -256, 256), read(L"searchTo", 0, -256, 256)};
    } catch (const std::exception&) { return std::nullopt; }
}
inline std::optional<MotionTarget> ReadMotionTarget(Instance& values, const std::wstring& prefix) {
    try {
        const auto read = [&](const wchar_t* key, double low, double high) {
            const auto result = Number(values.Require(prefix + L".motion." + key));
            if (!std::isfinite(result) || result < low || result > high) throw std::runtime_error("motion target out of range");
            return result;
        };
        return MotionTarget{read(L"targetX", -32768, 32768), read(L"targetY", -32768, 32768),
            read(L"targetWidth", 0, 32768), read(L"targetHeight", 0, 32768), read(L"targetRadius", 0, 32768),
            read(L"targetShadowY", -256, 256), read(L"targetShadowAlpha", 0, 1), read(L"targetBorderAlpha", 0, 1)};
    } catch (const std::exception&) { return std::nullopt; }
}
// Optional compatibility metadata maps an older native Header onto ordinary
// view properties. The mapping is staged, so a bad expression cannot publish
// only half of a legacy layout. Clearing a field restores the Vina declaration.
inline bool ApplyLegacyHeaderLayout(Instance& values, const ViewTree& tree, std::wstring_view header) {
    std::vector<std::pair<std::wstring, std::optional<Value>>> pending;
    try {
        const auto has = [&](const std::wstring& path) { return values.Schema()->Find(path) != std::wstring::npos; };
        for (const auto& node : tree.Nodes()) {
            const auto& path = node.block->path;
            for (const auto axis : {L"X", L"Y", L"Width", L"Height"}) {
                const auto key = values.GetText(path + L".legacy" + axis);
                if (key.empty()) continue;
                auto target = std::wstring(axis); target[0] = static_cast<wchar_t>(towlower(target[0]));
                const auto source = std::wstring(header) + L"." + key;
                std::optional<Value> overrideValue;
                double result = 0;
                if (!header.empty() && has(source)) {
                    result = Number(values.Require(source)) + Number(values.Require(path + L".legacyOrigin" + axis));
                    if (target == L"width") result += Number(values.Require(path + L".legacyExtraWidth"));
                    overrideValue = result;
                } else if (target == L"x" && !header.empty()) {
                    const auto align = values.GetText(path + L".legacyAlignX");
                    if (!align.empty() && Text(values.Require(std::wstring(header) + L"." + align, std::wstring{})) == L"center") {
                        const auto widthKey = values.GetText(path + L".legacyWidth");
                        const auto widthPath = std::wstring(header) + L"." + widthKey;
                        const auto width = !widthKey.empty() && has(widthPath) ? Number(values.Require(widthPath)) : Number(values.Require(path + L".legacyCenterWidth"));
                        result = std::trunc((Number(values.Input(L"pogget.width")) - width) / 2);
                        overrideValue = result;
                    }
                }
                if (overrideValue && (!std::isfinite(result) || std::abs(result) > 32768 || ((target == L"width" || target == L"height") && result < 0)))
                    throw std::runtime_error("legacy layout out of range");
                pending.emplace_back(path + L"." + target, std::move(overrideValue));
            }
        }
        for (auto& [path, value] : pending) { if (value) values.Set(std::move(path), std::move(*value)); else values.Clear(path); }
        return true;
    } catch (const std::exception&) { return false; }
}
} // namespace PoggetCore::Personalization
