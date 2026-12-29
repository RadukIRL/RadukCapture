#!/usr/bin/env python3
"""2026-12-27: the live page's Telemetry deck is the app's Telemetry deck.

The owner: "Recreate the same telemetry panels though, and from here
forward I want those maintained as the same. This way when I am at a star
party I can just give people my website."

The relay on Google Cloud draws the deck for the live page with the app's
own code: cloud/live-relay/deck/render.cpp compiles src/core/DeckJson.h and
everything it includes (TelemetryScene.h, Raster3D.h, DeckLayout.h,
FocusHud.h and theirs). Cloud Run builds from cloud/live-relay alone, so it
holds a copy of those headers in cloud/live-relay/deck/core/. This keeps
the copy exactly the app's: the same files, byte for byte, and no others.

A change to a panel in the app therefore fails CI until the copy is
refreshed (python tools/deck_sync.py), and the next relay deploy draws the
changed panel on the website.

One more drift it stops: a field added to the deck's feed (TelemetryScene.h
Data, Capture, HistRow, PoseSample, Drive; FocusEnv.h Sample, Marker;
FocusHud.h Line) that DeckJson.h does not carry would be drawn in the app
and missing on the website. Every member of those structs must appear in
DeckJson.h, which writes and reads it. (Data's panel is not carried: the
cloud rebuilds it from the history with the app's own BuildPanel.)

The page puts the deck's words over the picture in the app's own fonts
(site/public/fonts, from assets/fonts); those copies are checked too.

  python tools/deck_sync.py              refresh the copy
  python tools/deck_sync.py --check      CI: fail if the copy differs
  python tools/deck_sync.py --self-test
"""
import os
import re
import shutil
import sys
import tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SRC = os.path.join(ROOT, "src", "core")
DEST = os.path.join(ROOT, "cloud", "live-relay", "deck", "core")
ENTRY = "DeckJson.h"
FONT_SRC = os.path.join(ROOT, "assets", "fonts")
FONT_DEST = os.path.join(ROOT, "site", "public", "fonts")
FONTS = ["SpaceMono-Regular.ttf", "SpaceMono-Bold.ttf", "BarlowCondensed-Regular.ttf",
         "BarlowCondensed-Bold.ttf", "OFL-SpaceMono.txt", "OFL-BarlowCondensed.txt"]
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def closure(src_dir, entry):
    """Every header entry pulls in with #include "X.h", found in src_dir."""
    seen, todo, missing = set(), [entry], []
    while todo:
        name = todo.pop()
        if name in seen:
            continue
        path = os.path.join(src_dir, name)
        if not os.path.isfile(path):
            missing.append(name)
            continue
        seen.add(name)
        with open(path, encoding="utf-8", errors="replace") as f:
            for inc in INCLUDE.findall(f.read()):
                if "/" in inc or "\\" in inc:
                    missing.append(f"{inc} (from {name}: the copy takes headers beside it only)")
                    continue
                todo.append(inc)
    return sorted(seen), missing


def read(path):
    with open(path, "rb") as f:
        return f.read()


def problems(src_dir, dest_dir, entry=ENTRY):
    files, missing = closure(src_dir, entry)
    out = [f"src/core is missing {m}" for m in missing]
    have = sorted(os.listdir(dest_dir)) if os.path.isdir(dest_dir) else []
    for name in files:
        d = os.path.join(dest_dir, name)
        if not os.path.isfile(d):
            out.append(f"{name}: not in the relay's copy")
        elif read(d) != read(os.path.join(src_dir, name)):
            out.append(f"{name}: the relay's copy differs from src/core")
    for name in have:
        if name not in files:
            out.append(f"{name}: in the relay's copy but no longer used by {entry}")
    return out, files


# The deck's data, struct by struct: every member must travel in DeckJson.h.
CARRIED = [("TelemetryScene.h", s) for s in ("Data", "Capture", "HistRow", "PoseSample", "Drive")] + \
          [("FocusEnv.h", s) for s in ("Sample", "Marker")] + [("FocusHud.h", "Line")] + \
          [("WeatherLines.h", "Reading")]   # phase 240.0: the WEATHER scene's reading
# Rebuilt in the cloud from what is carried, with the app's own code.
REBUILT = {("Data", "panel")}


