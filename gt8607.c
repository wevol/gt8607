#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <IOKit/hid/IOHIDManager.h>
#include <IOKit/hidsystem/IOHIDLib.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "report.h"
#include "photopea.h"
#include "profiles.h"
#include "app-menu.h"
#include "usb-watch.h"

static volatile sig_atomic_t interrupted;
static bool drawing, held, matched, seen_absolute;
static bool pen_events, capture_tip_down, hotkeys, hotkey_held;
static bool open_with_option, open_with_menu;
static const char *capture_label;
static int tablet_x, tablet_y;
static CGPoint position;
static int64_t stroke;
static unsigned reports;
static ShortcutProfiles profiles;
static bool use_config, calibrating;
static int calibrated;

static bool load_shortcuts(const char *path) {
    FILE *file = fopen(path, "r");
    if (!file) {
        perror(path);
        return false;
    }
    char line[512];
    int number = 0;
    int section = -1;
    bool valid = true;
    while (fgets(line, sizeof line, file)) {
        ++number;
        if ((!strchr(line, '\n') && !feof(file)) || !profile_line(&profiles, &section, line)) {
            fprintf(stderr, "%s:%d: invalid shortcut or position\n", path, number);
            valid = false;
            break;
        }
    }
    if (ferror(file)) {
        perror(path);
        valid = false;
    }
    fclose(file);
    if (!valid) return false;
    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        if (!profiles.defaults.slots[i].positioned) {
            fprintf(stderr, "%s: missing position %d; run --calibrate-hotkeys first\n", path, i + 1);
            return false;
        }
        if (i && profiles.defaults.slots[i].x <= profiles.defaults.slots[i - 1].x) {
            fprintf(stderr, "%s: positions must go left to right\n", path);
            return false;
        }
    }
    return true;
}

static void calibrate(Sample sample) {
    if (!sample.down) {
        capture_tip_down = false;
        return;
    }
    if (capture_tip_down || calibrated == SHORTCUT_COUNT) return;
    capture_tip_down = true;
    if (calibrated && sample.x <= profiles.defaults.slots[calibrated - 1].x + 250) {
        fprintf(stderr, "Tap icon %d farther to the right.\n", calibrated + 1);
        return;
    }
    profiles.defaults.slots[calibrated].x = sample.x;
    profiles.defaults.slots[calibrated].y = sample.y;
    ++calibrated;
    if (calibrated < SHORTCUT_COUNT) fprintf(stderr, "Tap icon %d of 13.\n", calibrated + 1);
}


static void interrupt(int sig) {
    (void)sig;
    interrupted = 1;
}

static CGEventRef make_event(CGEventType type, double pressure) {
    CGEventRef event = CGEventCreateMouseEvent(NULL, type, position, kCGMouseButtonLeft);
    if (!event) return NULL;
    if (pen_events) {
        CGEventSetIntegerValueField(event, kCGMouseEventSubtype, kCGEventMouseSubtypeTabletPoint);
        CGEventSetIntegerValueField(event, kCGTabletEventDeviceID, 1);
        CGEventSetIntegerValueField(event, kCGTabletEventPointX, tablet_x);
        CGEventSetIntegerValueField(event, kCGTabletEventPointY, tablet_y);
        CGEventSetIntegerValueField(event, kCGTabletEventPointButtons,
                                    type == kCGEventLeftMouseDown || type == kCGEventLeftMouseDragged);
        CGEventSetDoubleValueField(event, kCGTabletEventPointPressure, pressure);
    }
    CGEventSetIntegerValueField(event, kCGMouseEventNumber, stroke);
    CGEventSetDoubleValueField(event, kCGMouseEventPressure, pressure);
    return event;
}

static void post(CGEventType type, double pressure) {
    CGEventRef event = make_event(type, pressure);
    if (!event) return;
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
}

static void release_pen(void) {
    if (!held) return;
    post(kCGEventLeftMouseUp, 0);
    held = false;
}

static CGEventRef make_open_event(CGKeyCode key, bool down, CGEventFlags flags) {
    // Creating a translated keyboard event can enter HIToolbox from this HID callback.
    CGEventRef event = CGEventCreate(NULL);
    if (!event) return NULL;
    CGEventSetType(event, down ? kCGEventKeyDown : kCGEventKeyUp);
    CGEventSetIntegerValueField(event, kCGKeyboardEventKeycode, key);
    CGEventSetFlags(event, flags);
    return event;
}

