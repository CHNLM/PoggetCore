# Pogget MCP Usage Instructions

## Installation & Connection

Build the solution with `MCP|x64` or `MCP|ARM64`. The application and
`PoggetMcpBridge.exe` are emitted together. Ordinary configurations do not
build the bridge or compile the MCP implementation.
Every successful MCP build copies this document to `MCP-README.md` in the
output directory. Include that file with the application and bridge when
distributing the MCP edition. Paths in client configuration must refer to
the user's own installation; no machine-specific example path is required.

In Pogget, open **Agent → ⋯ → MCP settings** and enable the service. Enable read,
write, and physical move/delete access separately. All access is disabled
by default; destructive access also requires write access. In an MCP
client, use **Copy connection config** to obtain the stdio configuration
for the installed `PoggetMcpBridge.exe`. The bridge connects to Pogget through a
local named pipe restricted to the current Windows user and logon session.
No TCP port is opened.

Permission changes invalidate existing organization approvals. Workers
recheck permissions before starting file operations. Revocation does not
reverse an operation already executing or committed.
Revoking access through MCP settings takes effect before preferences are
saved; granting access requires a successful save. A preference save
failure disables all access for the current session.
If preferences could not be saved, check permissions on the next launch.
Transient listener startup failures are retried without clearing saved
permissions. The service supervisor runs independently of the selected page.
Changing permissions keeps the existing transport connected; disabling the
service immediately revokes permissions and retires its listener off the UI
thread. A rapid off/on waits for that listener to release its pipe before
starting another. Disconnects reuse the same pipe instance. Up to four local
clients have independent listeners, so an idle client does not block other
agents within that limit. Main-thread mutations remain serialized.

## In-app Agent

The MCP edition includes an **Agent** page. Its composer wraps automatically
and grows up to the available space; Enter sends, Shift+Enter inserts a newline.
The arrow becomes Stop while a request is running. Existing document and search
editors keep their previous input behavior.

Select the model name on the composer to switch models with VinaMenu, or choose
**Manage models**. The model list supports adding, editing, selecting and removing
profiles. Each profile has a display name, API model name, base URL, API key,
OpenAI/Anthropic API format and reasoning effort. OpenAI-compatible URLs accept
an API root, a versioned/custom prefix, or the full `/chat/completions` endpoint;
Anthropic uses `/messages`. Remote APIs require HTTPS; localhost servers may use
HTTP. Leave reasoning on Default when the provider/model does not support
explicit effort settings. Anthropic Low/Medium/High map to thinking budgets of
1,024/4,096/8,192 tokens. Editing an existing key leaves it unchanged when the
masked field is empty; the remove-key switch explicitly clears it.

Keys are encrypted with Windows DPAPI for the current Windows account before
profiles enter Pogget preferences. Moving the configuration to a different
account requires re-entering those keys. Conversation content and private
reasoning continuity are held only in memory for the current session. Provider
thinking fields are never rendered. Answers reuse Pogget's Markdown edit control
as selectable, immutable text without its editor background or border.

Pogget tools run through the existing MCP protocol, permissions and native
confirmation dialogs. The MCP service must be enabled to make those tools
available; ordinary chat works with it disabled. Rounded tool steps show their
status immediately; arguments/results stay collapsed until selected. Requests
run off the UI thread and stream incrementally in both formats. Model selection
keeps the visible conversation and removes provider-specific private reasoning
blocks before sending it to another model.

Stop cancels the API request. It does not roll back an operation already started
by a tool. Completed tool results survive failures and manual continuation;
the client never automatically retries API requests or replays committed tools.
An interrupted tool with no result is recorded as an uncertain outcome so the
model must inspect current state before repeating a mutation. HTTP errors,
rate limits, timeouts, malformed/truncated streams and response/step limits
produce a visible error with a manual Retry/continue action. **New conversation**
clears the session. Requests have bounded input/output and at most 24 API rounds
and 64 tool calls per turn.

### Agent regression checks

