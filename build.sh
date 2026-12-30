#!/bin/sh
# build.sh - builds opengl32.dll from minimsi.c using Open Watcom.
#
# This is the exact, tested sequence that produced a working DLL (verified:
# clean compile, clean link, correct plain-named export table, correct
# imports resolved against both Msi95.dll and the real Win32 import libs).
# It's written for Open Watcom's Linux-hosted tools (binl64).
#
# Prerequisites, all expected in this directory:
#   minimsi.c, minimsi.def  - this project
#   msi95.h, Msi95.lib      - from the official MSISDK (MSI95/ folder),
#                             https://github.com/kytulendu/MSISDK
#
# Usage:
#   WATCOM=/path/to/open-watcom ./build.sh

set -e

: "${WATCOM:?Set WATCOM to your Open Watcom install root first}"
export PATH="$WATCOM/binl64:$PATH"
export INCLUDE="$WATCOM/h/nt;$WATCOM/h"
export LIB="$WATCOM/lib386/nt;$WATCOM/lib386"

HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"

for f in minimsi.c minimsi.def msi95.h Msi95.lib; do
    [ -f "$f" ] || { echo "Missing required file: $f" >&2; exit 1; }
done

# The msi95.h shipped in the SDK has a trailing DOS end-of-file byte
# (0x1A) that Watcom's compiler rejects outright (a real, confirmed
# failure here, not a maybe) - strip it if present. Idempotent: does
# nothing on a copy that's already been cleaned.
if tail -c1 msi95.h | od -An -tx1 | grep -q 1a; then
    echo "== Stripping stray DOS EOF byte from msi95.h =="
    python3 -c "
data = open('msi95.h','rb').read().replace(b'\x1a', b'')
open('msi95.h','wb').write(data)
"
fi

echo "== Compiling minimsi.c (forcing __cdecl default for msi95.h's =="
echo "== undecorated prototypes, so they match Msi95.lib)            =="
# -ox  : full optimisation
# -5s  : schedule for Pentium, stack-based args (explicit -ecc/WINAPI still win)
# -fp5 -fpi87 : Pentium FPU code, inline x87 instead of emulation-capable
#               code - this wrapper does a lot of per-vertex float math
# Override with e.g.  MINIMSI_CFLAGS="-d2" ./build.sh  to build with
# no optimisation and debug information instead.
wcl386 -bt=nt -bd ${MINIMSI_CFLAGS:--ox -5s -fp5 -fpi87} -ecc -c minimsi.c

OBJ=minimsi.o
[ -f "$OBJ" ] || OBJ=minimsi.obj   # Windows-hosted wcc386 names it .obj

echo "== Dumping object to find the real decorated export names =="
dmpobj "$OBJ" > dump.txt

echo "== Regenerating the export alias list from ground truth =="
python3 gen_exports.py dump.txt minimsi.def > exports.txt
EXPORTS=$(cat exports.txt)

echo "== Writing the linker directive file =="
cat > minimsi.lnk << EOF
system nt_dll
option quiet
name opengl32
file ${OBJ%.*}
library Msi95
library kernel32
library user32
export $EXPORTS
EOF

echo "== Linking =="
rm -f opengl32.dll
wlink @minimsi.lnk

if [ -f opengl32.dll ]; then
    echo "== Success: opengl32.dll built =="
else
    echo "== Link did not produce opengl32.dll - see errors above ==" >&2
    exit 1
fi
