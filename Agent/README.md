# Agent authoring (MCP edition)

## On-demand context and tool discovery

The in-app Agent initially sends only local discovery/search/read contracts and
the two small container/layout entry points. `pogget_find_tools` searches the
permission-filtered native catalog by exact name or literal English keywords;
all space-separated words must match. It activates at most four contracts per
page, with a working window of twelve discovered contracts. Evicted contracts
can be discovered again. Tool definitions are not repeated in discovery results.
External MCP clients retain their existing tools and contracts.

Tool text above 4096 bytes becomes a local immutable snapshot and a compact
manifest with `source_id`, byte size, partial flag and field inventory. Small
authoritative outcomes remain inline. `pogget_search_context` performs bounded
literal grep on JSON keys/values and text lines; hits report exact RFC6901 paths,
line numbers, byte offsets and explicit continuation. ASCII matching ignores
case by default; other UTF-8 bytes match exactly. `pogget_read_context` reads a
selected pointer/string or a UTF-8-safe byte window (4096 bytes by default,
8192 maximum). Search pages contain at most forty hits and approximately 12 KiB
of serialized data. Empty/invalid ranges and unknown references fail explicitly.
Cancellation is checked during traversal. Snapshots have a 64 MiB search budget;
completed native outcomes are retained before projection can fail.

User-selected attachments send manifests rather than complete bodies in every
provider format. Search/read access only the selected immutable snapshot and
cannot read arbitrary paths, recurse into directories or extract path-only files.
Full tool snapshots use the existing encrypted conversation store, restore on
reopen/retry and migrate older large saved results without replaying operations.
Permissions and provider-generation checks continue to protect outbound data.
Unlimited context does not disable individual retrieval bounds.

Agent execution has no fixed round, total-tool, or per-response tool-count cap.
It continues until the model answers, the user stops it, or a real transport,
provider, permission or data-validation error occurs. Cancellation checks remain
before requests and individual calls; completed outcomes are retained.

Consecutive tool calls form a single portrait-card strip (102 by 136 DIP at
normal width), with bounded text and smooth horizontal wheel scrolling. Ordinary
wheel input over an overflowing strip scrolls left/right; native horizontal wheel
input is supported too. Adjacent calls with the exact same tool name share one
card, with call count, aggregate failure count, running/completed state and the
latest argument summary. Different tools and transcript messages break a group.
Every underlying call is retained independently in history and saved presentation,
so existing conversations also group on reopening. Each textured
card uses `D2DDrawRoundRectWithTexture2`, a 13 DIP title, a 10 DIP muted summary
(each limited to two lines), and one FA7 detail icon at the bottom right. New calls follow
the last card until the user scrolls back to earlier cards. Flow artifacts remain below
their call strip. A card opens a selectable, copyable, read-only multiline log, with
numbered per-call status and full details for a group. Logs are stable snapshots;
a refresh button is available while a task runs, preserving selection and copying;
the full native result remains available locally. The transcript uses the shared
timed smooth scrollbar for wheel input, static message selection and streaming
follow, suspending motion when leaving the page. Form dialog switches, including
Agent add/edit model dialogs, use the personalization panel's inactive track,
border and knob palette in light and dark themes.

```powershell
cmd /c tools\test-agent.cmd
pwsh -NoProfile -File tools\build-agent.ps1 -Target Build -IntegrationTest -Fast -NoFileTracking
python tests\AgentPageIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\agent-context-light --context-tools
# Repeat with --dark for native dark-theme cards, logs, motion and switch pixels.
```

## Conversations, models and permissions

The history clock next to the overflow button opens the existing searchable
`VinaMenu`. Conversation titles, selected model, user/assistant/tool messages,
opaque provider continuity data, drafts and the rendered transcript are saved
under `Agent/Conversations` in the active configuration directory. Each record
uses Windows DPAPI encryption, a separately readable encrypted metadata header,
and a flushed temporary file followed by atomic replacement. A damaged record
does not hide other conversations. Switching sessions preserves the current
draft. A removed model requires selecting another model before submitting the
restored conversation. Recovery never automatically executes a stored tool call.

