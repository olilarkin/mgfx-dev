#import <ScreenSaver/ScreenSaver.h>
#import <QuartzCore/QuartzCore.h>
#import <mach/mach.h>
@interface ScreenSaverView (Snapshot)
- (NSData *)mgfxSnapshot;
- (BOOL)mgfxRaster;
@end
int main(int argc,char **argv){@autoreleasepool{
[NSApplication sharedApplication];
Class cls=[NSBundle bundleWithPath:@(argv[1])].principalClass;
NSRect rect=NSMakeRect(0,0,800,500);
ScreenSaverView *v=[[cls alloc]initWithFrame:rect isPreview:NO];
if(!v)return 1;
__attribute__((objc_precise_lifetime)) NSWindow *host=[[NSWindow alloc]initWithContentRect:rect styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
[host.contentView addSubview:v];
[v startAnimation];
double start=CACurrentMediaTime(),next=0,peak=0;
int frames=0, samples=0; NSData *previous=nil;
while(samples<atoi(argv[2])){@autoreleasepool{
double t=CACurrentMediaTime()-start;
if(t<next){[NSThread sleepForTimeInterval:.0008];continue;}
next=MAX(next+1./60,t);
[v animateOneFrame];frames++;
peak=MAX(peak,CACurrentMediaTime()-start-t);
if(t<samples+1)continue;
NSData *data=nil;
if([v mgfxRaster]){
 NSBitmapImageRep *image=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:800 pixelsHigh:500 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:3200 bitsPerPixel:32];
 [NSGraphicsContext saveGraphicsState];
 NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:image];
 [v drawRect:rect];[NSGraphicsContext restoreGraphicsState];
 data=[NSData dataWithBytes:image.bitmapData length:3200*500];
}else data=[v mgfxSnapshot];
if(!data || [data isEqual:previous]){fprintf(stderr,"No changed image at %.2f s\n",t);return 2;}
previous=data;samples++;
if(samples%5==0){
mach_task_basic_info_data_t info={};mach_msg_type_number_t count=MACH_TASK_BASIC_INFO_COUNT;
task_info(mach_task_self(),MACH_TASK_BASIC_INFO,(task_info_t)&info,&count);
printf("%ds %s, %d ticks, max %.1f ms, %.1f MiB\n",samples,[v mgfxRaster]?"CPU":"GPU",frames,peak*1000,info.resident_size/1048576.);fflush(stdout);peak=0;
}
}}
[v stopAnimation];}}
