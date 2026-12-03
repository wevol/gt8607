#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
mkdir -p "$temp/Library/LaunchAgents"
: > "$temp/Library/LaunchAgents/local.gt8607.usb.plist"
: > "$temp/my-shortcuts.txt"
sed 's|/bin/launchctl|./mock-launchctl|g' test-driver.sh > "$temp/test-driver.sh"
cat > "$temp/mock-launchctl" <<'MOCK'
#!/bin/sh
printf '%s\n' "$1" >> calls
case "$1" in
    print) exit "$PRINT_STATUS" ;;
    bootout) exit "$BOOT_STATUS" ;;
    bootstrap) exit "$RESTORE_STATUS" ;;
esac
MOCK
cat > "$temp/gt8607-test" <<'MOCK'
#!/bin/sh
echo driver >> calls
if [ "$DRIVER_STATUS" -eq 130 ]; then kill -INT "$PPID"; fi
exit "$DRIVER_STATUS"
MOCK
chmod +x "$temp/mock-launchctl" "$temp/gt8607-test"
for scenario in '0 0 0 0' '0 0 0 1' '0 0 0 130' '0 1 0 0' '0 0 1 0' '1 0 0 0'; do
    set -- $scenario
    export PRINT_STATUS="$1" BOOT_STATUS="$2" RESTORE_STATUS="$3" DRIVER_STATUS="$4"
    : > "$temp/calls"
    status=0
    HOME="$temp" sh "$temp/test-driver.sh" 2>"$temp/error" || status=$?
    calls=$(tr '\n' ' ' < "$temp/calls")
    if [ "$PRINT_STATUS" -ne 0 ]; then
        [ "$calls" = 'print driver ' ] && [ "$status" -eq 0 ]
    elif [ "$BOOT_STATUS" -ne 0 ]; then
        [ "$calls" = 'print bootout ' ] && [ "$status" -eq 1 ]
    else
        [ "$calls" = 'print bootout driver bootstrap ' ]
        if [ "$RESTORE_STATUS" -ne 0 ]; then
            [ "$status" -eq 1 ]
        else
            [ "$status" -eq "$DRIVER_STATUS" ]
        fi
    fi
done
echo "Exclusive driver handoff properties passed."
