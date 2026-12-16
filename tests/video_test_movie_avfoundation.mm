#include "video_test_movie.h"

#import <AVFoundation/AVFoundation.h>
#include <chrono>
#include <thread>

const char* const kTestMovieExtension = ".mov";

// Uncompressed BGRA frames in QuickTime (no outputSettings): needs no encoder,
// which the iOS simulator lacks for JPEG, and accepts any frame size.
bool writeTestMovie(const std::string& path, int width, int height, bool rotate90) {
    @autoreleasepool {
        NSURL* url = [NSURL fileURLWithPath:@(path.c_str())];
        [NSFileManager.defaultManager removeItemAtURL:url error:nil];
        NSError* error = nil;
        AVAssetWriter* writer = [AVAssetWriter assetWriterWithURL:url fileType:AVFileTypeQuickTimeMovie error:&error];
        if (!writer) return false;
        AVAssetWriterInput* input = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:nil];
        input.expectsMediaDataInRealTime = NO;
        if (rotate90) input.transform = CGAffineTransformMake(0, 1, -1, 0, height, 0);
        auto* adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:input
            sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                                          (id)kCVPixelBufferWidthKey: @(width), (id)kCVPixelBufferHeightKey: @(height)}];
        if (![writer canAddInput:input]) return false;
        [writer addInput:input];
        if (![writer startWriting]) return false;
        [writer startSessionAtSourceTime:kCMTimeZero];
        for (int i = 0; i < 10; ++i) {
            while (!input.readyForMoreMediaData) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            CVPixelBufferRef buffer = nullptr;
            if (CVPixelBufferPoolCreatePixelBuffer(nullptr, adaptor.pixelBufferPool, &buffer) != kCVReturnSuccess) return false;
            CVPixelBufferLockBaseAddress(buffer, 0);
            auto* rows = static_cast<unsigned char*>(CVPixelBufferGetBaseAddress(buffer));
            const size_t stride = CVPixelBufferGetBytesPerRow(buffer);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    const bool bright = rotate90 ? x >= width / 2 : i >= 5;
                    unsigned char* pixel = rows + y * stride + x * 4;
                    pixel[0] = pixel[1] = pixel[2] = bright ? 255 : 0;
                    pixel[3] = 255;
                }
            CVPixelBufferUnlockBaseAddress(buffer, 0);
            const bool appended = [adaptor appendPixelBuffer:buffer withPresentationTime:CMTimeMake(i, 10)];
            CVPixelBufferRelease(buffer);
            if (!appended) return false;
        }
        [input markAsFinished];
        [writer endSessionAtSourceTime:CMTimeMake(10, 10)];
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
        dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
        return writer.status == AVAssetWriterStatusCompleted;
    }
}

void runMainLoopBriefly() {
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.005, false);
}
