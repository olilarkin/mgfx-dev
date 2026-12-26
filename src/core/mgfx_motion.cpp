#include "mgfx_motion_backend.h"
#include "mgfx_log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <numbers>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#elif !defined(__APPLE__) || TARGET_OS_IPHONE
#define MGFX_MOTION_SDL
#include <SDL3/SDL.h>
#endif

namespace mgfx {

// ------------------------------------------------------------------
// Sensor fusion
// ------------------------------------------------------------------
namespace {

using Vec3 = std::array<double, 3>;
constexpr double kDegrees = 180.0 / std::numbers::pi;

Vec3 cross(const Vec3& a, const Vec3& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double length(const Vec3& v) { return std::hypot(v[0], v[1], v[2]); }

void normalize(std::array<double, 4>& q)
{
    const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (auto& v : q) v /= n;
}

// The world's up direction, seen from the device
Vec3 upFrom(const std::array<double, 4>& q)
{
    const auto [w, x, y, z] = q;
    return {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)};
}

} // namespace

void MotionFilter::update(const std::array<float, 3>& accel, const std::array<float, 3>* gyro,
                          float seconds)
{
    const Vec3 a{accel[0], accel[1], accel[2]};
    const double magnitude = length(a);
    const bool hasUp = magnitude > 1.0;  // nothing to go by in free fall
    const Vec3 measured = hasUp ? Vec3{a[0] / magnitude, a[1] / magnitude, a[2] / magnitude} : Vec3{0, 0, 1};
    const double dt = std::clamp(static_cast<double>(seconds), 0.0, 0.25);
    // How far from standing still: only then is all of the acceleration gravity
    const double disturbance = std::abs(magnitude / motion::kGravity - 1.0);

    Vec3 rate{};
    if (gyro) {
        rate = {(*gyro)[0], (*gyro)[1], (*gyro)[2]};
        // Learn the offset that a gyroscope reports at rest
        constexpr double restingRate = 2.0;
        if (disturbance < 0.05 && length(rate) < restingRate) {
            for (int i = 0; i < 3; ++i) bias_[i] += (rate[i] - bias_[i]) * std::min(1.0, dt * 0.5);
        }
        for (int i = 0; i < 3; ++i) rate[i] -= bias_[i];
    }

    if (state_.sequence == 0) {
        // Start from the tilt that gravity shows: the shortest turn from
        // measured to straight up
        q_ = {1.0 + measured[2], measured[1], -measured[0], 0.0};
        if (measured[2] < -0.9999) q_ = {0.0, 1.0, 0.0, 0.0};
        normalize(q_);
    } else {
        const Vec3 correction = cross(measured, upFrom(q_));
        double gain = hasUp ? (gyro ? 1.0 : 8.0) : 0.0;
        if (gyro) gain *= std::max(0.0, 1.0 - disturbance * 4.0);
        Vec3 turn;
        for (int i = 0; i < 3; ++i) turn[i] = (rate[i] / kDegrees + gain * correction[i]) * dt * 0.5;
        const auto [w, x, y, z] = q_;
        q_ = {w - x * turn[0] - y * turn[1] - z * turn[2],
              x + w * turn[0] + y * turn[2] - z * turn[1],
              y + w * turn[1] + z * turn[0] - x * turn[2],
              z + w * turn[2] + x * turn[1] - y * turn[0]};
        normalize(q_);
    }

    const Vec3 up = upFrom(q_);
    for (int i = 0; i < 3; ++i) {
        state_.accelerationIncludingGravity[i] = accel[i];
        state_.acceleration[i] = static_cast<float>(a[i] - up[i] * motion::kGravity);
        state_.rotationRate[i] = static_cast<float>(rate[i]);
    }
    state_.hasRotationRate = gyro != nullptr;

    // Z-X'-Y'' angles from the rotation matrix. Two sets of angles give the
    // same rotation; the specification takes the one with gamma in -90..90.
    const auto [w, x, y, z] = q_;
    const double m12 = 2 * (x * y - w * z);
    const double m22 = 1 - 2 * (x * x + z * z);
    const double side = up[2] < 0.0 ? -1.0 : 1.0;  // -1: screen facing down
    double alpha = std::atan2(-m12 * side, m22 * side) * kDegrees;
    double beta = std::asin(std::clamp(up[1], -1.0, 1.0)) * kDegrees;
    if (side < 0.0) beta = (up[1] >= 0.0 ? 180.0 : -180.0) - beta;
    if (alpha < 0.0) alpha += 360.0;
    state_.alpha = static_cast<float>(alpha);
    state_.beta = static_cast<float>(beta);
    state_.gamma = static_cast<float>(std::atan2(-up[0] * side, up[2] * side) * kDegrees);
    ++state_.sequence;
}

namespace motion {

// ------------------------------------------------------------------
// Shared state
// ------------------------------------------------------------------
namespace {

using Clock = std::chrono::steady_clock;

struct Service {
    std::mutex control;  // starting and stopping; never held by a backend
    int refs = 0;
    bool virtualAttached = false;
    std::unique_ptr<Backend> backend;

