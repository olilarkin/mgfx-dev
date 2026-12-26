// Sensor fusion, and the motion events that scripts get from a virtual sensor
#include <mgfx/mgfx_motion.h>
#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#endif

#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>

using namespace mgfx;
using Vec3 = std::array<float, 3>;

static int failures = 0;
#define CHECK(condition) \
    if (!(condition)) { \
        std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
        ++failures; \
    }

static bool near(float a, float b, float tolerance = 0.1f) { return std::abs(a - b) < tolerance; }
static float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180.0f; }

// What the accelerometer reads at rest with these angles (the specification's Z-X'-Y'')
static Vec3 gravityAt(float beta, float gamma)
{
    const float b = radians(beta), g = radians(gamma), size = 9.80665f;
    return {-std::cos(b) * std::sin(g) * size, std::sin(b) * size, std::cos(b) * std::cos(g) * size};
}

static void checkFilter()
{
    const Vec3 still{};
    // The first reading sets the tilt
    for (const auto [beta, gamma] : {std::pair{0.0f, 0.0f}, {30.0f, 0.0f}, {0.0f, 25.0f},
                                     {-40.0f, -60.0f}, {150.0f, 20.0f}, {-120.0f, 10.0f}}) {
        MotionFilter filter;
        filter.update(gravityAt(beta, gamma), &still, 0.0f);
        const auto& s = filter.state();
        CHECK(near(s.beta, beta) && near(s.gamma, gamma));
        CHECK(near(s.acceleration[0], 0) && near(s.acceleration[1], 0) && near(s.acceleration[2], 0));
        CHECK(s.sequence == 1 && s.hasRotationRate);
    }
    // Upside down, where the shortest turn from upright is not defined
    MotionFilter over;
    over.update({0, 0, -9.80665f}, &still, 0.0f);
    CHECK(near(std::abs(over.state().beta), 180) && near(over.state().gamma, 0));

    // The gyroscope alone turns the device about the vertical
    MotionFilter turning;
    const Vec3 yaw{0, 0, 90};
    turning.update(gravityAt(0, 0), &still, 0.0f);
    for (int i = 0; i < 100; ++i) turning.update(gravityAt(0, 0), &yaw, 0.01f);
    CHECK(near(turning.state().alpha, 90, 0.5f) && near(turning.state().beta, 0));

    // Turning about x and about y agrees with gravity in sign and size
    for (int axis = 0; axis < 2; ++axis) {
        MotionFilter tilting;
        Vec3 rate{};
        rate[axis] = 40;
        tilting.update(gravityAt(0, 0), &still, 0.0f);
        // Gravity held level throughout, so that only the gyroscope can do it
        for (int i = 0; i < 10; ++i) tilting.update(gravityAt(0, 0), &rate, 0.01f);
        CHECK(near(axis == 0 ? tilting.state().beta : tilting.state().gamma, 4, 0.4f));
    }

    // Gravity pulls the tilt back after the gyroscope has drifted, and an
    // offset at rest is not taken for a slow turn
    MotionFilter resting;
    const Vec3 offset{0.5f, 0.5f, -0.2f};
    resting.update(gravityAt(0, 0), &still, 0.0f);
    for (int i = 0; i < 3000; ++i) resting.update(gravityAt(20, 10), &offset, 0.01f);
    CHECK(near(resting.state().beta, 20, 0.3f) && near(resting.state().gamma, 10, 0.3f));
    CHECK(near(resting.state().rotationRate[2], 0, 0.01f));

    // No gyroscope
    MotionFilter plain;
    plain.update(gravityAt(0, 0), nullptr, 0.0f);
    for (int i = 0; i < 100; ++i) plain.update(gravityAt(0, 30), nullptr, 0.016f);
    CHECK(near(plain.state().gamma, 30, 0.3f) && !plain.state().hasRotationRate);
}

