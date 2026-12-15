#!/bin/bash
# Usage: run.sh /path/to/wine64
# Tests a Wine that already has the patched comdlg32 installed. Uses a temporary prefix, a private
# D-Bus session and no display, so it doesn't touch your prefixes or open any window.
# Needs: x86_64-w64-mingw32-gcc, dbus-run-session, python3 with dbus and gi
set -e
here=$(dirname "$(readlink -f "$0")")
if [ -z "$PORTAL_TEST_BUS" ]; then
    wine=$(readlink -f "$1"); [ -x "$wine" ] || { echo "usage: $0 /path/to/wine64"; exit 2; }
    PORTAL_TEST_BUS=1 exec dbus-run-session -- "$0" "$wine"
fi
wine=$1; tmp=$(mktemp -d)
server=$(dirname "$wine")/wineserver; [ -x "$server" ] || server=wineserver
export WINEPREFIX=$tmp/prefix WINEARCH=win64 WINEDEBUG=${WINEDEBUG:--all} WINEDLLOVERRIDES="mscoree,mshtml=" LC_ALL=C.UTF-8
unset DISPLAY WAYLAND_DISPLAY
trap '"$server" -k 2>/dev/null; kill $mock 2>/dev/null; rm -rf "$tmp"' EXIT

x86_64-w64-mingw32-gcc -w -finput-charset=UTF-8 -o "$tmp/test.exe" "$here/test.c" -lole32 -luuid -lcomdlg32
mkdir "$tmp/out"; touch "$tmp/out/exists.flac" "$tmp/out/two.flp"
python3 "$here/mock_portal.py" "$tmp/out" > "$tmp/mock.log" & mock=$!
WINEDEBUG= timeout 300 "$wine" wineboot -i > "$tmp/boot.log" 2>&1 ||
    { echo "FAIL: can't create a prefix"; tail -20 "$tmp/boot.log"; exit 1; }
"$wine" reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d null /f > /dev/null 2>&1
"$server" -k || true  # restart the desktop with the null driver
WINE_FORCE_PORTAL=1 timeout 90 "$wine" "$tmp/test.exe" > "$tmp/raw.txt" || echo "test.exe failed: $?" >> "$tmp/raw.txt"

dos=Z:$(echo "$tmp" | tr / '\\')
python3 - "$tmp/raw.txt" "$dos" > "$tmp/result.txt" <<'P'
import re, sys
text = open(sys.argv[1], encoding='utf-8').read().replace('\r', '').replace(sys.argv[2] + '\\out', 'OUT')
text = re.sub(r' off=\d+', '', text); text = re.sub(r' ext=\d+', '', text)
print('\n'.join(l.rstrip() for l in text.splitlines()))
P
[ -n "$UPDATE" ] && cp "$tmp/result.txt" "$here/expected.txt"
if diff -u "$here/expected.txt" "$tmp/result.txt"; then echo "PASS"; else echo "FAIL"; cat "$tmp/mock.log"; exit 1; fi
