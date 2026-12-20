#pragma once
#include <atomic>
#include <memory>
#include <os/log.h>

// Only read counters and static strings off the main thread. A run-loop timer
// cannot diagnose a blocked draw, a blocked stop, or a stalled run loop.
namespace {
struct Watch {
    std::atomic<const char*> stage{"start"};
    std::atomic<unsigned> frames{0}, callbacks{0}, backups{0}, completions{0};
    std::atomic<double> last{CACurrentMediaTime()};
    dispatch_source_t timer = nullptr;

    static std::shared_ptr<Watch> start() {
        auto state = std::make_shared<Watch>();
        std::weak_ptr<Watch> weak = state;
        auto timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,
                                            dispatch_get_global_queue(QOS_CLASS_UTILITY,0));
        state->timer = timer;
        dispatch_source_set_timer(timer,dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC),
                                  NSEC_PER_SEC,NSEC_PER_SEC/10);
        __block bool stalled = false;
        __block unsigned samples = 0;
        dispatch_source_set_event_handler(timer,^{
            auto s = weak.lock();
            if (!s) return;
            double gap = CACurrentMediaTime()-s->last.load();
            bool blocked = gap >= 2;
            if (++samples%15 == 0 || stalled != blocked) {
                os_log(OS_LOG_DEFAULT,"Mycelium 1.2 %{public}s stage=%{public}s gap=%.2fs frames=%u host=%u backup=%u gpuDone=%u",
                       blocked ? "stall" : stalled ? "resumed" : "running", s->stage.load(),
                       gap,s->frames.load(),s->callbacks.load(),s->backups.load(),s->completions.load());
            }
            stalled = blocked;
        });
        dispatch_resume(timer);
        os_log(OS_LOG_DEFAULT,"Mycelium 1.2 start");
        return state;
    }
    ~Watch() {
        if (timer) dispatch_source_cancel(timer);
        os_log(OS_LOG_DEFAULT,"Mycelium 1.2 stop frames=%u host=%u backup=%u gpuDone=%u",
               frames.load(),callbacks.load(),backups.load(),completions.load());
    }
};
}