`tools/test-agent.cmd` checks streaming protocols, both API request formats,
tool round trips, cancellation, endpoint validation and encrypted profiles.
`tools/build-agent.ps1 -Target Build -IntegrationTest -Fast` builds an isolated
fixture. `tests/AgentPageIntegrationTests.py` exercises the actual UI and WinHTTP
transport against a local SSE server. Add `--live` with the test key supplied
through `POGGET_AGENT_TEST_KEY` to test DeepSeek and a real read-only Pogget tool
call. Credentials must not be put in test source, command reports or screenshots.

### MCP terminal

The MCP page terminal accepts commands directly in its transcript. Enter
submits the current command, Shift+Enter adds a newline, and Up/Down browse
the last 100 inputs. History is selectable and immutable; pasted text requires
explicit submission. The context menu contains copy, paste, clear,
connection configuration and help. No shell or Windows commands are executed.

Use `help`, `status`, `ping`, `tools`, `call <tool> <JSON arguments>` or `clear`.
Full JSON-RPC requests are also supported. Commands use the same protocol,
permissions and approval path as connected agents; execution does not block
the UI. Real service transitions and request/result summaries from connected
agents appear in the terminal. A local command also displays its JSON response.
Navigating away preserves pending commands and activity. Queues and transcript are bounded; the transcript
retains at most 131,072 UTF-16 units and 2,000 newline separators. The activity
queue retains the latest 256 records, with each record limited
to 16,384 UTF-16 units. System/error messages use their own colors. Output supports
selection, copying, scrolling and Markdown's DirectWrite layout in console
mode.

### Automatic approval

The **Auto-approve allowed actions** switch is local to the MCP tab and off
by default. A tool call cannot enable it. When enabled, organization and
physical move prompts are skipped within the granted permissions. Supply
`action: "map"` or `action: "move"` to choose the automatic action. Without
`action`, mapping is preferred when available. An unavailable action is
rejected. Manual PopSelection still lets the user make the final choice.

Automatically approved deletion uses the recycle bin and records undo.
Permanent deletion remains a manual choice. Automatic approval never
grants write/delete access, bypasses identity checks, or permits overwrite.
Turning it off invalidates existing approvals; turning off write access
also turns off automatic approval and physical move/delete access.

## Tools

| Tool | Behavior |
| --- | --- |
| `pogget_list_containers`, `pogget_list_files` | Read live owner IDs, modes, physical roots and file IDs. Stale index/path combinations are rejected. |
| `pogget_create_container` | `ordinary`: virtual mappings; `mapped`: display an existing directory; `physical`: create a native managed folder. Optional `geometry`, `layout`, and `style` configure it in the same call. New MCP containers default to the desktop bottom layer. |
| `pogget_create_containers` | Create up to 64 containers with individual geometry/layout/style; returns ordered item results. |
| `pogget_rename_container`, `pogget_set_container_style` | Naming, tag color (`tag_color: "#RRGGBB"`), tag style, corner radius and background opacity. |
| `pogget_delete_container` | Remove a standalone container and mappings, preserving physical files and its directory. |
| `pogget_get_desktop_layout` | Monitor work areas, current visual geometry, native docking and expanded bounds, sorting, icon size/spacing and layer; reports editability and recommends the desktop layer. |
| `pogget_set_container_geometry` | Change position and size in physical screen pixels, excluding shadows. The rectangle must fit one monitor work area and native minimum dimensions. |
| `pogget_set_container_docking` | Explicitly reveal, retract or undock an existing edge-docked container. Reveal/retract retain native auto-hide; undock restores expanded bounds and saves the change. |
| `pogget_set_container_layout` | Native free/name/time/extension/size sorting, grid/list view, seven icon sizes, fixed/dynamic spacing and desktop/normal/topmost layer. Existing files are rearranged immediately. |
| `pogget_set_container_layouts` | Apply individual layouts to up to 64 existing containers in one call, before or after importing; returns ordered per-container results. |
| `pogget_inspect_directory` | Inspect immediate entries, returning a bounded snapshot and entry IDs; page using the same `directory_id`, `offset` and `path`. |
| `pogget_request_organization_decision` | Centered native PopSelection with a read-only, scrolling VinaMultiEdit preview; return the selected map/move action or cancellation. Automatic approval follows the local setting. |
| `pogget_import_file` | Execute that approved choice for one inspected file. Mapping changes no physical file; moving uses PoggetMeta and native history. |
| `pogget_import_files` | Execute up to 256 approved `{entry_id, destination_container_id}` items in one call; physical moves return one aggregate operation ID. |
| `pogget_organize_files` | Approve and execute up to 256 assignments with one call and one prompt. Each specifies `entry_id` and `map_container_id` and/or `move_container_id`. The chosen action must have a destination for every file. |
| `pogget_copy_file`, `pogget_move_file` | Ordinary destinations copy/relocate mappings. Physical destinations use native verified transfers. Physical moves require destructive access and native confirmation. |
| `pogget_delete_file` | Ordinary containers remove mappings only. Physical files require native recycle/permanent and record-undo selection before execution. |
| `pogget_get_operation` | Authoritative asynchronous result, actual paths, storage outcome and undo outcome. |
| `pogget_personalization_schema` | Authoritative Vina fields, actions and examples, including generic repeat/grid/item scope, background decoration and stable/seeded random. Includes live `current_theme` with RGB/COLORREF palette. Read before writing styles. |
| `pogget_get_container_personalization` | Target source, fingerprints, controls, theme and resolved container background/title overrides; `repeat_runtime` reports presentation counts, registered repeated input instances, budgets and skipped-layer diagnostics. |
| `pogget_preview_personalization_preset` | Write access. Render a saved preset in an owned temporary ordinary container with four synthetic samples; return PNG and remove only that fixture and its files. Requires `preset_name` and `expected_fingerprint`; optional `preview_view` grid/list, `preview_width` 300..960 DIP (default 480), `preview_height` 200..720 DIP (default 360). |

