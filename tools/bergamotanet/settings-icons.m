// settings-icons.m -> /usr/local/lib/settings-icons.dylib, linked into Settings (root_tweaks18.py --link-dylib): without a GPU -[IFSymbol imageForGraphicSymbolDescriptor:] returns nil, and HeadphoneManager (Settings with AirPods connected) force-unwraps it.
// Also writes the reason of an uncaught exception to /private/var/tmp/settings-icons.crash: the crash report leaves it out.
// It gives back the plain symbol then, which Apple's own function draws first and which needs no GPU.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <dlfcn.h>
@interface NSObject (IFSymbol)
- (id)imageForDescriptor:(id)d;
@end
static id (*asli)(id, SEL, id);
static id ganti(id self, SEL s, id d) { return asli(self, s, d) ?: [self imageForDescriptor:d]; }
static NSUncaughtExceptionHandler *lama;
static void catat(NSException *e) {
	[[NSString stringWithFormat:@"%@ %@: %@\n%@\n", [NSDate date], e.name, e.reason, e.callStackSymbols] writeToFile:@"/private/var/tmp/settings-icons.crash" atomically:NO encoding:NSUTF8StringEncoding error:NULL];
	if (lama) lama(e);
}
// The "contact sync" switch on the AirPods page names a method iOS 18.7.8 does not have, so touching it ended Settings. shortcut: the switch does nothing, find the real setter if it is ever needed
static void kosong(id self, SEL s, id v, id spec) {}
__attribute__((constructor)) static void mulai(void) {
	lama = NSGetUncaughtExceptionHandler(); NSSetUncaughtExceptionHandler(catat);
	dlopen("/System/Library/PrivateFrameworks/IconFoundation.framework/IconFoundation", RTLD_LAZY);
	Method m = class_getInstanceMethod(objc_getClass("IFSymbol"), @selector(imageForGraphicSymbolDescriptor:));
	if (m) { asli = (void *)method_getImplementation(m); method_setImplementation(m, (IMP)ganti); }
	dlopen("/System/Library/PrivateFrameworks/HeadphoneConfigs.framework/HeadphoneConfigs", RTLD_LAZY);
	Class k = objc_getClass("HPSSpatialProfileManager");
	if (k) class_addMethod(object_getClass(k), sel_registerName("setContactSync:specifier:"), (IMP)kosong, "v@:@@");
}
