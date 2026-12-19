#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#ifdef _WIN32
#include <Windows.h>
#endif

namespace PoggetCore::Flow {
// A per-runtime deadline wait. High-resolution waitable timers avoid changing
// the process/system timer resolution just to service a fast Flow.
class FlowWorkerSignal final {
public:
    using Clock=std::chrono::steady_clock;
    FlowWorkerSignal() noexcept {
#ifdef _WIN32
        event_=::CreateEventW(nullptr,FALSE,FALSE,nullptr);
        timer_=::CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_ALL_ACCESS);
        if(!timer_) timer_=::CreateWaitableTimerExW(nullptr,nullptr,0,TIMER_ALL_ACCESS);
#endif
    }
    ~FlowWorkerSignal() {
#ifdef _WIN32
        if(timer_) ::CloseHandle(timer_);
        if(event_) ::CloseHandle(event_);
#endif
    }
    FlowWorkerSignal(const FlowWorkerSignal&)=delete;
    FlowWorkerSignal& operator=(const FlowWorkerSignal&)=delete;
    void Notify() noexcept {
#ifdef _WIN32
        if(event_) ::SetEvent(event_);
#endif
    }
    // true: deadline, false: notification, nullopt: use the portable CV path.
    std::optional<bool> Wait(Clock::time_point deadline) noexcept {
#ifdef _WIN32
        if(!event_) return std::nullopt;
        if(deadline==(Clock::time_point::max)()) {
            if(timer_) ::CancelWaitableTimer(timer_);
            return ::WaitForSingleObject(event_,INFINITE)==WAIT_OBJECT_0?
                std::optional<bool>(false):std::nullopt;
        }
        if(!timer_) return std::nullopt;
        const auto remaining=deadline-Clock::now();
        if(remaining<=Clock::duration::zero()) return true;
        LARGE_INTEGER due{};
        due.QuadPart=-(std::max)(int64_t(1),std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count()/100);
        if(!::SetWaitableTimer(timer_,&due,0,nullptr,nullptr,FALSE)) return std::nullopt;
        const HANDLE handles[]{event_,timer_};
        const auto status=::WaitForMultipleObjects(2,handles,FALSE,INFINITE);
        if(status==WAIT_OBJECT_0) return false;
        if(status==WAIT_OBJECT_0+1) return true;
#else
        (void)deadline;
#endif
        return std::nullopt;
    }
private:
#ifdef _WIN32
    HANDLE event_=nullptr,timer_=nullptr;
#endif
};
}
