#include <assert.h>
#include "../usb-watch.h"

int main(void) {
    for (int now = 0; now < 300; ++now) {
        assert(usb_action(false, false, false, now, 0) == USB_WAIT);
        assert(usb_action(false, true, false, now, 0) == USB_STOP);
        assert(usb_action(false, true, true, now, 0) == USB_WAIT);
        assert(usb_action(true, true, false, now, 0) == USB_WAIT);
        assert(usb_action(true, true, true, now, 0) == USB_WAIT);
        assert(usb_action(true, false, false, now, now) == USB_START);
        assert(usb_action(true, false, false, now, now + 30) == USB_WAIT);
    }
}
