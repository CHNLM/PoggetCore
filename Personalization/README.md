# Vina 个性化绘制层

## 语义主题颜色与编辑目标

新样式优先使用以下主题输入；它们随当前应用调色板变化，不表示固定的白色或深色。

| 推荐名称 | 含义 | 保留兼容的旧名称 |
| --- | --- | --- |
| `pogget.theme.text` | 正文与图标前景 | `pogget.theme.white` |
| `pogget.theme.bg` | 主背景 | `pogget.theme.darknight` |
| `pogget.theme.bgSubtle` | 次级背景 | `pogget.theme.midnight` |
| `pogget.theme.bgSubtleStrong` | 对比更强的次级背景 | `pogget.theme.midnightplus` |

新旧名称在初始求值和实时主题切换中完全等价。内置预设、补全与 authoring schema 的示例使用推荐名称；现有用户文件无需迁移。

同一个基础依赖下可勾选多个子预设；勾选时菜单保持打开，再次点击取消。选择“默认（无依赖）”清除该组子预设，跨依赖选择切换到新组。多个子预设时，高级页显示优先级列表，越靠上的显式属性越优先，非冲突属性继续合并。

点击列表名称切换编辑目标并高亮该行，拖动左侧把手只调整优先级。编辑器上方显示“正在编辑 · 名称”，小圆点表示未保存。保存、重新加载、外部打开和可视化编辑都操作当前编辑目标。各文件按需创建编辑器并保留草稿、选区、光标、滚动和撤销记录；草稿检测按文本版本缓存。取消当前目标后选择相邻的剩余预设，全部取消后编辑基础预设，移除的未保存草稿仍保留到该窗口关闭。全局与单盒记住各自的编辑目标，同名文件共用一份草稿，防止互相覆盖。

## 通用重复、二维平铺、背景装饰与随机运算（2026-11-16）

任意普通 view（包含 slot 根与嵌套组）可声明 `repeat { count: ... }`，整数
范围仍为 0..256。重复的是该节点及普通子树，元数据不会生成节点或展开源码。
二维形式为：

```vina
Dots {
  view {
    type: "group", slot: "containerBackground",
    width: ${pogget.width}, height: ${pogget.height}, clip: true, clipLayer: true,
    Dot {
      type: "rect",
      repeat {
        columns: ceil(${pogget.width} / 26), rows: ceil(${pogget.height} / 26),
        stepX: 26, stepY: 26, originX: 13, originY: 13, stagger: 0
      },
      x: ${item.x}, y: ${item.y}, width: 3.2, height: 3.2,
      radius: 1.6, background: rgb(110,124,146), fillOpacity: .22
    }
  }
}
```

可直接使用随附的 `Presets/Personalization/DotPaper.vina`，它以小型依赖预设
继承 `Pogget_Std`，提供点距、直径、透明度和颜色控件，不改变默认预设。

`columns/rows` 是 0..4096 的整数，乘积至多 4096；零维度使该层为空。
`stepX/stepY` 必填，范围 (0,32768] DIP；原点默认 0，范围 ±32768。
`stagger` 默认 0、范围 0..1，对奇数行施加半格等比例偏移。count 与网格字段
互斥，未知字段和子块会拒绝。生成坐标也必须在 ±32768 DIP 内。

索引从零开始，按行优先。`item.index` 与通用 `pogget.repeat.index` 相同；
另有 `item.column/row/x/y`。`item.x = originX + (column + 奇数行的 stagger) * stepX`，
`item.y = originY + row * stepY`。x/y 是重复节点所在组内的 DIP 坐标；父级偏移
仅由正常布局叠加一次，不自动平移子树。请把 x/y 绑定到目标图元。推荐把裁剪组
放在 repeat 之外并直接重复 Dot，避免重复无绘制效果的组。溢出服从祖先
`clip/clipLayer/clipRadius`，命中也服从相同裁剪。

`item.*` 只允许出现在重复 view 的作用域内。嵌套 repeat 会在退出和失败时恢复
外层上下文；重复声明本身在外层上下文求值，不可使用自己的 item 来计算数量。
通用索引在循环外为 0。跨组件公式可使用通用索引，且仍参与依赖失效。
旧 PageIndicator 的 surface/dot/active 三阶段、`pogget.pageIndicator.index` 和
0..256 上限保持原样；其 dot pass 同时提供通用索引，不会再做一次通用展开。

每个网格最多 4096 pass；整树总预算为 16384 repeat pass、32768 展示记录
（包括组和嵌套展开）。拓扑保持为原有声明节点，仅缓存展开后的展示数据。
无变化的更新直接返回；与该层无关的宿主事实不重新求值或排序该网格。
几何和所有 pass 先完成求值再发布。非法步长、非整数或超限数量、非有限表达式、
任一 pass 的非法几何和预算溢出会跳过整个受影响层，独立兄弟层继续显示，
不会回放上一项或留下半张网格。输入的 NaN/Infinity 在 Instance 边界直接拒绝；
表达式产生的无效值按层处理。修复后自动恢复。候选源码校验及外部热更新拒绝
无效 repeat，现有已安装的运行时仍保留。

重复装饰通过 panel 的只绘制入口提交，不注册输入控件。显式声明
`interaction/action/holdAction/toggle` 的普通自定义项才接入输入，使用每项
几何和裁剪；数量/拓扑改变会取消旧手势。hover 属于共享模板，非逐项状态。
原生 slot 的动作仍服从对应宿主的控制器契约。静态点阵不要声明 interaction。

`containerBackground` 是独立的早期 slot，位于原生材质背景之后、分页点、文件
图标和标题之前。`pogget.native.Background.view` 也可挂普通子图元，自动提供
这个 slot，未声明的宽高跟随窗口，其原有设置映射不变。
`containerFrame` 完成整盒边框/光效，随后是文件提示覆盖阶段。z 继续只对同一父组/slot 的兄弟排序，
不跨原生绘制阶段；要换到背景请明确使用背景槽。

随机函数支持四种形式：

| 表达式 | 结果 |
| --- | --- |
| `random()` | 每个实例/属性/调用位置/重复项稳定的 [0,1) |
| `random(seed)` | 同一种子可复现的 [0,1) |
| `random(min,max)` | 隐式种子的 [min,max) |
| `random(min,max,seed)` | 显式种子的 [min,max) |

参数必须有限且为数值，min≤max；相等时直接返回边界。隐式种子隔离到收纳盒，
普通重绘和尺寸变动不重新洗牌，兼容热更新沿用种子，并按稳定声明路径识别属性
及重复层；默认不建立时钟依赖。显式种子采用无状态固定混合函数，不同实例、
调用点的相同种子得到相同分数。可用
`random(0, 400, ${item.index} + ${ui.Seed.value})`；给 y 或大小种子加不同偏移，
避免多个属性完全相关。需要重新洗牌时改变自定义 UI/state 种子。该函数用于
视觉采样，不用于密码学；不能假设每次读取都会产生新值。

Agent/MCP 的实时 schema 提供结构化 `repeat`、`random`、`background_decoration`
及可直接校验的 `repeat_grid_example/random_example`。内置 Agent 提示要求先读
这些部分，使用 repeat 代替批量展开，明确背景槽、预算、被动装饰和稳定随机语义。
`get_container_personalization.repeat_runtime` 返回诊断、展示总数、重复展示数及
预算，无需把数千项扩展进源码或工具响应。校验与保存复用同一编译和布局实现。

专项检查：`cmd /c tools\test-personalization-repeat.cmd`；真实应用离屏预览检查：
`python tests\PersonalizationRepeatIntegrationTests.py --app <isolated MCP fixture executable> --output <fresh output>`。

## 通用渐变填充与混色（2026-11-10）

`backgroundGradient` 和 `borderGradient` 是普通元素的属性块，共用解析、
校验和 Direct2D 画刷缓存，不是新的图元类型。原有 `background`、
`borderColor` 保留为关闭渐变时的实色；`border` 仍表示描边宽度。

```vina
GradientCard {
  view {
    type: "rect", x: 12, y: 12, width: 180, height: 80, radius: 12,
    border: 2, blendMode: "normal",
    backgroundGradient {
      type: "linear", startX: 0, startY: 0, endX: 1, endY: 1,
      stops {
        Start { position: 0, color: rgb(32,96,220) },
        End { position: 1, color: rgb(180,48,160), opacity: .7 }
      }
    },
    borderGradient {
      type: "radial", centerX: .5, centerY: .5, radiusX: .5, radiusY: .5,
      stops {
        Start { position: 0, color: rgb(255,255,255) },
        End { position: 1, color: rgb(64,160,255) }
      }
    },
    hover { backgroundGradient { endY: 0, stops { End { color: rgb(255,120,60) } } } }
  }
}
```

坐标相对于元素的宽高，独立于 DPI；支持 -8..8，径向半径为 .0001..8。
线性默认从 `(0,0)` 到 `(1,0)`，起终点不得相同；径向默认中心和两轴半径
均为 .5。2..16 个命名色标按 `position`（0..1）升序声明，相等位置表示
硬切换；颜色为现有 COLORREF，色标透明度默认 1，范围 0..1，端点外钳制。
色标透明度再乘父级/元素 `opacity` 及 `fillOpacity` 或 `borderOpacity`。
`enabled: false` 恢复实色。几何、颜色、色标位置/透明度支持现有表达式、
UI 引用和 `hover` 插值；Hover 只能覆盖已声明的色标，类型和启用状态在 .5
切换。未知字段、无效类型、色标顺序或数值会拒绝整个候选帧并保留最后有效帧。

普通 rect/button/container/solid 以及有显式背景的 group/text/icon/image/content
共用表面路径。只声明 `borderGradient` 的无背景元素只画描边。路径图元填充
实际路径，直线与平滑路径均支持渐变填充/描边；路径沿用原有实线描边语义。
普通表面的渐变边框支持虚线和 `borderOnly`；solid 保持直角。
普通表面保留现有的先描边、后填充顺序；纹理表面保留填充后的独立描边。
`backgroundGradient` 与 `texture` 互斥，纹理背景可以配渐变边框。
Glass 使用专用材质画刷，渐变可通过独立普通表面叠加。

`blendMode` 可取 `normal`（正常，默认）、`multiply`（正片叠底）、
`linearDodge`（线性减淡/添加）。从父级继承，显式 `normal` 可以重置；
Hover 在 .5 切换。每个元素把自己的前景绘制成一个整体后与已有画面混色，
group 将模式传给各子元素，不建立整个子树的隔离合成层。背景模糊先在原目标
采样，前景混色随后执行。透明背景使用非预乘混色公式并输出预乘颜色。

