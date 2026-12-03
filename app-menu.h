#ifndef GT8607_APP_MENU_H
#define GT8607_APP_MENU_H

#include "ax-utils.h"
#include "shortcuts.h"

static AXUIElementRef app_menu_child(AXUIElementRef parent, CFStringRef expected,
                                     CFStringRef item_role, bool unwrap_menu) {
    CFArrayRef children = ax_copy_attribute(parent, kAXChildrenAttribute, CFArrayGetTypeID());
    if (!children) return NULL;
    AXUIElementRef found = NULL;
    for (CFIndex i = 0; i < CFArrayGetCount(children) && !found; ++i) {
        AXUIElementRef child = (AXUIElementRef)CFArrayGetValueAtIndex(children, i);
        if (CFGetTypeID(child) != AXUIElementGetTypeID()) continue;
        CFStringRef role = ax_copy_attribute(child, kAXRoleAttribute, CFStringGetTypeID());
        if (!role) continue;
        if (unwrap_menu && CFEqual(role, kAXMenuRole)) {
            found = app_menu_child(child, expected, item_role, false);
        } else if (CFEqual(role, item_role)) {
            CFStringRef title = ax_copy_attribute(child, kAXTitleAttribute, CFStringGetTypeID());
            if (title && CFEqual(title, expected)) found = (AXUIElementRef)CFRetain(child);
            if (title) CFRelease(title);
        }
        CFRelease(role);
    }
    CFRelease(children);
    return found;
}

static bool app_menu_is_frontmost(AXUIElementRef system, pid_t expected_pid) {
    AXUIElementRef front = ax_focused_app(system);
    pid_t pid = 0;
    bool matches = front && AXUIElementGetPid(front, &pid) == kAXErrorSuccess && pid == expected_pid;
    if (front) CFRelease(front);
    return matches;
}

static const char *app_menu_perform(const Shortcut *slot, pid_t target) {
    if (target <= 0) return "no foreground app";
    AXUIElementRef system = AXUIElementCreateSystemWide();
    AXUIElementRef app = AXUIElementCreateApplication(target);
    AXUIElementRef node = system && app && app_menu_is_frontmost(system, target) ?
        ax_copy_attribute(app, kAXMenuBarAttribute, AXUIElementGetTypeID()) : NULL;
    const char *status = "foreground app has no accessible menu bar";
    if (node) {
        status = "menu path not found; check the exact labels for this app";
        for (int i = 0; node && i < slot->menu_count; ++i) {
            CFStringRef title = CFStringCreateWithCString(NULL, slot->menu_path[i], kCFStringEncodingUTF8);
            CFStringRef role = i == 0 ? kAXMenuBarItemRole : kAXMenuItemRole;
            AXUIElementRef next = title ? app_menu_child(node, title, role, i != 0) : NULL;
            if (title) CFRelease(title);
            CFRelease(node);
            node = next;
        }
        if (node) {
            CFBooleanRef enabled = ax_copy_attribute(node, kAXEnabledAttribute, CFBooleanGetTypeID());
            if (!app_menu_is_frontmost(system, target)) status = "menu skipped (foreground app changed)";
            else if (enabled && !CFBooleanGetValue(enabled)) status = "menu item is disabled";
            else status = AXUIElementPerformAction(node, kAXPressAction) == kAXErrorSuccess ?
                "activated app menu item" : "app does not allow this menu action";
            if (enabled) CFRelease(enabled);
            CFRelease(node);
        }
    }
    if (app) CFRelease(app);
    if (system) CFRelease(system);
    return status;
}
#endif