static void checkService()
{
    CHECK(motion::status() == motion::Status::Off && !motion::state());
    motion::attachVirtual();
    motion::sendVirtual({0, 0, 9.8f}, {}, 0.01f);  // nobody is listening
    CHECK(motion::status() == motion::Status::Off);
    motion::acquire();
    motion::acquire();
    CHECK(motion::status() == motion::Status::Starting && !motion::state());
    motion::sendVirtual({0, 0, 9.8f}, {}, 0.01f);
    CHECK(motion::status() == motion::Status::Running);
    CHECK(motion::state() && near(motion::state()->intervalMs, 10));
    motion::release();
    CHECK(motion::state());
    motion::release();
    CHECK(motion::status() == motion::Status::Off);
    motion::detachVirtual();
}

#ifdef MGFX_HAS_JS
static std::string eval(JsContext& js, const std::string& code)
{
    std::string result;
    CHECK(js.evaluateString(code, result));
    return result;
}

static void checkScripts()
{
    motion::attachVirtual();
    {
        JsContext js(nullptr);
        CHECK(js.executeScript(R"(
            var motions = [], turns = [], order = '';
            const listener = e => { motions.push(e); order += 'm'; };
            requestAnimationFrame(() => order += 'f');
        )"));
        CHECK(motion::status() == motion::Status::Off);
        CHECK(js.executeScript("window.addEventListener('devicemotion', listener);"
                               "window.ondeviceorientation = e => turns.push(e);"));
        CHECK(motion::status() == motion::Status::Starting);
        const auto tilted = gravityAt(0, 30);
        motion::sendVirtual(tilted, {}, 0.01f);
        js.processAnimationFrame(0);
        js.processAnimationFrame(16);  // no new reading
        CHECK(eval(js, "order") == "mf");
        CHECK(eval(js, "motions.length + ' ' + turns.length") == "1 1");
        CHECK(eval(js, "motions[0] instanceof DeviceMotionEvent && motions[0].type") == "devicemotion");
        CHECK(eval(js, "motions[0].accelerationIncludingGravity.x.toFixed(1)") == "-4.9");
        CHECK(eval(js, "Math.abs(motions[0].acceleration.x) < 0.01") == "true");
        CHECK(eval(js, "motions[0].interval.toFixed()") == "10");
        CHECK(eval(js, "turns[0].gamma.toFixed(1) + ' ' + turns[0].absolute") == "30.0 false");

        CHECK(eval(js, "screen.orientation.angle + ' ' + (window.screen === screen)") == "0 true");

        // Scripts can send themselves an event
        eval(js, "window.dispatchEvent(new DeviceMotionEvent('devicemotion', {rotationRate: {beta: 3}}))");
        CHECK(eval(js, "motions[1].rotationRate.beta + ' ' + motions[1].rotationRate.alpha + ' ' + motions[1].acceleration")
              == "3 null null");

        CHECK(js.executeScript("window.removeEventListener('devicemotion', listener)"));
        CHECK(motion::status() == motion::Status::Running);
        CHECK(js.executeScript("window.ondeviceorientation = null"));
        CHECK(motion::status() == motion::Status::Off);
        CHECK(js.executeScript("window.ondevicemotion = () => {}"));
        CHECK(motion::status() == motion::Status::Starting);
    }
    CHECK(motion::status() == motion::Status::Off);  // the context let go of the sensors
    {
        // Rendering to a file leaves the sensors off, in whichever order it starts
        JsContext before(nullptr), after(nullptr);
        before.setVirtualTime(0);
        CHECK(before.executeScript("window.ondevicemotion = () => {}"));
        CHECK(motion::status() == motion::Status::Off);
        CHECK(after.executeScript("window.ondevicemotion = () => {}"));
        CHECK(motion::status() == motion::Status::Starting);
        after.setVirtualTime(0);
        CHECK(motion::status() == motion::Status::Off);
    }
    motion::detachVirtual();

#ifdef __linux__
    // No sensor: one event with null values
    JsContext js(nullptr);
    CHECK(js.executeScript("var got = []; window.ondevicemotion = e => got.push(e.acceleration)"));
    js.processAnimationFrame(0);
    js.processAnimationFrame(16);
    CHECK(eval(js, "JSON.stringify(got)") == "[null]");
#endif
}
#endif

int main()
{
    checkFilter();
    checkService();
#ifdef MGFX_HAS_JS
    checkScripts();
#endif
    if (!failures) std::puts("Motion tests passed");
    return failures != 0;
}