现代 Direct2D `ID2D1DeviceContext6` 使用 `BlendImage`，不回读/复制背景。
未暴露该接口的旧 D2D 1.0 目标或离屏资源不可用时明确回退正常合成；要求这些后端
外观一致的预设应使用 `normal`。中间表面按实际绘制区域和物理像素对齐，
64 像素粒度复用，单轴上限 8192、每目标上限 64 MiB，超限同样正常合成。
无约束文本/宿主内容/变换图片使用完整目标覆盖，建议对此类大内容谨慎使用混色。

渐变描述按依赖版本求值并共享不可变结果；位置、尺寸和整体透明度改变不重建
色标集合。每目标最多缓存 32 个渐变画刷，动态改色使用 LRU 替换；未声明新属性
的预设继续走原有绘制路径。目标销毁/重建通过已有 `ClearRTContextCaches`
同步释放画刷、混色中间目标及其图标/纹理等下游缓存。

专项验证：`cmd /c tools\test-personalization-gradient-blend.cmd`。
当前 WIC 软件目标和 Intel UHD D3D11 目标均实际暴露混色接口，各通过 128 组
渐变完整像素对照、216 项独立透明混色公式检查及 5 组裁剪/透明度/异常像素
对照。目标重建、暖态绘制无 C++ 堆分配及动态改色缓存上限另有专项断言；
WIC 的结果不能推广到所有旧 GDI/硬件兼容目标。

## 自定义路径矢量（2026-11-09）

普通 `view` 支持 `type: "path"`，复用现有 `D2DDrawPath` 与
`D2DDrawSmoothPath`。`points` 使用空白分隔的 `x,y` 点对，2..512 点；
闭合路径至少 3 点。`pathWidth/pathHeight` 定义局部坐标宽高，默认 100；
点随 view 的 `width/height` 缩放，`x/y` 按 DIP 定位。支持 `closed`、
`smooth`、`tension`（0..1，默认 0.25）、`background/fillOpacity` 与
`border/borderColor/borderOpacity/borderOnly`。不声明 background 时默认仅描边，
填充作用于路径本身。原有 group 裁剪、透明度、hover 和 Action 继续适用，
命中区域仍为 view 矩形。此格式不是 SVG 命令字符串。

```vina
CheckMark {
  view {
    type: "path", interaction: "title",
    x: 14, y: 8, width: 24, height: 24,
    points: "8,50 38,80 92,16", closed: false,
    border: 2, borderColor: ${pogget.theme.text}
  }
}
```

点集解析有缓存；非法数字、无穷值、超限坐标/点数或错误点对会拒绝整个候选
场景并保留原有有效画面。AI 的实时 schema 提供 `vector_path` 和可执行的
`vector_path_example`，Agent 的提示同步要求读取这些约定再编辑预设。

本文记录当前已接入生产的实现与验证边界。完整验收仍以根目录 `goal.md` 为准。

2026-11-01 范围确认：本次交付聚焦收纳盒基本外观、标题、按钮、折叠状态和模糊接口；默认视觉与交互保持一致。Markdown 语义内部样式保留原生，无需新增定制接口。下面记录已完成能力，不代表继续扩大接入范围。

下文各历史阶段的构建与测试数字对应当时源码。当前源码的本阶段证据以“收纳盒资源循环验证”及 `core-endurance-verification-report.json` 为准；该阶段重跑核心像素矩阵，并核验生产代码及先前构建/输入证据未变。

## 数据流与所有权

### 预设管理与单层依赖

高级设置的预设下拉菜单在搜索框下提供“管理预设”子菜单，包含“新建预设”和直接打开 `Presets/Personalization` 的“管理预设”。管理入口与预设列表之间使用分隔线。没有依赖项的预设在一级菜单直接选择；存在依赖项时才展开二级菜单，第一项为“默认（无依赖）”，后面列出声明依赖它的预设。当前选择的基础组和具体预设显示勾选标记。每级菜单在打开时按实际文本宽度计算自身宽度，上限为 480 DIP；超长名称通过 `OmitString` 省略，保留完整搜索和选择身份。下拉按钮的名称也按可用宽度省略，结果只在名称或宽度变化时更新。

新建时可选择“复制自”或“依赖自”。复制会保存完整、独立的有效样式；从依赖预设复制也会展开依赖，因此之后修改基础预设不会改变副本。依赖模式只保存以下声明和需要调整的差异，编辑器和外部编辑始终操作这份差异文件：

```vina
Preset { dependsOn: "Pogget_Std" }

// 同路径的属性覆盖基础声明；未提及的属性、组件和子节点保留。
Panel { width: 480 }

// 新组件和新子节点按声明顺序追加。
CustomBadge {
    view { type: "text", x: 12, y: 12, width: 100, height: 24, text: "Custom" }
}
```

`Preset` 是依赖声明的保留组件，必须且只能包含一个非空字符串 `dependsOn`。名称不含 `.vina` 扩展名，使用与文件名相同的校验和 Windows 大小写规则。目前仅支持一个独立基础预设，不支持依赖链、多基础预设、自依赖，以及属性与块之间的互换。重复成员、未知引用、表达式循环和合成后的资源上限继续由现有解析器校验。

合成发生在加载、保存或异步热更新阶段，不进入绘制循环。基础文件改变也会触发依赖预设更新；相同源码继续复用已编译文档。读取、合成或编译失败保留已有不可变对象，保存前校验基础及差异文件快照，避免静默覆盖外部编辑。无效或缺失依赖不会使整个预设菜单不可用。

`PresetRepository` 共享不可变的 `Document`。每个收纳盒的 `Runtime` 持有独立的 `Instance`、轻量视图缓存和宿主输入；修改一个收纳盒不会修改另一个实例的参数。

`VinaStyle.hpp` 编译表达式并建立依赖图。输入变化只失效传递依赖，并标记属性版本。`VinaView.hpp` 根据这些版本更新受影响的节点，父节点变化传递到子节点；无变化时直接复用上一帧。兄弟排序使用预分配数组，相同 z 按声明顺序排列，子节点不能越过父组的层叠上下文。

路径索引支持 `wstring_view` 查询，更新未变化的宿主字符串前先比较现值，slot 适配只短暂借用当前帧，不逐次复制整份视图。回归在完成预热后执行 10,000 次相同宿主输入更新、属性查询和视图更新，断言 0 次堆分配、0 次额外节点解析；这不是整个窗口绘制的分配或耗时测量。

视图先完整计算到 staging 缓冲，再一起发布几何、绘制顺序和命中数据。运行时表达式错误保留整个最后有效帧。`SceneNode` 将 `PaintView` 交给已有 Direct2D 绘图函数，不另建 UI 框架。

原生 `VinaFAIcon` 与 `VinaGroupTag` 复用鼠标、长按、提示和文字切换控制器，通过可选 presentation 回调获取同一棵 Vina 树的布局和绘制。回调使用弱引用；热更新后的 slot 按名称重新解析，不跨版本保存节点下标。绑定 Vina 的按钮持有独立手势与鼠标捕获；释放前检查声明版本，失焦、移出、禁用和热更新均取消手势，先清理捕获再调用 Action。自定义节点执行相同的取消规则，旧节点退出场景后立即失效。

## 默认视觉的声明位置

`Presets/Personalization/Pogget_Std.vina` 的手写视觉定义包含以下组件；连同五个设置组件，默认预设现有 20 个顶层组件：

| 组件 | 内容 |
| --- | --- |
| `TitleSurface` | 经典、悬浮、胶囊标题，折叠几何，背景模糊、边框、阴影、玻璃高光和分隔线 |
| `TitleButtons` | 折叠、更多、固定按钮的布局、图标、颜色、按压/长按位移，以及固定按钮胶囊 |
| `TitleTag` | 五种标签样式、折叠胶囊、背景叠层、标记、下划线、文字及其阴影和切换裁剪 |
| `TitleSearch` | 普通与内联搜索布局、完整输入框皮肤、选区、占位符、图标、光标、搜索菜单及内联返回/取消按钮 |
| `TitleTabs` | 合并标签页宽度分配、标签栏占位、独立背景岛、选中/悬停、拖动阴影、文字省略和动画时长 |
| `FileIconSurface` | 文件图标背景与边框、选中虚线、双层悬停高亮及其几何、间距扩张和单元边界裁切 |
| `FileIconContent` | Shell 图标、文件夹前四项预览、图片/视频缩略图、音频封面、播放标记和外部拖入卡片 |
| `FileIconText` | 普通网格/媒体文件名、列表文件名与大小/日期详情、搜索高亮、换行/省略策略、字体、颜色、阴影与裁剪 |
| `FilePreview` | 文本/Markdown 卡片、正文裁剪与缩放、五层页脚、文件标题和省略预算 |
| `FileIconMotion` | 图标按压/排序形变、虚影跟随与列表摆动、透明度缩放、变换中心，以及悬停/按压/右键动画策略 |
| `FileGhost` | 列表虚影底板、边框与阴影 |
| `InlineContent` | 内联内容遮罩、边框、快照模糊及退出/层级切换快照的裁切、缩放、透明度与物理裁剪，以及编辑器/图标的宿主布局、进入/退出/切换动画策略 |
| `MarkdownEditor` | 多行编辑器背景、占位文字、选区、正文内容资源、光标、双轴滚动条、缩放提示及共享内容裁剪/缩放作用域 |
| `PageIndicator` | 横竖分页点的数量、间距、边缘小点及随页位置插值的活动标记 |
| `InlineNavigation` | 普通内联导航及编辑工具栏的胶囊、五类按钮完整皮肤/布局、隐藏与显示目标/时长/阈值 |

slot 只选择原生宿主的绘制阶段，不选择某个 C++ 样式。已接入的 slot：`titleSurface`、`titleCollapse`、`titleMore`、`titlePin`、`titlePinBackground`、`titlePinHotzone`、`titleTag`、`titleSearchSurface`、`titleSearchInput`、`titleSearchOptions`、`titleTab`、`inlineSearchSurface`、`inlineSearchBack`、`inlineSearchCancel`、`fileIconSurface`、`fileIconContent`、`fileIconText`、`fileIconTitle`、`fileIconDetail`、`fileGridTitle`、`fileSearchHighlight`、`fileSearchTitle`、`filePreview`、`fileGhostSurface`、`inlineNavigationSurface`、`inlineNavigationBack`、`inlineNavigationHome`、`inlineNavigationSave`、`inlineNavigationOpen`、`inlineNavigationSearch`、`pageIndicatorSurface`、`pageIndicatorDot`、`pageIndicatorActive`、`inlineContentSurface`、`inlineContentSnapshot`。

