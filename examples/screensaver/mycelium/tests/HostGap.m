#import <objc/runtime.h>
#import <ScreenSaver/ScreenSaver.h>
@interface ScreenSaverView (Render)
- (void)renderFrame;
@end
static int draws;
static IMP original;
static void countDraw(id view,SEL action){
    ++draws;
    ((void(*)(id,SEL))original)(view,action);
}
static void pump(double seconds){
    [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]];
}
int main(int argc,char **argv){@autoreleasepool{
    [NSApplication sharedApplication];
    Class cls=[NSBundle bundleWithPath:@(argv[1])].principalClass;
    if(!cls)return 1;
    Method method=class_getInstanceMethod(cls,@selector(renderFrame));
    if(!method)return 1;
    original=method_setImplementation(method,(IMP)countDraw);
    ScreenSaverView *v=[[cls alloc]initWithFrame:NSMakeRect(0,0,800,500) isPreview:NO];
    [v startAnimation];
    for(int i=0;i<8;i++){ [v animateOneFrame]; pump(.016); }
    int normal=draws;
    // Keep AppKit alive but stop calling animateOneFrame.
    pump(1.7);
    int recovered=draws-normal;
    [v stopAnimation];
    int stopped=draws;
    pump(.8);
    printf("normal=%d recovery=%d afterStop=%d\n",normal,recovered,draws-stopped);
    return recovered<15 || stopped!=draws;
}}
