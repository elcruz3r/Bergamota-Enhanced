/* replay-bgra.c -> /usr/local/lib/replay-bgra.dylib, linked into replayd only (tools/renegade/root_tweaks18.py --link-dylib). iOS asks for the recorded screen as '420f', and backboardd then draws straight into that two-plane surface. Crimson reads such
 * surfaces but cannot draw into them, so they stay zero: a green video. This asks for BGRA instead, through the controller's own option; VideoToolbox converts it for the encoder. */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
static void (*asli)(id, SEL);
static void mulai(id s, SEL c) {
    int bgra = 'BGRA'; CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &bgra);
    ((void (*)(id, SEL, id, id))objc_msgSend)(s, sel_registerName("setFigVirtualDisplayOption:forKey:"), (id)n, (id)CFSTR("defaultPixelFormat"));
    CFRelease(n); asli(s, c);
}
__attribute__((constructor)) static void pasang(void) {
    Class k = objc_getClass("FigScreenCaptureController"); Method m = k ? class_getInstanceMethod(k, sel_registerName("startCapture")) : NULL;
    if (m && class_getInstanceMethod(k, sel_registerName("setFigVirtualDisplayOption:forKey:"))) asli = (void *)method_setImplementation(m, (IMP)mulai);
}