static bool post_keys(pid_t target, CGEventRef events[], size_t count) {
    bool ready = target > 0;
    for (size_t i = 0; i < count; ++i) ready = ready && events[i];
    ready = ready && front_app(NULL, 0) == target;
    for (size_t i = 0; i < count; ++i) {
        if (ready) CGEventPostToPid(target, events[i]);
        if (events[i]) CFRelease(events[i]);
    }
    return ready;
}

static bool post_open(pid_t target) {
    CGKeyCode modifier = open_with_option ? kVK_Option : kVK_Command;
    CGEventFlags flags = open_with_option ? kCGEventFlagMaskAlternate : kCGEventFlagMaskCommand;
    CGEventRef events[] = {
        make_open_event(modifier, true, flags),
        make_open_event(kVK_ANSI_O, true, flags),
        make_open_event(kVK_ANSI_O, false, flags),
        make_open_event(modifier, false, 0),
    };
    return post_keys(target, events, sizeof events / sizeof events[0]);
}

static bool post_shortcut(const Shortcut *slot, pid_t target) {
    CGEventRef events[] = {
        make_open_event(slot->key, true, slot->flags),
        make_open_event(slot->key, false, slot->flags),
    };
    return post_keys(target, events, sizeof events / sizeof events[0]);
}

static bool process_shortcut(Sample sample) {
    if (hotkey_held) {
        hotkey_held = sample.down;
        return true;
    }
    if (held || !sample.down) return false;
    int index = shortcut_slot(&profiles.defaults, sample.x, sample.y);
    if (index < 0) return false;
    char bundle_id[BUNDLE_ID_SIZE] = "";
    pid_t target = front_app(bundle_id, sizeof bundle_id);
    const Shortcut *slot = profile_select(&profiles, bundle_id, index);
    if (!slot->enabled) return false;
    hotkey_held = true;
    if (slot->menu_count) {
        fprintf(stderr, "[Icon %d] %s (%s)\n", index + 1,
                app_menu_perform(slot, target), *bundle_id ? bundle_id : "default");
    } else if (slot->menu) {
        fprintf(stderr, "[Icon %d] %s\n", index + 1, photopea_open_menu(target));
    } else {
        bool sent = post_shortcut(slot, target);
        fprintf(stderr, "[Icon %d] %s (%s)\n", index + 1,
                sent ? "sent keyboard shortcut" : "shortcut skipped (target unavailable)",
                *bundle_id ? bundle_id : "default");
    }
    return true;
}

static void process_sample(Sample s) {
    if (!s.absolute) return;
    if (use_config && process_shortcut(s)) return;
    if (hotkeys && hotkey_held) {
        hotkey_held = s.down;
        return;
    }
    if (hotkeys && !held && s.down) {
        bool open = s.x >= 13650 && s.x <= 14300 && s.y <= 1050;
        if (open && open_with_menu) {
            fprintf(stderr, "[Open] %s\n", photopea_open_menu(front_app(NULL, 0)));
        } else if (open) {
            bool posted = post_open(front_app(NULL, 0));
            fprintf(stderr, "[Open] x=%d y=%d %s\n", s.x, s.y,
                    posted ? (open_with_option ? "sent Option-O" : "sent Command-O") :
                             "could not create keyboard event");
        } else if (s.y <= 2500) {
            fprintf(stderr, "[Top edge] x=%d y=%d outside Open area\n", s.x, s.y);
        }
        if (open) {
            hotkey_held = true;
            return;
        }
    }
    tablet_x = s.x;
    tablet_y = s.y;
    CGRect bounds = CGDisplayBounds(CGMainDisplayID());
    position = CGPointMake(bounds.origin.x + s.x * (bounds.size.width - 1) / 32767.0,
                           bounds.origin.y + s.y * (bounds.size.height - 1) / 32767.0);
    CGEventType type = kCGEventMouseMoved;
    if (s.down && !held) {
        ++stroke;
        type = kCGEventLeftMouseDown;
    } else if (s.down) {
        type = kCGEventLeftMouseDragged;
    } else if (held) {
        type = kCGEventLeftMouseUp;
    }
    post(type, s.down ? (double)s.pressure / GT8607_PRESSURE_MAX : 0);
    held = s.down;
}

static bool capture_key_report(uint32_t id, bool parsed, Sample sample) {
    if (id != 9 || !parsed) return true;
    if (sample.down == capture_tip_down) return false;
    capture_tip_down = sample.down;
    return true;
}

