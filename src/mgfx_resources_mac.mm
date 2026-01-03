// macOS bundle resource support for MGFX ResourceManager
// Locates resources in .app/Contents/Resources/

#include "mgfx_resources.h"

#import <Foundation/Foundation.h>

#include <string>

namespace mgfx {
namespace bundle {

std::string resolvePathInBundle(std::string_view relativePath) {
    @autoreleasepool {
        NSBundle* mainBundle = [NSBundle mainBundle];
        if (!mainBundle) {
            return "";
        }

        // Convert relative path to NSString
        NSString* pathStr = [NSString stringWithUTF8String:std::string(relativePath).c_str()];

        // Split into directory and filename
        NSString* directory = [pathStr stringByDeletingLastPathComponent];
        NSString* filename = [[pathStr lastPathComponent] stringByDeletingPathExtension];
        NSString* extension = [pathStr pathExtension];

        // Try to find the resource in the bundle
        NSString* resourcePath = nil;

        if ([directory length] > 0) {
            // Has subdirectory
            resourcePath = [mainBundle pathForResource:filename
                                                ofType:extension
                                           inDirectory:directory];
        } else {
            // Root level
            resourcePath = [mainBundle pathForResource:filename
                                                ofType:extension];
        }

        if (resourcePath) {
            return std::string([resourcePath UTF8String]);
        }

        // Also try Resources subdirectory explicitly
        NSURL* resourcesURL = [mainBundle resourceURL];
        if (resourcesURL) {
            NSURL* fullURL = [resourcesURL URLByAppendingPathComponent:pathStr];
            NSString* fullPath = [fullURL path];
            if ([[NSFileManager defaultManager] fileExistsAtPath:fullPath]) {
                return std::string([fullPath UTF8String]);
            }
        }

        return "";
    }
}

bool isRunningInBundle() {
    @autoreleasepool {
        NSBundle* mainBundle = [NSBundle mainBundle];
        if (!mainBundle) {
            return false;
        }

        // Check if we're running from a .app bundle
        NSString* bundlePath = [mainBundle bundlePath];
        return [bundlePath hasSuffix:@".app"];
    }
}

std::string bundleResourcePath() {
    @autoreleasepool {
        NSBundle* mainBundle = [NSBundle mainBundle];
        if (!mainBundle) {
            return "";
        }

        NSString* resourcePath = [mainBundle resourcePath];
        if (resourcePath) {
            return std::string([resourcePath UTF8String]);
        }

        return "";
    }
}

} // namespace bundle
} // namespace mgfx
