#ifndef GT8607_REPORT_H
#define GT8607_REPORT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { GT8607_PRESSURE_MAX = 2047 };

typedef struct {
    int x, y, pressure;
    bool down, absolute;
} Sample;

static bool parse(uint32_t id, const uint8_t *bytes, size_t size, Sample *out) {
    if (id != 8 && id != 9) return false;
    const size_t payload = id == 9 ? 7 : 5;
    if (size == payload + 1 && bytes[0] == id) {
        ++bytes;
        --size;
    }
    if (size != payload) return false;
    if (id == 9) {
        *out = (Sample){
            .x = bytes[1] | (bytes[2] << 8),
            .y = bytes[3] | (bytes[4] << 8),
            .pressure = bytes[5] | (bytes[6] << 8),
            .down = (bytes[0] & 1) != 0, .absolute = true
        };
        return out->x <= 32767 && out->y <= 32767 && out->pressure <= GT8607_PRESSURE_MAX;
    }
    *out = (Sample){.x = (int8_t)bytes[1], .y = (int8_t)bytes[2],
                    .down = (bytes[0] & 1) != 0};
    return true;
}
#endif
