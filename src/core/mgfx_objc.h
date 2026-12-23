// Private Objective-C classes for MGFX Cocoa plug-ins.
#pragma once

#import <Foundation/Foundation.h>
#import <objc/runtime.h>

typedef struct {
    Class cls;
    bool failed;
} MGFXClassBuilder;

// Cache the result once per class in the calling image. A fresh UUID also
// covers a later load of a bundle at a previously used address.
static inline Class MGFXCreateClass(Class base, const char* name, void (^configure)(MGFXClassBuilder*)) {
    NSString* suffix = [NSUUID.UUID.UUIDString stringByReplacingOccurrencesOfString:@"-" withString:@"_"];
    NSString* unique = [NSString stringWithFormat:@"%s_%@", name, suffix];
    Class cls = objc_allocateClassPair(base, unique.UTF8String, 0);
    if (!cls) return Nil;
    MGFXClassBuilder builder = {cls, false};
    configure(&builder);
    if (builder.failed) {
        objc_disposeClassPair(cls);
        return Nil;
    }
    objc_registerClassPair(cls);
    return cls;
}

namespace mgfx::objc {

template<class Result, class Receiver, class... Args>
static void addMethod(MGFXClassBuilder* builder, SEL sel, Result (*fn)(Receiver, SEL, Args...)) {
    // Use the compiler's @encode for the active architecture, including
    // BOOL, structs, enums and pointers. The byte offsets are optional.
    NSMutableString* encoding = [NSMutableString stringWithUTF8String:@encode(Result)];
    [encoding appendString:@"@:"];
    ([encoding appendString:[NSString stringWithUTF8String:@encode(Args)]], ...);
    if (!class_addMethod(builder->cls, sel, reinterpret_cast<IMP>(fn), encoding.UTF8String)) {
        builder->failed = true;
    }
}

template<class Result, class... Args>
static Result callSuper(Class base, id self, SEL sel, Args... args) {
    using Method = Result (*)(id, SEL, Args...);
    return reinterpret_cast<Method>(class_getMethodImplementation(base, sel))(self, sel, args...);
}

} // namespace mgfx::objc
