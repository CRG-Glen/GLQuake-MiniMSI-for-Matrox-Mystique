#!/bin/sh
# Compiles the real ../minimsi.c natively (Linux/gcc) against stub Windows and
# MSI headers and runs the logic tests - once normally and, if the compiler
# supports it, once more under AddressSanitizer (catches any overrun of the
# command list, vertex arena or other static buffers).
# Needs gcc and the SDK's msi95.h (place it next to ../minimsi.c, as for the real build).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -f "$HERE/../msi95.h" ] || { echo "Put msi95.h next to minimsi.c first" >&2; exit 1; }
W="$(mktemp -d)"
cp "$HERE/test_minimsi.c" "$HERE/windows.h" "$W/"
cp "$HERE/../minimsi.c" "$HERE/../msi95.h" "$W/"
# the SDK header ends with a DOS EOF byte; strip it
python3 -c "d=open('$W/msi95.h','rb').read().replace(b'\x1a',b'');open('$W/msi95.h','wb').write(d)"
cd "$W" && gcc -O0 -g -w -I. test_minimsi.c -o test_minimsi -lm && ./test_minimsi
if gcc -fsanitize=address -x c -o /dev/null - </dev/null 2>/dev/null || echo 'int main(void){return 0;}' | gcc -fsanitize=address -x c -o "$W/asan_probe" - 2>/dev/null; then
    gcc -O1 -g -w -fsanitize=address,undefined -fno-omit-frame-pointer -I. test_minimsi.c -o test_asan -lm
    echo "--- again under AddressSanitizer:"
    ASAN_OPTIONS=detect_leaks=0 ./test_asan | tail -1
fi
