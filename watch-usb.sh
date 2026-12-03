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
driver_pid=
retry_at=0
connected=0

stop_driver() {
    if [ -n "$driver_pid" ]; then
        kill -TERM "$driver_pid" 2>/dev/null || :
        wait "$driver_pid" 2>/dev/null || :
        driver_pid=
    fi
}

trap 'stop_driver; exit 0' INT TERM HUP

while :; do
    if /usr/sbin/ioreg -p IOUSB -l -w0 | usb_matches; then
        if [ "$connected" -eq 0 ]; then
            connected=1
            retry_at=0
            echo "GT8607 connected."
        fi
        if [ -n "$driver_pid" ] && ! kill -0 "$driver_pid" 2>/dev/null; then
            wait "$driver_pid" 2>/dev/null
            echo "GT8607 driver stopped (status $?)."
            driver_pid=
            retry_at=$(( $(/bin/date +%s) + 30 ))
        fi
        if [ -z "$driver_pid" ] && [ "$(/bin/date +%s)" -ge "$retry_at" ]; then
            GT8607_BACKGROUND=1 ./gt8607 --pen --shortcut-script my-shortcuts.txt &
            driver_pid=$!
        fi
    else
        if [ "$connected" -eq 1 ]; then
            echo "GT8607 disconnected."
        fi
        connected=0
        stop_driver
    fi
    /bin/sleep 1
done
