#!/usr/bin/env python3
"""
gen_exports.py - regenerate the Watcom wlink EXPORT directive for MiniMSI.

Why this exists: Open Watcom's __declspec(dllexport) support embeds export
records in the object file using the function's fully DECORATED internal
name (e.g. "_glViewport@16" - leading underscore from its default C name
mangling, trailing @N from __stdcall), not the plain name GLQuake's import
table actually asks for ("glViewport"). So the DLL has to be linked with
an explicit `EXPORT plainname=_decoratedname` for every function, and the
decorated form depends on each function's exact parameter list - not
something to maintain by hand if the code changes.

This script reads the real decorated names straight out of a `dmpobj`
dump of the compiled minimsi.o/.obj (so it's always ground truth, never a
guess), matches them against the plain names listed in minimsi.def's
EXPORTS section, and writes the wlink EXPORT directive text (each
decorated name single-quoted, which matters: wlink's directive-file
parser treats a bare, unquoted '@' as an "include another directive
file" token, so an unquoted _Name@N in the EXPORT list makes wlink try
to open a file named after the number and fail with a confusing
"cannot open <N>" error).

Usage:
    dmpobj minimsi.o > dump.txt      # or minimsi.obj on Windows
    python3 gen_exports.py dump.txt minimsi.def > exports.txt
    # then in your .lnk file:
    #   export <contents of exports.txt, pasted after "export ">
"""
import re
import sys


def parse_decorated_names(dump_path):
    decorated = {}
    with open(dump_path) as f:
        for line in f:
            if "Type:0" not in line:
                continue
            m = re.search(r"'(_[A-Za-z0-9_]+)(@[0-9]+)?'", line)
            if not m:
                continue
            full = m.group(0).strip("'")
            plain = full.lstrip("_").split("@")[0]
            # First match wins; a function should only have one PUBDEF.
            decorated.setdefault(plain, full)
    return decorated


def parse_def_exports(def_path):
    names = []
    in_exports = False
    with open(def_path) as f:
        for line in f:
            line = line.strip()
            if line == "EXPORTS":
                in_exports = True
                continue
            if in_exports and line:
                names.append(line)
    return names


def main():
    if len(sys.argv) != 3:
        print(f"usage: {sys.argv[0]} <dmpobj-dump.txt> <minimsi.def>", file=sys.stderr)
        sys.exit(1)

    decorated = parse_decorated_names(sys.argv[1])
    names = parse_def_exports(sys.argv[2])

    pairs = []
    missing = []
    for n in names:
        if n in decorated:
            pairs.append(f"{n}='{decorated[n]}'")
        else:
            missing.append(n)

    if missing:
        print(f"WARNING: {len(missing)} export(s) from {sys.argv[2]} were not "
              f"found in the object dump - did you compile with -ecc first, "
              f"and does minimsi.def still match minimsi.c's function list?",
              file=sys.stderr)
        for n in missing:
            print(f"  missing: {n}", file=sys.stderr)

    print(",".join(pairs))


if __name__ == "__main__":
    main()