    std::mutex data;  // everything below
    MotionFilter filter;
    float intervalMs = 0.0f;
    Status status = Status::Off;
    Clock::time_point started;
};

Service& service()
{
    static Service* s = new Service();  // never destroyed: used during static teardown
    return *s;
}

// With control held: run the backend if someone wants readings from hardware
void applyLocked(Service& s)
{
    const bool wanted = s.refs > 0;
    if (!wanted || s.virtualAttached) s.backend.reset();
    {
        std::lock_guard lock(s.data);
        s.filter.reset();
        s.status = wanted ? Status::Starting : Status::Off;
        s.started = Clock::now();
    }
    if (wanted && !s.virtualAttached && !s.backend) s.backend = createBackend();
}

} // namespace

void onReading(const std::array<float, 3>& accel, const std::array<float, 3>* gyro, float seconds,
               float intervalMs)
{
    auto& s = service();
    std::lock_guard lock(s.data);
    if (s.status == Status::Off) return;
    s.filter.update(accel, gyro, seconds);
    s.intervalMs = intervalMs;
    s.status = Status::Running;
}

void onUnavailable()
{
    auto& s = service();
    std::lock_guard lock(s.data);
    if (s.status == Status::Starting) s.status = Status::Unavailable;
}

void acquire()
{
    auto& s = service();
    std::lock_guard lock(s.control);
    if (++s.refs == 1) applyLocked(s);
}

void release()
{
    auto& s = service();
    std::lock_guard lock(s.control);
    if (s.refs > 0 && --s.refs == 0) applyLocked(s);
}

Status status()
{
    auto& s = service();
    std::lock_guard control(s.control);
    if (s.backend) s.backend->poll();
    std::lock_guard lock(s.data);
    // A sensor can be listed and still give nothing. Readings that come
    // later set the status to Running after all.
    if (s.status == Status::Starting && Clock::now() - s.started > std::chrono::seconds(2)) {
        s.status = Status::Unavailable;
    }
    return s.status;
}

std::optional<MotionState> state()
{
    if (status() != Status::Running) return std::nullopt;
    auto& s = service();
    std::lock_guard lock(s.data);
    if (s.status != Status::Running) return std::nullopt;
    auto result = s.filter.state();
    result.intervalMs = s.intervalMs;
    return result;
}

void attachVirtual()
{
    auto& s = service();
    std::lock_guard lock(s.control);
    if (s.virtualAttached) return;
    s.virtualAttached = true;
    applyLocked(s);
}

void detachVirtual()
{
    auto& s = service();
    std::lock_guard lock(s.control);
    if (!s.virtualAttached) return;
    s.virtualAttached = false;
    applyLocked(s);
}

void sendVirtual(const std::array<float, 3>& accel, const std::array<float, 3>& gyro, float seconds)
{
    auto& s = service();
    std::lock_guard lock(s.control);
    if (s.virtualAttached) onReading(accel, &gyro, seconds, seconds * 1000.0f);
}

// ------------------------------------------------------------------
// Browser: devicemotion
// ------------------------------------------------------------------
#ifdef __EMSCRIPTEN__
namespace {

// Browsers on iOS give the pull of gravity instead of the reaction to it. They
// all use WebKit, and an iPad calls itself a Mac.
EM_JS(int, mgfxGravityFlipped, (), {
    return /iPhone|iPad|iPod/.test(navigator.userAgent) ||
        (/Macintosh/.test(navigator.userAgent) && navigator.maxTouchPoints > 1);
});

class WebBackend : public Backend {
public:
    WebBackend()
    {
        if (emscripten_set_devicemotion_callback(this, false, onMotion) != EMSCRIPTEN_RESULT_SUCCESS) {
            onUnavailable();
        }
    }
    ~WebBackend() override { emscripten_set_devicemotion_callback(nullptr, false, nullptr); }

private:
    static EM_BOOL onMotion(int, const EmscriptenDeviceMotionEvent* e, void* user)
    {
        auto& self = *static_cast<WebBackend*>(user);
        std::array accel{static_cast<float>(e->accelerationIncludingGravityX),
                               static_cast<float>(e->accelerationIncludingGravityY),
                               static_cast<float>(e->accelerationIncludingGravityZ)};
        auto valid = [](const std::array<float, 3>& v) {
            return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
        };
        // A browser without sensors sends one event whose values are null,
        // which Emscripten turns into NaN
        if (!valid(accel) || accel == std::array<float, 3>{}) {
            onUnavailable();
            return false;
        }
        if (self.flipped_) for (auto& v : accel) v = -v;
        const std::array gyro{static_cast<float>(e->rotationRateAlpha),
                              static_cast<float>(e->rotationRateBeta),
                              static_cast<float>(e->rotationRateGamma)};
        const auto now = Clock::now();
        const float seconds = std::chrono::duration<float>(now - self.last_).count();
        self.last_ = now;
        onReading(accel, valid(gyro) ? &gyro : nullptr, seconds, seconds * 1000.0f);
        return false;
    }

