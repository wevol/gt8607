#ifndef GT8607_USB_WATCH_H
#define GT8607_USB_WATCH_H

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef enum { USB_WAIT, USB_START, USB_STOP } UsbAction;

static inline UsbAction usb_action(bool connected, bool running, bool stopping,
                                   time_t now, time_t retry_at) {
    if (!connected) return running && !stopping ? USB_STOP : USB_WAIT;
    return !running && now >= retry_at ? USB_START : USB_WAIT;
}

static CF_RETURNS_RETAINED CFDictionaryRef usb_properties(CFStringRef vendor_key,
                                                          CFStringRef product_key) {
    const int vendor = 0x2179, product = 0x0072;
    CFNumberRef vendor_id = CFNumberCreate(NULL, kCFNumberIntType, &vendor);
    CFNumberRef product_id = CFNumberCreate(NULL, kCFNumberIntType, &product);
    const void *keys[] = {vendor_key, product_key};
    const void *values[] = {vendor_id, product_id};
    CFDictionaryRef properties = vendor_id && product_id ?
        CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks) : NULL;
    if (vendor_id) CFRelease(vendor_id);
    if (product_id) CFRelease(product_id);
    return properties;
}

static CF_RETURNS_RETAINED CFMutableDictionaryRef usb_matching(void) {
    CFDictionaryRef properties = usb_properties(CFSTR("idVendor"), CFSTR("idProduct"));
    if (!properties) return NULL;
    CFMutableDictionaryRef matching = IOServiceMatching("IOUSBHostDevice");
    if (matching) CFDictionarySetValue(matching, CFSTR(kIOPropertyMatchKey), properties);
    CFRelease(properties);
    return matching;
}

static bool usb_present(void) {
    CFMutableDictionaryRef matching = usb_matching();
    if (!matching) return false;
    io_service_t device = IOServiceGetMatchingService(kIOMainPortDefault, matching);
    if (!device) return false;
    IOObjectRelease(device);
    return true;
}

typedef struct {
    bool connected, stopping;
    pid_t child;
    time_t retry_at;
} UsbWatcher;

static void usb_changed(void *context, io_iterator_t iterator) {
    UsbWatcher *watcher = context;
    io_service_t device;
    while ((device = IOIteratorNext(iterator))) IOObjectRelease(device);
    bool present = usb_present();
    if (watcher->connected != present) {
        watcher->connected = present;
        watcher->retry_at = 0;
        fprintf(stderr, "GT8607 %s.\n", present ? "connected" : "disconnected");
        if (!present && watcher->child && !watcher->stopping) {
            kill(watcher->child, SIGTERM);
            watcher->stopping = true;
        }
    }
}

static void usb_step(UsbWatcher *watcher, time_t now) {
    if (watcher->child) {
        int status;
        pid_t reaped = waitpid(watcher->child, &status, WNOHANG);
        if (reaped == watcher->child || (reaped < 0 && errno == ECHILD)) {
            if (!watcher->stopping) {
                watcher->retry_at = now + 30;
                fprintf(stderr, "GT8607 driver exited; retrying in 30 seconds.\n");
            }
            watcher->child = 0;
            watcher->stopping = false;
        }
    }
    switch (usb_action(watcher->connected, watcher->child != 0, watcher->stopping,
                       now, watcher->retry_at)) {
    case USB_STOP:
        kill(watcher->child, SIGTERM);
        watcher->stopping = true;
        break;
    case USB_START: {
        extern char **environ;
        char *const arguments[] = {"./gt8607", "--pen", "--shortcut-script", "my-shortcuts.txt", NULL};
        pid_t pid;
        int error = posix_spawn(&pid, arguments[0], NULL, NULL, arguments, environ);
        if (!error) watcher->child = pid;
        else {
            watcher->retry_at = now + 30;
            fprintf(stderr, "Could not start GT8607 driver: %s\n", strerror(error));
        }
        break;
    }
    case USB_WAIT:
        break;
    }
}

static kern_return_t usb_register(IONotificationPortRef port, const char *event,
                                  UsbWatcher *watcher, io_iterator_t *iterator) {
    CFMutableDictionaryRef matching = usb_matching();
    if (!matching) return kIOReturnNoMemory;
    kern_return_t result = IOServiceAddMatchingNotification(port, event, matching,
                                                            usb_changed, watcher, iterator);
    if (result == KERN_SUCCESS) usb_changed(watcher, *iterator);
    return result;
}

static inline int usb_supervise(const volatile sig_atomic_t *interrupted) {
    if (setenv("GT8607_BACKGROUND", "1", 1) != 0) return 1;
    IONotificationPortRef port = IONotificationPortCreate(kIOMainPortDefault);
    if (!port) return 1;
    CFRunLoopSourceRef source = IONotificationPortGetRunLoopSource(port);
    if (!source) {
        IONotificationPortDestroy(port);
        return 1;
    }
    UsbWatcher watcher = {0};
    io_iterator_t arrived = 0, departed = 0;
    kern_return_t result = usb_register(port, kIOFirstMatchNotification, &watcher, &arrived);
    if (result == KERN_SUCCESS)
        result = usb_register(port, kIOTerminatedNotification, &watcher, &departed);
    if (result == KERN_SUCCESS) {
        fprintf(stderr, "GT8607 USB notifications active.\n");
        CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
        while (!*interrupted) {
            usb_step(&watcher, time(NULL));
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, true);
        }
        CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    } else {
        fprintf(stderr, "Could not subscribe to GT8607 USB notifications: 0x%08x\n",
                (unsigned)result);
    }
    if (watcher.child) {
        if (!watcher.stopping) kill(watcher.child, SIGTERM);
        while (waitpid(watcher.child, NULL, 0) < 0 && errno == EINTR) {}
    }
    if (arrived) IOObjectRelease(arrived);
    if (departed) IOObjectRelease(departed);
    IONotificationPortDestroy(port);
    return result != KERN_SUCCESS;
}
#endif