History titles use `OmitString` to reserve room for the selection mark and
submenu arrow; search still indexes the full title. Each conversation opens an
icon-labelled submenu for opening, renaming or deleting the record. Renamed
titles remain encrypted and survive continued conversation and restart. Deleting
the active record clears its transcript and draft so autosave cannot recreate it.
The history menu opts into `VinaMenu` owner-client bounds, inherited by its
submenus, with scrolling and side switching to fit narrow windows.

`MCP 与权限` exposes `AgentUnlimitedContext`, default `false`. Enabling it removes
the application's transcript/block-count and total request-context budget; it
does not truncate or summarize messages. Provider limits and independent bounds
on streamed responses, tool outputs, tool steps and Windows HTTP/storage still
apply. The centered AI accuracy reminder appears on both empty and active chats.

Model profiles support Chat Completions, Responses, Anthropic Messages and a
custom endpoint with an explicitly selected wire format. Existing v1 profiles
remain readable. Custom endpoints preserve the entered path exactly. Normal
base URLs append the matching suffix and reject endpoints for a different API.
The form's placeholder changes when the API choice changes:

| Format | Root-base endpoint |
| --- | --- |
| OpenAI Chat Completions | `[BASE_URL]/v1/chat/completions` |
| OpenAI Responses | `[BASE_URL]/v1/responses` |
| Anthropic Messages | `[BASE_URL]/v1/messages` |
| Custom | Exact entered endpoint; selected wire format |

Responses uses stateless requests (`store: false`) and requests/retains opaque
encrypted reasoning items for tool continuity. These items never appear in the
transcript. Signed Anthropic blocks and compatible OpenAI reasoning continuity
retain their existing behavior. Model changes clear incompatible continuity
blocks. Local HTTP remains allowed; remote endpoints require HTTPS.

The model's explicit image-understanding switch controls availability of
`pogget_get_current_wallpaper`. It also requires MCP read access. Wallpaper
access receives a native confirmation unless data auto-approval is enabled.
The tool reads Windows wallpaper files through `IDesktopWallpaper` and WIC,
not screen pixels. It supplies monitor bounds, wallpaper fit mode and resized
JPEG attachments. Text-only models neither receive this tool nor saved images.
OpenAI, Responses and Anthropic each receive their native image content format;
images follow the complete tool-result group. Revoking permissions prevents the
next provider request from forwarding new tool data.

Desktop placement starts with `pogget_get_desktop_layout`. Its `geometry` is
the current native window rectangle. `docking.enabled` identifies native edge
auto-hide; off-screen positions and the remaining narrow strip are intentional.
`expanded_geometry` and `full_expanded_geometry` describe the revealed and full
content bounds. Negative coordinates alone are also valid on secondary monitors.
The Agent preserves docking during general organization and wallpaper/color
changes, and can change contents, sorting and colors without undocking.

When explicitly requested, `pogget_set_container_docking` accepts
`dock_action=reveal|retract|undock` for an existing dock. Reveal/retract use the
native asynchronous animation and retain pointer auto-hide, so the Agent must
read back the layout. Undock restores expanded bounds and persists the change;
an explicitly requested move to an ordinary position then uses the geometry
tool after another layout read. Locks and native interactions remain enforced.
The tool does not create new docks.

Approval policy is a multi-selection menu with plain FA7 checkmarks: data and
write/delete selected by default, external commands unselected. The master auto-approval switch retains
its existing default and write-access prerequisite. Unselected categories under
automatic approval require native confirmation, including background directory
inspection and in-app Flow tools. Existing organization decisions and delete
confirmations use the write policy. These choices do not grant base access,
create external-command tools, or trust/enable/execute AI-authored Flows.

