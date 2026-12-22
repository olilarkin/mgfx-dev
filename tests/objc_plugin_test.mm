// A Cocoa host with no SDL or MGFX of its own.
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <initializer_list>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

struct Plugin {
    bool (*open)(void*);
    void (*close)();
    bool (*focused)();
    bool (*ready)();
    int (*poll)();
    NSView* parent;

    explicit Plugin(const char* path) {
        void* module = dlopen(path, RTLD_LOCAL | RTLD_NOW);
        if (!module) {
            std::fprintf(stderr, "dlopen: %s\n", dlerror());
            std::exit(1);
        }
        open = reinterpret_cast<decltype(open)>(dlsym(module, "openEditor"));
        close = reinterpret_cast<decltype(close)>(dlsym(module, "closeEditor"));
        focused = reinterpret_cast<decltype(focused)>(dlsym(module, "hasFocus"));
        ready = reinterpret_cast<decltype(ready)>(dlsym(module, "editorReady"));
        poll = reinterpret_cast<decltype(poll)>(dlsym(module, "pollEditor"));
        check(open && close && focused && ready && poll, "find plug-in entry points");
        parent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
    }
};

IMP cursorMethod() {
    Method method = class_getClassMethod([NSCursor class], sel_registerName("invisibleCursor"));
    return method ? method_getImplementation(method) : nullptr;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    @autoreleasepool {
        [NSApplication sharedApplication];
        id delegate = NSApp.delegate;
        IMP cursor = cursorMethod();
        Plugin a(argv[1]), b(argv[2]);
        check(cursor == cursorMethod(), "loading plug-ins leaves NSCursor alone");
        NSWindow* host = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 480, 160)
                                                     styleMask:NSWindowStyleMaskTitled
                                                       backing:NSBackingStoreBuffered defer:NO];
        [b.parent setFrameOrigin:NSMakePoint(240, 0)];
        [host.contentView addSubview:a.parent];
        [host.contentView addSubview:b.parent];
        check(a.open((__bridge void*)a.parent) && b.open((__bridge void*)b.parent), "open both editors");
        check(NSApp.delegate == delegate, "host owns the application delegate");

        NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:10];
        while ((!a.ready() || !b.ready()) && deadline.timeIntervalSinceNow > 0) {
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        check(a.ready() && b.ready(), "both editors receive WebKit navigation and script callbacks");

        NSArray<NSView*>* left = a.parent.subviews;
        NSArray<NSView*>* right = b.parent.subviews;
        check(left.count && left.count == right.count, "matching editor subviews");
        for (NSUInteger i = 0; i < left.count; ++i) {
            // -class reports the original class even when KVO has subclassed it.
            Class first = left[i].class, second = right[i].class;
            std::printf("%s / %s\n", class_getName(first), class_getName(second));
            check(first != second && objc_lookUpClass(class_getName(first)) == first &&
                  objc_lookUpClass(class_getName(second)) == second, "independent class registrations");
        }
        check(class_getSuperclass(left.firstObject.class) != class_getSuperclass(right.firstObject.class),
              "each embedded view inherits from its module's own SDL class");
        [left.firstObject becomeFirstResponder];
        [right.firstObject resignFirstResponder];
        check(a.focused() && !b.focused(), "independent SDL focus");

        // A has SDL focus in its own module. A queued key for B must stay in
        // AppKit until the host delivers it, even when A polls first.
        [right.firstObject becomeFirstResponder];
        for (NSEventType type : {NSEventTypeKeyDown, NSEventTypeKeyUp}) {
            NSEvent* key = [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:0
                                            timestamp:NSProcessInfo.processInfo.systemUptime
                                         windowNumber:host.windowNumber context:nil characters:@"x"
                          charactersIgnoringModifiers:@"x" isARepeat:NO keyCode:7];
            [NSApp postEvent:key atStart:YES];
            check(a.poll() == 0 && b.poll() == (type == NSEventTypeKeyDown ? 0 : 1),
                  "plugins leave native events for the host");
            NSEvent* next = [NSApp nextEventMatchingMask:NSEventMaskKeyDown | NSEventMaskKeyUp
                                               untilDate:[NSDate distantPast]
                                                  inMode:NSDefaultRunLoopMode dequeue:YES];
            check(next && next.type == type && next.keyCode == key.keyCode &&
                  next.windowNumber == host.windowNumber, "the host can still dequeue its key");
            if (type == NSEventTypeKeyDown) [right.firstObject keyDown:next];
            else [right.firstObject keyUp:next];
        }
        check(a.poll() == 0 && b.poll() == 1, "only the destination handles the key once");
        a.close();
        [right.firstObject becomeFirstResponder];
        check(b.focused(), "second editor still handles events");
        check(a.open((__bridge void*)a.parent), "reopen first editor");
        check(a.parent.subviews.firstObject.class == left.firstObject.class, "reuse this module's class");
        a.close();
        b.close();
    }
    return 0;
}
