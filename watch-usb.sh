#!/bin/sh
set -u

usb_matches() {
    /usr/bin/awk '
        /\+-o / { vendor = product = 0 }
        /"idVendor" = 8569$/ { vendor = 1 }
        /"idProduct" = 114$/ { product = 1 }
        vendor && product { found = 1; exit }
        END { exit !found }
    '
}

if [ "${1:-}" = "--probe" ]; then
    usb_matches
    exit "$?"
fi

cd "$(dirname "$0")" || exit 1
exec ./gt8607-usb-watch --supervise-usb