static void report(void *context, IOReturn result, void *sender,
                   IOHIDReportType type, uint32_t id, uint8_t *bytes, CFIndex size) {
    (void)context; (void)sender; (void)type;
    if (result != kIOReturnSuccess || size <= 0) return;
    ++reports;
    Sample s = {0};
    bool parsed = parse(id, bytes, (size_t)size, &s);
    if (calibrating || drawing) {
        if (!parsed || !s.absolute) return;
        if (calibrating) calibrate(s);
        else {
            seen_absolute = true;
            process_sample(s);
        }
        return;
    }
    if (capture_label) {
        if (!capture_key_report(id, parsed, s)) return;
        printf("[%s] ", capture_label);
    }
    printf("id=%u raw=", id);
    for (CFIndex i = 0; i < size; ++i) printf("%02x ", bytes[i]);
    if (parsed) printf("x=%d y=%d tip=%d pressure=%d", s.x, s.y, s.down, s.pressure);
    putchar('\n');
    fflush(stdout);
}

static void attached(void *context, IOReturn result, void *sender, IOHIDDeviceRef device) {
    (void)context; (void)result; (void)sender; (void)device;
    matched = true;
}

static void removed(void *context, IOReturn result, void *sender, IOHIDDeviceRef device) {
    (void)context; (void)result; (void)sender; (void)device;
    release_pen();
    if (drawing) interrupted = 1;
}

static const char *hid_open_hint(IOReturn result) {
    return result == kIOReturnExclusiveAccess ?
        "The tablet is already open exclusively. Stop the other driver, or run ./test-driver.sh." :
        NULL;
}

static bool driver_start_timed_out(double elapsed, int seconds, bool received,
                                   bool background, bool device_matched) {
    return elapsed >= seconds && !received && (!background || !device_matched);
}

