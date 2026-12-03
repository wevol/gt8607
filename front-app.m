#import <AppKit/AppKit.h>
#include "profiles.h"

pid_t front_app(char *buffer, size_t size) {
    @autoreleasepool {
        NSRunningApplication *app = NSWorkspace.sharedWorkspace.frontmostApplication;
        if (!app || app.terminated) return 0;
        if (buffer && ![app.bundleIdentifier getCString:buffer maxLength:size encoding:NSUTF8StringEncoding]) {
            buffer[0] = 0;
        }
        return app.processIdentifier;
    }
}