`TitleType` 与 `TagStyle` 在新路径中允许 0..65535，预设可以增加 choice 并自行声明对应几何。旧编译路径仍使用原有实现。现有 `pogget.native.Header` 由 `legacy*` 元数据映射到普通视图属性；兼容映射先校验、后发布，清除映射会恢复预设声明。

合并标签页逐个向同一场景提交 `pogget.tab.*` 数据，并立即绘制；每个原生控件保存自己的成员上下文，不复制整份 Document 或 Instance。标签布局/时长属性索引在 Runtime 建立或热更新时缓存，稳态读取不拼接属性路径。源码替换、成员身份替换、禁用和销毁会取消捕获；重复按下、无按下的释放、非客户区失焦和回调销毁均有离屏回归。读个性化快照时支持合并宿主的精确 ID，并返回 `merged_tabs`；这不会允许通过原有写入接口修改合并宿主。

搜索编辑控件通过 `BindNativeEdit` 把只读文字、光标、选区、滚动和测量数据交给同一棵 Scene。背景、边框、内阴影、裁剪、文字、占位符、图标和光标均由普通 Vina 图元绘制。原生控件保留编辑、IME、撤销重做、拖选和动画器。`Input.editor` 的 `padding/textSize/font/caretDuration` 同时控制测量、命中、IME 坐标和光标周期；默认保留 30、14、Segoe UI 与原先 `.6f` 的时长精度。属性索引和字体策略按版本缓存，静态文字度量不在光标闪烁时重算；小数字号的文字绘制、命中与 IME 测量共用浮点字号。热更新取消拖选捕获但保留文本、选择和历史；非法实时参数保留编辑策略与整帧绘制的最后有效结果；缺少 `editor` 元数据的旧预设使用保留的原生路径。祖先圆角裁剪也限制编辑器命中。MCP 只读快照的 `search_editor` 返回测量策略和是否已绑定控件，不返回用户输入内容。

内联文件夹搜索使用相同输入框和 Scene 图元。`InlineChrome.motion` 声明工具栏和搜索框的布局及结果区占位，窄窗口在 204 的边界切换为第二行。返回、取消按钮的背景、文字、颜色、可见性、命中和动画时长均由 Vina 声明；原生 `VinaOptionCtl` 保留动画器与输入捕获。绑定按 Scene 的 shared owner 身份和 slot 缓存，热更新仍逐次检查当前代次与 Action；控件更换 Scene、slot 消失、失焦、禁用、销毁或按下期间更换声明都会取消捕获。布局读取与绑定在预热后不拼接路径、不分配堆内存。MCP 只读 `inline_search_layout` 返回搜索框矩形、结果区占位和是否使用第二行。没有新 slot 的旧预设继续兼容回退。

文件图标逐个提交 `FileIconSurfaceContext`，包括原生位置、拖动位置、图标尺寸、列表/预览分类、换行测量溢出、交互单元边界和动画状态。`FileIconSurface.vars` 计算背景、选中和悬停几何，普通 `rect` 图元绘制全部表面；`borderStyle: "dash"` 复用原有虚线后端。通用样式可以自由增加或改写子图元。可选背景字段继续作为稳定设置输入，原生逐帧路径拼接仅供没有新 slot 的兼容预设使用。失败的重复图标跳过表面绘制，避免借用上一图标的 last-good 几何。资源图标和媒体缩略图由下面的内容 slot 绘制；整体按压/排序变换使用 `FileIconMotion` 声明。

`FileIconContent` 接收 `FileIconContentContext` 中的文件路径、前四个已过滤的目录条目、拖动偏移、拖入数量、媒体分类和缩略图状态。原生控件保留目录枚举、图标缓存、缩略图加载/释放与设备生命周期；Vina 决定资源矩形、contain/stretch、圆角、透明度和层叠。`fileIconContent` 根矩形同时决定缩略图的视距加载范围，预设修改后资源加载与绘制几何共用同一结果。缩略图通过当前同步调用的 `ImageResources` span 借用，Scene 不保存或 AddRef 该资源；下一图标、缺资源调用或失效的重复行不能复用上一图标的位图。目录路径字符串复用控件内的容量，`Instance::SetText` 也复用已有文本输入容量。无 content slot 的旧预设继续执行原生绘制。

`FileIconText` 接收 `FileIconTextContext` 的文件名、已格式化详情、字体和文字偏好。`fileIconText` 根 slot 的 `textLayout` 声明 `titleWidth/titleSize/detailSize/font/omitOffset/omitScale/measureDetail`；标题测量宽度默认引用实际 `TitleClip.width`。原生只复用现有中间省略、详情宽度测量和文件大小/日期格式化，再同步提交结果；`fileIconTitle` 与 `fileIconDetail` 阶段分别绘制普通文字图元，保留与图像的原有先后顺序。字体与数值策略按属性版本缓存，失败的重复行不绘制上一成员的文本或几何；缺少根 slot 或 `textLayout` 的旧预设继续回退。MCP 只读 `file_text_layout` 返回测量策略，不返回文件名或详情。

普通网格和图片/视频/音频文件名通过 `fileGridTitle` 阶段绘制。`gridLayout` 的 `width/textSize/font/centered/wrap` 供现有 Unicode 省略与最多双行测量器使用，默认引用实际文字图元；`interactionWidth/interactionTextSize` 控制提前测量的悬停溢出量。默认保留普通标题绘制比提前测量多 2 DIP、媒体标题与提前测量同宽的原有差异。测量结果只作为文字和高度输入，矩形、文字样式与阴影均在 Vina 内。静态查询按版本缓存，非法重复行跳过绘制；只有列表声明的旧预设仍可回退网格原生路径。MCP 只读 `file_grid_text_layout` 返回测量策略。

带查询词的网格标题复用原有词项匹配、保留命中片段的省略与 DirectWrite 命中测量。`gridLayout` 在搜索状态读取 `SearchClip` 和其文字声明，`searchHeight` 决定布局的高度预算；原生缓存键同时包含高度与对齐，样式热更新不会沿用旧布局。每个命中仅提交 `hitX/Y/Width/Height`，`fileSearchHighlight` 绘制普通矩形；`fileSearchTitle` 借用当前同步调用的命名文本布局。Scene 不保存或 AddRef 布局，缺资源调用不能绘制上一文件。命中与文字共用一个裁剪栈，静态祖先只建立一次蒙版；阶段间裁剪坐标、尺寸、圆角、类型或抗锯齿模式变化会刷新对应作用域。缺少搜索 slot 的旧预设继续原生回退。


`FilePreview` 的 `filePreview` slot 使用普通纹理卡片、五层实色页脚和文字图元；`previewLayout.excerptUnits` 声明 Unicode 显示单位预算，`titleWidth/titleSize/titleFont/titleWrap` 为需要换行的标题提供测量策略，原生保留 UTF-8/ACP/BOM 读取、512 码元文本缓存、Markdown 解析以及文件名/快捷方式/别名规则。正文裁剪和 Markdown 的缩放、字号、字体、换行、颜色与透明度均来自预设。Markdown 内容通过通用 `type: "content"` 和命名的 `ContentResource` 同步绘制；仅宿主能登记函数指针与上下文，Vina 只能选择名称与样式，不获得原生指针或脚本能力。`contentScale` 以内容左上角为中心，在祖先裁剪建立后应用；RAII 在成功、缺资源或异常时恢复宿主变换与裁剪。Scene 不保存资源或 AddRef，热更新与不同文件不共享借用对象。Markdown 测量缓存包含字体、字号和换行，旧调用仍默认 Segoe UI/Consolas。MCP 的只读 `file_preview_layout` 仅返回省略预算与是否接入声明式绘制。缺少 slot 或策略的旧预设保留原生绘制。

`FileIconMotion.view.motion` 声明 `x/y/scaleX/scaleY/pivotX/pivotY/active`，同时供普通图标和 `DrawGhost` 使用。宿主仅提交原生位置、拖动输入、按压/排序进度、形变轴和列表鼠标横坐标；Vina 计算跟随位置、摆动、按压与透明度缩放、排序形变和中心点。坐标限制为 ±32768，scale 限制为 0.001..8；按属性版本缓存，非法重复行跳过绘制，不借用上一图标的变换。RAII 在整个图标绘制作用域结束或异常退出时恢复进入前的矩阵。MCP 只读 `file_icon_motion` 返回缩放、中心、启用状态与虚影表面是否存在，不返回鼠标位置。

`FileIconMotion.view.animation` 的 `hoverDuration/unhoverDuration/pressDuration/releaseDuration/rightPressDuration/rightReleaseDuration/rightPush` 控制现有图标动画器。时长范围 0..10 秒，0 交给原生动画器按其最小时长处理；右键目标进度为 0..1，默认列表 0.3、网格 0.6。右键两段动画使用按下时复制的回弹时长，播放期间替换预设不会混用策略，也不跨回调持有 Runtime 字段指针。策略按版本缓存；实时无效值使用当前列表/网格的原生默认值，非法源码替换保留整个最后有效场景。没有 `animation` 元数据的旧 motion 预设继续使用原有时长。MCP 只读 `file_icon_animation` 返回七项策略。

`DrawGhost` 复用同一 Scene 的图像、列表文字、网格/搜索标题和文本/Markdown 预览；`fileGhostSurface` 只绘制列表虚影额外的底板、边框和阴影，也作为虚影声明式绘制的兼容 opt-in。默认保留普通文件/音频虚影不画网格标题、文件夹/图片/视频虚影标题窄 2 DIP、普通文本未缓存时不主动读取等历史行为。网络文本虚影仍使用原包装器的普通文字配色、阴影与网格换行规则；测量高度和省略结果作为输入提交给普通文字图元。没有 motion 或虚影 slot 的旧预设分别保留原生变换和绘制。原生手势、动画器、缓动曲线和触发时机继续复用。

普通内联导航和编辑工具栏由 `InlineNavigation` 的普通 group/rect/text 图元绘制，包括胶囊、悬停扩张、边框、RGB 字节转换、字体与按钮位置。完整的 surface 加五个按钮 slot 才接管原生工具栏；旧预设或不完整工具栏保留整套原生回退。`pogget.inlineNavigation/inlineEditing/inlineNavigationOffset/inlineAlpha/inlineColor/inlineAvailable/inlinePendingExit` 是宿主事实，按钮 hover 仍由原生 Option 控制器提交。隐藏/失效/切换模式/替换源码会取消捕获；绘制前重新解析本帧滚动控制器刚更新的 offset，避免胶囊落后一帧。