The home page selects three or four suggestions from twenty localized daily
tasks. Clicking fills an editable draft; it does not send it. Mapping prompts
explicitly preserve original files. Flow prompts save disabled artifacts for
review. Random selection remains stable during paints and resets for a new chat.
Suggestions use the onboarding page's native `VinaGravityBubbleSpace`, matching
its pointer disturbance and protected click interaction. Their gradient is
deliberately subtle. Wider spacing and radial/angle variation stagger the
bubbles; the radial layout adapts to the shorter area above the composer and
compacts in small windows. If an expanded draft leaves insufficient space, hints temporarily hide.
The space releases its animation and continuous-input lease when leaving Agent,
opening MCP settings, submitting a message or shutting down.

```powershell
python tests\AgentPageIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\agent-gravity-light-final --gravity
# Repeat with --dark for the dark-theme native motion and lifecycle regression.
python tests\AgentPageIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\agent-menu-history-light-final --history
# --history covers long-title search, open/rename/delete, cancellation and bounds.
python tests\McpDockingIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\agent-docking-native-final
# Native docking state, exact animation endpoints, rollback and restart.
```

Regression commands and recorded results are in
[`AGENT_FEATURES_VERIFICATION.md`](../../AGENT_FEATURES_VERIFICATION.md).

## Attachments

The composer + menu attaches documents/files or folders using the native Windows
multi-selection picker. Up to eight attachments are allowed per message. UTF-8
(with optional BOM) and UTF-16 BOM text documents up to 64 KiB are read in the
background; + becomes × to cancel loading. Supported text extensions include
TXT, Markdown, CSV/TSV, JSON, XML, YAML, Vina and common source/config formats.
Other files (including PDF/Office documents), binary text and legacy encodings
are explicitly labelled as path references; their bodies are not extracted.
Folders provide at most 200 immediate entries with an explicit truncation flag;
child file bodies are not read. No attachment is sent until the user submits.
Attachment names open the manager; the separate × removes an item. Additional
items stay accessible through the count menu. Errors are available under +.

Selected document snapshots and folder listings are sent as untrusted context
in Chat Completions, Responses and Anthropic Messages. The visible user prompt
is kept separate. Draft attachments and sent snapshots use the existing DPAPI
conversation store. Retrying or reopening a conversation does not silently read
changed files or execute anything stored in an attachment.

## Personalization authoring

The MCP edition also exposes the native Vina personalization editor to Agent
and understands declarative repeated/grid decorations and stable/seeded random
through the live schema's `repeat`, `repeat_grid_example`,
`background_decoration`, `random`, and `random_example` fields. The prompt
directs patterns to `containerBackground` (or native Background children),
preserves PageIndicator behavior, and requires passive decorations to omit
interaction/actions. Source validation checks every generated pass before
accepting a candidate; `repeat_runtime` snapshots report budgets, counts and
skipped-layer diagnostics without expanding source nodes.

The native Vina personalization editor is available to Agent
and permission-checked MCP clients. Call `pogget_personalization_schema`, inspect
the exact container with `pogget_get_container_personalization`, then read its
editable preset and, when `depends_on` is nonempty, read that independent base.
Agent's system prompt, tool descriptions and authoritative schema all prefer
dependency presets: `Preset { dependsOn: "BaseName" }` plus only overrides and
additions. `copy_from` and `expected_fingerprint` identify the inspected original;
the create call's `source` is the complete small delta file. Existing dependent
presets keep their original base and unrelated delta customizations, including
when creating another variant; dependency chains are forbidden. Follow-up edits
update the same delta and preserve its dependency declaration. An independent
copy is a fallback for explicit independence or changes inheritance cannot
represent, with an explanation of that limitation.

Create commits a validated source atomically; update uses the same SHA256
conflict checks. Both accept complete editable `source`, or exact unique `edits`
and `append_source`. Existing copy-style MCP calls remain compatible. Source
files are bounded to 128 KiB; validation resolves dependencies and checks the
composed document against the existing Vina compiler, UI fields, native bindings
and allowed actions. The schema provides `creation_policy: dependency_first`,
an executable `dependency_example`, composition limits and the create/apply/edit
workflow. Full names and base declarations are always taken from inspected data.

