#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <string>
#include <vector>

namespace mgfx::detail {

// A poll can consume events that another editor will not handle until its own
// timer fires. SDL's text, drop and clipboard pointers expire at the next pump.
// Keep copies at stable addresses even when the batch grows or moves.
class SDLEventBatch {
public:
    void add(SDL_Event event) {
        switch (event.type) {
        case SDL_EVENT_TEXT_EDITING: event.edit.text = copy(event.edit.text); break;
        case SDL_EVENT_TEXT_INPUT: event.text.text = copy(event.text.text); break;
        case SDL_EVENT_TEXT_EDITING_CANDIDATES:
            event.edit_candidates.candidates =
                copy(event.edit_candidates.candidates, event.edit_candidates.num_candidates);
            break;
        case SDL_EVENT_DROP_BEGIN:
        case SDL_EVENT_DROP_FILE:
        case SDL_EVENT_DROP_TEXT:
        case SDL_EVENT_DROP_COMPLETE:
        case SDL_EVENT_DROP_POSITION:
            event.drop.source = copy(event.drop.source);
            event.drop.data = copy(event.drop.data);
            break;
        case SDL_EVENT_CLIPBOARD_UPDATE:
            event.clipboard.mime_types =
                copy(event.clipboard.mime_types, event.clipboard.num_mime_types);
            break;
        default: break;
        }
        events.push_back(event);
    }

    std::vector<SDL_Event> events;

private:
    const char* copy(const char* text) {
        if (!text) return nullptr;
        strings_.push_back(std::make_unique<std::string>(text));
        return strings_.back()->c_str();
    }

    const char** copy(const char* const* list, int count) {
        if (!list || count < 0) return nullptr;
        auto copied = std::make_unique<const char*[]>(static_cast<size_t>(count) + 1);
        for (int i = 0; i < count; ++i) copied[i] = copy(list[i]);
        lists_.push_back(std::move(copied));
        return lists_.back().get();
    }

    std::vector<std::unique_ptr<std::string>> strings_;
    std::vector<std::unique_ptr<const char*[]>> lists_;
};

} // namespace mgfx::detail