`InlineNavigation.view.motion` 声明 `hideOffset/showOffset/duration/scrollDelta/pointerArea/topThreshold`；坐标为 ±32768，时长 0..10 秒，三个阈值为 0..32768。原生继续控制触发顺序、缓动和窗口生命周期，非法实时策略使用原生默认值，非法源码替换保留整个最后有效场景。MCP 只读 `inline_navigation_motion` 返回六项设置，`inline_navigation_layout` 返回五个按钮的声明矩形及可见/启用状态（隐藏时也可检查几何），`scene_diagnostic` 返回当前视图解析错误。Home/Save/Open/搜索切换使用稳定 Action 调用当前原生状态；保存先复制文档及路径，重试重入后仅当相同 editor/path/text 仍有效时清除未保存状态，预览只按实际保存成功的路径失效。

`PageIndicator` 使用 `pageIndicatorSurface/pageIndicatorDot/pageIndicatorActive` 三个 slot；完整声明才接管分页指示器。根组的 `repeat { count }` 为 0..256 的整数，宿主只按数量提交 Dot 并最后提交 Active。`pogget.pageIndicator.width/height/count/position/visible/vertical` 是业务事实，`index` 是当前重复项序号；点数上限、中心页、间距、边缘小点和活动标记几何全部在 Vina 中。Surface 和 Active 阶段使用 index 0，绘制异常也恢复到 0；非法项跳过绘制，不能重放上一项的 last-good 几何。`repeat` 元数据不产生绘制或输入节点，任意祖先组裁剪覆盖全部重复阶段。MCP 只读 `page_indicator` 返回数量、方向、可见性、是否声明式接入及点/活动标记的矩形和圆角。无声明或不完整声明继续整套原生回退。

`InlineContent` 用 `inlineContentSurface/inlineContentSnapshot` 两个完整 slot 接管内联文件夹/编辑器的遮罩和退出/层级切换快照。宿主提交 `pogget.inlineContent.*` 的视口、起始矩形、动画进度、兼容模式、颜色、标题裁切偏移与快照存在状态；Vina 决定遮罩几何/圆角/边框、背景模糊、源图矩形、缩放/中心、透明度和固定物理裁剪。`inlineExit/inlineSwitch` 位图资源只在当前调用中借用；捕获、释放、设备重建、退出/切换宿主代次和文件/编辑器行为继续复用原生逻辑。异常恢复变换及裁剪作用域，缺失当前资源不能复用上一张快照。旧预设或缺少任一 slot 时完整回退。MCP 只读 `inline_content` 返回声明接入及图像几何/裁切/缩放，不能获取位图指针。内联编辑器、图标布局与进入/退出/切换的时长与 Bézier 控制点通过下面的 `animation` 元数据声明。

可选的完整 `InlineContent.view.animation` 声明 `enterDuration/exitDuration/switchDuration`（0..10 秒），以及三组 `enterX1/Y1/X2/Y2`、`exitX1/Y1/X2/Y2`、`switchX1/Y1/X2/Y2`（0..1）。有界曲线避免遮罩和透明度越界，默认 `f32` 保留原常量精度。七处原生请求共用同一策略，调度前刷新内联模式与进度事实，再复制选定参数。既有动画器的 setter 接口通过弱窗口引用、宿主查找和全局单调代次回写；替代任务先取消，失效窗口、移除/重建宿主、Data 赋值、旧完成回调均不能写入新状态。完成回调先清理自身 ID/代次，再执行原生业务清理；退出/切换业务回调也只捕获弱窗口引用，避免关闭途中形成窗口与动画任务的引用环。退出还会取消正在进行的切换；原快照捕获/释放顺序继续保留，退出/切换令牌语义由宿主代次统一承担，取消或关闭不会遗留 HWND 静态令牌表。安全调度桥同时用于新旧宏，宏切换策略来源。新字段不跨 Data 副本继承活动动画，赋值会失效旧 setter。旧预设或非法实时策略使用完整原生默认值；外部错误保留最后有效场景。MCP 的 `inline_content_animation` 只读返回参数，不触发动画。

可选的完整 `InlineContent.view.hostLayout` 同步控制原生编辑器的 `Set2` 输入矩形、图标管理器起点及测量宽度、位置更新视口、图标透明度、视距范围和折叠展开门槛。默认公式全部留在 Vina，宿主只提交尺寸、滚动、搜索占位和动画状态；整数转换沿用原控件 API。属性索引和版本缓存随候选原子替换，元数据不创建绘制或命中节点。旧预设不含该块时保持原生宿主布局；非法实时策略完整回退当前原生几何，非法外部源码保留最后有效场景。MCP 的 `inline_content_layout` 只读返回声明值，不返回编辑内容。

可选的完整 `InlineContent.view.editor` 将多行编辑器的 padding、margin、字号/字体、测量宽高、滚动轨道/滑块与命中矩形、光标/滚动/缩放/提示时长交给 Vina。原生绘制原点、文字命中、IME、搜索居中、滚动边界和缩放锚点共用同一份声明几何；默认公式保留原生 float 运算和 double 时长精度。绑定持有弱 Scene lifetime 与 owner/generation，重绑取消捕获和视图动画并保留文字焦点；旧预设或非法实时策略完整回退原生几何，外部错误保留最后有效场景。MCP 的 `markdown_editor_layout` 只读返回声明布局，不返回文档正文。几何、字体与时长和下面的绘制阶段、共享内容裁剪/缩放作用域共用声明；Markdown 语义内部样式按用户范围保留原生。

`MarkdownEditor` 的完整七个 slot（`markdownEditorSurface/Placeholder/Selection/Content/Caret/Scrollbars/ZoomHint`）把背景、占位文字、逐行选区、光标、双轴滚动条和缩放提示交给普通 Scene 图元。原生仅提供 `pogget.markdownEditor` 的控件状态、滚动/缩放和真实字形矩形；预设声明颜色、透明度、字体、形状与布局。正文通过命名 `markdownEditor` 的通用 `ContentResource` 同步绘制；资源和编辑器指针只在本次回调借用，表达式无法获得指针或执行任意代码。旧/部分 slot 集合保留整套原生皮肤；非法实时几何跳过本次声明绘制，外部无效保存保留最后有效场景。皮肤修改不重新测量静态正文，失效 Scene 不会被控件持有。只读 MCP `markdown_editor_skin` 返回图元几何/配色，不返回正文或占位文字。Markdown 语义内的表格、代码和图片样式按用户要求保留原生，不新增定制接口。

可选的 `markdownEditorViewport` 使用普通 group 的 `clip/clipLayer/clipRadius` 和唯一的同名内容资源，选区、正文与光标共享一个圆角 Layer；裁剪在内容缩放之前建立，保持原生抗锯齿合成顺序。Body 的世界原点与 `contentScale` 同步用于文字命中、IME 组合/候选坐标、滚动范围、换行测量、搜索居中和缩放锚点。以 `pogget.markdownEditor.zoom` 为独立倍率输入，实际 `scale/drawX/drawY/layoutScale` 是提交给内层图元的输出事实，不应反过来定义自身视口；乘法倍率会同步到 layoutScale，非线性缩放策略需要自行声明测量策略。稳定定制视口不会在原始与实际事实之间反复失效。资源只在外层遍历阶段同步借用，内层正文无法递归调用整个编辑器；异常恢复变换与裁剪，Scene 失效会丢弃定制倍率。缺少 viewport slot 的旧七阶段预设保留原生作用域；Agent 校验和外部候选发布共享资源完整性校验。MCP 的 `markdown_editor_viewport` 只读返回裁剪、原点和倍率。

## 绘制接口

支持 `group`、`solid`、`rect`/`rectangle`/`button`/`container`、`text`、`icon`、`image`、`glass`、`content`。group 的坐标、透明度、可见性、启用状态、slot、interaction 和裁剪作用于子节点。

纹理直接附在原图元上；光效使用 `glassRenderer: "lightEffect"`，无需声明高光开关。例如：

```vina
Badge {
  view { type: "button", width: 120, height: 36, radius: 8, background: 7895160, texture: 1.5 }
}
Glow {
  view { type: "glass", glassRenderer: "lightEffect", width: 120, height: 36, radius: 8 }
}
```

旧自定义预设需将纹理节点的 `type` 改为原组件类型并保留 `texture` 属性，将原光效 renderer 值更新为 `lightEffect`。发行预设与内嵌回退资源已同步。

常用属性：

- 布局：`x`、`y`、`width`、`height`、`z`、`visible`、`enabled`、`opacity`、`hitPaddingX/Y`。
- 外观：`background`、`fillOpacity`、`radius`、`border`、`borderColor`、`borderOpacity`、`borderOnly`、`borderStyle`（`solid`/`dash`）、`texture`、`blur`。`texture` 是背景绘制属性，不是节点类型；省略或 `false` 为普通填充，`true` 或数值 `0` 启用原有立体纹理，数值 `0..64` 保留纹理描边宽度含义。矩形/按钮/容器/solid 可直接设置；group/text/icon/image/content 需同时声明 `background`。纹理填充保留独立边框、虚线和 `borderOnly` 语义。
- 阴影：`shadowOpacity/Color/X/Y/Blur/Quality`；`innerShadowOpacity/Inset/Depth/LowerOpacity` 复用现有圆角内阴影后端。
- 文字：`label`/`icon`、`font`、`textSize`、`textX/Y`、`align`、`emphasized`；`textRenderer: "glyph"` 复用原生图标绘制，`dwrite2/dwrite3` 分别复用原有普通/半粗文字与阴影后端，并支持 `textNoWrap`。`textRenderer: "direct"` 使用原始 DirectWrite 布局，支持 `textColorFont`、`textAppFonts`、`align` 和零宽布局，祖先 group 负责裁剪。`textRenderer: "resource"` 按 `source` 查找当前 `PaintResources` 借用的文本布局；`textClip` 控制原生 DrawTextLayout 的 CLIP 标志，颜色与透明度来自图元，字体/对齐由测量策略设置。`textLiteral` 让用户文本按原文显示，不将内容解析为多语言 ID。`textFloatPosition` 暴露普通文字的浮点定位；正数 `textOmitUnits` 使用现有 Unicode 显示单位省略函数，是否省略及预算由 Vina 计算。
- 文字阴影：`textShadowOpacity/Color/X/Y/Blur/Quality`、`textShadowOnly`、`textShadowRingOpacity`、`textShadowScaleX/Y`。
- 内容：`type: "content"` 按 `source` 选择当前同步借用的宿主内容资源。`contentScale` 范围为 0.001..256，提供缩放前的布局宽高；支持普通样式、祖先 group 裁剪及文本属性。未登记的资源不绘制。
- 图像：`source`/`src`、`imageRenderer`（`wic`/`shell`/`resource`，默认 `wic`）和 `imageFit`（`stretch`/`contain`，默认 `stretch`）。`wic` 复用 Scene 自有图片缓存，`shell` 复用原生图标缓存，`resource` 仅查找当前绘制调用借用的命名位图。WIC/借用位图的正数 `radius` 复用现有圆角位图后端；Shell 图标需要圆角时使用祖先 group 的 `clip/clipRadius`。缺少资源时不保存上一调用的图片。
- 玻璃：`glassOpacity`、`glassBorder`、`glassActive`。`glassRenderer` 默认为 `standard`，可选 `lightEffect` 或 `liquidGlass`；`glassPointerX/Y` 须同时声明，使用目标坐标，不声明则保留现有鼠标采样。`glassTintEnabled`、`glassTintColor`、`glassTintAmount` 控制着色。`lightEffect` 无需设置 `glassActive`，显式设为 `false` 也能独立绘制；`standard` 保留该高光开关。`liquidGlass` 默认绘制对角高光，设为 `false` 时绘制纯色描边。光效使用 `borderOpacity`、`glassCustomEdge`/`borderColor` 控制基础边缘；普通玻璃继续使用 `fillOpacity`。

