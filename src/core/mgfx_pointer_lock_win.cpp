#include "mgfx_pointer_lock.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace mgfx::detail {
namespace {

// Puts the pointer back where it was each time its movement is read.
class WinPointerLock final : public PointerLock {
public:
    explicit WinPointerLock(POINT anchor) : anchor_(anchor) {}
    ~WinPointerLock() override { SetCursorPos(anchor_.x, anchor_.y); }

    Delta takeDelta() override {
        POINT p{};
        if (!GetCursorPos(&p) || (p.x == anchor_.x && p.y == anchor_.y)) return {};
        SetCursorPos(anchor_.x, anchor_.y);
        return {static_cast<float>(p.x - anchor_.x), static_cast<float>(p.y - anchor_.y)};
    }

    bool isPrimaryButtonDown() const override {
        const int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
        return (GetAsyncKeyState(button) & 0x8000) != 0;
    }

private:
    POINT anchor_;
};

} // namespace

std::unique_ptr<PointerLock> PointerLock::create() {
    POINT anchor{};
    if (!GetCursorPos(&anchor)) return nullptr;
    return std::make_unique<WinPointerLock>(anchor);
}

} // namespace mgfx::detail