For `Pogget_Std` icon background expansion, the schema's `icon_background`
describes `VinaIcon.ui.IconBackgroundExpandX` (left/right) and
`VinaIcon.ui.IconBackgroundExpandY` (up/down), each in DIP, range 0..64,
step 1 and initial default 4. They control the shared background/border surface,
not bitmap size, icon spacing, filename layout or hit bounds. Use the executable
`icon_background_example` as a dependency delta and override only the requested
axis defaults. Saved preset-local values still take precedence; inspect controls
and verify the applied result. The hidden `IconBackgroundExpand` scalar remains
a fallback for old saved values and dependency overrides; an explicit per-axis
value, including zero, wins on that axis. New edits use the two axis controls.

`VinaIcon.ui.IconBackgroundOffsetY` translates that same background/border
vertically without resizing it: -64..64 DIP, step 1, default 0; positive moves
down and negative moves up. The bitmap, filename and hit bounds stay fixed.
There is no X offset control. Old presets without this field use zero.

Before authoring source, read the live schema's `current_theme` and the target
snapshot's `theme` and `container_colors`. Theme names cover dark, light, the
installed tinted palettes and custom colors; `color_scheme` reports brightness
and `palette` exposes actual RGB/COLORREF values. Container background/title
overrides can differ from the application theme. Prefer live theme references;
never infer brightness from a symbol name or change the global theme to suit a
new preset.

Vision-enabled models receive `pogget_preview_personalization_preset`; text-only
models do not. After validating and saving, preview the exact preset fingerprint
with generated sample icons, compare the original at matching dimensions, and
check grid/list or narrow layouts as relevant. Review the returned PNG for
contrast, legibility, clipping, alignment and icon/filename overlap; revise before
applying to the real target. Rendering success is not an aesthetic verdict.
The tool owns and removes its temporary ordinary container and synthetic files
before returning, including cleanup attempts on failure. It accepts no user
paths or existing container IDs and reads no desktop pixels. Its neutral theme
backdrop cannot verify wallpaper/compositor effects, hover, animation or desktop
placement. Report these limits and never claim image review without vision.

`pogget_set_container_personalization` applies a saved preset to one container
with its current preset name and the destination fingerprint as preconditions.
Inherited appearance values become a local snapshot. Existing preset-local
overrides are preserved; defaults are not materialized as overrides. Writes
refuse unsaved source in the native editor and retain the last valid scene on
invalid external edits. The read tool exposes the invalid disk source and its
diagnostic so it can be repaired without discarding the active scene.

The schema includes executable examples for `pogget.native.Header`, native tag,
more/collapse placement, custom buttons and generated UI controls. The live
`pogget.isListView` reference and persisted `pogget.action.view.toggle` action
use the same native file layout as the existing menu. Declarative buttons keep
their own mouse gesture state so panel click-flag clearing cannot suppress
actions, releasing outside cancels the gesture, and the release hit test uses
the panel's physical-to-logical DPI conversion. Collapsible groups forward
character input to their focused child; closing the native editor clears its
draft session so a discarded draft cannot keep blocking automation.

```powershell
cmd /c tools\test-personalization-agent.cmd
python tests\PersonalizationPreviewIntegrationTests.py --app <fixture-exe> --output <output-dir>
python tests\PersonalizationAppIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\personalization-agent\native
# Opt-in real provider test: reuses an installed DPAPI-encrypted model profile.
# Only fresh fixture containers/presets are sent to the configured provider.
python tests\AgentPageIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\personalization-agent\live --personalization --installed-profiles <path-to-Pogget.vina>
```

The live test submits the original Collection! prompt, verifies a small saved
dependency delta against the inspected independent base and native bounds,
clicks the actual grid/list button in both directions,
and asks the model to edit that new element in the same preset, then clicks the
moved element again. Native regression
also covers conflict rollback, invalid actions/source, resize, restart, external
source repair and the native editor's unsaved draft boundary. ARM64 is compile
checked; interactive integration runs on x64.

