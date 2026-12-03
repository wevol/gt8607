#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
clang -Wall -Wextra -Werror tests/properties.m -framework AppKit \
  -framework ApplicationServices -framework IOKit -o "$build/properties"
if ! "$build/properties" 2>"$build/properties.log"; then
    cat "$build/properties.log" >&2
    exit 1
fi
clang -Wall -Wextra -Werror gt8607.c front-app.m -framework AppKit \
  -framework ApplicationServices -framework IOKit -o "$build/gt8607"
sh -n watch-usb.sh
for product in 0 1 113 114 115 65535; do
    if printf '%s\n' '+-o USB' '"idVendor" = 8569' "\"idProduct\" = $product" |
        ./watch-usb.sh --probe; then
        [ "$product" -eq 114 ]
    else
        [ "$product" -ne 114 ]
    fi
    if printf '%s\n' '+-o Vendor only' '"idVendor" = 8569' '+-o Product only' \
        "\"idProduct\" = $product" | ./watch-usb.sh --probe; then
        exit 1
    fi
done
echo "USB probe properties passed."

sh tests/exclusive.sh
clang -O2 -Wall -Wextra -Werror tests/watch-properties.c \
  -framework CoreFoundation -framework IOKit -o "$build/watch-properties"
"$build/watch-properties"
echo "USB notification supervisor properties passed."
