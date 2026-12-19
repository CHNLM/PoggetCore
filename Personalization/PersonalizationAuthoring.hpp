#pragma once
#include "PresetRepository.hpp"
#include "StandardPreset.hpp"
#include "PersonalizationActions.hpp"
#include "PersonalizationInputs.hpp"
#include "VinaView.hpp"
#include "../Flow/FlowTrust.hpp"
#include "../MCP/McpTools.hpp"
#include <set>

#ifdef POGGET_MCP
namespace PoggetCore::Personalization::Authoring {
namespace Json = Storage::FlowJson;
using J = Json::Value;
using O = J::Object;
using A = J::Array;
inline std::string String(const O& object, std::string_view key) {
    const auto* value = Json::Find(object, key);
    return value && value->get_if<std::string>() ? *value->get_if<std::string>() : std::string{};
}
inline J ColorSnapshot(std::uint32_t color) {
    color &= 0xffffff;
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string rgb = "#000000";
    for (unsigned channel = 0; channel < 3; ++channel) {
        const auto value = (color >> (channel * 8)) & 255;
        rgb[1 + channel * 2] = hex[value >> 4];
        rgb[2 + channel * 2] = hex[value & 15];
    }
    return O{{"colorref",std::int64_t(color)},{"rgb",std::move(rgb)}};
}
inline J ThemeSnapshot(std::uint32_t background, std::uint32_t text, std::uint32_t surface, std::uint32_t accent) {
    const auto pack = [](unsigned r,unsigned g,unsigned b){return r | (g<<8) | (b<<16);};
    std::string name = "custom";
    if(background==pack(255,255,255))name="light";
    else if(background==pack(10,10,10))name="dark";
    else if(background==pack(240,231,204))name="milk_tea";
    else if(background==pack(205,212,177))name="matcha";
    else if(background==pack(202,218,229))name="nord";
    else if(background==pack(255,214,202))name="rosy";
    else if(background==pack(241,255,240))name="mint";
    else if(background==pack(236,231,253))name="taro";
    const unsigned sum=(background&255)+((background>>8)&255)+((background>>16)&255);
    return O{{"name",name},{"color_scheme",sum<384?"dark":"light"},
        {"palette",O{{"background",ColorSnapshot(background)},{"surface",ColorSnapshot(surface)},
            {"text",ColorSnapshot(text)},{"accent",ColorSnapshot(accent)}}},
        {"source","current application palette; not the Windows theme or a guess from preset names"}};
}
inline std::string Fingerprint(std::wstring_view source) {
    std::array<unsigned char, 32> digest{};
    if (!Flow::FlowTrustDetail::Sha256(Encode(source), digest)) throw std::runtime_error("Cannot fingerprint preset");
    return Flow::FlowTrustDetail::Hex(digest);
}
inline std::wstring EditedSource(const Preset& original, const O& arguments) {
    if (Fingerprint(original.source) != String(arguments, "expected_fingerprint"))
        throw std::runtime_error("Preset changed; read it again before editing or copying");
    const auto* source = Json::Find(arguments, "source");
    const auto* edits = Json::Find(arguments, "edits");
    const auto* append = Json::Find(arguments, "append_source");
    if (source && (edits || append)) throw std::runtime_error("Supply source OR edits/append_source");
    auto result = source ? Decode(*source->get_if<std::string>()) : original.source;
    if (edits) for (const auto& edit : *edits->get_if<A>()) {
        const auto& item = *edit.get_if<O>();
        const auto before = Decode(String(item, "old_text")), after = Decode(String(item, "new_text"));
        const auto at = result.find(before);
        if (before.empty() || at == std::wstring::npos || result.find(before, at + before.size()) != std::wstring::npos)
            throw std::runtime_error("Each old_text must match exactly once; read source and include more context");
        result.replace(at, before.size(), after);
    }
    if (append) result += L"\n" + Decode(*append->get_if<std::string>());
    if (Encode(result).size() > 131072) throw std::runtime_error("Agent preset source exceeds 128 KiB");
    return result;
}
inline bool ValidAction(std::wstring_view action) {
    return IsNativeAction(action);
}
inline J StateSnapshot(Instance& values) {
    O variables;
    for (const auto id : values.Schema()->stateVariables) {
        const auto& path = values.Schema()->properties[id].path;
        variables.emplace_back(Encode(path), std::visit([](const auto& value) -> J {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, std::wstring>) return Encode(value);
            else return value;
        }, values.Require(path)));
    }
    return O{{"revision", static_cast<std::int64_t>(values.StateRevision())}, {"variables", std::move(variables)}, {"persistence", "session"}};
}
inline void ChangeState(Instance& values, const O& arguments) {
    const auto revision = Json::Find(arguments, "expected_state_revision");
    if (!revision || !revision->get_if<std::int64_t>() || *revision->get_if<std::int64_t>() != static_cast<std::int64_t>(values.StateRevision()))
        throw std::runtime_error("State changed; read the container again");
    const auto path = Decode(String(arguments, "state_path"));
    const auto operation = String(arguments, "state_operation");
    const auto input = Json::Find(arguments, "state_value");
    if (operation != "set" && input) throw std::runtime_error("state_value is only valid for set");
    if (operation == "toggle") values.ToggleState(path);
    else if (operation == "reset") values.ResetState(path);
    else if (operation == "set" && input) {
        if (const auto boolean = input->get_if<bool>()) values.SetState(path, *boolean);
        else if (const auto real = input->get_if<double>()) values.SetState(path, *real);
        else if (const auto integer = input->get_if<std::int64_t>()) values.SetState(path, static_cast<double>(*integer));
        else if (const auto text = input->get_if<std::string>()) values.SetState(path, Decode(*text));
        else throw std::runtime_error("state_value must be boolean, number or text");
    } else throw std::runtime_error("Use set with state_value, toggle or reset");
}
inline void ChangeStateChecked(Instance& values, ViewTree& scene, const O& arguments) {
    auto candidate = values;
    ChangeState(candidate, arguments);
    candidate.Validate();
    // Reuse topology and dependency invalidation. Update publishes a whole
    // valid frame or retains the old one; failed candidates never escape.
    if (!scene.Update(candidate) || !scene.RepeatDiagnostic().empty()) {
        scene.Update(values);
        throw std::runtime_error("State would produce an invalid view");
    }
    values = std::move(candidate);
}
inline std::shared_ptr<const Document> Validate(std::wstring_view source, std::shared_ptr<const Document> document = {}) {
    if (source.empty() || Encode(source).size() > 131072 || source.find(L'\0') != std::wstring_view::npos)
        throw std::runtime_error("Preset must contain 1..131072 UTF-8 bytes without NUL");
    if (!document) document = Compiler(source).Compile();
    if(document->components.empty()) throw std::runtime_error("Preset must declare at least one component");
    Instance values(document, [](std::wstring_view name) -> std::optional<Value> {
        if (name.starts_with(L"pogget.theme.")) return 0.0;
        return PresentationInputDefault(name);
    });
    values.Validate();
    static const auto bindings = [] {
        std::set<std::wstring> result;
        const auto standard = Compiler(StandardPreset()).Compile();
        Instance instance(standard);
        for (const auto& p : standard->properties) if (p.path.ends_with(L".bind")) result.insert(instance.GetText(p.path));
        return result;
    }();
    const auto require = [&](bool valid, const std::wstring& path, const char* message) {
        if (!valid) throw std::runtime_error(Encode(path) + ": " + message);
    };
    std::size_t headerCount=0;
    for(const auto& component:document->components) {
        if(values.GetText(component.path+L".view.type")==L"pogget.native.Header" && ++headerCount>1)
            throw std::runtime_error("Only one native Header component is allowed; edit the existing header");
        if(const auto ui=component.Find(L"ui"))for(const auto& field:ui->children) {
            const auto kind=values.GetText(field.path+L".control",values.GetText(field.path+L".type",L"number"));
            static const std::set<std::wstring> controls{L"slider",L"number",L"switch",L"toggle",L"choice",L"select",L"text",L"edit",L"color",L"button",L"font"};
            require(controls.count(kind)!=0,field.path,"unsupported UI control");
            if(kind!=L"button")require(document->Find(field.path+L".default")!=std::wstring::npos,field.path,"UI fields require a default value");
            if(kind==L"slider" || kind==L"number") {
                const auto low=values.GetNumber(field.path+L".min",0),high=values.GetNumber(field.path+L".max",1),step=values.GetNumber(field.path+L".step",0.01);
                const auto fallback=values.Get(field.path+L".default");
                const auto number=std::get_if<double>(&fallback);
                const bool nativeBlurSentinel=values.GetText(field.path+L".bind")==L"TitleBlurRadius" && number && *number==-1;
                require(number && low<=high && step>0 && (nativeBlurSentinel || (*number>=low && *number<=high)),field.path,"invalid numeric control bounds/default");
            }
            if(kind==L"select" || kind==L"choice") {
                const auto choices=field.Find(L"choices")?field.Find(L"choices"):field.Find(L"options");
                const auto index=values.GetNumber(field.path+L".default",-1);
                require(choices && index>=0 && std::floor(index)==index && index<static_cast<double>(choices->properties.size()+choices->children.size()),field.path,"select defaults must index a declared choices/options entry");
            }
            if(kind==L"switch" || kind==L"toggle")require(std::holds_alternative<bool>(values.Get(field.path+L".default")),field.path,"switch default must be boolean");
        }
    }
    for (const auto& p : document->properties) {
        const auto dot = p.path.rfind(L'.'); const auto key = p.path.substr(dot + 1);
        const auto value = values.Get(p.path);
        const auto* number = std::get_if<double>(&value);
        if (key == L"bind") require(bindings.count(Text(value)) != 0, p.path, "unsupported native setting binding; omit bind for custom controls");
        if (key == L"action" || key == L"holdAction") require(Text(value).empty() || ValidAction(Text(value)), p.path, "unsupported action; use the schema action IDs");
        if (p.path.find(L".view.") == std::wstring::npos) continue;
        const bool gradientProperty = p.path.find(L".backgroundGradient.") != std::wstring::npos || p.path.find(L".borderGradient.") != std::wstring::npos;
        if (key == L"type" && !gradientProperty) {
            static const std::set<std::wstring> types{L"text",L"icon",L"button",L"rect",L"rectangle",L"container",L"group",L"image",L"solid",L"glass",L"content",L"path",
                L"pogget.native.Header",L"pogget.native.Background",L"pogget.native.Tag",L"pogget.native.VinaIcon",L"pogget.native.Behavior"};
            require(types.count(Text(value)) != 0, p.path, "unsupported view type");
        }
        if(key==L"tagAlign")require(Text(value)==L"left" || Text(value)==L"center",p.path,"tagAlign must be left or center");
        if (key == L"width" || key == L"height" || key == L"w" || key == L"h" || key == L"tagWidth" || key == L"tagHeight")
            require(number && *number >= 0 && *number <= 32768, p.path, "size must be finite and in 0..32768");
        if (key == L"x" || key == L"y" || key == L"moreX" || key == L"moreY" || key == L"tagX" || key == L"tagY" || key == L"collapseX" || key == L"collapseY")
            require(number && std::abs(*number) <= 32768, p.path, "coordinate must be numeric and in -32768..32768");
        if (key == L"opacity" || key == L"shadowOpacity" || key == L"borderOpacity")
            require(number && *number >= 0 && *number <= 1, p.path, "opacity must be in 0..1");
    if (key == L"color" || key == L"background" || key == L"borderColor")
            require(number && *number >= 0 && *number <= 0xffffff && std::floor(*number) == *number, p.path, "color must be a decimal COLORREF");
    }
    // Validate both sides of live-state choices, not just the initial grid state.
    values.Set(L"pogget.isListView", true); values.Validate();
    ViewTree scene(document);
    require(scene.Update(values), L"view", "invalid scene presentation properties");
    if (!scene.RepeatDiagnostic().empty()) throw std::runtime_error(Encode(scene.RepeatDiagnostic()));
    for (const auto& node : scene.Nodes()) {
        if (node.backgroundGradient) node.backgroundGradient->Resolve(values, 1);
        if (node.borderGradient) node.borderGradient->Resolve(values, 1);
    }
    for (const auto& node : scene.Nodes()) if (node.block->Find(L"hoverRegion")) {
        const auto id = static_cast<std::size_t>(&node - scene.Nodes().data());
        PointerHoverRegion region(*document, node.block->path);
        region.Hit(values, scene.Frame()[id], false, 0, 0);
        region.Hit(values, scene.Frame()[id], true, 0, 0);
    }
    require(ValidMarkdownEditorViewport(scene),L"markdownEditorViewport","Markdown viewport requires exactly one named content body resource");
    for (const auto& component : document->components) if (values.GetText(component.path + L".view.slot") == L"titleSurface")
        require(ReadTitleMotionSettings(values, component.path).has_value(), component.path, "invalid title animation timing");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"titleTab")
        require(ReadTabPresentationLayout(values, node.block->path).has_value() && ReadTabStripMetrics(values, node.block->path).has_value(),
            node.block->path, "invalid tab layout or animation timing");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"titleSearchInput")
        require(EditorPresentationBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid editor measurement or animation timing");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"inlineSearchSurface")
        require(InlineSearchLayoutBinding(*document, node.block->path).Read(values).has_value(),
            node.block->path, "invalid inline search layout");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"fileIconText" && node.block->Find(L"textLayout"))
        require(FileIconTextBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid file text measurement policy");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"fileIconText" && node.block->Find(L"gridLayout"))
        require(FileGridTextBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid grid text measurement policy");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"filePreview" && node.block->Find(L"previewLayout"))
        require(FilePreviewBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid file preview excerpt policy");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"fileIconMotion")
        require(FileIconMotionBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid file icon motion");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"fileTooltip") {
        require(node.block->Find(L"tooltip") != nullptr,node.block->path,"fileTooltip requires tooltip policy metadata");
        require(FileTooltipBinding(*document,node.block->path).Read(values).has_value(),node.block->path,"invalid file tooltip policy");
    }
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"fileIconMotion" && node.block->Find(L"animation"))
        require(FileIconAnimationBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid file icon animation");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"inlineNavigationSurface")
        require(InlineNavigationBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid inline navigation motion");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"pageIndicatorSurface")
        require(PageIndicatorBinding(*document, node.block->path).ReadCount(values).has_value(),
            node.block->path, "invalid page indicator repeat count");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"inlineContentSurface" && node.block->Find(L"hostLayout"))
        require(InlineContentLayoutBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid inline content host layout");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"inlineContentSurface" && node.block->Find(L"animation"))
        require(InlineContentAnimationBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid inline content animation");
    for (const auto& node : scene.Nodes()) if (values.GetText(node.block->path + L".slot") == L"inlineContentSurface" && node.block->Find(L"editor"))
        require(MarkdownEditorGeometryBinding(*document, node.block->path).Read(values) != nullptr,
            node.block->path, "invalid Markdown editor layout, font or timing");
    return document;
}
inline J Describe(const Preset& preset) {
    A components;
    if(preset.document) {
        Instance values(preset.document);
        for (const auto& component : preset.document->components)
            components.emplace_back(O{{"name",Encode(component.name)},{"view_type",Encode(values.GetText(component.path + L".view.type"))}});
    }
    return O{{"preset_name",Encode(preset.name)},{"fingerprint",Fingerprint(preset.source)},
        {"depends_on",preset.dependency ? Encode(preset.dependency->name) : std::string{}},
        {"effective_fingerprint",Fingerprint(preset.EffectiveSource())},
        {"source",Encode(preset.source)},{"valid",static_cast<bool>(preset.document)},{"components",std::move(components)}};
}
inline J Schema() {
    A actions;
    for (const auto id : NativeActions) actions.emplace_back(Encode(id));
    return O{{"format","Vina personalization (native Pogget dialect)"},
        {"creation_policy","dependency_first"},
        {"preset_header","Preset { dependsOn: \"Pogget_Std\", disableParentPreset: true, parentValues { Background.ui.CornerRadius: 18 } }. "
            "parentValues keys must be existing parent UI field paths without .value/.default; values are typed number/boolean/text literals, within control bounds. "
            "They override legacy bound settings only for the child preset; saved child values have priority. disableParentPreset defaults false; true shows only explicitly declared child UI controls while retaining inherited rendering. "
            "Only one independent parent is supported. Names may include one folder, e.g. Theme/Base; deeper nesting and traversal are rejected."},
        {"external_images","imageRenderer:wic loads local source/src paths relative to the preset declaring the source, preserving parent origins during inheritance. "
            "Absolute paths are supported; HTTP and drive-relative paths are not. Missing/invalid images are skipped; decoded bitmaps are cached per node/target/path. "
            "Maximum 16777216 pixels and target bitmap dimension limits. preferThumbnail is a strict boolean, default false, used only by WIC: true uses the existing shared background decoder, embedded thumbnail or scaled decode, maximum 128px long edge. "
            "Pending/failed requests draw nothing and never trigger synchronous full-size fallback; completion refreshes the requesting window. CPU cache, queues and workers are bounded; GPU bitmaps are reused per node/target/path/mode. "
            "Shell paths/namespace identifiers and resource names stay unchanged; preferThumbnail has no effect on those backends. Isolated previews still reject external image paths. Path views have no default border; specify border>0 to draw a stroke."},
        {"matches",O{
            {"signature","matches(text, patternLiteral[, flagsLiteral]) returns a boolean substring search. The first argument must be text; pattern and flags must be string literals. Optional i enables ASCII case-insensitive matching; default is case-sensitive."},
            {"syntax","Literals, Unicode literals, ., absolute ^/$ anchors, groups (), alternation |, *, +, ?, [ranges], [^ranges], escaped punctuation, \\d, \\w, \\s, \\b. No captures are returned. Counted quantifiers, backreferences, lookaround, lazy quantifiers and other flags are rejected, never silently interpreted."},
            {"limits","Compiled and deduplicated once per immutable document. Maximum 512 pattern UTF-16 code units, 512 NFA states, 128 distinct patterns per document and 32768 text code units. No recursive backtracking; time is O(text length * states). Empty pattern matches empty text. Invalid syntax rejects the candidate; invalid runtime text retains the last valid frame."},
            {"escaping",R"VINA(In Vina source write "\\.(png|jpe?g|webp|gif|bmp|avif|jfif)$"; an outer JSON string needs another escape layer. Prefer pogget.tooltip.path for a tooltip preview, because pogget.hoveredIcon.path clears on leave while the tooltip may still fade out.)VINA"}}},
        {"visibility","visible:false on a node or ancestor excludes its painting and hit testing, before path resolution, WIC decoding, thumbnail requests and synchronous content callbacks. The retained topology, state, resolved property metadata and previously cached GPU bitmap remain available for reappearance; this is culling, not deletion. Expressions/dependency updates can still run. Already queued shared thumbnail work may finish; hiding does not cancel work used by other nodes. opacity:0 is not a substitute for visible:false."},
        {"file_tooltip","fileTooltip is the icon tooltip's existing final overlay phase after containerFrame; z does not move it between native phases. A root with this slot and tooltip metadata opts into the complete custom skin. The standard FileTooltip component preserves native geometry, wrapping, clipping, colors, opaque fill/alpha-width border, 600ms delay, 200ms linear fade-in/out, 150ms drag dismissal, compact locked-pointer anchor and special-item exclusion. Other controls' tooltips retain their own subsequent phases. The host retains pointer validation, cancellation on leave/drag/collapse/destruction, file metadata and DirectWrite measurement; no additional hit target is created. Old slot-free presets retain the native icon tooltip."},
        {"file_tooltip_policy","tooltip { enabled:true, paintEnabled:true, showSpecial:false, delay:600ms, fadeIn:200ms, fadeOut:200ms, dragFadeOut:150ms, pointerAnchor:false, followPointer:false, showMetadata:true, font:\"Segoe UI\", textSize:12, textWidth:1 }. Flags must be booleans, durations are 0..10 seconds, textSize 1..256, textWidth 1..32768 DIP, font nonempty and <=128 characters. paintEnabled gates drawing/metadata without changing scheduling. Vina owns compact thresholds, geometry, clipping and styles. Native submits nameWidth/sizeWidth/modifiedWidth, then measures wrappedLines at the declared textWidth. Keep measurement font/textSize/width aligned with drawn text. Invalid declared live policies skip that tooltip, never reuse a different icon's layout. Override FileTooltip.vars or FileTooltip.view.tooltip in the inspected dependency delta; keep tooltip decorations passive."},
        {"file_tooltip_inputs",A{"pogget.tooltip.path/name/sizeText/modifiedText (text)","pogget.tooltip.alpha (animation progress 0..1)","pogget.tooltip.iconX/iconY/iconWidth/iconHeight (DIP)","pogget.tooltip.viewportWidth/viewportHeight (DIP)","pogget.tooltip.mouseX/mouseY/anchorX/anchorY (DIP)","pogget.tooltip.hasMouse/special (boolean)","pogget.tooltip.nameWidth/sizeWidth/modifiedWidth (measured DIP)","pogget.tooltip.wrappedLines (measured line count)"}},
        {"date_and_icon_inputs","Read-only numeric pogget.date.year/month/day use the local system date; text pogget.hoveredIcon.path and pogget.selectedIcon.path use the current container's active icon view. "
            "No hover, no selection, multiple selection or document editing yields empty path text. Full paths include filenames. Neutral static validation uses 2000/1/1 and empty icon paths."},
        {"theme_context","Before writing style source, read current_theme from this live schema and theme/container_colors from the target's personalization snapshot. "
            "name identifies light/dark or an installed tint (milk_tea/matcha/nord/rosy/mint/taro); custom preserves other palettes. "
            "color_scheme reports the actual palette brightness and palette includes RGB plus COLORREF. Follow current colors and prefer pogget.theme references for adaptive designs. "
            "Use text for foreground text, bg for the main background, bgSubtle for raised surfaces, and bgSubtleStrong for stronger surface contrast. These follow the current palette, not literal white or dark colors. Legacy white/darknight/midnight/midnightplus remain compatible aliases respectively. Container overrides can differ from the application theme; do not change the global theme to match your design."},
        {"visual_preview",O{
            {"tool","pogget_preview_personalization_preset"},
            {"workflow","For a model that can inspect images, validate and save the candidate preset first, then call the preview tool with its name and exact fingerprint. "
                "The tool creates its own temporary ordinary container, fills it with synthetic sample files/icons, applies the saved preset, renders a PNG and removes its container and samples before returning. "
                "Use preview_view grid/list and narrower preview_width where relevant; preview the inspected original too for before/after comparison. "
                "Review contrast, readability, alignment, clipping, background Y offset and icon/filename overlap. Iterate the saved candidate if needed, then apply to the real target and read back. "
                "A returned image is not an aesthetic pass: state what you actually inspected. Text-only models must report validation only and never claim visual review."},
            {"privacy","No user files, folders, clipboard, desktop capture or existing-container screenshots. Tool parameters accept no paths or container IDs. "
                "Only program-generated samples are used; backdrop is a neutral theme color and external preset image paths are rejected. "
                "Transparent/window-compositor materials and real desktop placement still need user review; this isolated render does not measure them. "
                "Cleanup is automatic on success or failure, including before aesthetic review; keep the saved candidate preset for iteration. Normal MCP write permissions apply."}}},
        {"custom_state", "Declare typed session variables as Component { state { expanded: false, count: 0, caption: \"Text\" }, view { toggle: \"state.expanded\", width: ${state.expanded} ? 160 : 40 } }. Defaults are literals; negative finite numbers are allowed. toggle targets a declared boolean; it runs once on a completed short click before the optional native action. Long holds with holdAction do not toggle. State is isolated per container, retained for compatible same-preset hot reloads, and resets on restart or preset switch. Use native actions for persisted container settings. MCP change_personalization_state requires the applied fingerprint and custom_state.revision; use full Component.state.name paths."},
        {"custom_hover", "Every rendered view exposes read-only ${self.hovered} (boolean target) and ${self.hoverProgress} (animated 0..1); parent and full view paths are supported. Ordinary hover blocks and these inputs share the existing animator. transition/unhoverTransition control timing. Optional hoverRegion metadata declares world-DIP x/y/width/height, retainX/retainY/retainWidth/retainHeight and enabled, with distinct enter and retention rectangles. Omitted bounds default to the view/entry rectangle. The region must be visible/enabled; hidden/disabled/leave cancels hover. Use progress for animated geometry and hovered for immediate conditional state. The standard titlePinHotzone uses this same interface for the collapse/pin capsule."},
        {"rules","Read the target container and its editable source/fingerprint first. Prefer a dependency delta for a new preset or container-only customization; preserve the shared base. "
            "Preserve unrelated native components, UI controls and bindings. Read source/fingerprint before each edit. "
            "For a new dependency, supply the complete small delta in source: Preset { dependsOn: \"<inspected independent base>\" } plus only overrides/additions. "
            "copy_from and expected_fingerprint refer to the inspected original, not a requirement to duplicate its full source. "
            "If the original is already dependent, read depends_on too and keep that same base and all existing delta customizations; never create a dependency chain. "
            "Update an existing delta with exact unique edits plus append_source, or its complete delta source, preserving Preset.dependsOn. "
            "A full independent copy is a fallback only for explicit independence or a change overrides/additions cannot represent; explain why. Never flatten merely to bypass invalid source. "
            "Top-level names must be unique. Properties/blocks are comma separated. Expressions use ${...}; strings are double quoted. "
            "Use validate before save, then set_container_personalization and read back. Saved presets are real files used by the native editor. "
            "Native Header changes positions of existing tag/more/collapse controls; it does not replace their behavior. "
            "Keep centered tag and centered more vertically separated (e.g. tagY=0,tagHeight=24,moreY=30). "
            "Custom title elements should use interaction:title and z:10, which follows native hide/collapse/upward animations. "
            "Click actions use the native persisted view state. Never create a fake state variable for view switching. "
            "Use icon text with Font Awesome 7 Free Solid font. Decimal colors use Windows COLORREF. No script/native function execution. "
            "Custom ui fields default to a collapsible group; omit bind to keep values preset-local. Supported controls: slider,switch,select,text,color,button,font. "
            "Do not write the default preset when the user requested a new one. Updates affect all users of a shared preset."},
        {"dependency_rules","Preset is reserved metadata and requires exactly one nonempty literal dependsOn name without .vina. "
            "Only one independent base is supported. Matching nested properties override the base; new components/children append in declaration order. "
            "Unmentioned members and child order are inherited. No self-dependency, chains, multiple bases, inherited-member deletion or property/block replacement. "
            "source from read is always the editable file (a delta when depends_on is nonempty); effective_fingerprint describes composed source. "
            "Read the named base separately to inspect inherited members. Validation resolves and checks the complete composition."},
        {"dependency_example","Preset { dependsOn: \"Pogget_Std\" }\nPanel { width: 480 }"},
        {"dependency_workflow","Inspect the original and any independent base. Validate a complete dependency delta, then call "
            "pogget_create_personalization_preset with a new preset_name, copy_from=the inspected original name, "
            "expected_fingerprint=that original's fingerprint, source=the validated small delta. "
            "Do not combine source with edits/append_source. Apply the saved preset to the target and read back depends_on, source and native bounds. "
            "For later edits keep the same preset_name and dependency declaration, read its current fingerprint, update its delta, and verify again. "
            "The Pogget_Std name in dependency_example is illustrative; use the actual inspected independent base."},
        {"live_references",A{"pogget.width","pogget.height","pogget.title","pogget.isListView","pogget.locked","pogget.collapsed","pogget.mode","pogget.frame","pogget.staticMaterial","pogget.theme.text","pogget.theme.bg","pogget.theme.bgSubtle","pogget.theme.bgSubtleStrong","pogget.theme.accent"}},
        {"repeat",O{
            {"one_dimension","Any ordinary view/root in any slot may declare repeat { count: <integer 0..256> }. The view and its ordinary children are the template. No source, metadata paint nodes or default input controls are generated."},
            {"grid","Use repeat { columns: <integer>, rows: <integer>, stepX: <positive DIP>, stepY: <positive DIP>, originX: 0, originY: 0, stagger: 0 }. columns/rows are 0..4096, product <=4096; zero makes an empty layer. Count and grid fields cannot be mixed. Steps are required, finite, >0 and <=32768. Origins and final coordinates stay in +/-32768 DIP; stagger is 0..1."},
            {"items",A{"pogget.repeat.index (also available to existing PageIndicator dot passes)","item.index (zero-based, row-major)","item.column","item.row","item.x","item.y"}},
            {"coordinates","item.x=originX+(column+(odd row ? stagger : 0))*stepX, item.y=originY+row*stepY. These are computed group-local DIP positions; ordinary parent offsets apply once. There is no automatic child translation. Use x:${item.x},y:${item.y}. Prefer one non-repeated clipping group around the repeated dot primitive."},
            {"scope","item.* requires an enclosing repeated view. Nested repeats restore the outer context on exit and failure. A repeat declaration is evaluated once in its outer context; its own item cannot define its dimensions. pogget.repeat.index is neutral 0 outside passes. PageIndicator keeps its existing special surface/dot/active behavior and pogget.pageIndicator.index."},
            {"failure","Bad count/step/non-finite expressions, out-of-range coordinates, pass failures or budgets skip the entire affected layer, never retain a previous pass or leave a half grid. Independent sibling layers continue. Authoring validation rejects invalid candidates with the path. Whole scene budgets: 16384 repeat passes, 32768 presentation records including groups; nested products also consume them. get_container_personalization.repeat_runtime reports diagnostic and presentation/repeated counts without expanding thousands of elements."},
            {"input","Repeated decorations paint without registering panel input controls. Explicit action,holdAction,toggle or interaction opts an item into input. Input uses that pass's bounds, enabled/visible state and ancestor clips. Topology changes cancel old gestures; template hover is shared. Never add interaction to a passive dot grid."},
            {"clipping","Parent clip/clipLayer/clipRadius clips overflow and input, including nested groups. z sorts siblings inside their parent/slot; it does not move an element between native paint phases. Use containerBackground for background decoration. containerFrame finishes the container border/effects; fileTooltip follows it in the existing icon-tooltip overlay phase, before the other controls' tooltips."}}},
        {"background_decoration","Ordinary views may use slot:containerBackground. It paints after the native background and before page indicators, file icons and titles. Native pogget.native.Background.view also accepts ordinary children and supplies this slot and default window width/height; its native settings behavior is retained. Use a clipping group and pogget.width/height for responsive dot grids. Other slots keep their native phase."},
        {"repeat_grid_example","DotPaper { ui { Gap { label: \"点距 (DIP)\", type: \"number\", control: \"slider\", min: 12, max: 64, step: 1, default: 26 }, Size { label: \"圆点直径\", type: \"number\", control: \"slider\", min: 1, max: 8, step: .2, default: 3.2 }, Opacity { label: \"不透明度\", type: \"number\", control: \"slider\", min: 0, max: 1, step: .01, default: .22 }, Tint { label: \"圆点颜色\", type: \"number\", control: \"color\", min: 0, max: 16777215, step: 1, default: rgb(110,124,146) } }, view { type: \"group\", slot: \"containerBackground\", width: ${pogget.width}, height: ${pogget.height}, clip: true, clipLayer: true, Dot { type: \"rect\", repeat { columns: ceil(${pogget.width} / ${ui.Gap.value}), rows: ceil(${pogget.height} / ${ui.Gap.value}), stepX: ${ui.Gap.value}, stepY: ${ui.Gap.value}, originX: 13, originY: 13 }, x: ${item.x}, y: ${item.y}, width: ${ui.Size.value}, height: ${ui.Size.value}, radius: f32(${ui.Size.value} / 2), background: ${ui.Tint.value}, fillOpacity: ${ui.Opacity.value} } } }"},
        {"random",O{
            {"forms",A{"random() -> [0,1)","random(seed) -> deterministic [0,1)","random(min,max) -> [min,max)","random(min,max,seed) -> deterministic [min,max)"}},
            {"rules","Finite numeric arguments; min<=max; equal bounds return that bound. Implicit seeds are stable per container, property, call site and nested repeat item, retained on compatible hot reload; repaint and resize do not reshuffle existing items. Explicit numeric seeds are portable across instances and call sites: the same seed gives the same fraction. Change a state/UI seed or use random(min,max,${item.index}+${ui.Seed.value}) to reshuffle intentionally. Stateless non-cryptographic sampling; never use for security or assume a fresh value on every evaluation."}}},
        {"random_example","Speckles { ui { Seed { type: \"number\", control: \"number\", min: 0, max: 10000, step: 1, default: 42 } }, view { type: \"rect\", slot: \"containerBackground\", repeat { count: 32 }, x: random(0,400,${item.index}+${ui.Seed.value}), y: random(0,300,${item.index}+${ui.Seed.value}+1000), width: 3, height: 3, radius: 1.5, opacity: random(.1,.3,${item.index}+${ui.Seed.value}+2000), background: rgb(110,124,146) } }"},
        {"actions",std::move(actions)},
        {"header_example","HeaderLayout { view { type: \"pogget.native.Header\", tagAlign: \"center\", tagY: 0, tagHeight: 24, moreX: ${pogget.width} / 2 - 7, moreY: 30 } }"},
        {"new_element_example","ViewToggle { label: \"View switch\", ui { left { label: \"Left position\", type: \"number\", control: \"slider\", min: 0, max: 100, step: 1, default: 12 } }, view { type: \"button\", interaction: \"title\", x: ${ui.left.value}, y: 8, width: 28, height: 28, z: 10, radius: 6, background: ${pogget.theme.bgSubtle}, color: ${pogget.theme.text}, font: \"Font Awesome 7 Free Solid\", icon: ${pogget.isListView} ? \"\\uf03a\" : \"\\uf00a\", action: pogget.action.view.toggle, transition: 160ms, hover { opacity: 0.75 } } }"},
        {"header_fields",A{"tagAlign (left/center)","tagX","tagY","tagWidth","tagHeight","moreX","moreY","collapseX","collapseY"}},
        {"gradient",O{
            {"destinations",A{"backgroundGradient","borderGradient"}},
            {"types",A{"linear","radial"}},
            {"coordinates","Relative to element bounds. linear: startX/startY/endX/endY (default 0/0/1/0; endpoints must differ). radial: centerX/centerY/radiusX/radiusY (default .5/.5/.5/.5). Coordinates -8..8; radii .0001..8."},
            {"stops","stops contains 2..16 named blocks in ascending position order. Each requires position (0..1) and color (COLORREF); opacity (0..1) defaults to 1. Equal positions form hard stops. Outside endpoints clamps."},
            {"rules","Both destinations reuse one implementation. enabled:false uses the ordinary solid color. Background gradients enable a surface on ordinary primitives; path fills follow the path. borderGradient uses border width/opacity/style and borderOnly. Background gradient and texture are mutually exclusive; a textured background may have a gradient border. glass owns material brushes; overlay an ordinary gradient surface instead. hover may override geometry and existing named stops; topology cannot change. Parent opacity and fillOpacity/borderOpacity multiply stop opacity."}}},
        {"gradient_example","GradientCard { view { type: \"rect\", x: 12, y: 12, width: 180, height: 80, radius: 12, border: 2, backgroundGradient { type: \"linear\", endY: 1, stops { Start { position: 0, color: rgb(32,96,220) }, End { position: 1, color: rgb(180,48,160), opacity: .7 } } }, borderGradient { type: \"radial\", stops { Start { position: 0, color: rgb(255,255,255) }, End { position: 1, color: rgb(64,160,255) } } }, blendMode: \"normal\" } }"},
        {"blend",O{{"property","blendMode"},{"values",A{"normal","multiply","linearDodge"}},
            {"rules","Default normal. Inherits from parent; explicit normal resets. Each painted element composites its complete foreground once against previous destination pixels; groups propagate the mode, they are not isolated subtree layers. hover switches at .5. Backdrop blur runs before foreground blending. Direct2D DeviceContext6 uses GPU BlendImage without backdrop readback; legacy D2D 1.0 targets and unavailable/oversized intermediate resources fall back to normal source-over. Intermediates are bounded to 8192 per axis and 64 MiB per target. Use normal when exact appearance on legacy GDI/WIC is required."}}},
        {"vector_path",O{{"type","path"},{"points","2..512 ASCII x,y pairs separated by whitespace; finite coordinates -32768..32768; no SVG commands"},
            {"coordinates","points are local coordinates in pathWidth/pathHeight (default 100 by 100), scaled to the view width/height; x/y place the view in DIP; scaled local coordinates must remain within +/-1048576 DIP"},
            {"fields",A{"points (string, required)","pathWidth/pathHeight (0.001..32768)","closed (default true, needs >=3 points)","smooth (default false, native smooth path)","tension (0..1, default 0.25)","background/fillOpacity","border/borderColor/borderOpacity","borderOnly"}},
            {"rules","Native D2DDrawPath/D2DDrawSmoothPath rendering. Background fills the path, never its bounding rectangle. Without background only the stroke is drawn (default border=1 DIP). Smooth paths use native cubic interpolation through points; tension=0 gives straight segments. Use a parent group clip/clipRadius to bound overflow and inherited opacity/hover/actions for interaction. Hit testing uses the view rectangle, not the shape interior. borderStyle/texture/blur/shadow are rectangular surface effects, not vector stroke effects; omit them for pure paths."}}},
        {"vector_path_example","VectorMark { view { type: \"path\", interaction: \"title\", x: 14, y: 8, width: 24, height: 24, points: \"8,50 38,80 92,16\", closed: false, borderOnly: true, border: 2, borderColor: ${pogget.theme.text}, hover { opacity: 0.65 } } }"},
        {"vector_path_ui_example","EditableMark { label: \"Vector mark\", ui { Points { label: \"Points (x,y pairs)\", type: \"text\", control: \"text\", default: \"8,50 38,80 92,16\" }, Smooth { label: \"Smooth curve\", type: \"boolean\", control: \"switch\", default: false } }, view { type: \"path\", x: 14, y: 8, width: 24, height: 24, interaction: \"title\", points: ${ui.Points.value}, smooth: ${ui.Smooth.value}, closed: false, border: 2, borderColor: ${pogget.theme.text} } }"},
        {"file_preview","filePreview slot uses previewLayout.excerptUnits (integer 1..32768); default card/footer/text use ordinary primitives. pogget.fileIcon.markdown/previewText/previewTitle are native facts. type:content selects the synchronous host resource source:markdown, with contentScale, textSize, font, textNoWrap, color and opacity. Use ancestor group clip; it is established before content scaling. Resources are never retained or exposed as native pointers."},
        {"icon_background",O{
            {"component","VinaIcon"}, {"units","DIP"}, {"min",0.0}, {"max",64.0}, {"step",1.0}, {"default",4.0},
            {"axes",A{
                O{{"ui_path","VinaIcon.ui.IconBackgroundExpandX"}, {"view_path","VinaIcon.view.IconBackgroundExpandX"},
                    {"purpose","Expand the background and border equally to the left and right; X adds twice its value to width and does not change height."}},
                O{{"ui_path","VinaIcon.ui.IconBackgroundExpandY"}, {"view_path","VinaIcon.view.IconBackgroundExpandY"},
                    {"purpose","Expand the background and border equally upward and downward; Y adds twice its value to height and does not change width."}}}},
            {"rules","Standard Pogget_Std controls are independent sliders, visible when IconBackground or IconBorder is enabled. "
                "Change only the requested axis. Prefer overriding the matching ui field default in a dependency delta so the native slider stays connected. "
                "Saved preset-local values take precedence over defaults; inspect the target's current controls and read back the applied result. "
                "These fields are preset parameters, not native bind names or icon spacing. Expansion does not resize the icon bitmap, filename area or hit rectangle. "
                "FileIconSurface uses the two view fields; border shares that surface and radius is clamped to half the smaller dimension. Preserve other scene components."},
            {"offset_y",O{{"ui_path","VinaIcon.ui.IconBackgroundOffsetY"},{"view_path","VinaIcon.view.IconBackgroundOffsetY"},
                {"min",-64.0},{"max",64.0},{"step",1.0},{"default",0.0},{"units","DIP"},
                {"purpose","Translate the entire background and border vertically: positive moves down, negative moves up. Does not change surface width/height, bitmap or filename geometry. There is no X offset control."}}},
            {"compatibility","IconBackgroundExpand is a hidden legacy scalar fallback, not the control to use for new edits. "
                "Each axis defaults to VinaIcon.view.IconBackgroundExpand (normally 4 DIP), so old saved scalar values and scalar dependency overrides still feed any axis without its own override. "
                "An explicit axis value, including 0, wins for that axis. The native compatibility painter also falls back per missing axis for old presets without fileIconSurface."}}},
        {"icon_background_example","Preset { dependsOn: \"Pogget_Std\" }\nVinaIcon { ui { IconBackground { default: true }, IconBackgroundExpandX { default: 12 }, IconBackgroundExpandY { default: 6 }, IconBackgroundOffsetY { default: -3 } } }"},
        {"file_icon_motion","fileIconMotion slot uses motion { x,y,scaleX,scaleY,pivotX,pivotY,active }. Scale range is 0.001..8. Optional animation { hoverDuration,unhoverDuration,pressDuration,releaseDuration,rightPressDuration,rightReleaseDuration,rightPush } controls the existing native animator. Durations are 0..10 seconds and rightPush is 0..1. A right-click captures its release policy for the same cycle. Native facts include pogget.fileIcon.ghost,network,push,deform,deformAxis,inputX,inputY,cursorX,pressX. fileGhostSurface opts ghost painting into the shared file-icon and preview primitives. The native drag controller retains input and progress; Vina owns placement, transform and style. The transform scope restores its parent on exceptions."},
        {"inline_navigation","inlineNavigationSurface and all five inlineNavigationBack/Home/Save/Open/Search slots opt into native inline folder/editor navigation. Use ordinary group/rect/text primitives for surfaces and skins; group visibility also controls hit testing. motion { hideOffset,showOffset,duration,scrollDelta,pointerArea,topThreshold } configures the existing native hide/reveal controller. Offsets are -32768..32768, duration is 0..10 seconds, thresholds are 0..32768. Facts: pogget.inlineNavigation,inlineEditing,inlineNavigationOffset,inlineAlpha,inlineColor,inlineAvailable,inlinePendingExit and pogget.<slot>.hover. Actions: container.inlineBack,inlineHome,inlineSave,inlineOpen,toggleInlineSearch; file operations and search focus/IME remain native. Partial/old presets retain the full native toolbar. Invalid live motion uses native defaults; invalid source replacement preserves the last valid scene."},
        {"page_indicator","pageIndicatorSurface plus pageIndicatorDot/pageIndicatorActive slots opts pagination into ordinary primitives. Root repeat { count } is an integer 0..256; native submits that many dot passes and one active pass, without calculating geometry. Facts: pogget.pageIndicator.width,height,count,position,visible,vertical,index. Surface and active phases use index 0; each dot pass receives its own index. Invalid rows skip painting rather than replaying a previous item. Repetition metadata creates no paint/input nodes. Old/partial presets retain the complete native indicator. Native page state and animation remain in the host."},
        {"bitmap_presentation","Resource/WIC bitmaps support imageCrop plus imageSourceX/Y/Width/Height in source DIPs. Empty source rectangles skip painting. imageFit:contain uses the cropped aspect ratio; radius also applies to cropped images. imageScaleX/Y are 0.001..8 and imagePivotX/Y are -32768..32768; scaling composes with the host transform inside inherited clips and is restored on draw errors. Bitmap resources are borrowed for one synchronous pass and never retained. blurRenderer:title is the normal material backend; snapshot selects the retained D2DCreateBlur backend and requires a nonnegative sample origin."},
        {"inline_content","inlineContentSurface and inlineContentSnapshot opt the inline folder/editor mask and exit/switch snapshots into ordinary primitives. Native facts are pogget.inlineContent.width,height,startX,startY,startWidth,startHeight,progress,switchProgress,titleOffset,color,compatible,visible,exiting,switching,exitSnapshot,switchSnapshot. Image resource names inlineExit/inlineSwitch are borrowed only for the current paint pass. The preset owns mask geometry, border, backdrop blur, snapshot crop, scale, pivot, alpha and clipping. The host retains interruption handling, snapshot creation/release, device lifetime and file/editor behavior. Old/partial declarations retain the whole native background/snapshot path."},
        {"markdown_editor_layout","Optional complete editor metadata on inlineContentSurface controls Markdown editor padding, margin, content/base/layout dimensions, font/textSize, scrollbar tracks/thumbs/hit rectangles and caret/scroll/zoom/hint durations. Measurement, text hit testing, IME, scroll limits and zoom anchors share the declaration. Old/absent metadata uses native defaults; invalid replacement retains the last valid runtime. Provider lifetime and host generation guard bindings."},
        {"markdown_editor_skin","The complete markdownEditorSurface/Placeholder/Selection/Content/Caret/Scrollbars/ZoomHint slot set opts the multiline editor into ordinary primitives (each name has the markdownEditor prefix). Native submits request-time pogget.markdownEditor geometry/style/scroll/selection/caret/hover/drag/zoom facts and the borrowed markdownEditor ContentResource. The preset controls surfaces, placeholder typography, selection/caret, scrollbar geometry/state styles, hint and content presentation; native retains text input, glyph measurement, IME, editing, undo, syntax parsing and internal semantic styles. Text-layout segment rectangles remain authoritative glyph facts. Provider callbacks hold weak Scene ownership and borrow the content renderer only synchronously. Partial/absent slot sets use the complete native skin. Invalid live requests skip the declared pass, never repaint another editor's cached geometry. The optional markdownEditorViewport group uses ordinary clip/clipLayer/clipRadius and a unique markdownEditorViewport content resource to enclose selection, content and caret in one scope. Use native zoom (pogget.markdownEditor.zoom) as the independent input for contentScale; scale/drawX/drawY/layoutScale are submitted output facts and must not define their own viewport. Multiplicative custom zoom is reflected in layoutScale; nonlinear zoom policies must declare their layout strategy. Its contentScale and world origin also drive text hit tests, IME, scroll bounds, wrap measurement and zoom anchors. Without the viewport slot, older seven-stage skins retain the native scope. Internal semantic styles require further migration. Read-only MCP snapshots omit document/placeholder text."},
        {"inline_content_animation","Optional complete animation on inlineContentSurface declares enterDuration/exitDuration/switchDuration (0..10 seconds) and enterX1/Y1/X2/Y2, exitX1/Y1/X2/Y2, switchX1/Y1/X2/Y2 (0..1). All three native transitions use copied values and the existing animator. Bounded curves keep mask/opacity progress in range. Request-time facts refresh pogget.inlineEditing and pogget.inlineContent.progress,switchProgress,visible,exiting,switching. Default declarations use f32 where the original constants were floats. Animation metadata creates no paint or input nodes. Old/absent metadata or invalid live values use complete native animation defaults; invalid external source preserves the last valid runtime. Snapshot capture/release and file/editor behavior remain native. Native setter scheduling cancels replaced tasks and guards writes/completion with weak windows and host generations; no HWND token map survives cancellation."},
        {"inline_content_layout","Optional complete hostLayout on inlineContentSurface controls editorX/Y/Width/Height (DIP, used by the native input rectangle), iconsX/Y (truncated to integer manager origin), layoutWidth (integer measurement budget), viewportWidth/Height, iconsAlpha (0..1), viewTop/Bottom, cullMargin and expansionMargin. Dimensions and margins are 0..32768, signed coordinates -32768..32768 except scrolled iconsY (-1073741823..1073741823). Additional pogget.inlineContent facts: search, searchChrome, searchExtraY, scrollDepth and upward. Metadata creates no paint or hit nodes. Old/absent metadata and invalid live policies use the complete current native host layout; invalid external source retains the last valid scene. Editing, IME, search, folder layout algorithms and resource lifetime remain native."},
        {"container_frame","containerFrame is the final whole-container paint slot, using ordinary group/rect/glass primitives. Facts: pogget.containerFrame.widthPixels,heightPixels,scale,mode,frame,nativeRadius,background,borderColor,borderOpacity,customBorder,pointerX,pointerY,spotlight,tag,tagColor,upward,ambientLight,ambientRadius,glowIntensity,highlight,nativeBorder. The highlight fact follows the selected border on D3D11 (canvas) and the ambient switch in DComp and system modes; The built-in frame uses borderOpacity for the solid edge and sharp liquid-glass highlight. It binds glowIntensity to glassGlowOpacity (0..1) for the independent soft inset and pointer glow. It defaults to 0.35. Active liquid-glass light derives its color from white and explicit tint settings. The nativeBorder fact indicates a separate DComp border visual. System corners use 4/8 DIP. The native host owns pointer tracking and animation. Missing slots retain native fallback; declared hidden slots suppress the frame. glassRenderer is standard (default), lightEffect (soft inset glow), or liquidGlass (white diagonal highlights and pointer reflection by default). lightEffect is independent of glassActive; liquidGlass defaults to true and uses a solid edge when set to false. glassPointerX/Y must be declared together in target coordinates; omission retains native cursor input. glassTintColor/glassTintAmount/glassTintEnabled control tag tint. lightEffect and liquidGlass use glassCustomEdge/borderColor and borderOpacity for the edge, plus glassGlowIntensity (0..1, default 1 for a primitive) for brightness; standard glass retains fillOpacity. Invalid frames request native fallback."},
        {"texture","texture is a background property, never a view type or separate node. Omitted/false keeps the ordinary fill; true or numeric 0 enables the existing relief fill. Numeric 0..64 retains its relief border width. rect/rectangle/button/container/solid accept it directly; group/text/icon/image/content require an explicit background. Independent solid/dashed borders remain supported; borderOnly skips the textured fill. solid retains square corners. glass uses background for luminance, not a fill."},
        {"expression_rules","+ - * / % ^ comparisons && || ! ?:, min/max/clamp/abs/floor/ceil/round/sqrt/hypot/trunc/f32, matches(text,patternLiteral[,flagsLiteral]), random()/random(seed)/random(min,max)/random(min,max,seed), ui.field.value, self.width.value, parent.width. Use declarative repeat for iteration (see repeat and repeat_grid_example); no loops or scripts."}};
}
} // namespace PoggetCore::Personalization::Authoring
#endif
