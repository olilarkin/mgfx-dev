#pragma once

#include "params.h"
#include "typescript.h"

#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_window.h>
#include <filesystem>
#include <map>
#include <memory>
#include <utility>

namespace mgfx_cli {

// A context's callbacks and finalizers can still use its resources during teardown.
struct Sketch {
    std::unique_ptr<mgfx::ResourceManager> resources;
    std::unique_ptr<mgfx::WidgetContext> widgets;
    std::unique_ptr<mgfx::JsContext> js;
    bool failed = false;
};

class LiveReload {
public:
    // Save before executing any new code. Never let a failed edit mutate the
    // old simulation, or register handlers or timers on its JS context.
    bool begin(Sketch& sketch, mgfx::Window& window) {
        if (pending()) return false;
        if (!sketch.js->evaluateString("_mgfxSaveLive()", snapshot_)) return false;
        // The two runtimes share a native device. Unwind the old scopes before
        // the candidate can push any, even when it fails during startup.
        if (!sketch.js->executeScript("_mgfxSuspendGPUScopes()")) return false;
        previous_ = std::move(sketch);
        sourceMap_ = std::move(activeSourceMap);
        pipeline_ = window.postProcessPipeline();
        window.setPostProcessPipeline(nullptr);
        return true;
    }

    bool pending() const { return previous_.js != nullptr; }

    bool restore(mgfx::JsContext& js) {
        js.setBeatClock(previous_.js->beatClock());
        auto code = "_mgfxRestoreLive(JSON.parse(" + mgfx::js_detail::jsonString(snapshot_) + "))";
        snapshot_ = {};
        return js.executeScript(code);
    }

    // Finish between frames, after all the new sketch's drawing callbacks.
    void finish(Sketch& sketch) {
        if (!pending()) return;
        const bool rollback = sketch.failed;
        if (rollback) {
            std::swap(sketch, previous_);
            activeSourceMap = std::move(sourceMap_);
            if (auto* window = sketch.js->window()) window->setPostProcessPipeline(pipeline_);
        } else {
            watched_ = std::move(candidate_);
        }
        // Destroy JS before its widget context and resource manager.
        previous_.js.reset();
        if (rollback) sketch.js->executeScript("_mgfxResumeGPUScopes()");
        previous_ = {};
        sourceMap_ = {};
        pipeline_ = nullptr;
    }

    // Keep failed imports under observation too. Fixing just the broken
    // dependency should be enough to recover from a bad save.
    void observe(const std::filesystem::path& entry, const mgfx::JsContext* js) {
        candidate_.clear();
        auto add = [&](const std::filesystem::path& path) {
            const auto file = path.lexically_normal();
            auto found = watched_.find(file);
            const auto stamp = found == watched_.end() ? modified(file) : found->second;
            candidate_.emplace(file, stamp);
            watched_.emplace(file, stamp);
        };
        add(entry);
        if (!js) return;  // --watch only follows the entry.
        if (entry.extension() == ".ts") {
            for (const auto& name : activeSourceMap.sources)
                add(activeSourceMap.directory / name);
        } else {
            for (const auto& file : js->moduleFiles()) add(file);
        }
    }

    bool changed() {
        bool dirty = false;
        for (auto& [file, stamp] : watched_) {
            const auto current = modified(file);
            if (current != stamp && current != std::filesystem::file_time_type::min()) {
                stamp = current;
                dirty = true;
            }
        }
        return dirty;
    }

private:
    static std::filesystem::file_time_type modified(const std::filesystem::path& file) {
        std::error_code ec;
        return std::filesystem::last_write_time(file, ec);
    }

    Sketch previous_;
    SourceMap sourceMap_;
    mgfx::PostProcessPipeline* pipeline_ = nullptr;
    std::string snapshot_;
    std::map<std::filesystem::path, std::filesystem::file_time_type> watched_, candidate_;
};

} // namespace mgfx_cli
