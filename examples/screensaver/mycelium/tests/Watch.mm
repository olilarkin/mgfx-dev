#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <os/log.h>
#include <atomic>
#include <cstring>
static std::atomic<bool> observed{false}, resumed{false};
static void record(const char*) {}
static void record(const char*,const char* status,const char* stage,double gap,unsigned,unsigned,unsigned,unsigned) {
    if (!strcmp(status,"stall") && !strcmp(stage,"js-draw") && gap>=2) observed=true;
    if (!strcmp(status,"resumed") && observed && gap<2) resumed=true;
}
static void record(const char*,unsigned,unsigned,unsigned,unsigned) {}
#undef os_log
#define os_log(log,...) record(__VA_ARGS__)
#include "../src/Watch.h"

int main() {
    auto watch=Watch::start();
    watch->stage="js-draw";
    [NSThread sleepForTimeInterval:3.5];
    watch->stage="idle-gpu";
    watch->last=CACurrentMediaTime();
    [NSThread sleepForTimeInterval:1.2];
    printf("stall=%d resumed=%d\n",int(observed.load()),int(resumed.load()));
    return !resumed;
}
