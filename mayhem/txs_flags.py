#!/usr/bin/env python3
"""Print the compile flags / link inputs of upstream's `texstudio` target, so mayhem/build.sh can
compile harnesses like upstream's main.cpp and link them against every other texstudio object.
usage: txs_flags.py <build dir> cflags|objs|libs
       txs_flags.py <build dir> tu <source path suffix>   (that TU's flags, without -o/-c, and its object)"""
import json, os, shlex, subprocess, sys

bdir, what = sys.argv[1], sys.argv[2]
if what in ("cflags", "tu"):
    cmds = json.load(open(f"{bdir}/compile_commands.json"))
    suffix = "/src/main.cpp" if what == "cflags" else sys.argv[3]
    entry = next(c for c in cmds if c["file"].endswith(suffix))
    a = shlex.split(entry["command"])[1:]
    out, i = [], 0
    while i < len(a):
        if a[i] in ("-o", "-c"):
            i += 2; continue
        if a[i] == "-Xclang" and i + 1 < len(a) and a[i + 1] in ("-include-pch", "-include"):
            i += 4; continue
        if a[i] == "-Winvalid-pch":
            i += 1; continue
        out.append(a[i]); i += 1
    if what == "tu":
        o = shlex.split(entry["command"])
        out = [entry["file"], os.path.join(entry["directory"], o[o.index("-o") + 1])] + out
    print(shlex.join(out))
    sys.exit(0)
line = subprocess.check_output(["ninja", "-C", bdir, "-t", "commands", "texstudio"], text=True).strip().splitlines()[-1]
a = shlex.split(line)
seg = a[a.index("&&") + 1:]
seg = seg[:seg.index("&&")] if "&&" in seg else seg
objs = [x for x in seg if x.endswith(".o") and not x.endswith("/main.cpp.o")]
libs, skip = [], False
for j, x in enumerate(seg[1:], 1):
    if skip:
        skip = False; continue
    if x == "-o":
        skip = True; continue
    if x == "-Xlinker" and j + 1 < len(seg) and seg[j + 1].startswith("--dependency-file"):
        skip = True; continue
    if x.endswith(".o"):
        continue
    if x.endswith(".so") or ".so." in x or x.endswith(".a") or x.startswith("-l") or x.startswith("-Wl,"):
        libs.append(x)
if what == "objs":
    print(shlex.join(f"{bdir}/{o}" if not o.startswith("/") else o for o in objs))
else:
    print(shlex.join(libs))
