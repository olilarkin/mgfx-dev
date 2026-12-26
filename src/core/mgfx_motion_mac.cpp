// The motion sensor in Apple silicon MacBooks. CoreMotion does not offer it on
// macOS and Apple does not document it. Its two HID devices belong to the
// sensor processing unit (SPU):
//
// - AppleSPUHIDDevice, usage page 0xFF00: usage 3 is the accelerometer, 9 the
//   gyroscope. Both open without root. Go by the class as well as the usage:
//   the built-in keyboard has a device with usage page 0xFF00 and usage 3.
// - Nothing arrives until AppleSPUHIDDriver has been given a report interval
//   and switched on. These settings are shared by every process.
// - Reports are 22 bytes, with x, y, z as little-endian 16.16 fixed point at
//   byte 6: g for the accelerometer, which reports the pull of gravity (-1 on
//   z when flat), and degrees per second for the gyroscope.
#include "mgfx_motion_backend.h"
#include "mgfx_log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDLib.h>
#include <mach/mach_time.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <sys/file.h>
#include <unistd.h>

#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace mgfx::motion {
namespace {

constexpr int32_t kIntervalMicroseconds = 10000;
constexpr CFIndex kReportLength = 22;

enum class Kind { Accelerometer, Gyroscope };

std::optional<int32_t> property(io_service_t service, CFStringRef key)
{
    CFTypeRef value = IORegistryEntryCreateCFProperty(service, key, kCFAllocatorDefault, 0);
    if (!value) return std::nullopt;
    int32_t number = 0;
    const bool ok = CFGetTypeID(value) == CFNumberGetTypeID() &&
        CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt32Type, &number);
    CFRelease(value);
    return ok ? std::optional(number) : std::nullopt;
}

void setProperty(io_service_t service, CFStringRef key, int32_t value)
{
    CFNumberRef number = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &value);
    IORegistryEntrySetCFProperty(service, key, number);
    CFRelease(number);
}

std::optional<Kind> kindOf(io_service_t service)
{
    if (property(service, CFSTR("PrimaryUsagePage")) != 0xFF00) return std::nullopt;
    const auto usage = property(service, CFSTR("PrimaryUsage"));
    if (usage == 3) return Kind::Accelerometer;
    if (usage == 9) return Kind::Gyroscope;
    return std::nullopt;
}

template <typename Fn>
void forEachSensor(const char* className, Fn&& fn)
{
    io_iterator_t iterator = 0;
    if (IOServiceGetMatchingServices(0, IOServiceMatching(className), &iterator) != KERN_SUCCESS) return;
    while (io_service_t service = IOIteratorNext(iterator)) {
        if (const auto kind = kindOf(service)) fn(service, *kind);
        IOObjectRelease(service);
    }
    IOObjectRelease(iterator);
}

double seconds(uint64_t machTime)
{
    static const auto timebase = [] {
        mach_timebase_info_data_t info;
        mach_timebase_info(&info);
        return info;
    }();
    return static_cast<double>(machTime) * timebase.numer / timebase.denom * 1e-9;
}

// The MGFX processes that use the sensor share a lock on a file, and the last one
// to finish switches the sensor off. The file is not empty while the sensor is on
// because of MGFX. That also holds after a crash, so the next process to finish
// clears up. The sensor stays on if another program had switched it on.
class SensorUse {
public:
    // Waits while a process that is finishing switches the sensor off
    SensorUse()
    {
        char directory[PATH_MAX];
        const size_t length = confstr(_CS_DARWIN_USER_TEMP_DIR, directory, sizeof(directory));
        if (length == 0 || length > sizeof(directory)) return;
        const std::string path = std::string(directory) + "mgfx-motion.lock";
        file_ = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (file_ >= 0) flock(file_, LOCK_SH);
    }

    ~SensorUse()
    {
        if (file_ >= 0) close(file_);
    }

    SensorUse(const SensorUse&) = delete;
    SensorUse& operator=(const SensorUse&) = delete;

    void markSwitchedOn()
    {
        switchedOn_ = true;
        if (file_ >= 0 && pwrite(file_, "1", 1, 0) != 1) log::warn("MGFX: Failed to record the use of the motion sensor");
    }

    // True if the sensor should be switched off now. Other processes that start
    // to use it wait until this object is gone.
    bool finish()
    {
        if (file_ < 0) return switchedOn_;
        // Let go first: if two processes finish together and both hold on to
        // their share, neither gets the lock.
        flock(file_, LOCK_UN);
        if (flock(file_, LOCK_EX | LOCK_NB) != 0) return false;
        const bool on = switchedOn_ || lseek(file_, 0, SEEK_END) > 0;
        if (on && ftruncate(file_, 0) != 0) log::warn("MGFX: Failed to record the use of the motion sensor");
        return on;
    }

private:
    int file_ = -1;
    bool switchedOn_ = false;
};

// The devices report on the run loop of a thread of their own, so that a slow
// frame does not hold up the readings.
class SpuBackend : public Backend {
public:
    SpuBackend()
    {
        CFRunLoopSourceContext context{};
        context.info = this;
        context.perform = [](void* info) { CFRunLoopStop(static_cast<SpuBackend*>(info)->runLoop_); };
        stop_ = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &context);
        thread_ = std::thread([this] { run(); });
    }

    ~SpuBackend() override
    {
        // A source stays signalled if the run loop has not started yet
        CFRunLoopSourceSignal(stop_);
        {
            std::lock_guard lock(mutex_);
            if (runLoop_) CFRunLoopWakeUp(runLoop_);
        }
        thread_.join();
        CFRelease(stop_);
    }

