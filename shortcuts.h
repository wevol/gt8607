#ifndef GT8607_SHORTCUTS_H
#define GT8607_SHORTCUTS_H
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SHORTCUT_COUNT = 13, MENU_DEPTH_MAX = 4, MENU_TITLE_SIZE = 96 };

typedef struct {
    bool enabled, positioned, menu, configured;
    int x, y;
    CGKeyCode key;
    CGEventFlags flags;
    int menu_count;
    char menu_path[MENU_DEPTH_MAX][MENU_TITLE_SIZE];
} Shortcut;

typedef struct {
    Shortcut slots[SHORTCUT_COUNT];
} ShortcutConfig;

static char *shortcut_trim(char *text) {
    while (isspace((unsigned char)*text)) ++text;
    size_t end = strlen(text);
    while (end && isspace((unsigned char)text[end - 1])) text[--end] = 0;
    return text;
}

static int shortcut_key(const char *text) {
    static const CGKeyCode letters[] = {
        kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F,
        kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L,
        kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R,
        kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X,
        kVK_ANSI_Y, kVK_ANSI_Z,
    };
    static const CGKeyCode digits[] = {
        kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4,
        kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9,
    };
    static const struct { const char *name; CGKeyCode key; } named[] = {
        {"escape", kVK_Escape}, {"return", kVK_Return}, {"space", kVK_Space},
        {"tab", kVK_Tab}, {"delete", kVK_Delete}, {"left", kVK_LeftArrow},
        {"right", kVK_RightArrow}, {"up", kVK_UpArrow}, {"down", kVK_DownArrow},
        {"[", kVK_ANSI_LeftBracket}, {"]", kVK_ANSI_RightBracket},
        {"-", kVK_ANSI_Minus}, {"=", kVK_ANSI_Equal},
    };
    if (text[0] && !text[1]) {
        int key = toupper((unsigned char)text[0]);
        if (key >= 'A' && key <= 'Z') return letters[key - 'A'];
        if (key >= '0' && key <= '9') return digits[key - '0'];
    }
    for (size_t i = 0; i < sizeof named / sizeof named[0]; ++i) {
        if (strcasecmp(text, named[i].name) == 0) return named[i].key;
    }
    return -1;
}

static CGEventFlags shortcut_modifier(const char *text) {
    if (strcasecmp(text, "option") == 0 || strcasecmp(text, "alt") == 0) return kCGEventFlagMaskAlternate;
    if (strcasecmp(text, "command") == 0 || strcasecmp(text, "cmd") == 0) return kCGEventFlagMaskCommand;
    if (strcasecmp(text, "control") == 0 || strcasecmp(text, "ctrl") == 0) return kCGEventFlagMaskControl;
    if (strcasecmp(text, "shift") == 0) return kCGEventFlagMaskShift;
    return 0;
}

static bool shortcut_coordinate(char **text, int *coordinate) {
    char *end = NULL;
    errno = 0;
    long value = strtol(*text, &end, 10);
    if (end == *text || errno == ERANGE || value < 0 || value > 32767) return false;
    *text = shortcut_trim(end);
    *coordinate = (int)value;
    return true;
}

static bool shortcut_menu(Shortcut *slot, char *text) {
    char titles[MENU_DEPTH_MAX][MENU_TITLE_SIZE] = {0};
    int count = 0;
    for (;;) {
        char *separator = strchr(text, '>');
        if (separator) *separator = 0;
        char *title = shortcut_trim(text);
        if (count == MENU_DEPTH_MAX || !*title || strlen(title) >= MENU_TITLE_SIZE) return false;
        strcpy(titles[count++], title);
        if (!separator) break;
        text = separator + 1;
    }
    if (count < 2) return false;
    memcpy(slot->menu_path, titles, sizeof titles);
    slot->menu_count = count;
    slot->configured = slot->enabled = true;
    slot->menu = false;
    return true;
}

static inline bool shortcut_line(ShortcutConfig *config, const char *line) {
    char buffer[512];
    if (strlen(line) >= sizeof buffer) return false;
    strcpy(buffer, line);
    char *comment = strchr(buffer, '#');
    if (comment) *comment = 0;
    char *text = shortcut_trim(buffer);
    if (!*text) return true;
    bool position = strncmp(text, "position ", 9) == 0;
    if (position) text += 9;
    char *end = NULL;
    long number = strtol(text, &end, 10);
    if (number < 1 || number > SHORTCUT_COUNT || *shortcut_trim(end) != ':') return false;
    Shortcut *slot = &config->slots[number - 1];
    text = shortcut_trim(end + 1);
    if (position) {
        int x, y;
        if (!shortcut_coordinate(&text, &x) || *text != ',') return false;
        ++text;
        if (!shortcut_coordinate(&text, &y) || *text) return false;
        slot->positioned = true;
        slot->x = x;
        slot->y = y;
        return true;
    }
    char *arrow = strstr(text, "-->");
    if (!arrow) return false;
    text = shortcut_trim(arrow + 3);
    if (strncasecmp(text, "menu:", 5) == 0) return shortcut_menu(slot, text + 5);
    if (strcasecmp(text, "disabled") == 0 || strcasecmp(text, "photopea-open") == 0) {
        slot->configured = true;
        slot->menu_count = 0;
        slot->menu = strcasecmp(text, "photopea-open") == 0;
        slot->enabled = slot->menu;
        return true;
    }
    CGEventFlags flags = 0;
    char *plus;
    while ((plus = strchr(text, '+'))) {
        *plus = 0;
        CGEventFlags flag = shortcut_modifier(shortcut_trim(text));
        if (!flag || (flags & flag)) return false;
        flags |= flag;
        text = shortcut_trim(plus + 1);
    }
    int key = shortcut_key(text);
    if (key < 0) return false;
    slot->configured = true;
    slot->menu_count = 0;
    slot->key = (CGKeyCode)key;
    slot->flags = flags;
    slot->menu = false;
    slot->enabled = true;
    return true;
}

static inline int shortcut_slot(const ShortcutConfig *config, int x, int y) {
    int closest = -1;
    int distance = 901;
    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        const Shortcut *slot = &config->slots[i];
        int dx = abs(slot->x - x);
        if (slot->positioned && dx < distance && abs(slot->y - y) <= 900) {
            closest = i;
            distance = dx;
        }
    }
    return closest;
}
#endif
