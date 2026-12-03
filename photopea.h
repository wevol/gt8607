#ifndef GT8607_PHOTOPEA_H
#define GT8607_PHOTOPEA_H

#include <ApplicationServices/ApplicationServices.h>
#include <stdbool.h>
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

static CFTypeRef photopea_attribute(AXUIElementRef element, CFStringRef attribute,
                                   CFTypeID type) {
    CFTypeRef value = NULL;
    if (AXUIElementCopyAttributeValue(element, attribute, &value) != kAXErrorSuccess ||
        !value) return NULL;
    if (CFGetTypeID(value) == type) return value;
    CFRelease(value);
    return NULL;
}

typedef enum { PHOTOPEA_PAGE, PHOTOPEA_FILE, PHOTOPEA_OPEN } PhotopeaTarget;

static bool photopea_matches(AXUIElementRef element, PhotopeaTarget target) {
    if (target == PHOTOPEA_PAGE) {
        CFStringRef role = photopea_attribute(element, CFSTR("AXRole"), CFStringGetTypeID());
        bool web_area = role && CFEqual(role, CFSTR("AXWebArea"));
        if (role) CFRelease(role);
        if (!web_area) return false;
        CFURLRef url = photopea_attribute(element, CFSTR("AXURL"), CFURLGetTypeID());
        bool matches = url && photopea_https_url(CFURLGetString(url));
        if (url) CFRelease(url);
        return matches;
    }
    const CFStringRef fields[] = {CFSTR("AXTitle"), CFSTR("AXValue"), CFSTR("AXDescription")};
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; ++i) {
        CFStringRef label = photopea_attribute(element, fields[i], CFStringGetTypeID());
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
    CFArrayRef children = photopea_attribute(element, CFSTR("AXChildren"), CFArrayGetTypeID());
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

static bool photopea_click(AXUIElementRef target) {
    AXValueRef location = photopea_attribute(target, CFSTR("AXPosition"), AXValueGetTypeID());
    AXValueRef extent = photopea_attribute(target, CFSTR("AXSize"), AXValueGetTypeID());
    CGPoint point;
    CGSize size;
    bool valid = location && extent && AXValueGetValue(location, kAXValueCGPointType, &point) &&
        AXValueGetValue(extent, kAXValueCGSizeType, &size) && size.width > 0 && size.height > 0;
    if (location) CFRelease(location);
    if (extent) CFRelease(extent);
    if (!valid) return false;
    point.x += size.width / 2;
    point.y += size.height / 2;
    CGEventRef down = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDown, point, kCGMouseButtonLeft);
    CGEventRef up = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseUp, point, kCGMouseButtonLeft);
    bool ready = down && up;
    if (ready) {
        CGEventSetIntegerValueField(down, kCGMouseEventClickState, 1);
        CGEventSetIntegerValueField(up, kCGMouseEventClickState, 1);
        CGEventPost(kCGHIDEventTap, down);
        CGEventPost(kCGHIDEventTap, up);
    }
    if (down) CFRelease(down);
    if (up) CFRelease(up);
    return ready;
}

static AXUIElementRef photopea_focused(AXUIElementRef system) {
    return photopea_attribute(system, CFSTR("AXFocusedApplication"), AXUIElementGetTypeID());
}

static inline const char *photopea_open_menu(void) {
    const char *result = "Photopea must be the active tab in the foreground window";
    AXUIElementRef system = AXUIElementCreateSystemWide();
    AXUIElementRef app = photopea_focused(system);
    AXUIElementRef window = app ? photopea_attribute(app, CFSTR("AXFocusedWindow"),
                                                      AXUIElementGetTypeID()) : NULL;
    int remaining = 600;
    AXUIElementRef page = window ? photopea_find(window, PHOTOPEA_PAGE, 18, &remaining) : NULL;
    if (page) {
        remaining = 200;
        AXUIElementRef file = photopea_find(page, PHOTOPEA_FILE, 12, &remaining);
        if (file && photopea_click(file)) {
            result = "File clicked, but Open menu item was not found";
            const struct timespec delay = {.tv_nsec = 100000000};
            for (int attempt = 0; attempt < 4; ++attempt) {
                nanosleep(&delay, NULL);
                AXUIElementRef active = photopea_focused(system);
                bool still_active = active && CFEqual(app, active);
                if (active) CFRelease(active);
                if (!still_active) break;
                remaining = 400;
                AXUIElementRef open = photopea_find(page, PHOTOPEA_OPEN, 16, &remaining);
                if (open) {
                    result = photopea_click(open) ? "clicked File > Open" : "could not click Open";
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
