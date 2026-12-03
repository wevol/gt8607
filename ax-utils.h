#ifndef GT8607_AX_UTILS_H
#define GT8607_AX_UTILS_H
#include <ApplicationServices/ApplicationServices.h>

static CF_RETURNS_RETAINED CFTypeRef ax_copy_attribute(AXUIElementRef element, CFStringRef attribute,
                                   CFTypeID type) {
    CFTypeRef value = NULL;
    if (AXUIElementCopyAttributeValue(element, attribute, &value) != kAXErrorSuccess ||
        !value) return NULL;
    if (CFGetTypeID(value) == type) return value;
    CFRelease(value);
    return NULL;
}

static AXUIElementRef ax_focused_app(AXUIElementRef system) {
    return ax_copy_attribute(system, CFSTR("AXFocusedApplication"), AXUIElementGetTypeID());
}

#endif