int main(int argc, char **argv) {
    const char *command = argc > 1 ? argv[1] : "";
    const char *arg = argc > 2 ? argv[2] : "";
    const char *option = argc > 3 ? argv[3] : "";
    bool single = argc == 2;
    if (single && strcmp(command, "--usb-present") == 0) return !usb_present();
    if (single && strcmp(command, "--supervise-usb") == 0) {
        signal(SIGINT, interrupt);
        signal(SIGTERM, interrupt);
        signal(SIGHUP, interrupt);
        return usb_supervise(&interrupted);
    }
    if (single && strcmp(command, "--front-app") == 0) {
        fprintf(stderr, "Switch to the app now. Reading its bundle ID in 5 seconds.\n");
        const struct timespec delay = {.tv_sec = 5};
        if (nanosleep(&delay, NULL) != 0) return 1;
        char id[BUNDLE_ID_SIZE];
        if (front_app(id, sizeof id) <= 0 || !*id) return 1;
        puts(id);
        return 0;
    }

    bool test_menu = single && strcmp(command, "--test-photopea-menu") == 0;
    bool test_open = test_menu || (single && (strcmp(command, "--test-open-option") == 0 ||
                                               strcmp(command, "--test-open-command") == 0));
    open_with_option = test_open && strcmp(command, "--test-open-option") == 0;
    calibrating = single && strcmp(command, "--calibrate-hotkeys") == 0;
    int seconds = calibrating ? 180 : 15;
    if (strcmp(command, "--pen") == 0) {
        use_config = argc == 4 && strcmp(arg, "--shortcut-script") == 0;
        open_with_menu = argc == 4 && strcmp(arg, "--hotkeys") == 0 &&
            strcmp(option, "--photopea-menu") == 0;
        open_with_option = argc == 4 && strcmp(arg, "--hotkeys") == 0 &&
            strcmp(option, "--open-option") == 0;
        hotkeys = (argc == 3 && strcmp(arg, "--hotkeys") == 0) ||
            open_with_menu || open_with_option;
        if (use_config && !load_shortcuts(option)) return 2;
        drawing = pen_events = single || hotkeys || use_config;
    } else if (argc == 3 && strcmp(command, "--capture-key") == 0 && *arg) {
        capture_label = arg;
    } else {
        drawing = single && strcmp(command, "--draw") == 0;
    }
    if (!(drawing || calibrating || test_open || capture_label ||
          (single && strcmp(command, "--diagnose") == 0))) {
        fprintf(stderr, "Usage: %s --diagnose | --draw | --pen [--hotkeys [--open-option|--photopea-menu]] | --capture-key LABEL | --test-open-command | --test-open-option | --test-photopea-menu | --calibrate-hotkeys | --front-app | --pen --shortcut-script FILE\n", argv[0]);
        return 2;
    }

    if ((drawing || test_open) && !CGPreflightPostEventAccess()) {
        fprintf(stderr, "Grant Accessibility permission to your terminal, then retry.\n");
        if (!getenv("GT8607_BACKGROUND")) CGRequestPostEventAccess();
        return 1;
    }
    if (test_open) {
        const char *modifier = open_with_option ? "Option" : "Command";
        if (test_menu) fprintf(stderr, "Switch to Photopea now. Testing File > Open in 5 seconds.\n");
        else fprintf(stderr, "Switch to Photopea now. Sending %s-O in 5 seconds.\n", modifier);
        struct timespec delay = {.tv_sec = 5};
        if (nanosleep(&delay, NULL) != 0) return 1;
        if (test_menu) {
            const char *result = photopea_open_menu(front_app(NULL, 0));
            fprintf(stderr, "[Open] %s\n", result);
            return strcmp(result, "clicked File > Open") != 0;
        }
        if (!post_open(front_app(NULL, 0))) return 1;
        fprintf(stderr, "Sent %s-O.\n", modifier);
        return 0;
    }
    if (IOHIDCheckAccess(kIOHIDRequestTypeListenEvent) == kIOHIDAccessTypeDenied) {
        fprintf(stderr, "Input Monitoring is denied. Check Privacy & Security.\n");
    }
    CFDictionaryRef matching = usb_properties(CFSTR(kIOHIDVendorIDKey), CFSTR(kIOHIDProductIDKey));
    IOHIDManagerRef manager = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    if (!matching || !manager) {
        if (matching) CFRelease(matching);
        if (manager) CFRelease(manager);
        return 1;
    }
    IOHIDManagerSetDeviceMatching(manager, matching);
    CFRelease(matching);
    IOHIDManagerRegisterDeviceMatchingCallback(manager, attached, NULL);
    IOHIDManagerRegisterDeviceRemovalCallback(manager, removed, NULL);
    IOHIDManagerRegisterInputReportCallback(manager, report, NULL);
    IOHIDManagerScheduleWithRunLoop(manager, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    IOReturn result = IOHIDManagerOpen(manager, drawing ? kIOHIDOptionsTypeSeizeDevice : kIOHIDOptionsTypeNone);
    if (result != kIOReturnSuccess) {
        fprintf(stderr, "IOHIDManagerOpen: 0x%08x\n", (unsigned)result);
        const char *hint = hid_open_hint(result);
        if (hint) fprintf(stderr, "%s\n", hint);
        CFRelease(manager);
        return 1;
    }

    signal(SIGINT, interrupt);
    signal(SIGTERM, interrupt);
    if (open_with_menu) fprintf(stderr, "Photopea File > Open enabled.\n");
    else if (hotkeys) fprintf(stderr, "Open shortcut enabled (%s-O).\n",
                         open_with_option ? "Option" : "Command");
    if (calibrating) fprintf(stderr, "Tap the 13 icons left to right, lifting between taps. Tap icon 1 of 13.\n");
    else if (capture_label) fprintf(stderr, "15-second capture: tap %s twice with the pen.\n", capture_label);
    else fprintf(stderr, "%s\n", pen_events ? "Pen mode. Ctrl-C to stop." :
            drawing ? "Draw mode. Ctrl-C to stop." :
            "15-second capture. Hover, make a continuous stroke, then lift the pen.");
    CFAbsoluteTime start = CFAbsoluteTimeGetCurrent();
    while (!interrupted) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        double elapsed = CFAbsoluteTimeGetCurrent() - start;
        if (!drawing && elapsed >= seconds) break;
        if (calibrating && calibrated == SHORTCUT_COUNT) break;
        if (drawing && driver_start_timed_out(elapsed, seconds, seen_absolute,
                                              getenv("GT8607_BACKGROUND") != NULL, matched)) {
            fprintf(stderr, "No valid absolute report within 15 seconds. Run --diagnose.\n");
            break;
        }
    }
    release_pen();
    IOHIDManagerUnscheduleFromRunLoop(manager, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    IOHIDManagerClose(manager, drawing ? kIOHIDOptionsTypeSeizeDevice : kIOHIDOptionsTypeNone);
    CFRelease(manager);
    fprintf(stderr, "Matched: %s. Reports: %u.\n", matched ? "yes" : "no", reports);
    if (calibrating) {
        if (calibrated != SHORTCUT_COUNT) {
            fprintf(stderr, "Calibration incomplete: %d of 13. No positions written.\n", calibrated);
            return 1;
        }
        for (int i = 0; i < SHORTCUT_COUNT; ++i) {
            printf("position %d: %d,%d\n", i + 1, profiles.defaults.slots[i].x, profiles.defaults.slots[i].y);
        }
        return 0;
    }
    return drawing ? !seen_absolute : reports == 0;
}
