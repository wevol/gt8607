#ifndef GT8607_PHOTOPEA_H
#define GT8607_PHOTOPEA_H

#include "ax-utils.h"
#include <stdbool.h>
#include <math.h>
#include <time.h>

static inline bool photopea_https_url(CFStringRef text) {
    if (!text) return false;
    CFURLRef url = CFURLCreateWithString(NULL, text, NULL);
    if (!url) return false;
    CFStringRef host = CFURLCopyHostName(url);
    CFStringRef scheme = CFURLCopyScheme(url);
    bool matches = host && scheme && CFEqual(scheme, CFSTR("https")) &&
        (CFEqual(host, CFSTR("www.photopea.com")) || CFEqual(host, CFSTR("photopea.com")));
    if (host) CFRelease(host);
    if (scheme) CFRelease(scheme);
    CFRelease(url);
    return matches;
}

static inline bool photopea_open_label(CFStringRef text) {
    return text && (CFEqual(text, CFSTR("Open...")) || CFEqual(text, CFSTR("Open…")) ||
        CFStringHasPrefix(text, CFSTR("Open... ")) || CFStringHasPrefix(text, CFSTR("Open… ")));
}

typedef enum { PHOTOPEA_PAGE, PHOTOPEA_FILE, PHOTOPEA_OPEN } PhotopeaTarget;

static bool photopea_matches(AXUIElementRef element, PhotopeaTarget target) {
    if (target == PHOTOPEA_PAGE) {
        CFStringRef role = ax_copy_attribute(element, CFSTR("AXRole"), CFStringGetTypeID());
        bool web_area = role && CFEqual(role, CFSTR("AXWebArea"));
        if (role) CFRelease(role);
        if (!web_area) return false;
        CFURLRef url = ax_copy_attribute(element, CFSTR("AXURL"), CFURLGetTypeID());
        bool matches = url && photopea_https_url(CFURLGetString(url));
        if (url) CFRelease(url);
        return matches;
    }
    const CFStringRef fields[] = {CFSTR("AXTitle"), CFSTR("AXValue"), CFSTR("AXDescription")};
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; ++i) {
        CFStringRef label = ax_copy_attribute(element, fields[i], CFStringGetTypeID());
        if (!label) continue;
        bool matches = target == PHOTOPEA_FILE ? CFEqual(label, CFSTR("File")) :
                                                  photopea_open_label(label);
        CFRelease(label);
        if (matches) return true;
    }
    return false;
}

static AXUIElementRef photopea_find(AXUIElementRef element, PhotopeaTarget target,
                                   int depth, int *remaining) {
    if (depth == 0 || *remaining <= 0) return NULL;
    --*remaining;
    if (photopea_matches(element, target)) return (AXUIElementRef)CFRetain(element);
    CFArrayRef children = ax_copy_attribute(element, CFSTR("AXChildren"), CFArrayGetTypeID());
    if (!children) return NULL;
    AXUIElementRef found = NULL;
    for (CFIndex i = 0; i < CFArrayGetCount(children) && !found && *remaining > 0; ++i) {
        AXUIElementRef child = (AXUIElementRef)CFArrayGetValueAtIndex(children, i);
        if (CFGetTypeID(child) == AXUIElementGetTypeID()) {
            found = photopea_find(child, target, depth - 1, remaining);
        }
    }
    CFRelease(children);
    return found;
}

static bool photopea_contains(AXUIElementRef element, AXUIElementRef ancestor) {
    AXUIElementRef current = (AXUIElementRef)CFRetain(element);
    for (int depth = 0; current && depth < 24; ++depth) {
        if (CFEqual(current, ancestor)) {
            CFRelease(current);
            return true;
        }
        AXUIElementRef parent = ax_copy_attribute(current, CFSTR("AXParent"), AXUIElementGetTypeID());
        CFRelease(current);
        current = parent;
    }
    if (current) CFRelease(current);
    return false;
}

static bool photopea_context_matches(AXUIElementRef system, AXUIElementRef app,
                                     AXUIElementRef window, AXUIElementRef page) {
    AXUIElementRef current = ax_copy_attribute(system, CFSTR("AXFocusedApplication"), AXUIElementGetTypeID());
    AXUIElementRef focused_window = current && CFEqual(current, app) ?
        ax_copy_attribute(current, CFSTR("AXFocusedWindow"), AXUIElementGetTypeID()) : NULL;
    int remaining = 600;
    AXUIElementRef active_page = focused_window && CFEqual(focused_window, window) ?
        photopea_find(focused_window, PHOTOPEA_PAGE, 18, &remaining) : NULL;
    bool matches = active_page && CFEqual(active_page, page);
    if (active_page) CFRelease(active_page);
    if (focused_window) CFRelease(focused_window);
    if (current) CFRelease(current);
    return matches;
}