## Flow authoring

The native Agent composes `AgentFlowTools.hpp` with its permission-checked MCP
dispatcher. Flow authoring is local to Agent; external MCP clients receive no
Flow execution or trust capabilities.

`pogget_flow_list/read` inspect installed definitions and the current editor.
`pogget_flow_schema` exports the runtime's 22 modules, fields, examples, typed
ports, scope rules and variable syntax. `pogget_flow_create/update` validate the
complete document, every module and all dataflow references before saving.
Agent writes always disable the Flow. They never renew trust; the existing
native trust UI remains the only way to authorize running these artifacts.
The Agent exposes only this editor-aware Flow contract when composing native
MCP tools, filtering alternate Flow APIs and duplicate tool names. Each user
request must inspect the schema again; existing edits also require a fresh read.
Complete executable examples cover naming a calculation output with an alias
and copying it into typed mutable storage. Live regressions execute the generated
calculation/variable blocks and observe `total`, checking 5 before the edit and
30 afterward; an unrelated calculation plus a placeholder constant cannot pass.

Updates require a read in the same request and compare the complete inspected
document, not just its revision. Managed storage provides atomic writes,
backups and file-change detection. Writes are dispatched on the UI thread to
check unsaved editor changes at commit time. A successful update refreshes the
open editor and runtime. Chat displays a persistent session artifact button
even if the subsequent API request fails. Opening it resolves the current
installed Flow ID instead of accepting a path from the model.

Regression commands, from the repository root:

```powershell
cmd /c tools\test-agent.cmd
# Optional real HTTPS/SSE create, update, trust-invalidation and read tests:
# Set POGGET_AGENT_TEST_KEY in the process environment first.
cmd /c tools\test-agent.cmd --live
pwsh -File tools\build-agent.ps1 -Target Build -IntegrationTest -Fast
python tests\AgentPageIntegrationTests.py --app .codex-build-tmp\mcp-protocol\MCP-x64-fixture-out\Pogget.exe --output .codex-build-tmp\agent\flow-ui --flows
# Add --dark for dark-theme controls, or use --live-flow for the real API.
# Build tools\test-flow-animation.cmd first for --live-flow/--live-floating;
# these modes use its test-only trust helper exclusively in disposable profiles.
```

UI tests run an isolated portable process and verify artifact creation/opening,
current-Flow edits, stable IDs, disabled/untrusted state, measured model-button
width and overflow-menu bounds at normal, narrow and minimum window sizes.
Keys entered by fixtures are Windows-DPAPI encrypted; no key is stored in source
or reports. Existing client regressions also cover streaming, both API formats,
cancellation, retry continuity and provider failures.

Composable container position and Flow state
-------------------------------------------

`pogget.action.container.set` is the general Container Position block. It
accepts any nonempty subset of x/y/width/height as formulas or typed numeric
inputs from calculation, variable or information blocks. Unspecified properties
are retained. `coordinateMode=relative` adds x/y to current live coordinates;
size inputs always specify absolute sizes. Outputs include the actual id/x/y/w/h
and success/error. Missing or failed numeric inputs never fall back to zero.

`persist=true` saves a successful update once. `persist=false` changes live
bounds without writing geometry storage; disabling a Flow leaves the last live
position in place. A later explicit persistent update or normal user move may
save it. Native locks, grouping, visibility, work area, minimum size and an
optimistic read/modify/write check protect each transaction. There is no native
oscillator, implicit easing, recentering or hidden motion controller.

