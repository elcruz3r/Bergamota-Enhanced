// lswadah [-0] /Applications/X.app...: give system apps their existing data and group containers back in LaunchServices.
// lsplug/bergamotauicache registered them with IsContainerized=NO, so LSApplicationRecord has no container URL: Safari throws at launch
// ("nil container URL"). Containers are only looked up, never made or removed. Extensions are registered along, as lsplug does.
// -0: register without the app's own container and groups again (what lsplug wrote): the undo. Exit 1 when one is still wrong.
// Record keys as in lsplug.m and TrollStore's uicache.
#import <Foundation/Foundation.h>
#import <objc/message.h>
typedef struct __SecCode *SecStaticCodeRef;
extern OSStatus SecStaticCodeCreateWithPathAndAttributes(CFURLRef, uint32_t, CFDictionaryRef, SecStaticCodeRef *);
extern OSStatus SecCodeCopySigningInformation(SecStaticCodeRef, uint32_t, CFDictionaryRef *);
#define MSG(T, o, s, ...) ((T (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)(o, sel_registerName(s)
static NSDictionary *ents(NSString *bundle) {
	SecStaticCodeRef c = NULL; CFDictionaryRef i = NULL; NSDictionary *r = nil;
	if (SecStaticCodeCreateWithPathAndAttributes((__bridge CFURLRef)[NSURL fileURLWithPath:bundle], 0, NULL, &c) || !c) return nil;
	if (!SecCodeCopySigningInformation(c, 1 << 2, &i) && i) { r = [((__bridge NSDictionary *)i)[@"entitlements-dict"] copy]; CFRelease(i); }
	CFRelease(c);
	return r;
}
static NSDictionary *wadah(NSString *kind) {	// identifier -> path of the containers of one kind
	static NSMutableDictionary *all; if (!all) all = [NSMutableDictionary dictionary];
	if (all[kind]) return all[kind];
	NSMutableDictionary *m = [NSMutableDictionary dictionary]; NSString *dir = [@"/private/var/mobile/Containers" stringByAppendingPathComponent:kind];
	for (NSString *u in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil]) {
		NSString *c = [dir stringByAppendingPathComponent:u];
		NSString *i = [NSDictionary dictionaryWithContentsOfFile:[c stringByAppendingPathComponent:@".com.apple.mobile_container_manager.metadata.plist"]][@"MCMMetadataIdentifier"];
		if (i) m[i] = c;
	}
	return all[kind] = m;
}
static NSMutableDictionary *rec(NSString *ident, NSString *path, NSString *type, NSString *home, BOOL groups) {
	NSMutableDictionary *d = [@{ @"ApplicationType": type, @"CFBundleIdentifier": ident, @"CodeInfoIdentifier": ident, @"CompatibilityState": @0,
		@"IsContainerized": @(home != nil), @"Path": path, @"SignerIdentity": @"Apple iPhone OS Application Signing",
		@"SignerOrganization": @"Apple Inc.", @"IsAdHocSigned": @YES, @"LSInstallType": @1 } mutableCopy];
	if (home) {
		d[@"Container"] = home;
		d[@"EnvironmentVariables"] = @{ @"CFFIXED_USER_HOME": home, @"HOME": home, @"TMPDIR": [home stringByAppendingPathComponent:@"tmp"] };
	}
	if (groups) {
		NSMutableDictionary *g = [NSMutableDictionary dictionary]; NSArray *want = ents(path)[@"com.apple.security.application-groups"];
		if ([want isKindOfClass:NSArray.class]) for (NSString *n in want) if (wadah(@"Shared/AppGroup")[n]) g[n] = wadah(@"Shared/AppGroup")[n];
		if (g.count) d[@"GroupContainers"] = g;
	}
	return d;
}
static NSURL *punya(NSString *ident) {
	id a = MSG(id, (id)NSClassFromString(@"LSApplicationProxy"), "applicationProxyForIdentifier:", id), ident);
	return [a respondsToSelector:sel_registerName("dataContainerURL")] ? MSG(id, a, "dataContainerURL")) : nil;
}
int main(int argc, char **argv) {
	int bad = 0, done = 0, same = 0, none = 0;
	@autoreleasepool {
		BOOL undo = argc > 1 && !strcmp(argv[1], "-0");
		id ws = MSG(id, (id)NSClassFromString(@"LSApplicationWorkspace"), "defaultWorkspace"));
		for (int i = undo ? 2 : 1; i < argc; i++) @autoreleasepool {
			NSString *app = @(argv[i]), *ident = [NSDictionary dictionaryWithContentsOfFile:[app stringByAppendingPathComponent:@"Info.plist"]][@"CFBundleIdentifier"];
			NSString *home = ident ? wadah(@"Data/Application")[ident] : nil;
			if (!home) { none++; continue; }	// no container was ever made for it: leave its record alone
			NSString *now = punya(ident).URLByResolvingSymlinksInPath.path, *want = [NSURL fileURLWithPath:home].URLByResolvingSymlinksInPath.path;
			if (undo ? !now : [now isEqual:want]) { same++; continue; }
			NSMutableDictionary *d = rec(ident, app, @"System", undo ? nil : home, !undo), *plugins = [NSMutableDictionary dictionary];
			NSString *pdir = [app stringByAppendingPathComponent:@"PlugIns"];
			for (NSString *n in [NSFileManager.defaultManager contentsOfDirectoryAtPath:pdir error:nil]) {
				NSString *pp = [pdir stringByAppendingPathComponent:n], *pid = [NSDictionary dictionaryWithContentsOfFile:[pp stringByAppendingPathComponent:@"Info.plist"]][@"CFBundleIdentifier"];
				if (![n.pathExtension isEqual:@"appex"] || !pid) continue;
				NSString *ph = [ents(pp)[@"com.apple.security.app-sandbox"] boolValue] ? wadah(@"Data/PluginKitPlugin")[pid] : nil;
				NSMutableDictionary *p = rec(pid, pp, @"PluginKitPlugin", ph, !undo); p[@"PluginOwnerBundleID"] = ident; plugins[pid] = p;
			}
			if (plugins.count) d[@"_LSBundlePlugins"] = plugins;
			BOOL ok = MSG(BOOL, ws, "registerApplicationDictionary:", id), d);
			now = punya(ident).URLByResolvingSymlinksInPath.path;
			BOOL good = ok && (undo ? !now : [now isEqual:want]);
			printf("%s %s: ok=%d ekstensi=%lu grup=%lu wadah=%s\n", good ? "+" : "GAGAL", ident.UTF8String, ok, (unsigned long)plugins.count, (unsigned long)[d[@"GroupContainers"] count], now.UTF8String ?: "-");
			good ? done++ : bad++;
		}
	}
	printf("lswadah: %d dibetulkan, %d sudah benar, %d tanpa wadah, %d gagal\n", done, same, none, bad);
	return bad != 0;
}