private:
    struct Device {
        SpuBackend* owner = nullptr;
        Kind kind = Kind::Accelerometer;
        IOHIDDeviceRef ref = nullptr;
        std::vector<uint8_t> report = std::vector<uint8_t>(4096);
    };

    void run()
    {
        pthread_setname_np("MGFX motion");
        {
            std::lock_guard lock(mutex_);
            runLoop_ = CFRunLoopGetCurrent();
        }
        CFRunLoopAddSource(runLoop_, stop_, kCFRunLoopDefaultMode);

        SensorUse use;
        use_ = &use;
        std::vector<std::unique_ptr<Device>> devices;
        bool hasAccelerometer = false;
        forEachSensor("AppleSPUHIDDevice", [&](io_service_t service, Kind kind) {
            IOHIDDeviceRef ref = IOHIDDeviceCreate(kCFAllocatorDefault, service);
            if (!ref) return;
            if (const IOReturn result = IOHIDDeviceOpen(ref, kIOHIDOptionsTypeNone); result != kIOReturnSuccess) {
                log::warn("MGFX: Failed to open the motion sensor: {:#x}", static_cast<uint32_t>(result));
                CFRelease(ref);
                return;
            }
            auto device = std::make_unique<Device>();
            device->owner = this;
            device->kind = kind;
            device->ref = ref;
            IOHIDDeviceRegisterInputReportWithTimeStampCallback(
                ref, device->report.data(), static_cast<CFIndex>(device->report.size()), onReport, device.get());
            IOHIDDeviceScheduleWithRunLoop(ref, runLoop_, kCFRunLoopDefaultMode);
            devices.push_back(std::move(device));
            if (kind == Kind::Accelerometer) hasAccelerometer = true;
        });

        CFRunLoopTimerRef watchdog = nullptr;
        if (hasAccelerometer) {
            CFRunLoopTimerContext context{};
            context.info = this;
            watchdog = CFRunLoopTimerCreate(
                kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + 0.1, 0.25, 0, 0,
                [](CFRunLoopTimerRef, void* info) { static_cast<SpuBackend*>(info)->checkSensor(); }, &context);
            CFRunLoopAddTimer(runLoop_, watchdog, kCFRunLoopDefaultMode);
        } else {
            onUnavailable();
        }
        CFRunLoopRun();  // until stop_

        if (watchdog) {
            CFRunLoopTimerInvalidate(watchdog);
            CFRelease(watchdog);
        }

        for (auto& device : devices) {
            IOHIDDeviceUnscheduleFromRunLoop(device->ref, runLoop_, kCFRunLoopDefaultMode);
            IOHIDDeviceClose(device->ref, kIOHIDOptionsTypeNone);
            CFRelease(device->ref);
        }
        if (use.finish()) setSensors(false);
        use_ = nullptr;
        std::lock_guard lock(mutex_);
        runLoop_ = nullptr;
    }

    static void setSensors(bool on)
    {
        forEachSensor("AppleSPUHIDDriver", [on](io_service_t driver, Kind) {
            setProperty(driver, CFSTR("SensorPropertyReportingState"), on);
            setProperty(driver, CFSTR("SensorPropertyPowerState"), on);
            setProperty(driver, CFSTR("ReportInterval"), on ? kIntervalMicroseconds : 0);
        });
    }

    // Every process shares the one switch, and its state cannot be read. So
    // listen first: if readings arrive, the sensor is on already. If they stop,
    // another program has switched it off, and this one takes over.
    void checkSensor()
    {
        if (!reported_) {
            setSensors(true);
            use_->markSwitchedOn();
        }
        reported_ = false;
    }

    static void onReport(void* context, IOReturn result, void*, IOHIDReportType, uint32_t,
                         uint8_t* report, CFIndex length, uint64_t timestamp)
    {
        if (result != kIOReturnSuccess || length != kReportLength) return;
        auto& device = *static_cast<Device*>(context);
        auto& self = *device.owner;
        std::array<float, 3> value;
        for (size_t i = 0; i < 3; ++i) {
            int32_t raw;
            std::memcpy(&raw, report + 6 + 4 * i, sizeof(raw));
            value[i] = static_cast<float>(raw) / 65536.0f;
        }
        if (device.kind == Kind::Gyroscope) {
            self.gyro_ = value;
            return;
        }
        self.reported_ = true;
        for (auto& v : value) v *= -kGravity;
        const double now = seconds(timestamp);
        const double elapsed = self.last_ > 0.0 ? now - self.last_ : 0.0;
        // Another process can have the sensor running faster than needed here
        if (self.last_ > 0.0 && elapsed < 0.004) return;
        self.last_ = now;
        onReading(value, self.gyro_ ? &*self.gyro_ : nullptr, static_cast<float>(elapsed),
                  kIntervalMicroseconds / 1000.0f);
    }

    std::mutex mutex_;  // runLoop_, while the thread starts and ends
    CFRunLoopRef runLoop_ = nullptr;
    CFRunLoopSourceRef stop_ = nullptr;
    std::optional<std::array<float, 3>> gyro_;  // the motion thread only, like the rest
    double last_ = 0.0;
    bool reported_ = false;  // since the last checkSensor()
    SensorUse* use_ = nullptr;
    std::thread thread_;
};

} // namespace

std::unique_ptr<Backend> createBackend() { return std::make_unique<SpuBackend>(); }

} // namespace mgfx::motion