整盒收尾描边使用 `containerFrame` slot，默认 `ContainerFrame` 通过普通 `rect`/`glass` 绘制。`pogget.containerFrame.*` 提供客户区像素宽高、scale、mode、frame、nativeRadius、background、borderColor、borderOpacity、customBorder、pointerX/Y、spotlight、tag、tagColor、upward、ambientLight、ambientRadius、glowIntensity、highlight、nativeBorder。D3D11 选择「画布」且开启氛围光时启用外框高光，DComp 开启氛围光后直接启用。默认对角高光与鼠标光斑使用白光，自定义边框色可轻微染色外框高光。「边框不透明度」调节纯色描边和细边高光。「辉光强度」通过 `glassGlowOpacity` 独立调节内沿光晕和鼠标的散射光，默认 35%。液态玻璃的光源颜色使用固定白光或显式指定的颜色，背景色参与透明合成。宿主保留鼠标追踪和动画控制；Vina 负责布局、描边和标签着色公式。缺少 slot 时保留原生回退；声明后隐藏 slot 会主动隐藏描边。非法绘制属性请求原生回退。`hypot(x,y)`、`f32()` 用于保持原生浮点计算精度。
- 裁剪：`clip`、`clipLayer`、`clipRadius`、`clipAntialias`（默认 `perPrimitive`，可选 `aliased`）。保留每一级裁剪的类型、坐标、抗锯齿模式和圆角，按组开启/关闭作用域，重叠子图元共享同一个蒙版合成层。普通面板组件和原生 slot 都使用该路径；圆角也限制自定义 Action 的命中。
- 行为：`action`、`holdAction`、`holdDelay`。长按在有效释放时执行一次，默认阈值 400 ms。
- 动画：`transition`（默认 200 ms）、`unhoverTransition`（默认随 `transition`）、`pressDuration`、`releaseDuration`、`pressScale`、`holdDuration`、`holdScale`、`holdOffset`。原生按钮由既有动画器读取这些值；自定义节点的 Hover 使用 `transition`。

`imageCrop` 配合 `imageSourceX/Y/Width/Height` 声明 WIC/借用位图的源图 DIP 矩形，空矩形跳过绘制；`imageFit: "contain"` 按源图裁切后的宽高比排版，圆角后端也支持源图裁切。`imageScaleX/Y` 为 0.001..8，`imagePivotX/Y` 为宿主 DIP 坐标；缩放与已有变换组合，在祖先裁剪内生效，并在异常时恢复。

`blurRenderer: "title"` 为默认材质后端；`"snapshot"` 复用 `D2DCreateBlur`，用于保持内联切换原有的模糊效果，负采样原点跳过该后端以避免无符号坐标回绕。

`blur` 使用已有 `RenderContainerTitleBlur` 后端，按当前窗口的兼容模式和静态材质设置绘制。尺寸、颜色、透明度、模糊等值在进入绘图后端前校验；动画目标也有独立范围校验。

颜色使用十进制 COLORREF。表达式提供 `rgb(r,g,b)`、`red/green/blue/average(color)` 和兼容 `VuiFadeColor` 的 `fade(color,amount)`。`rgb` 截断并限制各通道到 0..255；默认按钮预设显式保留旧代码的 RGB 字节转换语义。`trunc()` 对负数向零截断，与原生整数坐标一致。Hover 颜色逐 RGB 通道插值。`f32()` 显式保留旧浮点布局的中间舍入，避免半像素处转为整数时产生一像素差异。

`TitleSurface.motion` 的 `duration`、`transitionDuration`、`searchDuration` 分别控制折叠、标题切换和搜索展开时长；`searchFrom/To` 控制搜索展开的起止值。默认保持 400 ms、-4→0 和原有弹簧曲线。时长、目标与渲染属性均在候选发布前校验，非法实时参数保留最近的有效值。

`TitleTabs.view.motion` 声明标签目标矩形、岛和标签条几何、权重，以及 `hoverDuration/unhoverDuration/selectionDuration/deselectionDuration/layoutDuration`。`contentReserve/titleExtension/minimumHeight/collapsedGap` 控制周围内容的占位和显示门槛。默认保持旧宽度分配、44 的最小宽度、1.35 的活动权重和原动画曲线；C++ 只遍历成员、累计权重并调用现有点击/排序行为。

## 宿主输入与 Action

`PersonalizationInputs.hpp` 是中立预览输入的类型与默认值表。运行时另同步窗口尺寸、方向、折叠状态、模式、主题、标题颜色，以及重复标签的 `pogget.tab.*`、文件图标的 `pogget.fileIcon.*`、搜索编辑器的 `pogget.editor.*`、内联搜索的 `pogget.inline*`、`pogget.titleCollapse.*`、`titleMore.*`、`titlePin.*`、`titleSearchOptions.*` 和 `pogget.tag.*` 的控制器状态。宿主文本测量结果仅作为数据输入；视觉公式在预设中。

`PersonalizationActions.hpp` 同时供运行时和 authoring validator 使用。包含 view 切换、lock、personalization，以及 `container.collapse`、`expand`、`toggleCollapse`、`hoverCollapse`、`menu`、`tagMenu`、`searchMenu`、`pin`、`endTemporarySession`、`inlineBack`、`exitInlineSearch`、`inlineHome`、`inlineSave`、`inlineOpen`、`toggleInlineSearch` 等稳定 ID。Action 只调用已有原生行为。collapse/expand 对当前折叠状态作幂等检查。菜单/标签/固定按钮分派直接调用原生行为入口，避免重新进入声明式 Action。

菜单的 40 个能力由 `PersonalizationMenuActions.inl` 显式登记，合计 62 个稳定 Action。菜单项在声明处绑定 ID，执行时按当前状态重新构建并检查父级/子级启用状态；首次调用无需先展开菜单，也不依赖翻译文本、菜单位置或旧的回调快照。未知 Action 不执行。authoring validator 同时校验 `action` 和 `holdAction`，并复用生产视图和时长校验。

多语言标识符继续通过 `PoggetPersonalizationLabels.inl` 映射现有 `MultiLanguage` 文本。

## 热更新与回退

容器 HWND 的 350 ms 计时器检查文件元数据，不要求窗口持续绘制；窗口销毁时注销。无变化不触发重绘。读取和解析在后台完成，UI 线程在安全点接收候选。绘制路径不读取或解析预设文件。

候选复制当前宿主输入并载入实例参数，校验表达式、视图范围、动画目标和模型应用后再发布。失败时保留当前运行时，并以 2 秒退避重试。恢复有效源码后，空闲窗口也会重新加载并失效一次。原生布局回调不持有旧版本的节点下标。

使用 `python tools/generate-personalization-preset.py --embed` 将源文件嵌入 `StandardPreset.hpp`。生成器普通模式保留视觉定义 marker 后的手写源码。

首次安装出厂默认源码时记录 `.shipped` 基线。后续版本仅升级与基线逐字节一致的默认文件：Windows 先锁定并核对原文件，将同一文件句柄重命名为永久 `.previous.*` 备份，再以“不替换已有文件”方式安装新默认值。并发外部保存优先；失败恢复也不会覆盖新文件。用户修改过、没有基线或被外部编辑器锁定的文件保持原样，继续走兼容路径。基线和备份不出现在预设列表。

## 回归命令与证据

```powershell
cmd /c tools\test-personalization-vina.cmd
cmd /c tools\test-personalization-agent.cmd
cmd /c tools\test-personalization-paint.cmd
cmd /c tools\test-personalization-colors.cmd
pwsh -NoProfile -File tools\build-agent.ps1 -Target Build -IntegrationTest -Fast
pwsh -NoProfile -File tools\build-agent.ps1 -Target Build -IntegrationTest -Fast -LegacyPersonalization
python tests\PersonalizationSceneIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\personalization-vina\scene-runtime-regression
```

统一宏为 `POGGET_VINA_PERSONALIZATION`。旧宏构建使用独立目录，不覆盖新实现测试程序。本轮同时通过新旧宏的 `/Od` 与 `/O2 /GL` MCP x64 fixture 和标准 Release x64 `/O2 /GL` 完整构建；新路径在两种 fixture 配置下均通过相同的 137 项运行时检查。优化配置使用同一脚本去掉 `-Fast`，产物另存后再恢复跟踪的临时构建文件。标准 Release 程序未启动桌面验收，全面 GPU/内存验收仍未完成。

`PersonalizationViewTests.cpp` 覆盖 group 继承、裁剪命中、稳定层级、整帧回退、依赖失效、原生标题/按钮/标签/搜索的几何基准、旧 Header、第四种源码定义样式及动画目标边界。一次本机结果：100 万次空闲更新约 14.5 ms；1,000 个折叠图标 Hover 帧约 14.5 ms。测试断言每个 Hover 帧只重新解析该图标。这些数字不包含 GPU 绘制，不能据此推断整体 CPU/GPU 或像素一致性。

