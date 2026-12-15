#include "mgfx_js_internal.h"
#include "mgfx_beat_clock.h"

#include <cmath>

namespace mgfx {
using namespace js_detail;

BeatClock& JsContext::Impl::getBeatClock() {
    if (!clock) clock = std::make_shared<BeatClock>();
    return *clock;
}

std::shared_ptr<BeatClock> JsContext::beatClock() {
    impl_->getBeatClock();
    return impl_->clock;
}

void JsContext::setBeatClock(std::shared_ptr<BeatClock> clock) {
    impl_->clock = std::move(clock);
}

void JsContext::Impl::registerClockBindings() {
    auto& ctx = *jsContext;
    auto api = ctx.object();
#ifdef MGFX_HAS_LINK
    api.setProperty("linkAvailable", ctx.boolean(true));
#else
    api.setProperty("linkAvailable", ctx.boolean(false));
#endif
    api.setProperty("capture", ctx.function("capture", [this](jsengine::Context& c, jsengine::Value, auto args) {
        const double quantum = getArg<double>(args, 0, 4);
        const double offsetMs = getArg<double>(args, 1, 0);
        if (!(quantum >= 0.000001 && quantum <= 1000000) || !(std::abs(offsetMs) <= 86400000))
            return c.undefined();
        auto& timeline = getBeatClock();
        const auto at = timeline.now() + BeatClock::Time{std::llround(offsetMs * 1000)};
        const auto state = timeline.capture(at, quantum);
        auto result = c.object();
        result.setProperty("timeMs", c.number(at.count() / 1000.0));
        result.setProperty("bpm", c.number(state.bpm));
        result.setProperty("beat", c.number(state.beat));
        result.setProperty("phase", c.number(state.phase));
        result.setProperty("quantum", c.number(state.quantum));
        result.setProperty("playing", c.boolean(state.playing));
        result.setProperty("transportTimeMs", c.number(state.transportTime.count() / 1000.0));
        result.setProperty("linkEnabled", c.boolean(timeline.linkEnabled()));
        result.setProperty("peers", c.number(static_cast<double>(timeline.numPeers())));
        result.setProperty("startStopSync", c.boolean(timeline.startStopSync()));
        return result;
    }));
    api.setProperty("setTempo", ctx.function("setTempo", [this](jsengine::Context& c, jsengine::Value, auto args) {
        return c.boolean(getBeatClock().setTempo(getArg<double>(args, 0, 0)));
    }));
    api.setProperty("setPlaying", ctx.function("setPlaying", [this](jsengine::Context& c, jsengine::Value, auto args) {
        getBeatClock().setPlaying(getArg<bool>(args, 0, false));
        return c.undefined();
    }));
    api.setProperty("setLinkEnabled", ctx.function("setLinkEnabled", [this](jsengine::Context& c, jsengine::Value, auto args) {
        return c.boolean(getBeatClock().setLinkEnabled(getArg<bool>(args, 0, false)));
    }));
    api.setProperty("setStartStopSync", ctx.function("setStartStopSync", [this](jsengine::Context& c, jsengine::Value, auto args) {
        return c.boolean(getBeatClock().setStartStopSync(getArg<bool>(args, 0, false)));
    }));
    ctx.getGlobal("mgfx").setProperty("clock", api);
}

} // namespace mgfx