static bool photopea_click(AXUIElementRef system, AXUIElementRef app, AXUIElementRef window,
                           AXUIElementRef page, AXUIElementRef target, pid_t pid) {
    if (!photopea_context_matches(system, app, window, page) ||
        !photopea_contains(target, page)) return false;
    AXError pressed = AXUIElementPerformAction(target, kAXPressAction);
    if (pressed == kAXErrorSuccess) return true;
    if (pressed != kAXErrorActionUnsupported && pressed != kAXErrorNotImplemented) return false;
    AXValueRef location = ax_copy_attribute(target, CFSTR("AXPosition"), AXValueGetTypeID());
    AXValueRef extent = ax_copy_attribute(target, CFSTR("AXSize"), AXValueGetTypeID());
    CGPoint point;
    CGSize size;
    bool valid = location && extent && AXValueGetValue(location, kAXValueCGPointType, &point) &&
        AXValueGetValue(extent, kAXValueCGSizeType, &size) && size.width > 0 && size.height > 0;
    if (location) CFRelease(location);
    if (extent) CFRelease(extent);
    if (!valid) return false;
    point.x += size.width / 2;
    point.y += size.height / 2;
    if (!isfinite(point.x) || !isfinite(point.y)) return false;

    AXUIElementRef hit = NULL;
    AXError hit_result = AXUIElementCopyElementAtPosition(system, (float)point.x, (float)point.y, &hit);
    bool hits_target = hit_result == kAXErrorSuccess && hit && photopea_contains(hit, target);
    if (hit) CFRelease(hit);
    if (!hits_target || !photopea_context_matches(system, app, window, page)) return false;

    CGEventRef down = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDown, point, kCGMouseButtonLeft);
    CGEventRef up = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseUp, point, kCGMouseButtonLeft);
    bool ready = down && up;
    if (ready) {
        CGEventSetIntegerValueField(down, kCGMouseEventClickState, 1);
        CGEventSetIntegerValueField(up, kCGMouseEventClickState, 1);
        CGEventPostToPid(pid, down);
        CGEventPostToPid(pid, up);
    }
    if (down) CFRelease(down);
    if (up) CFRelease(up);
    return ready;
}

static inline const char *photopea_open_menu(pid_t expected_pid) {
    const char *result = "Photopea must be the active tab in the foreground window";
    if (expected_pid <= 0) return result;
    AXUIElementRef system = AXUIElementCreateSystemWide();
    if (!system) return result;
    AXUIElementRef app = ax_focused_app(system);
    pid_t pid = 0;
    AXUIElementRef window = app && AXUIElementGetPid(app, &pid) == kAXErrorSuccess &&
        pid == expected_pid ? ax_copy_attribute(app, CFSTR("AXFocusedWindow"),
                                                 AXUIElementGetTypeID()) : NULL;
    int remaining = 600;
    AXUIElementRef page = window ? photopea_find(window, PHOTOPEA_PAGE, 18, &remaining) : NULL;
    if (page) {
        remaining = 200;
        AXUIElementRef file = photopea_find(page, PHOTOPEA_FILE, 12, &remaining);
        if (file && photopea_click(system, app, window, page, file, pid)) {
            result = "File clicked, but Open menu item was not found";
            const struct timespec delay = {.tv_nsec = 100000000};
            for (int attempt = 0; attempt < 4; ++attempt) {
                nanosleep(&delay, NULL);
                if (!photopea_context_matches(system, app, window, page)) {
                    result = "focused window or page changed";
                    break;
                }
                remaining = 400;
                AXUIElementRef open = photopea_find(page, PHOTOPEA_OPEN, 16, &remaining);
                if (open) {
                    result = photopea_click(system, app, window, page, open, pid) ? "clicked File > Open" : "could not click Open";
                    CFRelease(open);
                    break;
                }
            }
        } else {
            result = "could not locate or click the Photopea File menu";
        }
        if (file) CFRelease(file);
        CFRelease(page);
    }
    if (window) CFRelease(window);
    if (app) CFRelease(app);
    CFRelease(system);
    return result;
}
#endif
