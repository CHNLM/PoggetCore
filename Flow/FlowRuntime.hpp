#pragma once

#include "FlowDataflow.hpp"
#include "FlowTrust.hpp"
#include "FlowWorkerSignal.hpp"
#include "../PoggetHistoryFileSystem.hpp"
#include "../Storage/FlowCatalog.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace PoggetCore::Flow {

    struct ContainerSnapshot {
        std::string id;
        std::vector<std::filesystem::path> paths;
        std::filesystem::path directory; // Optional physical section; scan only on the Flow worker.
    };

    struct MapFileResult {
        bool success = false;
        std::filesystem::path mappedPath;
        std::wstring error;
    };

    struct ResolveContainerFolderResult {
        bool success = false;
        std::filesystem::path folder;
        std::wstring error;
    };

    struct ShowTipResult {
        bool success = false;
        bool accepted = false;
        std::wstring error;
        std::wstring value;
        int selectedIndex = -1;
    };

    struct CreateContainerResult {
        bool success = false;
        std::string id;
        std::wstring name;
        std::wstring error;
    };

    struct RenameContainerResult {
        bool success = false;
        std::wstring error;
    };

    struct ContainerGeometry {
        std::optional<int> x, y, width, height;
        int zOrder = 1; // 0 bottom, 1 normal, 2 top
    };

    struct DisplayInfoResult {
        bool success = false;
        int w = 0, h = 0, dpi = 96;
        int x = 0, y = 0, workX = 0, workY = 0, workW = 0, workH = 0;
        std::wstring error;
    };

    struct ContainerInfoResult {
        bool success = false;
        std::string id;
        std::wstring name, mode, targetDirectory;
        int x = 0, y = 0, w = 0, h = 0;
        std::wstring error;
    };

    struct RuntimeAdapters {
        std::function<ResolveContainerFolderResult(const std::string&)>
            resolveMoveTargetFolder;
        std::function<MapFileResult(const std::string&,
            const std::filesystem::path&, MapInsertPosition)> mapFile;
        std::function<ShowTipResult(const std::wstring&, const std::wstring&)> showTip;
        std::function<ShowTipResult(const std::wstring&, const std::wstring&,
            const std::vector<std::wstring>&)> showSelection;
        std::function<ShowTipResult(const std::wstring&, const std::wstring&,
            const std::wstring&)> showInput;
        std::function<CreateContainerResult(const std::wstring&, std::string_view,
            const std::wstring&, const ContainerGeometry&, std::string_view)> createContainer;
        std::function<DisplayInfoResult(std::string_view)> getDisplayInfo;
        std::function<ContainerInfoResult(std::string_view, const std::wstring&)> getContainerInfo;
        std::function<RenameContainerResult(const std::string&, const std::wstring&)>
            renameContainer;
        // expected guards the read/modify/write transaction; persist=false changes only live bounds.
        std::function<ContainerInfoResult(const std::string&, const ContainerGeometry&, bool,
            const std::optional<ContainerGeometry>&)> setContainerGeometry;
        std::function<void(const std::wstring&, const std::wstring&)> log;
        std::function<std::chrono::system_clock::time_point()> currentTime;
    };

    class FlowRuntime final {
        using ContainerSnapshots = std::unordered_map<std::string, ContainerSnapshot>;
        using StateDefinition = std::shared_ptr<const std::string>;

        struct Configuration {
            std::filesystem::path root;
            RuntimeAdapters adapters;
        };

    public:
        explicit FlowRuntime(std::filesystem::path root = {}, RuntimeAdapters adapters = {})
            : configuration_(std::make_shared<const Configuration>(
                Configuration{std::move(root), std::move(adapters)})),
            worker_([this](std::stop_token stop) { WorkerLoop(stop); }) {}

        ~FlowRuntime() {
            worker_.request_stop();
            WakeWorker();
            if (worker_.joinable()) worker_.join();
        }

        FlowRuntime(const FlowRuntime&) = delete;
        FlowRuntime& operator=(const FlowRuntime&) = delete;

        void Configure(std::filesystem::path root, RuntimeAdapters adapters) {
            auto configuration = std::make_shared<const Configuration>(
                Configuration{std::move(root), std::move(adapters)});
            {
                std::lock_guard lock(mutex_);
                configuration_ = std::move(configuration);
                resetMonitoringPending_ = true;
                tickPending_ = true;
            }
            WakeWorker();
        }

        void UpdateContainerSnapshots(std::vector<ContainerSnapshot> snapshots) {
            auto latest = std::make_shared<ContainerSnapshots>();
            latest->reserve(snapshots.size());
            for (auto& snapshot : snapshots) {
                if (snapshot.id.empty()) continue;
                const auto id = snapshot.id;
                latest->emplace(id, std::move(snapshot));
            }
            std::lock_guard lock(mutex_);
            latestContainers_ = std::move(latest);
        }

        void RequestTick() {
            {
                std::lock_guard lock(mutex_);
                tickPending_ = true;
                sharedTickPending_ = true;
            }
            WakeWorker();
        }

        void RequestManualRun(std::filesystem::path installedPath) {
            if (installedPath.empty()) return;
            std::function<void(const std::wstring&, const std::wstring&)> logger;
            bool queued = false;
            {
                std::lock_guard lock(mutex_);
                if (manualQueue_.size() >= maxManualQueue_) {
                    logger = configuration_->adapters.log;
                }
                else {
                    manualQueue_.push_back(std::move(installedPath));
                    queued = true;
                }
            }
            if (!queued) {
                if (logger) {
                    try { logger(L"WARNING", L"Flow manual-run queue is full."); }
                    catch (...) {} // Logging must not take down a caller or the worker.
                }
                return;
            }
            WakeWorker();
        }

        bool Busy() const {
            std::lock_guard lock(mutex_);
            return busy_ || resetMonitoringPending_ || tickPending_ || !manualQueue_.empty();
        }

        bool NeedsContainerSnapshots() const noexcept {
			return needsContainerSnapshots_.load(std::memory_order_relaxed);
		}

        bool NeedsClipboardContainer() const noexcept {
            return needsClipboardContainer_.load(std::memory_order_relaxed);
        }

    private:
        enum class EventKind { created, removed, modified, added };

        struct Event {
            EventKind kind = EventKind::created;
            std::filesystem::path path;
            std::string containerId;
        };

        struct EntryStamp {
            std::uintmax_t size = 0;
            std::filesystem::file_time_type writeTime{};
            bool directory = false;

            bool operator==(const EntryStamp& other) const noexcept {
                return size == other.size && writeTime == other.writeTime &&
                    directory == other.directory;
            }
        };

        using DirectorySnapshot = std::map<std::filesystem::path, EntryStamp>;

        struct DirectoryState {
            std::shared_ptr<const DirectorySnapshot> snapshot;
        };

        struct ContainerState {
            std::set<std::filesystem::path> paths;
            bool initialized = false;
            std::filesystem::path sourceDirectory;
        };

        struct TriggerScheduleState {
            std::int64_t lastTimeSlot = -1;
            std::uint64_t lastSharedTick = 0;
            std::chrono::steady_clock::time_point nextIntervalDue{};
            std::int64_t sharedIntervalMs = 0;
            std::int64_t intervalMs = 0;
            bool timerModeInitialized = false;
            bool safeTimer = true;
            bool runOnStartExecuted = false;
        };

        struct AutomaticFlowEntry {
            std::filesystem::path path;
            Storage::FlowDocument document;
            std::wstring watchKey;
            StateDefinition stateDefinition;
            bool referencesClipboard = false;
            bool validAutomaticTrigger = false;
            bool validDataflow = false;
        };

        static ContainerGeometry GeometryOf(const ContainerInfoResult& info) {
            ContainerGeometry geometry;
            geometry.x=info.x;geometry.y=info.y;geometry.width=info.w;geometry.height=info.h;
            return geometry;
        }
        using RuntimeValue = std::variant<std::filesystem::path, std::wstring, bool, double>;
        using Context = std::unordered_map<std::wstring, RuntimeValue>;
        struct FlowState {
            StateDefinition definition;
            Context values;
            std::size_t textUnits = 0;
        };
        // Accessed only by the serial worker. State is memory-only and bound to
        // the exact trusted definition, never shared by different Flows.
        std::unordered_map<std::string, FlowState> flowStates_;
        FlowState* executingState_ = nullptr;
        std::chrono::steady_clock::time_point lastCatalogCheck_{};
        const std::chrono::steady_clock::time_point clockOrigin_ = std::chrono::steady_clock::now();
        std::chrono::steady_clock::time_point nextAutomaticWake_=(std::chrono::steady_clock::time_point::max)();

        void WakeWorker() noexcept {
            workerSignal_.Notify();
            condition_.notify_one();
        }

        static bool UsesFlowState(const std::vector<Storage::FlowNode>& nodes) {
            for (const auto& node : nodes) {
                if (!node.enabled) continue;
                if (node.type == ActionSetVariable && StringParameter(node,"scope","run")=="flow") return true;
                for (const auto& branch : node.branches)
                    if (UsesFlowState(branch.second)) return true;
            }
            return false;
        }

        static std::wstring Utf8ToWide(std::string_view text) {
            if (text.empty()) return {};
#ifdef _WIN32
            if (text.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
                return {};
            const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                text.data(), static_cast<int>(text.size()), nullptr, 0);
            if (length <= 0) return {};
            std::wstring result(static_cast<std::size_t>(length), L'\0');
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                text.data(), static_cast<int>(text.size()), result.data(), length) != length)
                return {};
            return result;
#else
            std::wstring result;
            result.reserve(text.size());
            for (const unsigned char character : text) result.push_back(character);
            return result;