`PersonalizationSceneIntegrationTests.py` 只通过独立 fixture 的 MCP API 验证生产运行时。它核验 pipe 服务端 PID，不读取桌面像素、不枚举窗口、不注入鼠标输入；涵盖第四个标题选择、实例隔离、嵌套 group、外部保存、错误文件回退和空闲恢复。137 项检查还包含真实合并宿主、成员上下文隔离、权重和动画源码修改，以及非法标签时长、占位、编辑字体、光标周期、内阴影、内联搜索布局及按钮退出时长参数回退，还验证 fixture 自有文件图标接入 Scene、表面与 Shell 资源矩形热更新、非法边框样式/图像后端/缩放方式回退及空闲恢复；还覆盖真实列表文字与 Arial 字体接入、裁剪宽度同步到测量、非法测量字号及裁剪模式回退与恢复；还覆盖真实网格标题、绘制与交互宽度差异、自定义宽度/字体热更新及非法网格测量策略回退，并验证搜索文本资源阶段已安装、搜索高度预算热更新、错误声明回退与恢复。独立 fixture 还使用自有文本和 Markdown 文件验证预览适配器、预算/缩放/字体/换行声明热更新、错误预算和缩放回退及空闲恢复。新增检查核验普通图标 motion 与虚影 slot 已安装、自定义 scale/active 热更新、非法 scale/pivot 拒绝和空闲恢复；还核验动画时长/右键幅度热更新、非法时长/幅度拒绝及空闲恢复；没有注入真实拖动输入。fixture 未打开搜索输入或查询结果界面；编辑绑定和网格搜索匹配、命中测量、资源借用与绘制由离屏生产适配器回归覆盖。 新增普通内联导航 motion、隐藏按钮矩形热更新、非法时长/滚动与指针阈值回退和空闲恢复；同一组 137 项检查在 `/Od` 及 `/O2 /GL` fixture 上均通过；新增分页检查核验真实两页、纵向布局和 Scene 接入、重复数量与点样式热更新、负数/过大/小数数量及非法几何/表达式的回退与空闲恢复。新增 8 项内联内容检查读取隐藏控件的只读声明几何，核验快照裁切/缩放热更新、非法图像与模糊参数回退及恢复；fixture 未进入内联编辑或执行真实设备快照捕获。另有 10 项宿主布局检查读取 `inline_content_layout`，验证编辑器输入矩形和图标测量参数热更新、七类非法/缺失参数回退及恢复。另有 10 项动画策略检查核验三组时长/曲线安装与热更新、七类错误拒绝及恢复；fixture 不触发真实内联动画，调度和回调在离屏边界验证。

`PersonalizationPaintTraceTests.cpp` 直接提取并执行当前保留的原生标题/标签/图标/编辑器绘制代码与生产 Scene 绘制、事件处理代码，图形与输入边界由离屏记录器替代。150,538 组绘制输入覆盖三种标题、五种标签、搜索、置顶背景、切换动画、合并标签页、内联搜索工具栏、文件图标背景/选中/悬停表面及透明度阈值；其中 5,184 组覆盖 Shell 图标、空/部分/四项文件夹、横向/纵向/正方形缩略图、缺缩略图回退、音频封面、视频播放标记和单/多文件拖入卡片，7,776 组覆盖列表单/双行文件名与大小/日期详情、字体/字号/配色/阴影、内联状态、省略与完整裁剪栈，5,184 组覆盖普通网格/媒体文件名、间距、字体/字号/配色/阴影和换行，并核对提前测量的交互溢出量，5,184 组覆盖搜索展开/收起、多词/通配符/未命中查询、片段省略、字体与配色、高亮和资源文字布局；另有 7,776 组覆盖文本/Markdown 预览的主题、内联状态、字号、窄宽度、预算偏移、字体、渲染偏好和 DPI，核对顺序、颜色、坐标、字体、完整裁剪栈、变换和圆角；新增 29,160 组内联遮罩与退出/层级切换快照对照，涵盖五种兼容模式、两种起始矩形、动画端点、缺失快照、标题裁切、主题、窗口与 DPI；另有 41,472 组宿主调用对照，核对内联编辑器输入矩形、图标布局/测量预算、透明度和视距裁剪；另有 42 个新旧动画请求的精确参数对照、53 项动画策略/调度/中断/资源/生命周期检查，执行七处实际生产调用、取消和 setter 代次保护及退出/切换回调，另逐值核对 48 组原生引用/setter 重载的浮点插值，并检查回调抛出后的清理、退出/切换回调不持有已关闭窗口；10,000 次稳态策略读取无新增分配、求值或节点解析。41 项专项检查覆盖定制、五种 DPI 下的折叠像素边界、缺失资源、错误回退、实例隔离和元数据节点隔离，预热后读取 10,000 次没有新增堆分配、表达式求值或节点解析。另有 13 项内联内容定制/资源/异常作用域/兼容检查，以及 31 项图像裁切/缩放/模糊检查，最后一项直接执行生产圆角位图函数并读取自有 WIC 离屏像素。新增 20,736 组分页绘制对照，覆盖横竖方向、1..1,000 页、负数及半页位置、窄窗口、主题、DPI 和业务可见性；另有 21 项重复数量/样式/异常隔离/裁剪/兼容检查。新增 12,960 组普通内联导航/编辑工具栏对照，覆盖编辑分类、透明度/隐藏 offset 边界、悬停、缺失目标、PendingExit、主题及 DPI；另有 122 项导航策略/Action/保存重入/动画调度和 24 项工具栏输入/生命周期检查，核对 7 个原生动画请求；1,080 组普通图标按压/排序变换，以及 1,738 组完整虚影，涵盖列表、Shell/文件夹/媒体、文本/Markdown、网络文本、搜索命中/未命中、未缓存或缺 renderer 与旧预设回退。另从保留的原生代码提取标签栏布局，与 20,736 个 Vina 标签矩形对照，包含极窄窗口、活动成员位置、向上展开和折叠进度；另对照 19,200 个内联搜索布局，含小数窗口宽度及双行切换边界。文字阴影中相同颜色的样本按可交换绘制顺序归一化后比较；宽或高为零的裁剪下，原生仍提交而 Scene 提前跳过的不可见指令归一化删除，两者都不能贡献像素；圆角框颜色按实际后端的低 24 位 COLORREF 比较，保留旧可选背景的 float + 0.5 转换语义。另有 43 项自定义输入、24 项原生按钮输入、36 项合并标签输入、60 项原生编辑器输入及生命周期、58 项内联按钮输入及生命周期、16 项内联 Action 状态检查、8 项整组裁剪作用域、阶段间几何/类型/抗锯齿模式更新和异常清理、8 项菜单分派检查、8 项文件图标表面、10 项图像资源、9 项列表文字与 10 项网格文字与 12 项搜索资源文字及 21 项预览策略/内容资源/缓存/自定义/兼容检查、9 项 motion/虚影定制/隔离/作用域/兼容检查、28 项文件动画策略/调度/隔离/兼容检查，涵盖 100/150/200% DPI、长按边界、重复事件、取消、声明更换和回调销毁。额外断言 10,000 次预热后的标签布局/时长/权重、编辑器字体/布局/时长、内联布局读取、内联按钮缓存绑定及文件图标事实/表面/资源内容、列表/网格文字策略、单命中搜索资源文字、预览策略、图标 motion/animation、内联导航 motion 策略与空目标绘制读取不分配堆内存、不增加节点解析；另核对 10,000 个光标帧不重新测量静态文字。失败的重复行不会绘制另一成员的 last-good 文本或几何。它们验证绘图指令与控制器逻辑，不能代替真实 GPU 像素及桌面输入验收。

新旧宏的 MCP fixture（`/Od`、`/O2 /GL`）及标准 Release x64（`/O2 /GL`）均完成编译和链接；标准 Release 程序未启动桌面验收。测试批处理严格检查所有非零退出码，包括 Windows 的负数异常退出码，避免后续命令掩盖失败；解析器测试使用生产的中立输入，仅解析真实外部引用，断言失败会输出源码行和条件。

分页性能回归分别测量稳态和重复求值：10,000 个隐藏帧、10,000 个单点空目标帧均为零堆分配；九点重复绘制的 10,000 个空目标帧只解析 90,000 次 Dot，其余节点复用缓存，本机约 3,254 ms（与构建并行）、1,080,000 次短期分配。后者包含每项表达式和临时视图的求值，不能表述为零分配，也不包含真实 GPU 绘制。

View 单元检查还确保 `animation`/`repeat` 元数据不生成绘制或命中节点，动画策略更新不重算无关视觉节点。

文件动画回归直接提取生产 `VinaIcon` 的悬停、按压、回弹及右键链式调度，以记录器替代动画计时边界。列表/网格在三种 DPI 下的 36 个请求与保留的原生路径逐项对照，核对目标、时长、曲线与回调顺序；另覆盖播放中更新策略、重复右键取消、零/最大时长、非法实时策略、缺宿主及旧预设回退。没有注入真实输入或启动桌面动画。

Markdown 离屏回归以内容绘制记录器替代语义绘制后端，生产 `Update` 的 DirectWrite 创建/缓存段则真实执行，用于验证字体、字号和换行失效。独立进程 fixture 执行完整生产预览路径；本轮未对 Markdown 内部表格、图片及文字的 GPU 像素做验收。

多行编辑器新增 432 组真实 DirectWrite 测量/命中/视口/时长对照，以及 432 对自有 WIC 软件位图逐字节对照，覆盖 100/150/200% DPI、窄尺寸、换行、缩放、普通/Markdown 文字、选区与光标。另有 31 项定制/字体/缓存/生命周期/非法参数和 8 项 Scene 绑定检查；10,000 次预热查询及不变绑定无新增 C++ 堆分配或求值。原生视口回归覆盖平滑滚动、缩放上下限、四种 DPI 锚点、换行、resize/reuse、析构和变换恢复。它们不代表桌面 GPU 或真实输入验收。两种 fixture 各增加 10 项隐藏元数据安装、定制热更新、七类错误回退和恢复检查，未激活真实内联编辑。

编辑器皮肤新增 448 对自有 WIC 软件位图逐字节对照，执行完整生产编辑器、Scene 适配和通用图元，覆盖三种 DPI、三种缩放、窄窗口、换行、普通/Markdown、占位、选区/光标和滚动条悬停/拖动。另有 8 项定制/内容/缓存/错误恢复/部分声明/生命周期检查；10,000 次不变皮肤空目标查询无新增 C++ 堆分配、求值或节点解析。新增 11 项 fixture 检查验证皮肤安装、背景/光标/滚动条热更新、六类非法声明拒绝、恢复及部分 slot 回退。WIC 对照不是桌面 GPU 或真实指针/IME 输入验收。