    const bool flipped_ = mgfxGravityFlipped();
    Clock::time_point last_ = Clock::now();
};

} // namespace

std::unique_ptr<Backend> createBackend() { return std::make_unique<WebBackend>(); }

// ------------------------------------------------------------------
// iOS, Android, Windows: SDL (which has no sensors on Linux)
// ------------------------------------------------------------------
#elif defined(MGFX_MOTION_SDL)
namespace {

// SDL wants its sensors opened and closed on the main thread, but a script can
// ask for them on another. The devices outlive the backend until that is done.
struct SdlSensors {
    SDL_Sensor* accel = nullptr;
    SDL_Sensor* gyro = nullptr;
    bool initialized = false;
    std::mutex mutex;
};

class SdlBackend : public Backend {
public:
    SdlBackend() { runOnMain(open); }
    ~SdlBackend() override { runOnMain(close); }

    void poll() override
    {
        std::array<float, 3> accel{}, gyro{};
        bool hasGyro = false;
        {
            std::lock_guard lock(sensors_->mutex);
            if (!sensors_->accel || !SDL_GetSensorData(sensors_->accel, accel.data(), 3)) return;
            hasGyro = sensors_->gyro && SDL_GetSensorData(sensors_->gyro, gyro.data(), 3);
        }
        if (accel == std::array<float, 3>{}) return;  // no reading yet
#ifdef _WIN32
        // Windows sensors report the pull of gravity, not the reaction to it
        for (auto& v : accel) v = -v;
#endif
        for (auto& v : gyro) v *= static_cast<float>(kDegrees);
        const auto now = Clock::now();
        const float seconds = std::chrono::duration<float>(now - last_).count();
        if (seconds < 0.002f) return;  // status() and state() in the same frame
        last_ = now;
        onReading(accel, hasGyro ? &gyro : nullptr, seconds, 1000.0f / 60.0f);
    }

private:
    using Handle = std::shared_ptr<SdlSensors>;

    void runOnMain(SDL_MainThreadCallback callback)
    {
        auto* handle = new Handle(sensors_);
        if (!SDL_RunOnMainThread(callback, handle, false)) {
            delete handle;
            onUnavailable();
        }
    }

    static void SDLCALL open(void* user)
    {
        std::unique_ptr<Handle> handle(static_cast<Handle*>(user));
        auto& s = **handle;
        std::lock_guard lock(s.mutex);
        s.initialized = SDL_InitSubSystem(SDL_INIT_SENSOR);
        int count = 0;
        SDL_SensorID* ids = s.initialized ? SDL_GetSensors(&count) : nullptr;
        for (int i = 0; ids && i < count; ++i) {
            const auto type = SDL_GetSensorTypeForID(ids[i]);
            if (type == SDL_SENSOR_ACCEL && !s.accel) s.accel = SDL_OpenSensor(ids[i]);
            if (type == SDL_SENSOR_GYRO && !s.gyro) s.gyro = SDL_OpenSensor(ids[i]);
        }
        SDL_free(ids);
        if (!s.accel) onUnavailable();
    }

    static void SDLCALL close(void* user)
    {
        std::unique_ptr<Handle> handle(static_cast<Handle*>(user));
        auto& s = **handle;
        std::lock_guard lock(s.mutex);
        if (s.accel) SDL_CloseSensor(s.accel);
        if (s.gyro) SDL_CloseSensor(s.gyro);
        if (s.initialized) SDL_QuitSubSystem(SDL_INIT_SENSOR);
        s.accel = s.gyro = nullptr;
        s.initialized = false;
    }

    Handle sensors_ = std::make_shared<SdlSensors>();
    Clock::time_point last_ = Clock::now();
};

} // namespace

std::unique_ptr<Backend> createBackend() { return std::make_unique<SdlBackend>(); }
#endif

} // namespace motion
} // namespace mgfx