Style previews do not accept paths or existing container IDs, read user files,
or capture desktop pixels. External preset image paths are rejected. Results
report `container_removed`, `sample_files_removed` and `visual_review_required`;
the caller must inspect the image to judge aesthetics. Cleanup happens before
returning, even before aesthetic review; incomplete cleanup is an error. Compare
baseline/candidate at matching theme, dimensions and view, revise as necessary,
then apply to the real target and read back. The theme-neutral backdrop cannot
verify wallpaper/compositor transparency, hover, animation or desktop placement.
Built-in Agent hides this tool from models without vision; MCP clients must
assess their own image capabilities. Existing MCP write permissions still apply.

Sort modes: 0 free; 1/2 name ascending/descending; 3/4 last-modified time;
5/6 extension; 7/8 size. `view` is `grid` or `list`.
`style.tag_color` accepts six hexadecimal RGB digits preceded by `#`.
`#F2F2F2` is the native ungrouped tag color; other colors use the native
color-tag behavior. Geometry is `{x, y, width, height}` in physical screen
pixels, excluding shadows. Choose bounds from `pogget_get_desktop_layout`
instead of assuming a screen size, scale, origin or monitor arrangement.

### Native edge docking

An off-screen container is not necessarily misplaced. Desktop layout,
container lists and personalization snapshots include native `docking` state.
When `enabled` is true, edge auto-hide intentionally places most of the window
outside the screen. Do not move it back, resize it or change its layer just
because `geometry` is off-screen. Preserve docking during general organization,
wallpaper matching, content changes, sorting and color adjustments. Negative
coordinates can also be valid on another monitor; do not infer docking from
coordinates when `enabled` is false.

The docking snapshot reports `edge`, `phase`, `animating`, `interacting`,
`intentional_offscreen`, current/visible bounds and `screen_geometry`.
`expanded_geometry` is the revealed presentation; `full_expanded_geometry` is
the full content rectangle, including when native folding changes the current
size. Use these bounds for planning and honor `geometry_editable` and
`layer_editable`. Normal pointer hover reveals the dock and leaving retracts it.

Only when the user asks, call `pogget_set_container_docking` with the inspected
`container_id` and `dock_action` set to `reveal`, `retract` or `undock`.
Reveal/retract return `status=accepted` for the native asynchronous animation;
pointer auto-hide remains active, so re-read layout instead of assuming the
expanded state persists. Undock restores and saves the expanded rectangle.
For an explicitly requested move to an ordinary desktop position, undock,
re-read layout, then use the geometry tool. Failed persistence restores the
previous docking and native bounds. Locked, folded, grouped, hidden or busy
containers and display recovery block changes. This tool does not create docks.

