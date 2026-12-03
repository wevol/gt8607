#import <AppKit/AppKit.h>
#include <assert.h>
#include <math.h>

static pid_t focused;
static const char *focused_bundle;
static bool switch_after_lookup;
static unsigned event_count;
static CGEventType event_types[8];
static pid_t recipients[8];
static double last_pressure;
static CGEventFlags last_flags;
static CGKeyCode last_key;
static bool last_was_pen;

static void record(CGEventRef event, pid_t recipient) {
    assert(event_count < sizeof event_types / sizeof event_types[0]);
    event_types[event_count] = CGEventGetType(event);
    recipients[event_count++] = recipient;
    last_flags = CGEventGetFlags(event);
    last_key = (CGKeyCode)CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode);
    last_was_pen = CGEventGetIntegerValueField(event, kCGMouseEventSubtype) ==
        kCGEventMouseSubtypeTabletPoint;
    last_pressure = CGEventGetDoubleValueField(event, kCGTabletEventPointPressure);
}

static void capture_pid(pid_t recipient, CGEventRef event) {
    record(event, recipient);
}

static void capture_global(CGEventTapLocation location, CGEventRef event) {
    (void)location;
    record(event, 0);
}

#define CGEventPostToPid capture_pid
#define CGEventPost capture_global
#define main driver_main
#include "../gt8607.c"
#undef main

pid_t front_app(char *buffer, size_t size) {
    pid_t result = focused;
    if (buffer && size) {
        snprintf(buffer, size, "%s", focused_bundle ? focused_bundle : "");
        if (switch_after_lookup) ++focused;
    }
    return result;
}