内容视口阶段另以保存的上一阶段生产编辑器代码独立对照 448 对默认 WIC 像素；128 组定制倍率的命中/扩展命中与 DirectWrite 一致，65 项专项检查覆盖四种 DPI、换行、IME 坐标计算、滚动范围、缩放锚点、真实像素裁剪/原点/倍率变化、非法资源、异常作用域恢复、旧预设及弱生命周期。10,000 次预热后的定制视口布局/命中/几何/绘制事实查询无新增 C++ 堆分配、求值或节点解析。两种 fixture 各新增 10 项视口安装、热更新、五类错误保留旧场景、旧七阶段兼容及恢复检查，共各 137 项；六套完整构建、432 组原有几何与原生平滑视口回归、150,538 组绘制对照均通过。IME 坐标测试没有向桌面 IME 或输入窗口注入事件。

## 收纳盒核心外观与按钮验收（2026-11-01）

本阶段按用户确认的基本样式范围收尾，没有增加 Markdown 内部或辅助提示的定制接口。新增 `tools/test-personalization-core-pixels.cmd`：使用真实 Font Awesome Solid 字体，校验关闭、折叠、更多、固定四个字形存在，在自有 WIC 软件位图和硬件 D3D11 纹理上执行生产绘制；玻璃高光的指针坐标由测试边界固定，不读取桌面。每个后端各 3,841 对标题、按钮及固定胶囊的 PBGRA 字节完全一致。覆盖三种标题、深浅主题、100/125/150/200% DPI、四种进度（含 35% 和 50%）、上下折叠及两种边框状态；软件目标覆盖 mode 0/3，Intel UHD 硬件目标覆盖 mode 2/4。原生图标纯绘制段与宿主按钮几何经核验和 Git HEAD 完全一致。

这组像素测试发现并修复了固定按钮整数坐标、标题玻璃高光和阴影在浮点中间值上的舍入差异。默认预设显式保留原生 `float` 的计算顺序，嵌入资源同步更新。每个后端另有 9 项真实像素定制、命中布局、Action、模糊和弱生命周期检查；10,000 次不变按钮绑定和空目标绘制查询无新增 C++ 分配、求值或节点解析。

原生按钮绑定按 Scene owner 和 slot 缓存，输入字段名只构造一次；同一 Scene 热更新仍按代次与 Action 检查并取消手势。更换 Scene、隐藏、禁用、移除声明和析构会清理捕获；声明移除后的待处理抬起不会进入原生回退 Action。按钮命中与悬停遵守祖先圆角裁剪。新增 245 项生产绑定/输入/生命周期检查在受控平台边界运行，另保留原有 24 项按钮输入检查；它们没有向操作系统注入鼠标事件。

完整绘制记录器、预设和视图单测，以及新路径优化版 MCP fixture、新旧标准 Release 完整构建通过。结果与源码哈希记录在 `.codex-build-tmp/personalization-vina/core-chrome-verification-report.json`，之前阶段报告保持原样。此处 GPU 证据仅覆盖自有纹理上的核心 chrome，不代表整窗桌面合成和真实鼠标验收。

## 收纳盒多语言与透明合成回归（2026-11-01）

在同一自有目标上按原生顺序合成标题、标签文字、固定胶囊及折叠/固定/更多按钮。WIC 和 Intel UHD 硬件 D3D11 各新增 480 对逐字节一致的 PBGRA 对照，覆盖三种标题、五种标签、上下展开、折叠端点、文字及标题动画、100/125/150/200% DPI，背景 alpha 为 0/0.37/1，并包含中、英、西班牙及阿拉伯语文字与 Segoe UI/Arial 字体。每个后端另有 16 项目标缓存清理与重建检查；GPU 检查实际重建 D3D11 设备，继续复用原 Scene 并核对重建前后的全部像素。

真实合成发现两处默认预设偏差：原生裁剪回调使用整数坐标，文字切换动画须保留该转换边界；标签色标的 padding 与尺寸须保留原生 float 运算顺序。默认 Vina 和内嵌资源已同步修正。绘制记录器的回调签名也改为与生产一致的整数参数；View 基准按原生 float 中间值计算，未放宽像素比较或数值断言容差。

本阶段在最终源码上重跑上述核心 3,841 对/后端像素矩阵、150,538 组完整绘制对照、245 项核心按钮输入/生命周期检查、预设和 View 单测，以及 137 项独立进程检查；优化版 fixture 与新旧标准 Release 的 `/O2 /GL` 构建均通过。最终构建使用全新独立目录，并核验 exe 中包含本次修正的默认表达式，避免仅依赖增量构建成功状态。源码、日志和二进制哈希记录在 `.codex-build-tmp/personalization-vina/core-composition-verification-report.json`。先前报告保留。目标正常重建的结果不代表强制设备移除、DWM 合成或长时间运行已完成验收。

## 收纳盒资源循环验证（2026-11-01）

`tools/test-personalization-core-endurance.cmd` 复用完整核心合成矩阵。默认在 WIC 与硬件 D3D11 各执行 24 轮，每轮 480 对原生/Scene 像素与 16 项目标重建检查；硬件路径复用一个 D3D/D2D device，与生产共享方式一致。每轮结束记录本进程私有内存、工作集、句柄/GDI 数量和 DXGI 显存使用，并断言十类目标缓存及访问元数据已清空，字体格式缓存预热后不继续增加。原始遥测与阶段记录位于 `.codex-build-tmp/personalization-vina/core-endurance-final.csv` 和 `core-endurance-stage-notes.md`。可用 `--cycles 24 --backend D3D11 --output path.csv` 单独复核硬件路径，`--device-mode recreate` 可复核整设备反复重建。

循环发现旧测试的半透明 GPU 棋盘背景偶发一个像素重复混合，纯背景实验也能复现。测试改为 CPU 生成并直接上传 PBGRA 背景，23,040 帧背景检查逐字节一致；核心 8,642 对像素矩阵在新边界上重跑。目标析构也对齐生产代码已有的解绑/刷新、D2D device 资源清理与 D3D ClearState/Flush。这里修改的是离屏测试基础设施，生产视觉与交互源码未变；没有降低像素比较容差。

循环结果只反映自有离屏资源的有限压力场景，CPU/耗时包含双路径绘制、背景、读取比较、Scene/目标创建销毁；整设备模式还包含 GPU 设备重建，不能代表桌面新旧实现的独立性能对照。内存与句柄原始数据、生产证据复用的哈希边界和剩余限制见 `core-endurance-verification-report.json`；不能把这一有限循环当作小时级桌面、真实鼠标或异常设备恢复验收。

共享设备与整设备重建两组均完成双后端各 24 轮，合计 46,080 对核心像素一致。硬件目标反复重建时仍有句柄增长；`--paint-mode native` 只调用保留的原生绘制，六轮基线测得每轮 43 个句柄，与共享设备 native/Scene 测量段末八轮的增长相同。另有不包含 Pogget/Scene/Vina 的 D3D/D2D 小实验也复现了绘制后的句柄增长，采样设备的最终 COM 引用计数为零。本轮没有发现这项测量上的 Vina 额外增长，但底层原因仍未完全解决，不判定资源商业验收通过。

## 核心 Action 分发与原生折叠验证（2026-11-01）

`tools/test-personalization-core-actions.cmd` 从生产 `ActionDispatch` 直接提取宿主有效性保护及折叠、展开、切换折叠、更多菜单、悬停折叠、固定和临时置顶结束分支。测试只替换窗口存活、存储可写性及原生入口边界，保留实际 Action 选择与幂等判断，隐藏布局通过真实 `Instance` 读取。633 项检查覆盖 144 种折叠/悬停/只读/隐藏布局组合、空/销毁/已移除宿主、缺控制器、原生转发和回调重入；它证明分发器选择了正确原生入口，不把替身入口当作真实窗口动画。

同一工具随后运行原有 `EdgeDockCollapseTests.cpp`，直接提取并执行生产折叠、贴边和 resize 代码，替换的仍是平台几何与动画调度边界。288 组原生按钮组合、240 组折叠/贴边动画组合、40 组显示恢复组合、200 次循环以及打断、销毁、重启和非法记录恢复通过。该原生回归源文件和提取器保持原样，本阶段没有更改生产折叠逻辑。与 Scene 按钮输入检查合起来，它补上了从 Action ID 到现有折叠控制器的两侧证据，仍不代替桌面鼠标和 DWM 验收。

## 多实例动态样式与资源验证（2026-11-01）

`tools/test-personalization-core-multi.cmd --seconds 300 --instances 16` 在 WIC 和硬件 D3D11 各运行五分钟，同时保留 16 个独立 Runtime/Scene、三个原生按钮绑定与各自绘制目标，共享一个不可变 Document。轮换 16 个状态，覆盖三种标题、五种标签、四种 DPI、上下折叠、动画中间值、透明与多语言；用真实 Instance 设置输入并传播依赖失效。每个实例都应用/撤销按钮位置与颜色定制，48 轮预热覆盖全部组合；每 64 轮替换一个 Scene，核验旧弱引用过期、旧绑定无法绘制，并持续检查各实例输入 Revision 隔离。

默认帧逐字节对照保留的原生绘制参考，自定义帧对照初次生成的 Scene 参考，并单独断言像素改变、按钮几何和撤销后恢复原生像素。两个计数在报告中分开，不能把自定义重复帧称为独立原生对照。目标上下文、图标/noise 项和字体格式数按完整预热状态集检查，最终销毁实例后断言十类目标缓存为空、全部 Scene/Runtime 释放。结果及资源范围见 `core-multi-verification-report.json` 和 `core-multi-stage-notes.md`。

动态输入设置耗时、真实绘制回调/提交耗时、C++ 分配和求值/节点解析增量分列记录；背景上传、像素回读/比较和输出排除在提交计时外。此处为 Scene 动态负载，不能当作新旧动态渲染器对照或桌面 CPU/GPU 利用率。内存还包含 32 份参考图、大离屏目标和 staging 纹理，不是 16 个产品收纳盒的实际内存。多实例自有资源验证不能替代同时多个 HWND、DWM、真实鼠标、小时级桌面或异常设备移除验收，也不能消除前序目标重建时的原生 Event 残留问题。

## 核心实际绘制性能对照（2026-11-01）

`tools/test-personalization-core-performance.cmd` 在相同自有 WIC / 硬件 D3D11 目标上分别执行保留的原生和生产 Scene 绘制。每个后端选取 15 个状态，覆盖三种标题、五种标签、四种 DPI、上下折叠、动画进度与透明背景；每个状态预热 8 对、测量 100 对，测量时交替绘制顺序，每对仍检查完整 PBGRA 字节一致。稳态绘制保留完整按钮/标签原生后端调用，不用空目标查询代替真实绘制。原生路径包含原来的逐帧按钮几何设置，Scene 路径包含 View 更新和三个按钮的状态适配；预设解析、初次绑定与目标/设备创建不在计时内。

