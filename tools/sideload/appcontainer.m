// appcontainer.m: appcontainer [-m] make|remove|show BUNDLEID, appcontainer unregister /Applications/X.app: data container of a sideloaded app, and its LaunchServices record. lswadah only gives apps a container that exists;
// the phone's app containers date from its first boot; com.bergamota.run (no-sandbox), registered later by bergamotauicache, has none.
//   make   make it, or find it:  "container new=0|1 PATH"      remove  delete it with its data      show  "registered PATH container=PATH|-" or "not registered"
//   unregister  take the app off LaunchServices, while its folder is still there. lsd asks the caller for can-register-install-results; bergamotauicache -u lacks it and always fails on 18.7.8.
// -m: as mobile (501), whose containers these are. Exit 1 on an error, with containermanagerd's code.
#import <Foundation/Foundation.h>
#import <objc/message.h>
#include <dlfcn.h>
#include <grp.h>
#include <unistd.h>
#define MSG(T, o, s, ...) ((T (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)(o, sel_registerName(s)
static int salah(const char *what, NSError *e) { printf("FAILED %s: %s %ld\n", what, e.domain.UTF8String ?: "-", (long)e.code); return 1; }
int main(int argc, char **argv) {
	BOOL m = argc > 1 && !strcmp(argv[1], "-m");
	if (argc != 3 + m) { fprintf(stderr, "appcontainer [-m] make|remove|show BUNDLEID | unregister APP\n"); return 2; }
	gid_t g = 501;
	if (m && (setgroups(1, &g) || setgid(501) || setuid(501))) { perror("setuid"); return 1; }
	const char *cmd = argv[1 + m];
	@autoreleasepool {
		NSString *ident = @(argv[2 + m]);
		if (!strcmp(cmd, "show")) {
			id a = MSG(id, (id)NSClassFromString(@"LSApplicationProxy"), "applicationProxyForIdentifier:", id), ident);
			if (!a || !MSG(BOOL, a, "isInstalled"))) { printf("not registered\n"); return 0; }
			printf("registered %s container=%s\n", MSG(NSURL *, a, "bundleURL")).path.UTF8String ?: "-", MSG(NSURL *, a, "dataContainerURL")).path.UTF8String ?: "-");
			return 0;
		}
		if (!strcmp(cmd, "unregister")) {
			id w = MSG(id, (id)NSClassFromString(@"LSApplicationWorkspace"), "defaultWorkspace"));
			BOOL ok = MSG(BOOL, w, "unregisterApplication:", NSURL *), [NSURL fileURLWithPath:ident isDirectory:YES]);
			printf("%s %s\n", ok ? "unregistered" : "FAILED unregister", ident.UTF8String);
			return !ok;
		}
		BOOL make = !strcmp(cmd, "make"), existed = NO; NSError *e = nil;
		if (!make && strcmp(cmd, "remove")) return 2;
		dlopen("/System/Library/PrivateFrameworks/MobileContainerManager.framework/MobileContainerManager", RTLD_NOW);
		Class k = NSClassFromString(@"MCMAppDataContainer");
		if (!k) return salah("no MCMAppDataContainer", nil);
		id c = MSG(id, (id)k, "containerWithIdentifier:createIfNecessary:existed:error:", id, BOOL, BOOL *, NSError **), ident, make, &existed, &e);
		NSString *p = c ? MSG(NSURL *, c, "url")).path : nil;
		if (!p) return salah(cmd, e);
		if (![p containsString:@"/mobile/Containers/Data/Application/"]) { printf("FAILED %s: unexpected place %s\n", cmd, p.UTF8String); return 1; }
		if (make) { printf("container new=%d %s\n", !existed, p.UTF8String); return 0; }
		dispatch_semaphore_t s = dispatch_semaphore_create(0); __block NSError *d = nil;
		MSG(void, c, "destroyContainerWithCompletion:", id), ^(NSError *x) { d = x; dispatch_semaphore_signal(s); });
		if (dispatch_semaphore_wait(s, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC))) { printf("FAILED remove: no answer in 20 s\n"); return 1; }
		if (d || !access(p.fileSystemRepresentation, F_OK)) return salah("remove", d);
		printf("removed %s\n", p.UTF8String);
	}
	return 0;
}
