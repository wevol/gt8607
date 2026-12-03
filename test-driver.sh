#!/bin/sh
set -eu
cd "$(dirname "$0")"
domain="gui/$(/usr/bin/id -u)"
service="$domain/local.gt8607.usb"
plist="$HOME/Library/LaunchAgents/local.gt8607.usb.plist"
restore=0

if [ ! -x ./gt8607-test ] || [ ! -r my-shortcuts.txt ]; then
    echo "The test executable and my-shortcuts.txt are required." >&2
    exit 1
fi

cleanup() {
    code=$?
    trap - EXIT
    if [ "$restore" -eq 1 ]; then
        if ! /bin/launchctl bootstrap "$domain" "$plist"; then
            echo "Could not restart the GT8607 USB monitor." >&2
            code=1
        fi
    fi
    exit "$code"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

if /bin/launchctl print "$service" >/dev/null 2>&1; then
    if [ ! -r "$plist" ]; then
        echo "Cannot restore the USB monitor without its LaunchAgent file." >&2
        exit 1
    fi
    /bin/launchctl bootout "$service"
    restore=1
fi

./gt8607-test --pen --shortcut-script my-shortcuts.txt