def members(text, struct):
    """The data members of `struct` in a header: functions, nested types and
    constants left out; `int a = 0, b = 0;` gives a and b."""
    m = re.search(r"\bstruct\s+" + struct + r"\s*\{", text)
    if not m:
        return None
    i, depth, body = m.end(), 1, []
    while i < len(text) and depth:
        c = text[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif depth == 1:
            body.append(c)
        i += 1
    body = re.sub(r"//[^\n]*", "", "".join(body))
    out = []
    for decl in body.split(";"):
        decl = decl.strip()
        if not decl or decl.startswith(("struct", "enum", "static", "using", "constexpr", "friend")):
            continue
        if "(" in decl.split("=")[0]:
            continue   # a function
        parts, dep, cur = [], 0, ""
        for ch in decl:
            if ch in "<(":
                dep += 1
            elif ch in ">)":
                dep -= 1
            if ch == "," and dep == 0:
                parts.append(cur)
                cur = ""
            else:
                cur += ch
        parts.append(cur)
        for p in parts:
            ids = re.findall(r"[A-Za-z_]\w*", re.sub(r"\[[^\]]*\]", "", p.split("=")[0]))
            if ids:
                out.append(ids[-1])
    return out


def carried_problems(src_dir):
    out = []
    json_text = open(os.path.join(src_dir, ENTRY), encoding="utf-8").read()
    for header, struct in CARRIED:
        ms = members(open(os.path.join(src_dir, header), encoding="utf-8").read(), struct)
        if ms is None:
            out.append(f"{header}: struct {struct} not found (update CARRIED in tools/deck_sync.py)")
            continue
        for name in ms:
            if (struct, name) in REBUILT:
                continue
            if not re.search(r"\." + name + r"\b", json_text):
                out.append(f"{header} {struct}::{name} is not carried by {ENTRY} (the website would miss it)")
    return out


def font_problems():
    out = []
    for name in FONTS:
        s, d = os.path.join(FONT_SRC, name), os.path.join(FONT_DEST, name)
        if not os.path.isfile(s):
            out.append(f"assets/fonts/{name}: missing")
        elif not os.path.isfile(d):
            out.append(f"site/public/fonts/{name}: missing")
        elif read(s) != read(d):
            out.append(f"site/public/fonts/{name}: differs from assets/fonts")
    return out


def write(src_dir, dest_dir, entry=ENTRY):
    files, missing = closure(src_dir, entry)
    if missing:
        raise SystemExit("deck_sync: " + "; ".join(missing))
    os.makedirs(dest_dir, exist_ok=True)
    for name in os.listdir(dest_dir):
        if name not in files:
            os.remove(os.path.join(dest_dir, name))
    for name in files:
        shutil.copyfile(os.path.join(src_dir, name), os.path.join(dest_dir, name))
    return files


def self_test():
    with tempfile.TemporaryDirectory() as t:
        s, d = os.path.join(t, "s"), os.path.join(t, "d")
        os.makedirs(s)
        open(os.path.join(s, "A.h"), "w").write('#include "B.h"\n#include <vector>\n')
        open(os.path.join(s, "B.h"), "w").write("// b\n")
        open(os.path.join(s, "C.h"), "w").write("// not used\n")
        p, files = problems(s, d, "A.h")
        assert files == ["A.h", "B.h"], files
        assert len(p) == 2, p
        write(s, d, "A.h")
        assert problems(s, d, "A.h")[0] == []
        open(os.path.join(s, "B.h"), "w").write("// b changed\n")
        assert any("differs" in x for x in problems(s, d, "A.h")[0])
        write(s, d, "A.h")
        open(os.path.join(d, "Old.h"), "w").write("")
        assert any("no longer used" in x for x in problems(s, d, "A.h")[0])
        open(os.path.join(s, "A.h"), "w").write('#include "../x/Z.h"\n')
        assert any("beside it only" in x for x in problems(s, d, "A.h")[0])
    t = """struct S {
        std::array<uint8_t, 128> v{};   // a, comment
        int a = 0, b = 0;
        std::array<uint8_t, 128> r{}, g{}, bb{};
        struct In { int no; };
        bool Any() const { return a > 0; }
        static constexpr int kNo = 1;
        std::vector<In> list;
        double aux[kAux] = {NAN, NAN};
    };"""
    assert members(t, "S") == ["v", "a", "b", "r", "g", "bb", "list", "aux"], members(t, "S")
    print("deck_sync self-test: PASS")


def main():
    if "--self-test" in sys.argv:
        self_test()
        return 0
    if "--check" in sys.argv:
        p, files = problems(SRC, DEST)
        p += font_problems() + carried_problems(SRC)
        if p:
            print("deck_sync: the live page's copy of the Telemetry deck is not the app's:")
            for x in p:
                print("  " + x)
            print("Run: python tools/deck_sync.py   (then commit cloud/live-relay/deck/core and site/public/fonts)")
            return 1
        print(f"deck_sync: the relay's deck code is the app's ({len(files)} headers)")
        return 0
    files = write(SRC, DEST)
    os.makedirs(FONT_DEST, exist_ok=True)
    for name in FONTS:
        shutil.copyfile(os.path.join(FONT_SRC, name), os.path.join(FONT_DEST, name))
    print(f"deck_sync: copied {len(files)} headers to cloud/live-relay/deck/core and {len(FONTS)} font files to site/public/fonts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
