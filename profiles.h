#ifndef GT8607_PROFILES_H
#define GT8607_PROFILES_H

#include "shortcuts.h"
#include <sys/types.h>

enum { PROFILE_MAX = 32, BUNDLE_ID_SIZE = 256 };

typedef struct {
    char bundle_id[BUNDLE_ID_SIZE];
    ShortcutConfig shortcuts;
} ShortcutProfile;

typedef struct {
    ShortcutConfig defaults;
    ShortcutProfile apps[PROFILE_MAX];
    int count;
} ShortcutProfiles;

pid_t front_app(char *buffer, size_t size);

static int profile_find(const ShortcutProfiles *profiles, const char *bundle_id) {
    if (!bundle_id || !*bundle_id) return -1;
    for (int i = 0; i < profiles->count; ++i) {
        if (strcasecmp(bundle_id, profiles->apps[i].bundle_id) == 0) return i;
    }
    return -1;
}

static inline bool profile_line(ShortcutProfiles *profiles, int *section, const char *line) {
    char buffer[512];
    if (strlen(line) >= sizeof buffer) return false;
    strcpy(buffer, line);
    char *comment = strchr(buffer, '#');
    if (comment) *comment = 0;
    char *text = shortcut_trim(buffer);
    if (*text != '[') {
        if (*section >= 0 && strncmp(text, "position ", 9) == 0) return false;
        if (*section < 0) {
            return shortcut_line(&profiles->defaults, text);
        }
        return shortcut_line(&profiles->apps[*section].shortcuts, text);
    }

    size_t length = strlen(text);
    if (length < 3 || text[length - 1] != ']') return false;
    text[length - 1] = 0;
    char *id = shortcut_trim(text + 1);
    if (strcasecmp(id, "default") == 0) {
        *section = -1;
        return true;
    }
    if (!*id || strlen(id) >= BUNDLE_ID_SIZE || !strchr(id, '.') ||
        strspn(id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") != strlen(id)) {
        return false;
    }
    int index = profile_find(profiles, id);
    if (index < 0) {
        if (profiles->count == PROFILE_MAX) return false;
        index = profiles->count++;
        strcpy(profiles->apps[index].bundle_id, id);
    }
    *section = index;
    return true;
}

static inline const Shortcut *profile_select(const ShortcutProfiles *profiles,
                                      const char *bundle_id, int icon) {
    int index = profile_find(profiles, bundle_id);
    if (index >= 0 && profiles->apps[index].shortcuts.slots[icon].configured) {
        return &profiles->apps[index].shortcuts.slots[icon];
    }
    return &profiles->defaults.slots[icon];
}

#endif