The existing variable block supports `scope=run|flow` and
`operation=assign|initialize`. Defaults retain the existing per-run assignment
behavior. Flow scope keeps typed values in memory between triggers;
initialize reads existing storage without evaluating its initializer again.
State is isolated by Flow and exact trusted definition, and resets on disable,
edit, trust revocation, removal, reconfiguration or restart. Capacity is bounded
to 256 stateful Flows, 256 values per Flow and 65536 UTF-16 units per state text.
Text budgets also cap each Flow at 1M units and the runtime at 8M units;
state definition snapshots are capped at 16 MiB across the runtime.
Time information exposes Unix `timestampMs` and runtime `monotonicMs` in
addition to existing outputs. Generic timed triggers, stable state, calculations
and position updates can be composed into continuous movement, alignment,
relative displacement and other behaviors. Fast timers recheck the catalog and
trust at most 500 ms apart; managed writes request an immediate refresh.

Set-variable values retain their type and scope. Canonical references observe
reassignment inside loops. Invalid numbers/booleans stop execution instead of
publishing wrong-type values. Agent schemas describe these primitive contracts
without a canned implementation for a particular user prompt.

Flow cards share cached DirectWrite layouts between measurement, drawing and
hit testing, and grow with multiline titles, descriptions and port routes.
Markdown tables preserve source text for copying and support alignment, wrapped
cells, escaped/code pipes and cell hit testing/selection. Editing/plain/console
modes retain source behavior. Parsing excludes fenced code and bounds tables to
32 columns, 512 rows and 8192 cells per message; excess content remains text.
Visible-row culling bounds rendering work in long tables.

Additional regression commands:

```powershell
cmd /c tools\test-flow-layout.cmd
cmd /c tools\test-flow-animation.cmd
# Real Agent page + exact Playlist prompt + native execution after test-only trust:
# python tests\AgentPageIntegrationTests.py --app <fixture-exe> --output <output-dir> --live-floating
# --live also exports the disabled, untrusted artifact from the exact Playlist prompt.
# Execute that artifact only inside a disposable integration profile:
# python tests\FlowAnimationIntegrationTests.py --app <fixture-exe> --seed .codex-build-tmp\flow-layout\animation-fixture.exe --flow .codex-build-tmp\agent\deepseek-floating.flow.json --output <output-dir> --pipe <fixture-pipe>
```

Real-model regressions check behavior instead of requiring a predetermined
block arrangement. They cover an arbitrary named container centered from live
display/container inputs, repeated relative displacement, composed periodic
motion, and creation/edit/retrust. A measured range mismatch in the UI test is
recorded as a model-semantic failure and exercises a normal corrective user
turn; the test never rewrites generated formulas itself.

Flow timing and UI dispatch
---------------------------

`PoggetUiTaskQueue` posts a coalesced wake message to its own message-only
window when work arrives. Its 50ms timer serves progress updates and recovery;
Flow reads/writes do not wait for that timer. Batches retain an 8ms work budget
and defer backlog continuation to a short timer so input/paint/progress can run.
Modal-loop reentrancy remains blocked; a closed queue rejects Flow dispatch
without waiting for a timeout. Async transfer regressions cover these contracts.

The Flow worker waits for the next actual deadline, instead of sleeping a new
10ms after each execution. Windows uses an interruptible per-runtime high
resolution waitable timer, falling back to an ordinary timer or portable
condition variable when needed. This does not request a global timer-resolution
change. Missed periods are skipped; executions stay serial and trust refreshes
remain active. Formulas, variables and container position remain ordinary blocks.

Performance regression commands:

```powershell
cmd /c tools\test-flow-timing.cmd --check
cmd /c tools\test-ui-dispatch.cmd
# tests/FlowPerformanceIntegrationTests.py measures actual native window changes
# without an MCP roundtrip per sample. Default: 80px amplitude / 1s cycle.
# --amplitude 16 --period-ms 3000 measures the small-motion quantization case.
```

Position updates are integer physical pixels. A sine motion with amplitude A
and full period P traverses 4*A pixels per cycle. For +/-16px over 3 seconds,
there are only about 21 distinct one-pixel changes per second even if the Flow
executes 100 times per second. Native coordinate-update counts and screen/DWM
presentation FPS are different measurements; the performance report labels them.