计时边界区分实际绘制回调和 BeginDraw 至 EndDraw 的提交墙钟时间，均可能包含后端同步；合成背景上传、像素回读、比较和 CSV 写入在外。硬件另以 timestamp/disjoint query 记录从绘制开始到 EndDraw 提交后的 GPU 时间跨度，该跨度可能包含 CPU 生产间隙，不能解释为 GPU 忙碌时长或利用率。C++ 分配只统计本测试可见的普通 `operator new`，范围为绘制回调，不包含 COM/驱动内部申请。未改动状态的 Scene 表达式求值和节点解析增量均为零。

本机每路径/后端各 1,500 个测量样本中，WIC 提交耗时 p50/p95 为原生 1.974/3.693 ms、Vina 1.984/3.728 ms；Intel UHD 硬件 D3D11 为原生 1.123/1.884 ms、Vina 1.115/1.831 ms。3,000 对测量和 240 对预热的像素全部一致，硬件时间戳没有无效区间。本轮测试不据单机测量宣称所有设备性能已验收，原始样本、逐状态分位数和计时口径见 `core-performance-samples.csv` 与 `core-performance-verification-report.json`。

新增的无 Pogget/Scene/Vina 句柄分步实验进一步把残留定位为 Event：空目标、空帧和仅清屏均回到预热基线，提交矩形绘制并释放全部资源后多出一个 Event，空闲一秒仍在。启用 D3D11 调试层的相同实验仅报告探针当时主动持有的 Device，最终 Release 返回零，没有报告额外存活的应用子资源。这里只缩小了复现范围，未确定运行时/驱动根因，也没有手动关闭不属于应用管理的句柄；资源商业验收仍保留未完成状态。

## 整盒描边分离与回归（2026-11-02）

普通整盒描边与光效边缘也由默认 `ContainerFrame` 的普通图元声明。宿主在原有收尾绘制位置传递事实，保留原生鼠标和动画控制。旧预设缺少该 slot 时回退；显式隐藏消费绘制阶段；非法属性回退且不会二次采样鼠标。原生回退的几何、颜色和绘制表达式与本阶段前的保存快照一致。

`tools/test-personalization-container-frame.cmd` 对 WIC 和 Intel UHD 硬件 D3D11 各比较 3,840 对完整 PBGRA 字节，覆盖 5 个兼容层、4 种边框模式、6 个 DPI、两主题、极小折叠高度及边框/高光/标签配对状态，并分别通过 10 项自定义、撤销、隐藏、非法值、旧预设、空目标和圆角裁剪检查。完整绘制 trace 增加 3,840 组精确相等的原生/Vina 参数和 320 组真实宿主分支路由/鼠标采样检查。稳态事实更新一万次无堆分配和重复求值。

同时重跑此前 8,642 对核心像素、完整绘制/输入与 Action/折叠回归，三套新目录 `/O2 /GL` 构建通过。阶段结果、源码与二进制哈希见 `core-frame-verification-report.json`。这些结果不解决此前的原生 Event 残留，也不代替整窗/DWM、真实鼠标和长期资源验收。

## 含整盒描边的完整核心组合（2026-11-02）

`tools/test-personalization-final-composition.cmd --iterations 100` 将整盒边框放在与当前宿主相同的最后绘制阶段，在相同自有目标上对照原生与 Vina 完整标题、标签、固定胶囊、三个按钮和边框。WIC 与 Intel UHD 硬件 D3D11 均验证 mode 3/4、frame 1/3；每策略完整 480 状态并保留正常目标重建检查。全部 3,840 对状态矩阵、960 对预热、12,000 对实际测量与 64 对重建恢复画面完全相等，合计 16,864 对完整 PBGRA 比对。

每后端测量 60 个分布状态，原生/Vina 提交耗时 p50/p95 分别为：WIC 2.689/5.012 ms 与 2.687/5.022 ms；D3D11 1.512/3.155 ms 与 1.501/3.186 ms。不变状态的额外表达式求值和节点解析为零。计时排除背景上传、像素回读/比较、输出和初始化；GPU timestamp 为提交跨度，不是利用率，结果不能推广为所有硬件的性能保证。

64 次正常目标重建及每策略结束的十类目标缓存清理均通过。D3D11 策略间 handles 仍从 272 增至 612，应用缓存归零不能据此宣称无原生资源残留。该记录为同一原生/Scene 混合测试进程的计数，不能归因于其中某一路。本轮只扩展测试，生产代码、默认预设及前阶段三套正式构建未变；记录见 `core-final-composition-verification-report.json`。整窗/真实输入与商业资源验收仍未完成。

## 自有设备的真实移除与恢复（2026-11-02）

`tools/test-personalization-device-removal.cmd path-to-new.csv` 使用私有 D3D11On12 测试设备，通过 `ID3D12Device5::RemoveDevice` 在原生和 Vina 完整绘制命令已提交、`EndDraw` 尚未执行时注入真实设备移除。它不创建 HWND、不访问桌面或其他进程。mode 3/4、frame 1/3 各覆盖三种标题的 15 个代表状态，包含四 DPI、标签、折叠和方向。

最终实测 60 次移除均返回 `DXGI_ERROR_DEVICE_REMOVED`，两个同设备目标的 120 次 `EndDraw` 及 120 次回读均报告设备失效。旧目标和恢复目标共有 240 项十类缓存清理检查通过；保持原 Scene 和按钮绑定，180 对新设备恢复画面及 60 对无关原生 D3D11 设备画面逐字节一致，按钮位置/颜色定制与撤销的 120 项检查通过。完整矩阵与故障检查合计 2,252 对 PBGRA 比较。结果见 `.codex-build-tmp/personalization-vina/core-device-removal-verification-report.json`。

这是通用 Scene、绘制缓存和按钮定制跨实际设备失效的有界证据。D3D11On12 仅用于测试故障注入，没有接入产品；它不能证明生产原生 D3D11 的 HWND/DComp 自动恢复，也不能解决先前的原生 Event 残留或替代长期多窗口验收。本轮桌面入口在启动隔离 Pogget 副本时再次被自动审批拒绝，未使用其他桌面接口。

## 文件图标提示、匹配表达式与缩略图（2026-11-18）

标准 `FileTooltip` 组件接管 `fileTooltip` 最后覆盖阶段，仍位于 `containerFrame` 之后、其他控件自身 tooltip 之前。几何、紧凑阈值、夹紧、锚点、换行、裁剪、表面与文字由普通 Vina 图元声明。`view.tooltip` 管理 enabled/paintEnabled/showSpecial、delay/fadeIn/fadeOut/dragFadeOut、pointerAnchor/followPointer、showMetadata，以及 DirectWrite 测量 font/textSize/textWidth；`FileTooltip.hpp` 提供严格校验与 `pogget.tooltip.*` 类型化事实。宿主保留悬停有效性和取消、文件信息格式化与文字测量；缺 slot 的旧独立预设回退。默认保留旧绘制器的不透明填充及 alpha 宽度边框，不能误将整个气泡改成 alpha 淡入。提示图片使用淡出期间稳定的 `pogget.tooltip.path`。计时/策略读取阶段无文件信息与测量输出，不用这些值反向决定自身的测量字体或启动条件。当前悬停的启停开关在重绘时协调，已运行动画不因时长字段修改而重启。

`matches(text,"pattern"[,"i"])` 对文本执行子串查找；后两参数必须是字面量。模式在 Document 中编译/去重，不使用 std::regex 或第三方运行库。`TextPattern.hpp` 是 Thompson NFA，匹配固定存储、无堆分配/递归回溯；512 UTF-16 模式单元、512 状态、32 层分组、每文档128种模式、32768文本单元的上限独立检查。支持字面量、点、绝对锚点、分组/或、基本量词、字符组、常用 ASCII 字符类与单词边界；ASCII 忽略大小写仅接受 i 标记，不支持的正则语法拒绝预设。Vina 源字符串需要双反斜杠，例如 `"\\.(png|jpe?g)$"`。

WIC image 的 `preferThumbnail` 默认 false，true 复用现有两线程有界后台服务，最长边128像素，优先内嵌缩略图/缩小解码，后台缩放回退。UI 线程只上传 ready 像素，没有同步完整解码回退。路径/目标/模式改变重建节点GPU缓存；Shell/resource 不受该选项影响，Shell 路径和原生标识保持原样。部分解码器仍可能后台读取完整帧。`visible:false` 保留拓扑、状态和旧位图缓存，但跳过绘制、命中、图片路径解析、解码/缩略图请求及同步内容回调；表达式仍可更新，已排队共享任务仍可完成。

Agent schema/prompt 提供上述策略、类型、限制与覆盖方式；MCP `file_tooltip` 快照只返回最近提示上下文下的策略摘要，不添加真实文件路径/提示文本。文档新增 CustomVina“文件图标提示气泡”列表。验证工具为 `tools/test-personalization-tooltip.cmd`；范围与最终结果见仓库根目录 `PERSONALIZATION_TOOLTIP_VERIFICATION.md`。

## 尚未完成的验收

- 实际桌面截图与交互一致性回归尚未验证。当前会话的自动审批曾拒绝读取 Pogget 窗口画面，未改用其他截图或输入方式绕过。
- 普通标题、内联文件夹搜索、普通内联导航与编辑工具栏已迁移；文件图标的表面、资源图像/媒体预览、图标内的外部拖入卡片、列表/网格/搜索标题、文本/Markdown 预览、虚影和整体变换/动画策略已迁移。分页指示、内联内容遮罩与快照已迁移；内联编辑器和图标的宿主布局已迁移；内联业务动画策略已迁移；文件提示气泡的样式与计时策略已迁移。宿主拖入数量/意图徽章、投放/取消徽章、日期标题和滚动条等保留原生，不作为本次基本样式交付的接入要求。多行 Markdown 编辑器的共享几何、字体和时长已迁移，编辑器七个绘制阶段已迁移，共享内容裁剪/缩放作用域已迁移，Markdown 语义内部样式按用户范围保留原生；原生文本输入、IME 和编辑行为继续复用现有控制器。
- 已存在且不含新 slot、没有出厂基线的用户预设继续使用兼容回退；不会猜测其来源或覆盖源码。
- 控件整体视距裁剪仍使用原生包围盒；任意跨网格扩展不在本次基本样式定制范围。
- 核心标题和按钮已有四 DPI 的硬件 GPU 像素证据；整窗合成、长期内存、全语言和设备异常恢复的完整对比仍未验收。

上述证据不代表 `goal.md` 的完整验收通过。