#endif
        }

        static std::string WideToUtf8(std::wstring_view text) {
#ifdef _WIN32
            if (text.empty()) return {};
            const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
            if (length <= 0) return {};
            std::string result(static_cast<std::size_t>(length), '\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                static_cast<int>(text.size()), result.data(), length, nullptr, nullptr) != length)
                return {};
            return result;
#else
            return std::string(text.begin(), text.end());
#endif
        }

        static std::filesystem::path PathFromUtf8(std::string_view text) {
#if defined(__cpp_lib_char8_t)
            const auto* begin = reinterpret_cast<const char8_t*>(text.data());
            return std::filesystem::path(std::u8string(begin, begin + text.size()));
#else
            return std::filesystem::u8path(text.begin(), text.end());
#endif
        }

        static std::wstring EventName(EventKind kind) {
            switch (kind) {
            case EventKind::created: return L"created";
            case EventKind::removed: return L"removed";
            case EventKind::modified: return L"modified";
            case EventKind::added: return L"added";
            }
            return {};
        }

        static const Storage::FlowJson::Value* Parameter(
            const Storage::FlowNode& node, std::string_view key) noexcept {
            return Storage::FlowJson::Find(node.parameters, key);
        }

        static std::string StringParameter(const Storage::FlowNode& node,
            std::string_view key, std::string fallback = {}) {
            return Detail::StringParameter(node, key, std::move(fallback));
        }

        static bool BoolParameter(const Storage::FlowNode& node,
            std::string_view key, bool fallback) {
            const auto* value = Parameter(node, key);
            const auto* boolean = value ? value->get_if<bool>() : nullptr;
            return boolean ? *boolean : fallback;
        }

        static std::int64_t IntegerParameter(const Storage::FlowNode& node,
            std::string_view key, std::int64_t fallback) {
            const auto* value = Parameter(node, key);
            const auto* integer = value ? value->get_if<std::int64_t>() : nullptr;
            return integer ? *integer : fallback;
        }

        static bool IsSafeRegexPattern(std::wstring_view pattern) noexcept {
            if (pattern.size() > maxRegexCharacters_) return false;
            bool escaped = false;
            bool inClass = false;
            for (wchar_t character : pattern) {
                if (escaped) {
                    if (character >= L'0' && character <= L'9') return false;
                    escaped = false;
                    continue;
                }
                if (character == L'\\') {
                    escaped = true;
                    continue;
                }
                if (character == L'[') inClass = true;
                else if (character == L']') inClass = false;
                else if (!inClass && (character == L'(' || character == L')' ||
                    character == L'|' || character == L'{' || character == L'}')) return false;
            }
            return !escaped && !inClass;
        }

        static bool IsSafeExtensionPattern(std::wstring_view pattern) noexcept {
            if (pattern.empty() || pattern.size() > maxRegexCharacters_) return false;
            std::size_t start = 0;
            std::size_t alternatives = 0;
            while (start <= pattern.size()) {
                const auto end = pattern.find(L'|', start);
                const auto part = pattern.substr(start,
                    end == std::wstring_view::npos ? end : end - start);
                if (part.size() < 3 || part.substr(0, 2) != L"\\." || part.back() != L'$' ||
                    !IsSafeRegexPattern(part)) return false;
                if (++alternatives > 16) return false;
                if (end == std::wstring_view::npos) break;
                start = end + 1;
            }
            return alternatives > 0;
        }

        const std::wregex* Regex(std::wstring_view pattern) {
            for (const auto& entry : regexCache_)
                if (entry.pattern == pattern)
                    return entry.expression ? &*entry.expression : nullptr;
            RegexEntry entry;
            entry.pattern = pattern;
            try {
                entry.expression.emplace(entry.pattern,
                    std::regex_constants::ECMAScript | std::regex_constants::optimize);
            }
            catch (const std::regex_error&) {} // Cache invalid patterns too.
            if (regexCache_.size() == maxCachedRegex_) {
                regexCache_[nextRegexSlot_] = std::move(entry);
            }
            else {
                regexCache_.push_back(std::move(entry));
            }
            const auto& cached = regexCache_[nextRegexSlot_];
            nextRegexSlot_ = (nextRegexSlot_ + 1) % maxCachedRegex_;
            return cached.expression ? &*cached.expression : nullptr;
        }

        bool RegexMatches(const std::wstring& text, std::wstring_view pattern) {
            try {
                const auto* expression = Regex(pattern);
                return expression && std::regex_search(text, *expression);
            }
            catch (const std::regex_error&) { return false; }
        }

        bool NameMatches(const std::filesystem::path& path,
            const std::string& utf8Pattern) {
            if (utf8Pattern.empty()) return true;
            const auto pattern = Utf8ToWide(utf8Pattern);
            const auto name = path.filename().wstring();
            if (pattern.empty() || name.size() > maxRegexInputCharacters_ ||
                !IsSafeRegexPattern(pattern)) return false;
            return RegexMatches(name, pattern);
        }

        static std::wstring ValueText(const RuntimeValue& value) {
            if (const auto* path = std::get_if<std::filesystem::path>(&value))
                return path->wstring();
            if (const auto* text = std::get_if<std::wstring>(&value)) return *text;
            if (const auto* number = std::get_if<double>(&value)) return Utf8ToWide(FlowFormula::Format(*number));
            return std::get<bool>(value) ? L"true" : L"false";
        }

        static double EvaluateFormula(std::string_view formula, const Context& context) {
            return FlowFormula::Evaluate(formula, [&context](std::string_view key) {
                const auto found = context.find(Utf8ToWide(key));
                if (found == context.end()) throw std::runtime_error("formula variable is unavailable");
                if (const auto* number = std::get_if<double>(&found->second)) return *number;
                if (const auto* text = std::get_if<std::wstring>(&found->second))
                    return FlowFormula::Number(WideToUtf8(*text));
                throw std::runtime_error("formula variable must be numeric");
            });
        }

        static std::wstring Expand(std::wstring_view input, const Context& context, bool regexReplacement = false) {
            std::wstring output;
            output.reserve((std::min)(input.size() + 32, maxExpandedCharacters_));
            const auto append = [&](std::wstring_view value) {
                output.append(value.substr(0, (std::min)(value.size(), maxExpandedCharacters_ - output.size())));
            };
            std::size_t cursor = 0;
            for (const auto& span : References::Parse(input)) {
                append(input.substr(cursor, span.start - cursor));
                const std::wstring key(input.substr(span.start + 2, span.length - 3));
                const auto found = context.find(key);
                if (found != context.end()) {
                    const auto value = ValueText(found->second);
                    if (regexReplacement) {
                        for (const auto character : value) {
                            append(std::wstring_view(&character, 1));
                            if (character == L'$') append(L"$");
                            if (output.size() >= maxExpandedCharacters_) return output;
                        }
                    }
                    else append(value);
                }
                else append(input.substr(span.start, span.length));
                cursor = span.End();
                if (output.size() >= maxExpandedCharacters_) return output;
            }
            append(input.substr(cursor));
            return output;
        }

        static bool EventAccepted(EventKind kind, std::string_view configured) noexcept {
            if (configured == "any") return true;
            if (configured == "created") return kind == EventKind::created;
            if (configured == "removed") return kind == EventKind::removed;
            if (configured == "modified") return kind == EventKind::modified;
            if (configured == "added") return kind == EventKind::added;
            return false;
        }

        static void StoreNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, RuntimeValue value) {
            const auto key = Utf8ToWide(FlowOutputKey(node, port));
            context[key] = value;
            if (port == "file" || port == "path") {
                const auto text = ValueText(value);
                context[L"FilePath"] = value;
                context[L"FileName"] = std::filesystem::path(text).filename().wstring();
                context[L"FileExtension"] = std::filesystem::path(text).extension().wstring();
                context[L"FileDirectory"] = std::filesystem::path(text).parent_path().wstring();
            }
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, const RuntimeValue& value) {
            StoreNodeOutput(context, node, port, value);
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, RuntimeValue&& value) {
            StoreNodeOutput(context, node, port, std::move(value));
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, bool value) {
            StoreNodeOutput(context, node, port, RuntimeValue(value));
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, double value) {
            StoreNodeOutput(context, node, port, RuntimeValue(value));
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, const std::wstring& value) {
            StoreNodeOutput(context, node, port, RuntimeValue(value));
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, std::wstring&& value) {
            StoreNodeOutput(context, node, port, RuntimeValue(std::move(value)));
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, const std::filesystem::path& value) {
            StoreNodeOutput(context, node, port, RuntimeValue(value));
        }

        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, std::filesystem::path&& value) {
            StoreNodeOutput(context, node, port, RuntimeValue(std::move(value)));
        }

        template<std::size_t length>
        static void SetNodeOutput(Context& context, const Storage::FlowNode& node,
            std::string_view port, const wchar_t (&value)[length]) {
            StoreNodeOutput(context, node, port,
                RuntimeValue(std::wstring(value)));
        }

        static void SyncVisibleAliases(Context& context,
            const std::vector<FlowPortReference>& available) {
            for (const auto& output : available) {
                if (output.variableAlias.empty()) continue;
                const auto found = context.find(Utf8ToWide(
                    FlowOutputKey(output.nodeId, output.portId)));
                if (found != context.end())
                    context[Utf8ToWide(output.variableAlias)] = found->second;
            }
        }

        static std::optional<std::filesystem::path> ResolveFileInput(
            const Storage::FlowNode& node, std::string_view inputId,
            std::string_view legacyParameter, const Context& context) {
            if (const auto* binding = FindFlowInput(node, inputId)) {
                const auto found = context.find(Utf8ToWide(
                    FlowOutputKey(binding->nodeId, binding->portId)));
                if (found == context.end()) return std::nullopt;
                if (const auto* path = std::get_if<std::filesystem::path>(&found->second))
                    return *path;
                if (const auto* text = std::get_if<std::wstring>(&found->second)) {
                    if (!text->empty()) return std::filesystem::path(*text);
                }
                return std::nullopt;
            }
            const auto legacy = Expand(
                Utf8ToWide(StringParameter(node, legacyParameter)), context);
            if (legacy.empty()) return std::nullopt;
            return std::filesystem::path(legacy);
        }

        static const RuntimeValue* ResolveBoundInput(
            const Storage::FlowNode& node, std::string_view inputId,
            const Context& context) noexcept {
            const auto* binding = FindFlowInput(node, inputId);
            if (!binding) return nullptr;
            const auto found = context.find(Utf8ToWide(
                FlowOutputKey(binding->nodeId, binding->portId)));
            return found == context.end() ? nullptr : &found->second;
        }

        static std::wstring WatchKey(const std::filesystem::path& installedPath,
            const Storage::FlowNode& trigger) {
            const auto path = installedPath.lexically_normal().wstring();
            return std::to_wstring(path.size()) + L":" + path + Utf8ToWide(trigger.id);
        }

        static bool IsClipboardContainerAlias(std::string_view id) noexcept {
            return id == "clipboard" || id == "pasteboard" || id == "剪贴盒";
        }

        static bool ReferencesClipboard(const Storage::FlowNode& node) {
            if (!node.enabled) return false;
            const auto parameterIsClipboard = [&node](std::string_view key) {
                return IsClipboardContainerAlias(StringParameter(node, key));
            };
            if (node.type == TriggerContainer && parameterIsClipboard("containerId"))
                return true;
            if ((node.type == ActionMapFile || node.type == ActionMoveFile ||
                node.type == ActionRenameContainer || node.type == ActionSetContainer) &&
                (parameterIsClipboard(node.type == ActionMapFile ? "containerId" :
                    node.type == ActionMoveFile ? "destinationContainerId" : "containerId")))
                return true;
            if (node.type == ActionGetContainer && StringParameter(node, "by") == "id" &&
                parameterIsClipboard("query")) return true;
            for (const auto& branch : node.branches)
                for (const auto& child : branch.second)
                    if (ReferencesClipboard(child)) return true;
            return false;
        }

        static bool DueAtSharedCadence(const Storage::FlowNode& trigger,
            TriggerScheduleState& state, std::uint64_t sharedTick,
            bool sharedTickPulse) noexcept {
            if (!sharedTickPulse) return false;
            auto intervalMs = IntegerParameter(trigger, "intervalMs", 2'600);
            intervalMs = (std::max)(std::int64_t{ 2'600 }, intervalMs);
            // Shared monitor callbacks arrive on a 2.6 s cadence.  Round a
            // larger safe interval up to the next shared-timer boundary so
            // the setting remains deterministic even when it is not aligned
            // to that cadence.
            constexpr std::int64_t cadenceMs = 2'600;
            if (intervalMs > cadenceMs) {
                const auto remainder = intervalMs % cadenceMs;
                if (remainder != 0 && intervalMs <=
                    (std::numeric_limits<std::int64_t>::max)() - (cadenceMs - remainder))
                    intervalMs += cadenceMs - remainder;
            }
            if (state.sharedIntervalMs != intervalMs) {
                state.sharedIntervalMs = intervalMs;
                state.lastSharedTick = 0;
            }
            const auto periodTicks = static_cast<std::uint64_t>(
                (intervalMs + cadenceMs - 1) / cadenceMs);
            if (state.lastSharedTick != 0 &&
                sharedTick - state.lastSharedTick < periodTicks)
                return false;
            state.lastSharedTick = sharedTick;
            return true;
        }

        static bool DueAtIndependentCadence(const Storage::FlowNode& trigger,
            TriggerScheduleState& state, std::uint64_t sharedTick,
            bool sharedTickPulse, std::chrono::steady_clock::time_point now) noexcept {
            const bool safeTimer = BoolParameter(trigger, "safeTimer", true);
            if (!state.timerModeInitialized || state.safeTimer != safeTimer) {
                state.timerModeInitialized = true;
                state.safeTimer = safeTimer;
                if (safeTimer) state.lastSharedTick = 0;
                else state.nextIntervalDue = now;
            }
            if (safeTimer) {
                return DueAtSharedCadence(trigger, state, sharedTick, sharedTickPulse);
            }
            auto interval = IntegerParameter(trigger, "intervalMs", 2'600);
            interval = (std::max)(std::int64_t{ 10 }, interval);
            if (state.intervalMs != interval) {
                state.intervalMs = interval;
                state.nextIntervalDue = now;
            }
            const auto period = std::chrono::milliseconds(interval);
            if (state.nextIntervalDue == std::chrono::steady_clock::time_point{}) {
                state.nextIntervalDue = now;
                return true;
            }
            if (now < state.nextIntervalDue) return false;
            // Advance from the previous deadline so a slow Flow does not
            // accumulate a burst of duplicate executions.
            state.nextIntervalDue = now + (period - (now - state.nextIntervalDue) % period);
            return true;
        }

        std::optional<std::pair<std::int64_t, std::pair<int, int>>>
            CurrentLocalTimeSlot() const noexcept {
            std::chrono::system_clock::time_point now;
            try {
                now = activeAdapters_->currentTime ? activeAdapters_->currentTime() :
                    std::chrono::system_clock::now();
            }
            catch (...) { return std::nullopt; }
            const std::time_t value = std::chrono::system_clock::to_time_t(now);
            std::tm local{};
#ifdef _WIN32
            if (localtime_s(&local, &value) != 0) return std::nullopt;
#else
            if (!localtime_r(&value, &local)) return std::nullopt;
#endif
            const auto localSlot = (static_cast<std::int64_t>(local.tm_year) * 366 +
                local.tm_yday) * 24 * 60 + local.tm_hour * 60 + local.tm_min;
            return std::pair{ localSlot,
                std::pair{ local.tm_hour, local.tm_min } };
        }

        static bool IsSafeFileName(const std::wstring& name) noexcept {
            if (name.empty() || name == L"." || name == L".." ||
                name.size() > 255 || name.back() == L'.' || name.back() == L' ')
                return false;
            for (const wchar_t character : name) {
                if (character < 32 || character == L'<' || character == L'>' ||
                    character == L':' || character == L'"' || character == L'/' ||
                    character == L'\\' || character == L'|' || character == L'?' ||
                    character == L'*') return false;
            }
            auto stem = name.substr(0, name.find(L'.'));
            std::transform(stem.begin(), stem.end(), stem.begin(), ::towupper);
            static constexpr std::wstring_view reserved[] = {
                L"CON", L"PRN", L"AUX", L"NUL", L"COM1", L"COM2", L"COM3",
                L"COM4", L"COM5", L"COM6", L"COM7", L"COM8", L"COM9",
                L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5", L"LPT6",
                L"LPT7", L"LPT8", L"LPT9"
            };
            return std::none_of(std::begin(reserved), std::end(reserved),
                [&stem](std::wstring_view value) { return stem == value; });
        }

        static bool ReadTextFile(const std::filesystem::path& source,
            std::size_t maximumBytes, std::wstring& output,
            std::wstring& message) {
            output.clear();
            message.clear();
            maximumBytes = (std::min)(maximumBytes, std::size_t{ 32 * 1024 });
            std::error_code error;
            const auto status = std::filesystem::symlink_status(source, error);
            if (error || status.type() != std::filesystem::file_type::regular) {
                message = L"source is not a regular file: " + source.wstring();
                return false;
            }
            const auto size = std::filesystem::file_size(source, error);
            if (error) {
                message = L"file size could not be read";
                return false;
            }
            if (size > maximumBytes) {
                message = L"file exceeds the configured read limit";
                return false;
            }
            std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
            std::ifstream input(source, std::ios::binary);
            if (!input) {
                message = L"file could not be opened for reading";
                return false;
            }
            if (!bytes.empty()) {
                input.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
                if (input.gcount() != static_cast<std::streamsize>(bytes.size())) {
                    message = L"file could not be read completely";
                    return false;
                }
            }

            std::size_t offset = 0;
            bool utf16 = false;
            bool bigEndian = false;
            if (bytes.size() >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb &&
                bytes[2] == 0xbf) offset = 3;
            else if (bytes.size() >= 2 && bytes[0] == 0xff && bytes[1] == 0xfe) {
                utf16 = true;
                offset = 2;
            }
            else if (bytes.size() >= 2 && bytes[0] == 0xfe && bytes[1] == 0xff) {
                utf16 = true;
                bigEndian = true;
                offset = 2;
            }

            if (utf16) {
                if ((bytes.size() - offset) % 2 != 0) {
                    message = L"UTF-16 text has an incomplete code unit";
                    return false;
                }
                output.reserve((bytes.size() - offset) / 2);
                for (std::size_t index = offset; index < bytes.size(); index += 2) {
                    const auto unit = static_cast<std::uint16_t>(bigEndian ?
                        (static_cast<std::uint16_t>(bytes[index]) << 8) |
                            bytes[index + 1] :
                        (static_cast<std::uint16_t>(bytes[index + 1]) << 8) |
                            bytes[index]);
                    if (unit == 0) {
                        message = L"file appears to contain binary data";
                        return false;
                    }
                    if (unit >= 0xd800 && unit <= 0xdbff) {
                        if (index + 3 >= bytes.size()) {
                            message = L"UTF-16 text contains an invalid surrogate";
                            return false;
                        }
                        const auto next = static_cast<std::uint16_t>(bigEndian ?
                            (static_cast<std::uint16_t>(bytes[index + 2]) << 8) |
                                bytes[index + 3] :
                            (static_cast<std::uint16_t>(bytes[index + 3]) << 8) |
                                bytes[index + 2]);
                        if (next < 0xdc00 || next > 0xdfff) {
                            message = L"UTF-16 text contains an invalid surrogate";
                            return false;
                        }
                    }
                    else if (unit >= 0xdc00 && unit <= 0xdfff) {
                        const bool followsHigh = !output.empty() &&
                            output.back() >= 0xd800 && output.back() <= 0xdbff;
                        if (!followsHigh) {
                            message = L"UTF-16 text contains an invalid surrogate";
                            return false;
                        }
                    }
                    output.push_back(static_cast<wchar_t>(unit));
                }
            }
            else {
                if (std::find(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                    bytes.end(), 0) != bytes.end()) {
                    message = L"file appears to contain binary data";
                    return false;
                }
                std::string utf8;
                if (offset < bytes.size()) utf8.assign(
                    reinterpret_cast<const char*>(bytes.data() + offset),
                    bytes.size() - offset);
                output = Utf8ToWide(utf8);
                if (!utf8.empty() && output.empty()) {
                    message = L"file is not valid UTF-8, UTF-16 LE, or UTF-16 BE text";
                    return false;
                }
            }
            if (std::any_of(output.begin(), output.end(), [](wchar_t character) {
                return character < 32 && character != L'\t' &&
                    character != L'\r' && character != L'\n';
            })) {
                output.clear();
                message = L"file appears to contain binary control data";
                return false;
            }
            return true;
        }

        void WorkerLoop(std::stop_token stop) {
            executionStop_ = stop;
            while (!stop.stop_requested()) {
                bool runTick = false;
                bool sharedTickPulse = false;
                bool resetMonitoring = false;
                std::vector<std::filesystem::path> manual;
                std::shared_ptr<const Configuration> configuration;
                std::shared_ptr<const ContainerSnapshots> containers;
                {
                    std::unique_lock lock(mutex_);
                    const auto pending = [this]() {
                        return resetMonitoringPending_ || tickPending_ ||
                            !manualQueue_.empty();
                    };
                    if (!pending()) {
                        const bool fast=fastLoopEnabled_.load(std::memory_order_relaxed);
                        const auto deadline=fast?nextAutomaticWake_:(std::chrono::steady_clock::time_point::max)();
                        lock.unlock();
                        const auto awakened=workerSignal_.Wait(deadline);
                        lock.lock();
                        if (awakened) {
                            if (*awakened) tickPending_=true;
                        } else if (fast) {
                            if (!condition_.wait_until(lock,stop,deadline,pending)) tickPending_=true;
                        } else condition_.wait(lock,stop,pending);
                    }
                    if (stop.stop_requested()) break;
                    resetMonitoring = resetMonitoringPending_.exchange(false);
                    runTick = std::exchange(tickPending_, false);
                    sharedTickPulse = std::exchange(sharedTickPending_, false);
                    manual.swap(manualQueue_);
                    configuration = configuration_;
                    containers = latestContainers_;
                    busy_ = true;
                }

                activeAdapters_ = &configuration->adapters;
                try {
                    if (resetMonitoring) {
                        flowStates_.clear();
                        directoryStates_.clear();
                        containerStates_.clear();
                        triggerScheduleStates_.clear();
                        automaticFlows_.clear();
                        regexCache_.clear();
                        nextRegexSlot_ = 0;
                        automaticCatalogInitialized_ = false;
                        needsContainerSnapshots_.store(false, std::memory_order_relaxed);
                        needsClipboardContainer_.store(false, std::memory_order_relaxed);
                        fastLoopEnabled_.store(false, std::memory_order_relaxed);
                        sharedTick_ = 0;
                    }
                    if (runTick && !configuration->root.empty() && !ExecutionCancelled()) {
                        const ContainerSnapshots empty;
                        RunAutomaticTick(configuration->root, containers ? *containers : empty,
                            sharedTickPulse);
                    }
                    for (const auto& path : manual) {
                        if (ExecutionCancelled()) break;
                        RunManual(configuration->root, path);
                    }
                }
                catch (const std::exception& error) {
                    Log(L"ERROR", L"Flow worker iteration failed: " + Utf8ToWide(error.what()));
                }
                catch (...) {
                    Log(L"ERROR", L"Flow worker iteration failed unexpectedly.");
                }
                activeAdapters_ = nullptr;

                {
                    std::lock_guard lock(mutex_);
                    busy_ = false;
                }
            }
        }

        bool ExecutionCancelled() const noexcept {
            return executionStop_.stop_requested() ||
                resetMonitoringPending_.load(std::memory_order_relaxed);
        }

        void RunAutomaticTick(const std::filesystem::path& root,
            const ContainerSnapshots& containers,
            bool sharedTickPulse) {
            const auto trustCheckNow=std::chrono::steady_clock::now();
            nextAutomaticWake_=trustCheckNow+std::chrono::milliseconds(500);
            bool catalogRefreshed = false;
            if (sharedTickPulse || !automaticCatalogInitialized_ ||
                trustCheckNow-lastCatalogCheck_>=std::chrono::milliseconds(500)) {
                lastCatalogCheck_=trustCheckNow;
                const auto catalog = Storage::FlowCatalog(root).Scan();
                if (!catalog) {
                    flowStates_.clear();
                    automaticFlows_.clear();
                    directoryStates_.clear();
                    containerStates_.clear();
                    triggerScheduleStates_.clear();
                    automaticCatalogInitialized_ = false;
                    needsContainerSnapshots_.store(false, std::memory_order_relaxed);
                    needsClipboardContainer_.store(false, std::memory_order_relaxed);
                    fastLoopEnabled_.store(false, std::memory_order_relaxed);
                    Log(L"ERROR", L"Flow catalog scan failed during monitor tick.");
                    return;
                }
                std::vector<AutomaticFlowEntry> refreshed;
                refreshed.reserve(catalog.entries.size());
                const FlowTrustStore trustStore(root);
                for (const auto& entry : catalog.entries) {
                    if (entry.state != Storage::FlowCatalogEntryState::ready) continue;
                    if (ExecutionCancelled()) return;
                    auto trust = trustStore.Inspect(entry.path, entry.document.id);
                    if (!trust.trusted()) {
                        Log(L"WARNING", L"Skipped untrusted Flow during automatic execution: " +
                            entry.path.filename().wstring());
                        continue;
                    }
                    AutomaticFlowEntry cached;
                    cached.path = entry.path;
                    cached.document = std::move(trust.document);
                    if (cached.document.trigger)
                        cached.watchKey = WatchKey(cached.path, *cached.document.trigger);
                    cached.validDataflow = PrepareDocument(cached.document, cached.stateDefinition);
                    cached.referencesClipboard = cached.document.enabled &&
                        ((cached.document.trigger && ReferencesClipboard(*cached.document.trigger)) ||
                            std::any_of(cached.document.actions.begin(), cached.document.actions.end(),
                                [](const auto& node) { return ReferencesClipboard(node); }));
                    if (cached.document.enabled && cached.document.trigger &&
                        cached.document.trigger->enabled &&
                        IsAutomaticTrigger(cached.document.trigger->type)) {
                        const auto validation = ValidateModule(*cached.document.trigger, "$.trigger");
                        cached.validAutomaticTrigger = static_cast<bool>(validation);
                        if (!validation)
                            Log(L"WARNING", L"Skipped invalid Flow trigger: " +
                                Utf8ToWide(validation.message));
                    }
                    refreshed.push_back(std::move(cached));
                }
                std::erase_if(flowStates_,[&](const auto& item) {
                    const bool valid=std::any_of(refreshed.begin(),refreshed.end(),[&](const auto& entry) {
                        if(entry.document.id!=item.first || !entry.validDataflow || !entry.document.trigger || !entry.document.trigger->enabled) return false;
                        if(!entry.document.enabled && !IsManualTrigger(entry.document.trigger->type)) return false;
                        return entry.stateDefinition && (entry.stateDefinition == item.second.definition ||
                            (item.second.definition && *entry.stateDefinition == *item.second.definition));
                    });
                    return !valid;
                });
                automaticFlows_.swap(refreshed);
                automaticCatalogInitialized_ = true;
                catalogRefreshed = true;
            }

            if (sharedTickPulse) ++sharedTick_;
            std::unordered_set<std::wstring> activeDirectoryKeys;
            std::unordered_set<std::wstring> activeContainerKeys;
			std::unordered_set<std::wstring> activeScheduleKeys;
            bool hasContainerMonitor = false;
            bool hasFastLoop = false;
            bool needsClipboard = false;
            std::unordered_map<std::wstring, std::shared_ptr<const DirectorySnapshot>> scanCache;
            for (const auto& entry : automaticFlows_) {
                if (ExecutionCancelled()) return;
                const auto& document = entry.document;
                if (entry.referencesClipboard) needsClipboard = true;
                if (!document.enabled || !document.trigger ||
                    !document.trigger->enabled || !entry.validAutomaticTrigger ||
                    !entry.validDataflow) continue;
                const auto& trigger = *document.trigger;
                const auto& key = entry.watchKey;
                if (catalogRefreshed) activeScheduleKeys.insert(key);
                auto& scheduleState = triggerScheduleStates_[key];
                if (trigger.type == TriggerDirectory) {
                    if (catalogRefreshed) activeDirectoryKeys.insert(key);
                    auto& state = directoryStates_[key];
                    if (!DueAtSharedCadence(trigger, scheduleState, sharedTick_,
                        sharedTickPulse))
                        continue;
                    const auto rootPath = PathFromUtf8(StringParameter(trigger, "path"));
                    const bool recursive = BoolParameter(trigger, "recursive", false);
                    const auto cacheKey = rootPath.lexically_normal().wstring() +
                        (recursive ? L"\nR" : L"\nN");
                    auto cached = scanCache.find(cacheKey);
                    if (cached == scanCache.end())
                        cached = scanCache.emplace(cacheKey,
                            ScanDirectory(rootPath, recursive)).first;
                    if (!cached->second) continue;
                    ProcessDirectory(document, trigger, state,
                        cached->second, entry.stateDefinition);
                }
                else if (trigger.type == TriggerContainer) {
					hasContainerMonitor = true;
                    if (catalogRefreshed) activeContainerKeys.insert(key);
                    auto& state = containerStates_[key];
                    const auto id = StringParameter(trigger, "containerId");
                    needsClipboard = needsClipboard || IsClipboardContainerAlias(id);
                    if (!DueAtSharedCadence(trigger, scheduleState, sharedTick_,
                        sharedTickPulse))
                        continue;
                    const bool runOnStart = BoolParameter(trigger, "runOnStart", false);
                    if (!runOnStart) scheduleState.runOnStartExecuted = false;
                    else if (!scheduleState.runOnStartExecuted) {
                        scheduleState.runOnStartExecuted = true;
                        Execute(document, std::nullopt, entry.stateDefinition);
                    }
                    const auto found = containers.find(id);
                    if (found == containers.end()) continue;
                    const auto& snapshot = found->second;
                    const auto sourceDirectory = snapshot.directory.lexically_normal();
                    if (state.sourceDirectory != sourceDirectory) {
                        state.paths.clear();
                        state.initialized = false;
                        state.sourceDirectory = sourceDirectory;
                    }
                    if (snapshot.directory.empty()) {
                        ProcessContainer(document, trigger, state, snapshot.paths, entry.stateDefinition);
                    } else {
                        // Hidden storage has no live icon manager while QuickPanel is closed.
                        // Reuse bounded scans and the per-tick cache on this worker; failed
                        // scans preserve the previous baseline and never synthesize removals.
                        const auto cacheKey = snapshot.directory.lexically_normal().wstring() + L"\nN";
                        auto cached = scanCache.find(cacheKey);
                        if (cached == scanCache.end())
                            cached = scanCache.emplace(cacheKey, ScanDirectory(snapshot.directory, false)).first;
                        if (!cached->second) continue;
                        std::vector<std::filesystem::path> paths;
                        paths.reserve(cached->second->size());
                        for (const auto& [path, stamp] : *cached->second) {
                            (void)stamp;
                            paths.push_back(path);
                        }
                        ProcessContainer(document, trigger, state, paths, entry.stateDefinition);
                    }
                }
                else if (trigger.type == TriggerSchedule) {
                    if (!sharedTickPulse) continue;
                    const auto slot = CurrentLocalTimeSlot();
                    if (!slot) continue;
                    const auto hour = static_cast<int>(
                        IntegerParameter(trigger, "hour", -1));
                    const auto minute = static_cast<int>(
                        IntegerParameter(trigger, "minute", -1));
                    if (slot->second.first == hour && slot->second.second == minute &&
                        scheduleState.lastTimeSlot != slot->first) {
                        scheduleState.lastTimeSlot = slot->first;
                        Execute(document, std::nullopt, entry.stateDefinition);
                    }
                }
                else if (trigger.type == TriggerInterval) {
                    const bool safeTimer = BoolParameter(trigger, "safeTimer", true);
                    hasFastLoop = hasFastLoop || !safeTimer;
                    if (DueAtIndependentCadence(trigger, scheduleState, sharedTick_,
                        sharedTickPulse, std::chrono::steady_clock::now()))
                        Execute(document, std::nullopt, entry.stateDefinition);
                    if (!safeTimer) nextAutomaticWake_=(std::min)(nextAutomaticWake_,scheduleState.nextIntervalDue);
                }
            }
            if (catalogRefreshed) {
                std::erase_if(directoryStates_, [&activeDirectoryKeys](const auto& item) {
                    return !activeDirectoryKeys.contains(item.first);
                });
                std::erase_if(containerStates_, [&activeContainerKeys](const auto& item) {
                    return !activeContainerKeys.contains(item.first);
                });
                std::erase_if(triggerScheduleStates_, [&activeScheduleKeys](const auto& item) {
                    return !activeScheduleKeys.contains(item.first);
                });
            }
            needsContainerSnapshots_.store(hasContainerMonitor, std::memory_order_relaxed);
            needsClipboardContainer_.store(needsClipboard, std::memory_order_relaxed);
            fastLoopEnabled_.store(hasFastLoop, std::memory_order_relaxed);
        }

        std::shared_ptr<const DirectorySnapshot> ScanDirectory(
            const std::filesystem::path& root, bool recursive) {
            std::error_code error;
            const auto rootStatus = std::filesystem::symlink_status(root, error);
            if (error || rootStatus.type() != std::filesystem::file_type::directory) {
                Log(L"WARNING", L"Flow monitor directory is unavailable: " + root.wstring());
                return {};
            }
            DirectorySnapshot snapshot;
            auto add = [&snapshot](const std::filesystem::directory_entry& entry) {
                std::error_code statusError;
                const auto status = entry.symlink_status(statusError);
                if (statusError || status.type() == std::filesystem::file_type::symlink ||
                    (status.type() != std::filesystem::file_type::regular &&
                        status.type() != std::filesystem::file_type::directory)) return;
                EntryStamp stamp;
                stamp.directory = status.type() == std::filesystem::file_type::directory;
                stamp.writeTime = entry.last_write_time(statusError);
                if (statusError) return;
                if (!stamp.directory) {
                    stamp.size = entry.file_size(statusError);
                    if (statusError) return;
                }
                snapshot.emplace(entry.path().lexically_normal(), stamp);
            };

            bool exceededLimit = false;
            std::size_t visited = 0;
            if (recursive) {
                std::filesystem::recursive_directory_iterator iterator(root,
                    std::filesystem::directory_options::skip_permission_denied, error), end;
                while (!error && iterator != end && visited < maxDirectoryEntries_ && !ExecutionCancelled()) {
                    ++visited;
                    add(*iterator);
                    iterator.increment(error);
                }
                exceededLimit = !error && iterator != end;
            }
            else {
                std::filesystem::directory_iterator iterator(root,
                    std::filesystem::directory_options::skip_permission_denied, error), end;
                while (!error && iterator != end && visited < maxDirectoryEntries_ && !ExecutionCancelled()) {
                    ++visited;
                    add(*iterator);
                    iterator.increment(error);
                }
                exceededLimit = !error && iterator != end;
            }
            if (ExecutionCancelled()) return {};
            if (error || exceededLimit) {
                Log(L"WARNING", L"Flow monitor scan failed or exceeded its entry limit: " +
                    root.wstring());
                return {};
            }
            return std::make_shared<const DirectorySnapshot>(std::move(snapshot));
        }

        void ProcessDirectory(const Storage::FlowDocument& document,
            const Storage::FlowNode& trigger, DirectoryState& state,
            const std::shared_ptr<const DirectorySnapshot>& currentSnapshot,
            const StateDefinition& stateDefinition) {
            if (!state.snapshot) {
                state.snapshot = currentSnapshot;
                return;
            }
            const auto& current = *currentSnapshot;
            std::vector<Event> events;
            events.reserve((std::min)(maxEventsPerFlow_, current.size()));
            const auto configured = StringParameter(trigger, "event", "any");
            const auto pattern = StringParameter(trigger, "nameRegex");
            for (const auto& [path, stamp] : current) {
                const auto previous = state.snapshot->find(path);
                const auto kind = previous == state.snapshot->end() ? EventKind::created :
                    (previous->second == stamp ? std::optional<EventKind>{} : EventKind::modified);
                if (kind && EventAccepted(*kind, configured) && NameMatches(path, pattern))
                    events.push_back({ *kind, path, {} });
                if (events.size() >= maxEventsPerFlow_) break;
            }
            if (events.size() < maxEventsPerFlow_) {
                for (const auto& [path, ignored] : *state.snapshot) {
                    (void)ignored;
                    if (!current.contains(path) && EventAccepted(EventKind::removed, configured) &&
                        NameMatches(path, pattern))
                        events.push_back({ EventKind::removed, path, {} });
                    if (events.size() >= maxEventsPerFlow_) break;
                }
            }
            state.snapshot = currentSnapshot;
            for (const auto& event : events) {
                if (ExecutionCancelled()) break;
                Execute(document, event, stateDefinition);
            }
        }

        void ProcessContainer(const Storage::FlowDocument& document,
            const Storage::FlowNode& trigger, ContainerState& state,
            const std::vector<std::filesystem::path>& paths, const StateDefinition& stateDefinition) {
            std::set<std::filesystem::path> current;
            for (const auto& path : paths) {
                if (path.empty()) continue;
                current.insert(path.lexically_normal());
                if (current.size() > maxContainerEntries_) {
                    Log(L"WARNING", L"Flow container snapshot exceeded its entry limit.");
                    return;
                }
            }
            if (!state.initialized) {
                state.paths = std::move(current);
                state.initialized = true;
                return;
            }
            std::vector<Event> events;
            const auto configured = StringParameter(trigger, "event", "any");
            const auto pattern = StringParameter(trigger, "nameRegex");
            const auto containerId = StringParameter(trigger, "containerId");
            for (const auto& path : current) {
                if (!state.paths.contains(path) && EventAccepted(EventKind::added, configured) &&
                    NameMatches(path, pattern))
                    events.push_back({ EventKind::added, path, containerId });
                if (events.size() >= maxEventsPerFlow_) break;
            }
            if (events.size() < maxEventsPerFlow_) {
                for (const auto& path : state.paths) {
                    if (!current.contains(path) && EventAccepted(EventKind::removed, configured) &&
                        NameMatches(path, pattern))
                        events.push_back({ EventKind::removed, path, containerId });
                    if (events.size() >= maxEventsPerFlow_) break;
                }
            }
            state.paths = std::move(current);
            for (const auto& event : events) {
                if (ExecutionCancelled()) break;
                Execute(document, event, stateDefinition);
            }
        }

        void RunManual(const std::filesystem::path& root,
            const std::filesystem::path& path) {
            auto trust = FlowTrustStore(root).Inspect(path);
            if (!trust.trusted()) {
                if (!trust.document.id.empty()) flowStates_.erase(trust.document.id);
                Log(L"WARNING", L"Blocked manual execution of an untrusted Flow: " +
                    path.filename().wstring());
                return;
            }
            StateDefinition stateDefinition;
            if (PrepareDocument(trust.document, stateDefinition))
                Execute(trust.document, std::nullopt, stateDefinition);
        }

        bool PrepareDocument(Storage::FlowDocument& document, StateDefinition& stateDefinition) {
            const auto dataflow = ValidateFlowDataflow(document);
            if (!dataflow) {
                Log(L"ERROR", L"Flow contains an invalid data connection: " + Utf8ToWide(dataflow.message));
                return false;
            }
            stateDefinition.reset();
            // Keep state tied to the original trusted definition. Compile aliases
            // only in the in-memory execution document, never in the stored file.
            if (UsesFlowState(document.actions)) {
                std::string definition;
                if (!Storage::SerializeFlowJson(document, definition)) return false;
                stateDefinition = std::make_shared<const std::string>(std::move(definition));
            }
            CanonicalizeFlowExpressions(document);
            return true;
        }

        void Execute(const Storage::FlowDocument& document,
            const std::optional<Event>& event, const StateDefinition& stateDefinition) {
            try {
                executingState_ = nullptr;
                if (stateDefinition) {
                    if (!flowStates_.contains(document.id) && flowStates_.size() >= 256)
                        throw std::runtime_error("Flow state capacity reached");
                    auto& state = flowStates_[document.id];
                    if (!state.definition || (state.definition != stateDefinition && *state.definition != *stateDefinition)) {
                        std::size_t definitionBytes = stateDefinition->size();
                        for (const auto& [id, other] : flowStates_)
                            if (id!=document.id && other.definition) definitionBytes+=other.definition->size();
                        if (definitionBytes>16*1024*1024) throw std::runtime_error("Flow state definition capacity reached");
                        state.values.clear();
                        state.textUnits=0;
                    }
                    state.definition = stateDefinition;
                    executingState_ = &state;
                }
                Context context;
                if (event) {
                    context.emplace(L"event.path", event->path);
                    context.emplace(L"event.name", event->path.filename().wstring());
                    context.emplace(L"event.type", EventName(event->kind));
                    context.emplace(L"event.containerId", Utf8ToWide(event->containerId));
                    if (document.trigger) {
                        SetNodeOutput(context, *document.trigger, "file", event->path);
                        SetNodeOutput(context, *document.trigger, "path", event->path.wstring());
                        SetNodeOutput(context, *document.trigger, "name",
                            event->path.filename().wstring());
                        SetNodeOutput(context, *document.trigger, "eventType",
                            EventName(event->kind));
                    }
                }
                std::size_t executed = 0;
                bool breakRequested = false;
                ExecuteNodes(document.actions, context, 1, executed,
                    FlowValuesBefore(document, 0), breakRequested);
            }
            catch (const std::exception& error) {
                Log(L"ERROR", L"Flow execution failed: " + Utf8ToWide(error.what()));
            }
            catch (...) {
                Log(L"ERROR", L"Flow execution failed unexpectedly.");
            }
            executingState_ = nullptr;
        }

        bool ExecuteNodes(const std::vector<Storage::FlowNode>& nodes,
            Context& context, std::size_t depth, std::size_t& executed,
            std::vector<FlowPortReference> available, bool& breakRequested) {
            if (depth > maxExecutionDepth_) {
                Log(L"ERROR", L"Flow execution depth limit was reached.");
                return false;
            }
            for (const auto& configuredNode : nodes) {
                if (ExecutionCancelled()) return false;
                if (!configuredNode.enabled) continue;
                std::optional<Storage::FlowNode> transformedNode;
                for (std::size_t index = 0; index < configuredNode.parameters.size(); ++index) {
                    const auto& parameter = configuredNode.parameters[index];
                    if (!IsFlowExpressionParameter(configuredNode.type, parameter.first)) continue;
                    if (configuredNode.type == ControlLoop) continue;
                    if (const auto* text = parameter.second.get_if<std::string>()) {
                        auto canonical = TransformFlowExpression(*text, available, false);
                        for (const auto& span : References::Parse(std::string_view(canonical))) {
                            const auto key = canonical.substr(span.start + 2, span.length - 3);
                            if (key.rfind("node.", 0) == 0 && !context.contains(Utf8ToWide(key))) {
                                Log(L"ERROR", L"Flow variable has no value: " + Utf8ToWide(key));
                                return false;
                            }
                        }
                        if (canonical != *text) {
                            if (!transformedNode) transformedNode = configuredNode;
                            transformedNode->parameters[index].second = std::move(canonical);
                        }
                    }
                }
                const auto& node = transformedNode ? *transformedNode : configuredNode;
                for (const auto name : FlowFileVariables) context.erase(Utf8ToWide(name));
                const auto setFileVariables = [&context](const std::filesystem::path& file) {
                    context[L"FilePath"] = file;
                    context[L"FileName"] = file.filename().wstring();
                    context[L"FileExtension"] = file.extension().wstring();
                    context[L"FileDirectory"] = file.parent_path().wstring();
                };
                for (const auto& output : available) {
                    if (output.valueType != FlowValueType::file) continue;
                    const auto found = context.find(Utf8ToWide(FlowOutputKey(output.nodeId, output.portId)));
                    if (found != context.end())
                        if (const auto* file = std::get_if<std::filesystem::path>(&found->second)) setFileVariables(*file);
                }
                SyncVisibleAliases(context, available);
                if (FindFlowInput(node, "file") || Parameter(node, "source")) {
                    if (const auto file = ResolveFileInput(node, "file", "source", context)) setFileVariables(*file);
                }
                for (const auto& parameter : node.parameters) {
                    if (!IsFlowExpressionParameter(node.type, parameter.first)) continue;
                    if (node.type == ControlLoop) continue;
                    if (const auto* text = parameter.second.get_if<std::string>())
                        for (const auto& span : References::Parse(std::string_view(*text))) {
                            const auto key = text->substr(span.start + 2, span.length - 3);
                            if (IsFlowFileVariable(key) && !context.contains(Utf8ToWide(key))) {
                                Log(L"ERROR", L"Flow file variable has no value: " + Utf8ToWide(key));
                                return false;
                            }
                        }
                }
                AppendFlowOutputs(available, node, FlowPortScope::following);
                if (++executed > maxExecutedNodes_) {
                    Log(L"ERROR", L"Flow execution node limit was reached.");
                    return false;
                }
                const auto validation = ValidateModule(node, "$.actions");
                if (!validation) {
                    Log(L"ERROR", L"Flow stopped at an invalid or unsupported module: " +
                        Utf8ToWide(validation.message));
                    return false;
                }
                if (node.type == ActionCalculate || node.type == ActionGetDisplayInfo ||
                    node.type == ActionGetTime || node.type == ActionGetContainer) {
                    for (const auto& port : DescribeFlowOutputs(node))
                        SetNodeOutput(context, node, port.portId, std::wstring{});
                    SetNodeOutput(context, node, "success", false);
                    const auto number = [&](std::string_view key, double value) {
                        SetNodeOutput(context, node, key, value);
                    };
                    try {
                        if (node.type == ActionCalculate)
                            number("result", EvaluateFormula(StringParameter(node, "formula"), context));
                        else if (node.type == ActionGetDisplayInfo) {
                            if (!activeAdapters_->getDisplayInfo) throw std::runtime_error("display information adapter is unavailable");
                            const auto info = activeAdapters_->getDisplayInfo(StringParameter(node, "monitor", "primary"));
                            if (!info.success) throw std::runtime_error(WideToUtf8(info.error.empty() ? L"display information is unavailable" : info.error));
                            if (info.w <= 0 || info.h <= 0 || info.dpi <= 0)
                                throw std::runtime_error("display information is invalid");
                            number("w", info.w); number("h", info.h); number("dpi", info.dpi);
                            number("scale", info.dpi / 96.0);
                            number("x", info.x); number("y", info.y);
                            number("workX", info.workX); number("workY", info.workY);
                            number("workW", info.workW); number("workH", info.workH);
                        }
                        else if (node.type == ActionGetTime) {
                            const auto now = activeAdapters_->currentTime ? activeAdapters_->currentTime() : std::chrono::system_clock::now();
                            const auto timestamp = std::chrono::floor<std::chrono::seconds>(now.time_since_epoch()).count();
                            const auto value = std::chrono::system_clock::to_time_t(now);
                            const bool utc = StringParameter(node, "timezone", "local") == "utc";
                            std::tm time{};
#ifdef _WIN32
                            if ((utc ? gmtime_s(&time, &value) : localtime_s(&time, &value)) != 0)
#else
                            if (!(utc ? gmtime_r(&value, &time) : localtime_r(&value, &time)))
#endif
                                throw std::runtime_error("current time cannot be converted");
                            wchar_t formatted[64]{};
                            if (!std::wcsftime(formatted, std::size(formatted), utc ? L"%Y-%m-%dT%H:%M:%SZ" : L"%Y-%m-%dT%H:%M:%S", &time))
                                throw std::runtime_error("current time cannot be formatted");
                            SetNodeOutput(context, node, "time", formatted);
                            number("timestamp", static_cast<double>(timestamp));
                            number("timestampMs", std::chrono::duration<double,std::milli>(now.time_since_epoch()).count());
                            number("monotonicMs", std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-clockOrigin_).count());
                            number("year", time.tm_year + 1900); number("month", time.tm_mon + 1);
                            number("day", time.tm_mday); number("hour", time.tm_hour);
                            number("minute", time.tm_min); number("second", time.tm_sec);
                        }
                        else {
                            if (!activeAdapters_->getContainerInfo) throw std::runtime_error("container information adapter is unavailable");
                            const auto query = Expand(Utf8ToWide(StringParameter(node, "query")), context);
                            if (query.empty()) throw std::runtime_error("container lookup cannot be empty");
                            const auto info = activeAdapters_->getContainerInfo(StringParameter(node, "by"), query);
                            if (!info.success || info.id.empty()) throw std::runtime_error(WideToUtf8(info.error.empty() ? L"container was not found" : info.error));
                            SetNodeOutput(context, node, "id", Utf8ToWide(info.id));
                            SetNodeOutput(context, node, "name", info.name);
                            SetNodeOutput(context, node, "mode", info.mode);
                            SetNodeOutput(context, node, "targetDirectory", info.targetDirectory);
                            number("x", info.x); number("y", info.y); number("w", info.w); number("h", info.h);
                        }
                        SetNodeOutput(context, node, "success", true);
                    }
                    catch (const std::exception& error) {
                        SetNodeOutput(context, node, "error", Utf8ToWide(error.what()));
                        Log(L"ERROR", L"Flow information/calculation failed: " + Utf8ToWide(error.what()));
                    }
                    catch (...) {
                        SetNodeOutput(context, node, "error", L"information/calculation adapter failed unexpectedly");
                    }
                    continue;
                }
                if (node.type == ControlIf) {
                    const auto source = ResolveFileInput(node, "file", "source", context);
                    const bool condition = EvaluateCondition(node, source, context);
                    const std::string branchName = condition ? "then" : "else";
                    if (source) {
                        SetNodeOutput(context, node, "file", *source);
                        SetNodeOutput(context, node,
                            condition ? "then.file" : "else.file", *source);
                    }
                    SetNodeOutput(context, node, "matched", condition);
                    const auto branch = std::find_if(node.branches.begin(), node.branches.end(),
                        [&branchName](const auto& item) { return item.first == branchName; });
                    auto branchAvailable = available;
                    AppendFlowOutputs(branchAvailable, node, condition ?
                        FlowPortScope::thenBranch : FlowPortScope::elseBranch);
                    if (branch != node.branches.end() &&
                        !ExecuteNodes(branch->second, context, depth + 1, executed,
                            std::move(branchAvailable), breakRequested)) return false;
                    continue;
                }
                if (node.type == ControlBreak) {
                    breakRequested = true;
                    return true;
                }
                if (node.type == ControlLoop) {
                    const auto body = std::find_if(node.branches.begin(), node.branches.end(),
                        [](const auto& branch) { return branch.first == "body"; });
                    if (body == node.branches.end()) continue;
                    const auto maxIterations = static_cast<std::size_t>(
                        (std::max)(std::int64_t{ 1 }, IntegerParameter(node, "maxIterations", 100'000)));
                    std::size_t iterations = 0;
                    const auto runBody = [&]() {
                        auto bodyAvailable = LoopBodyInputs(available, node);
                        return ExecuteNodes(body->second, context, depth + 1, executed,
                            std::move(bodyAvailable), breakRequested);
                    };
                    bool completed = true;
                    if (StringParameter(node, "mode", "while") == "for") {
                        double value = EvaluateFormula(StringParameter(node, "start"), context);
                        const double end = EvaluateFormula(StringParameter(node, "end"), context);
                        const auto stepText = StringParameter(node, "step", "1");
                        const double step = EvaluateFormula(stepText, context);
                        const auto variable = StringParameter(node, "variable");
                        if (step == 0.0 || variable.empty()) {
                            Log(L"ERROR", L"Flow for-loop has an invalid step or variable.");
                            return false;
                        }
                        const auto shouldContinue = [&]() {
                            return step > 0.0 ? value <= end : value >= end;
                        };
                        while (shouldContinue() && iterations < maxIterations) {
                            const auto bodyAvailable = LoopBodyInputs(available, node);
                            SetLoopVariable(context, bodyAvailable, variable, value);
                            if (!runBody()) { completed = false; break; }
                            AppendFlowListOutputs(available, body->second);
                            ++iterations;
                            if (breakRequested) { breakRequested = false; break; }
                            value += step;
                        }
                    }
                    else {
                        while (EvaluateLoopCondition(node, context, available) &&
                            iterations < maxIterations) {
                            if (!runBody()) { completed = false; break; }
                            AppendFlowListOutputs(available, body->second);
                            ++iterations;
                            if (breakRequested) { breakRequested = false; break; }
                        }
                    }
                    if (iterations >= maxIterations &&
                        EvaluateLoopCondition(node, context, available)) {
                        Log(L"ERROR", L"Flow loop iteration limit was reached.");
                        completed = false;
                    }
                    SetNodeOutput(context, node, "iterations", static_cast<double>(iterations));
                    AppendFlowListOutputs(available, body->second);
                    if (!completed) return false;
                    continue;
                }
                if (node.type == ActionSetVariable) {
                    const auto name = StringParameter(node, "name");
                    const auto key = Utf8ToWide(name);
                    const bool persistent = StringParameter(node,"scope","run") == "flow";
                    auto& storage = persistent ? executingState_->values : context;
                    const auto valueType = StringParameter(node, "valueType", "text");
                    RuntimeValue value;
                    try {
                        const auto existing = storage.find(key);
                        const bool initialized = existing != storage.end();
                        if (initialized && ((valueType=="number" && !std::holds_alternative<double>(existing->second)) ||
                            (valueType=="boolean" && !std::holds_alternative<bool>(existing->second)) ||
                            (valueType=="text" && !std::holds_alternative<std::wstring>(existing->second))))
                            throw std::runtime_error("variable type cannot change");
                        if (initialized && StringParameter(node,"operation","assign")=="initialize") value=existing->second;
                        else {
                        const auto valueText = Expand(Utf8ToWide(StringParameter(node, "value")), context);
                        value = valueText;
                        if (valueType == "number") value = EvaluateFormula(WideToUtf8(valueText), context);
                        else if (valueType == "boolean") {
                            if(valueText==L"true"||valueText==L"1"||valueText==L"yes") value=true;
                            else if(valueText==L"false"||valueText==L"0"||valueText==L"no") value=false;
                            else throw std::runtime_error("boolean requires true/false, yes/no or 1/0");
                        }
                        }
                        if (persistent) {
                            if (!initialized && storage.size() >= 256) throw std::runtime_error("Flow state variable limit reached");
                            const auto* text=std::get_if<std::wstring>(&value);
                            const auto units=text?text->size():0;
                            if (units>65536)
                                throw std::runtime_error("Flow state text is too large");
                            const auto* previous=initialized?std::get_if<std::wstring>(&existing->second):nullptr;
                            const auto nextUnits=executingState_->textUnits-(previous?previous->size():0)+units;
                            std::size_t totalUnits=nextUnits;
                            for (const auto& item : flowStates_)
                                if (&item.second!=executingState_) totalUnits+=item.second.textUnits;
                            if (nextUnits>1024*1024 || totalUnits>8*1024*1024)
                                throw std::runtime_error("Flow state text capacity reached");
                            storage[key]=value;
                            executingState_->textUnits=nextUnits;
                        }
                    }
                    catch (...) {
                        Log(L"ERROR", L"Flow variable assignment could not be evaluated.");
                        return false; // Never publish a value of the wrong type after failed assignment.
                    }
                    for(const auto& output:available)
                        if(output.semantic==FlowPortSemantic::variableValue && output.variableAlias==name)
                            context[Utf8ToWide(FlowOutputKey(output.nodeId,output.portId))]=value;
                    SetNodeOutput(context, node, "value", value);
                    if (!name.empty()) context[Utf8ToWide(name)] = value;
                    continue;
                }
                if (node.type == ActionMoveFile) {
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    const auto failMove = [this, &context, &node](std::wstring message) {
                        if (message.empty()) message = L"move-file action failed";
                        SetNodeOutput(context, node, "success", false);
                        SetNodeOutput(context, node, "error", message);
                        Log(L"ERROR", L"Move-file action failed: " + message);
                    };
                    const auto resolvedSource = ResolveFileInput(
                        node, "file", "source", context);
                    if (!resolvedSource) {
                        failMove(L"input file is unavailable");
                        continue;
                    }
                    const auto& source = *resolvedSource;
                    std::filesystem::path directory;
                    const auto destinationContainer = WideToUtf8(Expand(Utf8ToWide(
                        StringParameter(node, "destinationContainerId")), context));
                    if (!destinationContainer.empty()) {
                        if (!activeAdapters_->resolveMoveTargetFolder) {
                            failMove(L"container resolver is unavailable");
                            continue;
                        }
                        ResolveContainerFolderResult resolved;
                        try {
                            resolved = activeAdapters_->resolveMoveTargetFolder(
                                destinationContainer);
                        }
                        catch (...) {
                            failMove(L"container resolver failed unexpectedly");
                            continue;
                        }
                        if (!resolved.success) {
                            failMove(resolved.error.empty() ?
                                L"move target container is unavailable" : resolved.error);
                            continue;
                        }
                        directory = resolved.folder;
                    }
                    else {
                        directory = std::filesystem::path(Expand(Utf8ToWide(
                            StringParameter(node, "destinationDirectory")), context));
                    }
                    std::error_code error;
                    const auto sourceStatus = std::filesystem::symlink_status(source, error);
                    if (error || sourceStatus.type() != std::filesystem::file_type::regular) {
                        failMove(L"source is not a regular file: " + source.wstring());
                        continue;
                    }
                    const auto directoryStatus = std::filesystem::symlink_status(directory, error);
                    if (error || directoryStatus.type() != std::filesystem::file_type::directory) {
                        failMove(L"destination is not a directory: " + directory.wstring());
                        continue;
                    }
                    const auto destination = directory / source.filename();
                    try {
                        const auto moved = PoggetCore::HistoryFileSystem::MovePath(
                            source, destination, true);
                        if (!moved) {
                            failMove(moved.context.empty() ?
                                L"file move was not completed" : moved.context);
                            continue;
                        }
                        error.clear();
                        const auto destinationStatus =
                            std::filesystem::symlink_status(destination, error);
                        if (error || destinationStatus.type() !=
                            std::filesystem::file_type::regular) {
                            failMove(L"move completed without a verifiable destination");
                            continue;
                        }
                        context[L"movedPath"] = destination;
                        SetNodeOutput(context, node, "file", destination);
                        SetNodeOutput(context, node, "success", true);
                        SetNodeOutput(context, node, "error", std::wstring{});
                        const auto legacyResult = Utf8ToWide(StringParameter(node, "result"));
                        if (!legacyResult.empty() && legacyResult != L"movedPath")
                            context[legacyResult] = destination;
                    }
                    catch (...) {
                        failMove(L"file move failed unexpectedly");
                    }
                    continue;
                }
                if (node.type == ActionMapFile) {
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    const auto failMap = [this, &context, &node](std::wstring message) {
                        if (message.empty()) message = L"map-file action failed";
                        SetNodeOutput(context, node, "success", false);
                        SetNodeOutput(context, node, "error", message);
                        Log(L"ERROR", L"Map-file action failed: " + message);
                    };
                    const auto resolvedSource = ResolveFileInput(
                        node, "file", "source", context);
                    if (!resolvedSource) {
                        failMap(L"input file is unavailable");
                        continue;
                    }
                    const auto& source = *resolvedSource;
                    std::error_code error;
                    const auto status = std::filesystem::symlink_status(source, error);
                    if (error || status.type() != std::filesystem::file_type::regular ||
                        !activeAdapters_->mapFile) {
                        failMap(L"source is not a regular file or mapper is unavailable");
                        continue;
                    }
                    MapFileResult mapped;
                    try {
                        mapped = activeAdapters_->mapFile(
                            WideToUtf8(Expand(Utf8ToWide(StringParameter(node, "containerId")), context)), source,
                            StringParameter(node, "insertPosition") == MapInsertBeginning ?
                                MapInsertPosition::beginning : MapInsertPosition::end);
                    }
                    catch (...) {
                        failMap(L"mapper failed unexpectedly");
                        continue;
                    }
                    if (!mapped.success) {
                        failMap(mapped.error.empty() ?
                            L"file was not mapped" : mapped.error);
                        continue;
                    }
                    error.clear();
                    const auto mappedStatus = std::filesystem::symlink_status(
                        mapped.mappedPath, error);
                    if (mapped.mappedPath.empty() || error ||
                        mappedStatus.type() != std::filesystem::file_type::regular) {
                        failMap(L"mapping completed without a verifiable file result");
                        continue;
                    }
                    context[L"mappedPath"] = mapped.mappedPath;
                    SetNodeOutput(context, node, "file", mapped.mappedPath);
                    SetNodeOutput(context, node, "success", true);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    const auto legacyResult = Utf8ToWide(StringParameter(node, "result"));
                    if (!legacyResult.empty() && legacyResult != L"mappedPath")
                        context[legacyResult] = mapped.mappedPath;
                    continue;
                }
                if (node.type == ActionRegexRename) {
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    const auto failRename = [this, &context, &node](std::wstring message) {
                        if (message.empty()) message = L"regex rename failed";
                        SetNodeOutput(context, node, "success", false);
                        SetNodeOutput(context, node, "error", message);
                        Log(L"ERROR", L"Regex-rename action failed: " + message);
                    };
                    const auto resolvedSource = ResolveFileInput(
                        node, "file", "source", context);
                    if (!resolvedSource) {
                        failRename(L"input file is unavailable");
                        continue;
                    }
                    const auto source = resolvedSource->lexically_normal();
                    std::error_code error;
                    const auto status = std::filesystem::symlink_status(source, error);
                    if (error || status.type() != std::filesystem::file_type::regular) {
                        failRename(L"source is not a regular file: " + source.wstring());
                        continue;
                    }
                    const auto pattern = Utf8ToWide(StringParameter(node, "pattern"));
                    const auto replacement = Expand(
                        Utf8ToWide(StringParameter(node, "replacement")), context, true);
                    if (pattern.empty() || !IsSafeRegexPattern(pattern)) {
                        failRename(L"rename pattern is invalid or unsafe");
                        continue;
                    }
                    std::wstring renamedName;
                    const auto* expression = Regex(pattern);
                    if (!expression) {
                        failRename(L"rename pattern could not be compiled");
                        continue;
                    }
                    try {
                        renamedName = std::regex_replace(source.filename().wstring(), *expression, replacement);
                    }
                    catch (const std::regex_error&) {
                        failRename(L"rename pattern could not be compiled");
                        continue;
                    }
                    if (!IsSafeFileName(renamedName)) {
                        failRename(L"rename result is not a valid file name");
                        continue;
                    }
                    const auto destination =
                        (source.parent_path() / renamedName).lexically_normal();
                    if (destination == source) {
                        SetNodeOutput(context, node, "file", source);
                        SetNodeOutput(context, node, "success", true);
                        SetNodeOutput(context, node, "error", std::wstring{});
                        continue;
                    }
                    error.clear();
                    const auto destinationStatus =
                        std::filesystem::symlink_status(destination, error);
                    if (!error && destinationStatus.type() !=
                        std::filesystem::file_type::not_found) {
                        failRename(L"destination already exists: " + destination.wstring());
                        continue;
                    }
                    if (error && error != std::errc::no_such_file_or_directory) {
                        failRename(L"destination could not be inspected");
                        continue;
                    }
                    try {
                        const auto moved = PoggetCore::HistoryFileSystem::MovePath(
                            source, destination, true);
                        if (!moved) {
                            failRename(moved.context.empty() ?
                                L"file rename was not completed" : moved.context);
                            continue;
                        }
                    }
                    catch (...) {
                        failRename(L"file rename failed unexpectedly");
                        continue;
                    }
                    error.clear();
                    const auto finalStatus =
                        std::filesystem::symlink_status(destination, error);
                    if (error || finalStatus.type() !=
                        std::filesystem::file_type::regular) {
                        failRename(L"rename completed without a verifiable destination");
                        continue;
                    }
                    SetNodeOutput(context, node, "file", destination);
                    SetNodeOutput(context, node, "success", true);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    continue;
                }
                if (node.type == ActionReadText) {
                    SetNodeOutput(context, node, "content", std::wstring{});
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    const auto failRead = [this, &context, &node](std::wstring message) {
                        if (message.empty()) message = L"read-text action failed";
                        SetNodeOutput(context, node, "content", std::wstring{});
                        SetNodeOutput(context, node, "success", false);
                        SetNodeOutput(context, node, "error", message);
                        Log(L"ERROR", L"Read-text action failed: " + message);
                    };
                    const auto source = ResolveFileInput(node, "file", "source", context);
                    if (!source) {
                        failRead(L"input file is unavailable");
                        continue;
                    }
                    std::wstring content;
                    std::wstring readError;
                    if (!ReadTextFile(*source, static_cast<std::size_t>(
                        IntegerParameter(node, "maximumBytes", 16 * 1024)),
                        content, readError)) {
                        failRead(std::move(readError));
                        continue;
                    }
                    SetNodeOutput(context, node, "content", std::move(content));
                    SetNodeOutput(context, node, "success", true);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    continue;
                }
                if (node.type == ActionCreateContainer) {
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "id", std::wstring{});
                    SetNodeOutput(context, node, "name", std::wstring{});
                    SetNodeOutput(context, node, "error", std::wstring{});
                    if (!activeAdapters_->createContainer) {
                        SetNodeOutput(context, node, "error", L"container creation adapter is unavailable");
                        continue;
                    }
                    const auto name = Expand(Utf8ToWide(StringParameter(node, "name")), context);
                    const auto mode = StringParameter(node, "mode");
                    const auto target = Expand(Utf8ToWide(StringParameter(node, "targetDirectory")), context);
                    CreateContainerResult created;
                    try {
                        const auto id = WideToUtf8(Expand(Utf8ToWide(StringParameter(node, "id")), context));
                        if (!id.empty() && !IsValidNewContainerId(std::string_view(id)))
                            throw std::runtime_error("invalid or reserved container ID");
                        ContainerGeometry geometry;
                        const auto coordinate = [&](const char* key, std::optional<int>& output, int minimum, int maximum) {
                            if (!Parameter(node, key)) return;
                            const auto value = std::round(EvaluateFormula(StringParameter(node, key), context));
                            if (value < minimum || value > maximum)
                                throw std::runtime_error(std::string(key) + " is outside the allowed screen coordinate/size range");
                            output = static_cast<int>(value);
                        };
                        coordinate("x", geometry.x, -1000000, 1000000);
                        coordinate("y", geometry.y, -1000000, 1000000);
                        coordinate("width", geometry.width, 200, 32768);
                        coordinate("height", geometry.height, 40, 32768);
                        const auto layer = StringParameter(node, "layer", "normal");
                        if (layer == "bottom" || layer == "bottommost") geometry.zOrder = 0;
                        else if (layer == "top" || layer == "topmost") geometry.zOrder = 2;
                        else if (layer != "normal" && layer != "middle")
                            throw std::runtime_error("unsupported container layer");
                        created = activeAdapters_->createContainer(name, mode, target, geometry, id);
                    }
                    catch (const std::exception& error) { created.error = Utf8ToWide(error.what()); }
                    catch (...) { created.error = L"container creation failed unexpectedly"; }
                    if (!created.success || created.id.empty()) {
                        SetNodeOutput(context, node, "error", created.error.empty() ?
                            L"container creation failed" : created.error);
                        continue;
                    }
                    SetNodeOutput(context, node, "id", Utf8ToWide(created.id));
                    SetNodeOutput(context, node, "name", created.name.empty() ? name : created.name);
                    SetNodeOutput(context, node, "success", true);
                    continue;
                }
                if (node.type == ActionSetContainer) {
                    for (const auto& port : DescribeFlowOutputs(node))
                        SetNodeOutput(context, node, port.portId, std::wstring{});
                    SetNodeOutput(context, node, "success", false);
                    try {
                        if (!activeAdapters_->setContainerGeometry || !activeAdapters_->getContainerInfo)
                            throw std::runtime_error("native container geometry adapter is unavailable");
                        std::string id = WideToUtf8(Expand(Utf8ToWide(StringParameter(node,"containerId")),context));
                        if (const auto* binding = ResolveBoundInput(node,"container",context)) {
                            const auto* text = std::get_if<std::wstring>(binding);
                            if (!text) throw std::runtime_error("container input must be text");
                            id = WideToUtf8(*text);
                        } else if (FindFlowInput(node,"container")) throw std::runtime_error("container input has no value");
                        if (id.empty()) throw std::runtime_error("container ID is empty");
                        const auto current = activeAdapters_->getContainerInfo("id",Utf8ToWide(id));
                        if (!current.success || current.id.empty())
                            throw std::runtime_error(WideToUtf8(current.error.empty()?L"container is unavailable":current.error));
                        ContainerGeometry geometry;
                        for (const auto key : {"x","y","width","height"}) {
                            if (!Parameter(node,key) && !FindFlowInput(node,key)) continue;
                            double value;
                            if (FindFlowInput(node,key)) {
                                const auto* bound = ResolveBoundInput(node,key,context);
                                const auto* number = bound ? std::get_if<double>(bound) : nullptr;
                                if (!number) throw std::runtime_error("geometry input requires an available numeric value");
                                value = *number;
                            } else value = EvaluateFormula(StringParameter(node,key),context);
                            const bool horizontal = std::string_view(key)=="x";
                            const bool vertical = std::string_view(key)=="y";
                            if ((horizontal || vertical) && StringParameter(node,"coordinateMode","absolute")=="relative")
                                value += horizontal ? current.x : current.y;
                            value = std::round(value);
                            const int minimum = std::string_view(key)=="width"?200:std::string_view(key)=="height"?80:-1000000;
                            const int maximum = (horizontal || vertical)?1000000:32768;
                            if (!std::isfinite(value) || value<minimum || value>maximum)
                                throw std::runtime_error("container geometry out of range");
                            auto& field = horizontal?geometry.x:vertical?geometry.y:std::string_view(key)=="width"?geometry.width:geometry.height;
                            field = static_cast<int>(value);
                        }
                        const auto result = activeAdapters_->setContainerGeometry(current.id,geometry,
                            BoolParameter(node,"persist",true),GeometryOf(current));
                        if (!result.success || result.id.empty())
                            throw std::runtime_error(WideToUtf8(result.error.empty()?L"geometry update failed":result.error));
                        SetNodeOutput(context,node,"id",Utf8ToWide(result.id));
                        SetNodeOutput(context,node,"x",static_cast<double>(result.x));
                        SetNodeOutput(context,node,"y",static_cast<double>(result.y));
                        SetNodeOutput(context,node,"w",static_cast<double>(result.w));
                        SetNodeOutput(context,node,"h",static_cast<double>(result.h));
                        SetNodeOutput(context,node,"success",true);
                    } catch (const std::exception& error) {
                        SetNodeOutput(context,node,"error",Utf8ToWide(error.what()));
                        Log(L"ERROR",L"Container position failed: "+Utf8ToWide(error.what()));
                    } catch (...) { SetNodeOutput(context,node,"error",L"container position adapter failed unexpectedly"); }
                    continue;
                }
                if (node.type == ActionRenameContainer) {
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "error", std::wstring{});
                    if (!activeAdapters_->renameContainer) {
                        SetNodeOutput(context, node, "error", L"container rename adapter is unavailable");
                        continue;
                    }
                    std::string id = WideToUtf8(Expand(Utf8ToWide(StringParameter(node, "containerId")), context));
                    if (const auto* binding = ResolveBoundInput(node, "container", context))
                        id = WideToUtf8(ValueText(*binding));
                    const auto name = Expand(Utf8ToWide(StringParameter(node, "name")), context);
                    RenameContainerResult renamed;
                    try { renamed = activeAdapters_->renameContainer(id, name); }
                    catch (...) { renamed.error = L"container rename failed unexpectedly"; }
                    if (!renamed.success)
                        SetNodeOutput(context, node, "error", renamed.error.empty() ?
                            L"container rename failed" : renamed.error);
                    else SetNodeOutput(context, node, "success", true);
                    continue;
                }
                if (node.type == ActionRunProgram) {
                    SetNodeOutput(context, node, "success", false);
                    SetNodeOutput(context, node, "exitCode", std::wstring{});
                    SetNodeOutput(context, node, "error", std::wstring{});
                    const auto source = ResolveFileInput(node, "file", "source", context);
                    if (source) SetNodeOutput(context, node, "file", *source);
                    const auto workingDirectory = Expand(Utf8ToWide(
                        StringParameter(node, "workingDirectory")), context);
                    struct CommandLine { std::wstring text; std::size_t line; };
                    std::vector<CommandLine> commands;
                    bool valid = true;
                    const auto appendCommand = [&](std::wstring text, std::size_t line) {
                        if (text.find_first_not_of(L" \t") == std::wstring::npos ||
                            text.size() >= 32767 || text.find_first_of(L"\r\n") != std::wstring::npos ||
                            text.find(L'\0') != std::wstring::npos) {
                            SetNodeOutput(context, node, "error", L"invalid command at line " + std::to_wstring(line));
                            valid = false;
                            return;
                        }
                        commands.push_back({ std::move(text), line });
                    };
                    if (Parameter(node, "commandLine")) {
                        // Split configured lines before expansion: data containing a
                        // newline must never introduce another executable command.
                        const auto configured = Utf8ToWide(StringParameter(node, "commandLine"));
                        std::size_t start = 0, line = 1;
                        while (start < configured.size()) {
                            const auto end = configured.find_first_of(L"\r\n", start);
                            auto text = configured.substr(start, end == std::wstring::npos ? end : end - start);
                            const auto first = text.find_first_not_of(L" \t");
                            if (first != std::wstring::npos)
                                appendCommand(Expand(text.substr(first), context), line);
                            if (!valid || end == std::wstring::npos) break;
                            start = end + 1;
                            if (configured[end] == L'\r' && start < configured.size() && configured[start] == L'\n') ++start;
                            ++line;
                        }
                    }
                    else {
                        const auto executable = Expand(Utf8ToWide(StringParameter(node, "executable")), context);
                        const auto arguments = Expand(Utf8ToWide(StringParameter(node, "arguments")), context);
                        if (!executable.empty()) {
                            auto text = L"\"" + executable + L"\"";
                            if (!arguments.empty()) text += L" " + arguments;
                            appendCommand(std::move(text), 1);
                        }
                    }
                    // Finish validation before launching any commands. Reject an
                    // oversized expansion immediately rather than retaining it
                    // once for every remaining configured line.
                    if (!valid) continue;
                    if (commands.empty()) {
                        SetNodeOutput(context, node, "error", L"command is empty");
                        continue;
                    }
#ifdef _WIN32
                    const auto cwd = workingDirectory.empty() ? nullptr : workingDirectory.c_str();
                    const bool wait = BoolParameter(node, "wait", true);
                    bool success = true;
                    for (const auto& line : commands) {
                        std::vector<wchar_t> command(line.text.begin(), line.text.end());
                        command.push_back(L'\0');
                        STARTUPINFOW startup{};
                        startup.cb = sizeof(startup);
                        PROCESS_INFORMATION process{};
                        if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                            CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW, nullptr, cwd,
                            &startup, &process)) {
                            const auto error = GetLastError();
                            SetNodeOutput(context, node, "exitCode", std::wstring{});
                            SetNodeOutput(context, node, "error", L"could not start command at line " +
                                std::to_wstring(line.line) + L" (Windows error " + std::to_wstring(error) + L")");
                            success = false;
                            break;
                        }
                        DWORD exitCode = 0;
                        const bool completed = !wait || (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                            GetExitCodeProcess(process.hProcess, &exitCode));
                        CloseHandle(process.hThread);
                        CloseHandle(process.hProcess);
                        if (!completed) {
                            SetNodeOutput(context, node, "exitCode", std::wstring{});
                            SetNodeOutput(context, node, "error", L"could not wait for command at line " + std::to_wstring(line.line));
                            success = false;
                            break;
                        }
                        SetNodeOutput(context, node, "exitCode", std::to_wstring(exitCode));
                        if (exitCode != 0) {
                            SetNodeOutput(context, node, "error", L"command at line " + std::to_wstring(line.line) +
                                L" exited with code " + std::to_wstring(exitCode));
                            success = false;
                            break;
                        }
                    }
                    SetNodeOutput(context, node, "success", success);
#else
                    SetNodeOutput(context, node, "error", L"local program execution is only supported on Windows");
#endif
                    continue;
                }
                if (node.type == InteractionTip) {
                    const auto title = Expand(Utf8ToWide(StringParameter(node, "title")), context);
                    const auto message = Expand(Utf8ToWide(StringParameter(node, "message")), context);
                    const auto mode = StringParameter(node, "mode", "yesNo");
                    ShowTipResult result;
                    if (mode == "selection") {
                        std::vector<std::wstring> options;
                        const auto raw = Expand(Utf8ToWide(StringParameter(node, "options")), context);
                        std::size_t start = 0;
                        while (start <= raw.size()) {
                            const auto end = raw.find(L'|', start);
                            auto option = raw.substr(start, end == std::wstring::npos ? end : end - start);
                            if (!option.empty()) options.push_back(std::move(option));
                            if (end == std::wstring::npos) break;
                            start = end + 1;
                        }
                        if (options.size() < 2)
                            result.error = L"selection prompt requires at least two options";
                        else if (activeAdapters_->showSelection)
                            result = activeAdapters_->showSelection(title, message, options);
                        else if (activeAdapters_->showTip)
                            result = activeAdapters_->showTip(title, message);
                        else result.error = L"selection prompt adapter is unavailable";
                    }
                    else if (mode == "input") {
                        const auto prompt = Expand(Utf8ToWide(StringParameter(node, "input")), context);
                        const auto initial = Expand(Utf8ToWide(StringParameter(node, "default")), context);
                        if (activeAdapters_->showInput)
                            result = activeAdapters_->showInput(title, prompt, initial);
                        else if (activeAdapters_->showTip)
                            result = activeAdapters_->showTip(title, prompt);
                        else result.error = L"input prompt adapter is unavailable";
                    }
                    else if (activeAdapters_->showTip)
                        result = activeAdapters_->showTip(title, message);
                    else result.error = L"prompt adapter is unavailable";
                    if (!result.success) {
                        Log(L"ERROR", L"Prompt could not be shown: " + result.error);
                        return false;
                    }
                    SetNodeOutput(context, node, "accepted", result.accepted);
                    SetNodeOutput(context, node, "value", mode == "yesNo" ?
                        (result.accepted ? L"true" : L"false") : result.value);
                    SetNodeOutput(context, node, "selectedIndex",
                        static_cast<double>(result.selectedIndex));
                    continue;
                }
                Log(L"ERROR", L"Flow stopped at an unsupported action module.");
                return false;
            }
            return true;
        }

        static void SetLoopVariable(Context& context,
            const std::vector<FlowPortReference>& available,
            std::string_view alias, double value) {
            // The loop variable is appended after outputs produced by earlier
            // iterations. Resolve from the newest visible producer so a body
            // assignment with the same alias cannot hijack the loop slot.
            const auto found = std::find_if(available.rbegin(), available.rend(),
                [alias](const auto& port) {
                    return port.variableAlias == alias || port.portAlias == alias;
                });
            if (found != available.rend())
                context[Utf8ToWide(FlowOutputKey(found->nodeId, found->portId))] = value;
            else context[Utf8ToWide(alias)] = value;
        }

        static std::vector<FlowPortReference> LoopBodyInputs(
            const std::vector<FlowPortReference>& available,
            const Storage::FlowNode& node) {
            auto result = available;
            AppendFlowLoopVariableOutput(result, node);
            return result;
        }

        static bool EvaluateLoopCondition(const Storage::FlowNode& node,
            const Context& context, const std::vector<FlowPortReference>&) {
            const auto configured = StringParameter(node, "condition");
            if (configured.empty()) return true;
            const auto expanded = Expand(Utf8ToWide(configured), context);
            if (expanded == L"true" || expanded == L"yes" || expanded == L"1") return true;
            if (expanded == L"false" || expanded == L"no" || expanded == L"0" || expanded.empty()) return false;
            try { return FlowFormula::Number(WideToUtf8(expanded)) != 0.0; }
            catch (...) { return false; }
        }

        bool EvaluateCondition(const Storage::FlowNode& node,
            const std::optional<std::filesystem::path>& source,
            const Context& context) {
			const auto configuredLeft = StringParameter(node, "left");
			std::wstring left;
			bool leftAvailable = false;
			if (configuredLeft == ConditionFilePath) {
				left = source ? source->wstring() : L"";
				leftAvailable = !left.empty();
			}
			else if (configuredLeft == ConditionFileName) {
				left = source ? source->filename().wstring() : L"";
				leftAvailable = !left.empty();
			}
			else if (configuredLeft == ConditionFileExtension) {
				left = source ? source->extension().wstring() : L"";
				leftAvailable = source.has_value();
			}
			else if (configuredLeft == ConditionFileExists) {
				std::error_code error;
				leftAvailable = source.has_value();
				left = leftAvailable && std::filesystem::exists(*source, error) && !error ?
					L"true" : L"false";
			}
			else if (configuredLeft == ConditionTextInput) {
				if (const auto* value = ResolveBoundInput(node, "text", context)) {
					left = ValueText(*value);
					leftAvailable = true;
				}
			}
			else if (configuredLeft == ConditionBooleanInput) {
				if (const auto* value = ResolveBoundInput(node, "boolean", context)) {
					left = ValueText(*value);
					leftAvailable = true;
				}
			}
            else if (configuredLeft == ConditionNumberInput) {
                if (const auto* value = ResolveBoundInput(node, "number", context)) {
                    left = ValueText(*value);
                    leftAvailable = !left.empty();
                }
            }
			else if (configuredLeft.find("${") != std::string::npos) {
				left = Expand(Utf8ToWide(configuredLeft), context);
				leftAvailable = !left.empty();
			}
			else {
				const auto found = context.find(Utf8ToWide(configuredLeft));
				if (found != context.end()) {
					left = ValueText(found->second);
					leftAvailable = true;
				}
			}
            const auto operation = StringParameter(node, "operation");
            const auto right = Expand(Utf8ToWide(StringParameter(node, "right")), context);
            if (operation == "greater" || operation == "less" || operation == "greaterOrEqual" || operation == "lessOrEqual" ||
                ((operation == "equals" || operation == "notEquals") && configuredLeft == ConditionNumberInput)) {
                try {
                    const auto a = FlowFormula::Number(WideToUtf8(left));
                    const auto b = FlowFormula::Number(WideToUtf8(right));
                    if (operation == "greater") return a > b;
                    if (operation == "less") return a < b;
                    if (operation == "greaterOrEqual") return a >= b;
                    if (operation == "lessOrEqual") return a <= b;
                    return operation == "equals" ? a == b : a != b;
                }
                catch (...) { return false; }
            }
			if (operation == "exists") return leftAvailable && !left.empty();
            if (operation == "equals") return left == right;
            if (operation == "notEquals") return left != right;
            if (operation == "contains") return left.find(right) != std::wstring::npos;
            if (operation == "isTrue")
                return left == L"true" || left == L"1" || left == L"yes";
            const bool safeExtensionPattern = configuredLeft == ConditionFileExtension &&
                IsSafeExtensionPattern(right);
            if (operation == "matches" && (IsSafeRegexPattern(right) || safeExtensionPattern) &&
                left.size() <= maxRegexInputCharacters_) {
                return RegexMatches(left, right);
            }
            return false;
        }

        void Log(const std::wstring& level, const std::wstring& message) const noexcept {
            if (activeAdapters_ && activeAdapters_->log) {
                try { activeAdapters_->log(level, message); }
                catch (...) {} // Diagnostic failures must not terminate the worker.
            }
        }

        mutable std::mutex mutex_;
        std::condition_variable_any condition_;
        FlowWorkerSignal workerSignal_;
        std::shared_ptr<const Configuration> configuration_;
        const RuntimeAdapters* activeAdapters_ = nullptr;
        std::shared_ptr<const ContainerSnapshots> latestContainers_;
        std::vector<std::filesystem::path> manualQueue_;
        bool tickPending_ = false;
        bool sharedTickPending_ = false;
        std::atomic_bool resetMonitoringPending_{ false };
        bool busy_ = false;
		std::atomic_bool needsContainerSnapshots_{ false };
        std::atomic_bool needsClipboardContainer_{ false };
        std::atomic_bool fastLoopEnabled_{ false };
        std::stop_token executionStop_;
        std::unordered_map<std::wstring, DirectoryState> directoryStates_;
        std::unordered_map<std::wstring, ContainerState> containerStates_;
        std::unordered_map<std::wstring, TriggerScheduleState> triggerScheduleStates_;
        std::vector<AutomaticFlowEntry> automaticFlows_;
        bool automaticCatalogInitialized_ = false;
        std::uint64_t sharedTick_ = 0;

        struct RegexEntry {
            std::wstring pattern;
            std::optional<std::wregex> expression;
        };
        std::vector<RegexEntry> regexCache_;
        std::size_t nextRegexSlot_ = 0;

        // Start only after every worker-owned member has been initialized.
        std::jthread worker_;

        static constexpr std::size_t maxDirectoryEntries_ = 20'000;
        static constexpr std::size_t maxContainerEntries_ = 10'000;
        static constexpr std::size_t maxEventsPerFlow_ = 256;
        static constexpr std::size_t maxExecutionDepth_ = 32;
        static constexpr std::size_t maxExecutedNodes_ = 10'000;
        static constexpr std::size_t maxManualQueue_ = 32;
        static constexpr std::size_t maxRegexCharacters_ = 128;
        static constexpr std::size_t maxCachedRegex_ = 32;
        static constexpr std::size_t maxRegexInputCharacters_ = 512;
        static constexpr std::size_t maxExpandedCharacters_ = 32 * 1024;
    };

} // namespace PoggetCore::Flow