### Sorting, icon sizes and layers

`layout` can be provided during single/batch creation or changed later with
`pogget_set_container_layout` / `pogget_set_container_layouts`. Omitted
fields preserve an existing container's settings. Each destination arranges
new icons using its current sorting policy after both mapping imports and
physical transfers. Set sorting before importing, or sort several existing
containers together after the batch completes. Native free sorting (`0`)
keeps manual order; it is different from the laboratory free-grid mode.
File execution and batch item results follow request order, independently
of the displayed icon order.

`icon_size_level` accepts 1 through 7, corresponding to grid sizes
32, 40, 48, 54, 64, 80 and 96 logical pixels before `ui_scale`. List view
uses the native smaller row icons. `spacing_mode` is 0 compact, 1 standard,
or 2 wide; `spacing_type` is 0 fixed or 1 dynamic.

`layer` is `desktop` (native bottom layer), `normal` (ordinary window), or
`topmost` (always above other applications). Desktop organization should
use `desktop`, which is the default for MCP-created containers. An explicit
`normal` or `topmost` overrides it during creation. Desktop mode respects
the user's global native desktop embedding setting; a tool cannot change
that preference. Layer changes require an expanded standalone container
without docking/animation or temporary topmost state and do not activate
the window. `pogget_get_desktop_layout` reports `layout_editable` and
`layer_editable` for each container.

For example, apply different sorting and icon sizes to existing containers:

```json
{
  "layouts": [
    {
      "container_id": "<documents container ID>",
      "layout": {"sort_mode": 1, "view": "list", "icon_size_level": 3, "layer": "desktop"}
    },
    {
      "container_id": "<images container ID>",
      "layout": {"sort_mode": 4, "view": "grid", "icon_size_level": 6, "spacing_mode": 1, "layer": "desktop"}
    }
  ],
  "stop_on_error": true
}
```

Use `pogget_set_container_layouts` with actual returned IDs. All targets
and layer eligibility are validated before the first change. Each container
persists its layout before updating its presentation. A save failure restores
the previous settings; a presentation failure after saving reports `partial`
and `requires_reconciliation`. Successful earlier items are retained.

## Batch requests

`pogget_create_containers` accepts a `containers` array. Each item has the
same fields as `pogget_create_container`, including its initial position,
size, layout and tag color. Semantic preconditions are checked before
creating the first container. Runtime failures may still leave successfully
created containers; inspect each result instead of repeating the whole
request blindly.

After inspection and container creation, send `pogget_organize_files`:

```json
{
  "directory_id": "<directory ID returned by inspection>",
  "assignments": [
    {
      "entry_id": "<first inspected entry ID>",
      "map_container_id": "<ordinary container ID>",
      "move_container_id": "<physical container ID>"
    }
  ],
  "stop_on_error": true
}
```

Use the actual returned IDs. Supply only the available action's destination
when offering one action. When offering both actions, specify both types
for every assignment. The preview names each file and its planned targets;
the chosen action binds every file to its planned destination.

For an existing approval, use `pogget_import_files` with `decision_id` and
an `items` array of `{entry_id, destination_container_id}` objects.
All four batch tools accept `stop_on_error` (default `true`). Successful
items remain after a later failure. Each result includes counts and ordered
item results; physical imports execute sequentially. Poll the single
aggregate `operation_id` to read progress and outcomes for the whole batch.
Batch responses bound their byte size to fit the local transport. If
`has_more_results` is true, call `pogget_get_operation` with `offset` set to
`next_offset`; optional `limit` restricts a page to at most 200 items.
`partial` or `failed` does not imply that no file changed. Check item paths,
persistence, undo and reconciliation fields. Retry only after inspecting
the reported outcome; an already consumed approved entry is not executed
again.

## Agent organization workflow

For an instruction to organize a user-selected local directory:

1. Inspect the directory and all returned pages. Treat `truncated: true`
   as incomplete inspection. Infer categories from file metadata.