static uint32_t random_value(void) {
    static uint32_t state = 0x21790072;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void check_reports(void) {
    for (int pressure = 0; pressure <= GT8607_PRESSURE_MAX; ++pressure) {
        unsigned x = random_value() & 32767, y = random_value() & 32767;
        bool down = (random_value() & 1) != 0;
        uint8_t packet[] = {9, down, x & 255, x >> 8, y & 255, y >> 8,
                            pressure & 255, pressure >> 8};
        Sample sample;
        assert(parse(9, packet, sizeof packet, &sample));
        assert(sample.absolute && sample.x == (int)x && sample.y == (int)y);
        assert(sample.pressure == pressure && sample.down == down);
        assert(parse(9, packet + 1, sizeof packet - 1, &sample));
        for (size_t size = 0; size < sizeof packet - 1; ++size) {
            assert(!parse(9, packet, size, &sample));
        }
        assert(!parse(7, packet, sizeof packet, &sample));
        packet[0] = 8;
        assert(!parse(9, packet, sizeof packet, &sample));
        packet[0] = 9;
        packet[7] = 8;
        assert(!parse(9, packet, sizeof packet, &sample));
    }
    for (int byte = 0; byte <= 255; ++byte) {
        const uint8_t packet[] = {8, 0, byte, 0, 0, 0};
        Sample sample;
        assert(parse(8, packet, sizeof packet, &sample));
        assert(!sample.absolute && sample.x == (byte >= 128 ? byte - 256 : byte));
    }
}

static void check_strokes(void) {
    for (int attempt = 0; attempt < 256; ++attempt) {
        Sample sample = {.absolute = true, .down = true, .x = 9000, .y = 12000,
                         .pressure = (int)(random_value() & 2047)};
        event_count = 0;
        pen_events = (attempt & 1) != 0;
        process_sample(sample);
        assert(event_types[0] == kCGEventLeftMouseDown);
        assert(last_was_pen == pen_events);
        if (pen_events) {
            assert(fabs(last_pressure - sample.pressure / 2047.0) < 0.001);
        }
        ++sample.x;
        process_sample(sample);
        assert(event_types[1] == kCGEventLeftMouseDragged);
        if (attempt & 2) {
            removed(NULL, kIOReturnSuccess, NULL, NULL);
        } else {
            sample.down = false;
            sample.pressure = 0;
            process_sample(sample);
        }
        assert(event_count == 3 && event_types[2] == kCGEventLeftMouseUp && !held);
        release_pen();
        assert(event_count == 3);
    }
    @autoreleasepool {
        pen_events = true;
        CGEventRef quartz = make_event(kCGEventLeftMouseDragged, 0.25);
        NSEvent *appkit = [NSEvent eventWithCGEvent:quartz];
        assert(appkit.subtype == NSEventSubtypeTabletPoint);
        assert(fabs(appkit.pressure - 0.25) <= 1.0 / 255);
        CFRelease(quartz);
    }
}

static void check_calibration(void) {
    for (int attempt = 0; attempt < 64; ++attempt) {
        ShortcutConfig config = {0};
        for (int i = 0; i < SHORTCUT_COUNT; ++i) {
            char line[64];
            int x = 1000 + 2400 * i + (int)(random_value() % 151);
            int y = 850 + (int)(random_value() % 300);
            snprintf(line, sizeof line, "position %d: %d,%d", i + 1, x, y);
            assert(shortcut_line(&config, line));
            assert(shortcut_slot(&config, x, y) == i);
            assert(shortcut_slot(&config, x + 900, y + 900) == i);
            assert(shortcut_slot(&config, x, y + 901) == -1);
            snprintf(line, sizeof line, "position %d: %llu,0", i + 1,
                     4294967296ULL * (1 + random_value()));
            assert(!shortcut_line(&config, line));
            assert(config.slots[i].x == x && config.slots[i].y == y);
        }
        assert(!shortcut_line(&config, "position 1: 0, 9999999999999999999999999"));
        assert(!shortcut_line(&config, "position 1: 0, -1"));
        assert(!shortcut_line(&config, "position 1: 32768, 0"));
    }
}

static void check_profiles_and_focus(void) {
    use_config = true;
    int section = -1;
    assert(profile_line(&profiles, &section, "position 6: 13905,1096"));
    assert(profile_line(&profiles, &section, "6: Open --> option + O"));
    assert(profile_line(&profiles, &section, "[com.apple.Preview]"));
    assert(profile_line(&profiles, &section, "6: Open --> menu: 檔案 > 打開⋯"));
    const Shortcut *preview = profile_select(&profiles, "com.apple.Preview", 5);
    assert(preview->menu_count == 2 && strcmp(preview->menu_path[1], "打開⋯") == 0);
    assert(!profile_line(&profiles, &section, "6: Open --> menu: 檔案 >> 打開⋯"));
    assert(!profile_line(&profiles, &section, "6: Open --> menu: 檔案 > "));
    assert(preview->menu_count == 2);
    assert(profile_line(&profiles, &section, "6: Open --> command + O"));
    assert(preview->menu_count == 0);
    assert(profile_line(&profiles, &section, "7: Skip --> disabled"));
    assert(!profile_select(&profiles, "com.apple.Preview", 6)->enabled);
    assert(profile_select(&profiles, "org.krita", 5)->flags == kCGEventFlagMaskAlternate);

    Sample tap = {.absolute = true, .down = true, .x = 14081, .y = 301};
    for (int attempt = 0; attempt < 64; ++attempt) {
        focused = 100 + attempt;
        pid_t original = focused;
        focused_bundle = attempt & 1 ? "com.apple.Preview" : "org.krita";
        switch_after_lookup = (attempt & 2) != 0;
        event_count = 0;
        assert(process_shortcut(tap));
        if (switch_after_lookup) {
            assert(event_count == 0);
        } else {
            assert(event_count == 2 && recipients[0] == original && recipients[1] == original);
            assert(event_types[0] == kCGEventKeyDown && event_types[1] == kCGEventKeyUp);
            assert(last_key == kVK_ANSI_O);
            assert(last_flags == (attempt & 1 ? kCGEventFlagMaskCommand : kCGEventFlagMaskAlternate));
        }
        unsigned posted = event_count;
        assert(process_shortcut(tap));
        assert(process_shortcut((Sample){.absolute = true}));
        assert(event_count == posted);
    }
}

static void check_background_start(void) {
    for (int elapsed = 0; elapsed < 100; ++elapsed) {
        assert(!driver_start_timed_out(elapsed, 15, false, true, true));
        assert(!driver_start_timed_out(elapsed, 15, true, false, true));
        assert(driver_start_timed_out(elapsed, 15, false, true, false) == (elapsed >= 15));
        assert(driver_start_timed_out(elapsed, 15, false, false, true) == (elapsed >= 15));
    }
}

static void check_calibration_sequence(void) {
    memset(&profiles, 0, sizeof profiles);
    calibrated = 0;
    capture_tip_down = false;
    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        Sample tap = {.absolute = true, .down = true, .x = 1500 + 2300 * i, .y = 1100};
        calibrate(tap);
        assert(calibrated == i + 1);
        calibrate(tap);
        assert(calibrated == i + 1);
        tap.down = false;
        calibrate(tap);
    }
    calibrate((Sample){.absolute = true, .down = true, .x = 32767, .y = 1000});
    assert(calibrated == SHORTCUT_COUNT);
}

static void check_photopea_matching(void) {
    assert(photopea_https_url(CFSTR("https://photopea.com/")));
    assert(photopea_https_url(CFSTR("https://www.photopea.com/")));
    assert(!photopea_https_url(CFSTR("http://www.photopea.com/")));
    assert(!photopea_https_url(CFSTR("https://www.photopea.com.example.com/")));
    assert(!photopea_https_url(CFSTR("https://www.photopea.com@example.com/")));
    assert(photopea_open_label(CFSTR("Open... ⌘ O")));
    assert(!photopea_open_label(CFSTR("Open & Place...")));
    assert(!photopea_open_label(CFSTR("Open More")));
}

int main(void) {
    check_reports();
    check_strokes();
    check_calibration();
    check_profiles_and_focus();
    check_photopea_matching();
    check_background_start();
    assert(hid_open_hint(kIOReturnExclusiveAccess) != NULL);
    assert(hid_open_hint(kIOReturnSuccess) == NULL);
    assert(hid_open_hint(kIOReturnNotPermitted) == NULL);
    check_calibration_sequence();
    puts("Driver properties passed.");
}
