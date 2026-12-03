#import <AppKit/AppKit.h>
#include <stdbool.h>
#include <stddef.h>

bool front_app_id(char *buffer, size_t size) {
    @autoreleasepool {
        NSString *bundleID = NSWorkspace.sharedWorkspace.frontmostApplication.bundleIdentifier;
        return bundleID && [bundleID getCString:buffer maxLength:size encoding:NSUTF8StringEncoding];
    }
}