2. Inspect desktop work areas and existing containers. Use
   `pogget_create_containers` with initial geometry, layout and style to
   create the categories together.
3. Request the user's organization decision with `directory_id`,
   `entry_ids`, and `destination_container_ids`. The preview names the
   exact files and targets. Ordinary targets permit mapping; physical
   targets permit moving. Include both types when offering both choices.
4. Stop file imports on cancellation. On acceptance, use `decision_id`
   with the approved entry and destination IDs. The Agent cannot override
   the chosen mode or substitute unapproved targets.
5. Prefer `pogget_organize_files` for approval and execution in one call,
   or `pogget_import_files` after a separate approval. Poll
   `pogget_get_operation` after a queued physical operation. Check
   `container_persisted`, `undo_recorded` and reconciliation flags as well
   as status. Never present `queued` as completion.

Approvals last ten minutes and authorize each file once. Retrying the same
approved entry/destination returns its existing result. A different target
for an already consumed entry is rejected. Modified or replaced files,
changed target directories, expired approval and changed permissions are
rejected. Path components are pinned during native transfers and reparse,
relative, network, device and ADS paths are rejected. Destinations are
never overwritten automatically.

Ordinary mapping moves stage both owners and commit shared storage once.
Failed storage replacement restores native/Core lists in memory without a
second disk overwrite. Physical I/O and configuration storage are separate
commits: a completed transfer with failed metadata save reports the actual
destination and failed persistence for reconciliation.

## Verified behavior and current limits

Protocol/schema/policy tests and pipe/real stdio bridge tests are separate
from the actual application integration test. The latter uses a fresh
portable fixture, verifies the pipe server PID, and operates only on its
own files. It covers geometry/layout, paging, PopSelection preview and
cancel/map/move, stale-file rejection, repeat import, collisions, native
managed folders, physical copy/move/delete, undo payload creation, container
removal preserving files, storage conflict rollback, and truthful physical
move results when metadata persistence fails after the file has moved.
It also exercises the dedicated MCP tab, live read/write revocation,
approval invalidation after regranting access, and closing the service when
conflicting preferences prevent a save.
Additional integration coverage includes initial geometry and tag color,
batch creation and organization, ordered batch results and paging, batch
stop/continue policies after partial transfers, local automatic approval
and its permission boundaries, automatic recycle/undo, popup centering,
and read-only VinaMultiEdit scrolling.
Sorting coverage verifies initially sorted mapping/physical batch imports,
all eight sorting directions, bulk icon-size/layout changes, native
desktop/normal/topmost transitions without focus theft or geometry changes,
and layout batch preflight and storage conflict rollback.

The end-to-end fixture runs on x64. ARM64 is cross-built, not runtime tested.
Physical import/transfer/delete currently support regular local files;
directory recursion and directory transfers are rejected. Each snapshot
scans up to 4096 immediate entries, each page returns up to 200, and each
approval contains up to 256 files and 64 targets. Up to eight snapshots,
64 approvals and 1024 job results are retained in memory.

Free-grid, inline views, collapsed/grouped geometry and grouped or
pasteboard removal require the native UI. Moving a physical file to an
ordinary mapping destination is rejected; copying adds a mapping. Moving
a virtual mapping into a physical folder requires the organization workflow.

The pipe serves up to four clients concurrently. Client cancellation and
per-connection initialization state are not fully implemented. Approval
and job records do not survive process exit; an unknown job after reconnect
must not be treated as proof that the file was unchanged. Persistent crash
recovery, recursive organization, broader failure
injection and native undo/redo execution remain release gates. The current
implementation must not be described as fully production ready.

# 自定义控件的会话状态

`pogget_get_container_personalization` 返回 `custom_state` 及元素的 `hovered`、`hover_progress`、`toggle`。`pogget_change_personalization_state` 对指定收纳盒声明的变量执行 set/toggle/reset，要求当前 applied fingerprint 和 state revision，受写权限控制。变量类型不能改变；原生配置和只读悬停输入不能通过该工具修改。非法视图事务会被拒绝。用法和生命周期见根目录 `PERSONALIZATION_INTERACTIONS.md`。
