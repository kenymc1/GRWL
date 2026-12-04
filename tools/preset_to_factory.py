#!/usr/bin/env python3
"""Turns presets saved in TOXN (.toxnpreset files) into factory preset entries for Source/Presets.h.

    python3 tools/preset_to_factory.py "My Growl.toxnpreset" "Big Sub.toxnpreset" [--category TEAROUT] [--tag "SOME LINE"]

Prints one v.push_back (...) line per preset, listing only the values that differ from the defaults, plus its
macros when they differ from the standard ones. Paste them into factoryPresets() in Source/Presets.h, in the bank
they belong to. Warnings go to stderr: a preset that uses a SAMPLE or its own wavetable ("Yours") needs that file
shipped with the plugin before it can be a factory preset.

The defaults come from tools/param_defaults.json. When the parameters change, rebuild it:
    c++ -std=c++17 -I Source tools/dump_defaults.cpp -o /tmp/dump_defaults && /tmp/dump_defaults > tools/param_defaults.json
"""
import argparse
import json
import os
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))

# the macros every factory preset gets unless it says otherwise (ToxnAudioProcessor::resetMacros)
STANDARD_MACROS = [
    (1, "growl", 0.7), (1, "body", 0.25),
    (2, "mangle", 0.4), (2, "grit1_drive", 0.35),
    (3, "talk_vowel", 0.8), (3, "comb_tune", 0.25),
    (4, "filt_cutoff", 0.45), (4, "wt_pos", 0.7), (4, "mid_fm", 0.4),
]
USER_TABLE = 6   # wt_table: "Yours"


def fmt(v):
    r = round(v, 2)
    return str(int(r)) if abs(r - round(r)) < 1e-6 else ("%g" % r)


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def convert(path, defaults, category, tag):
    root = ET.parse(path).getroot()
    if root.tag != "ToxnPreset":
        raise ValueError("%s is not a TOXN preset" % path)
    name = root.get("name") or os.path.splitext(os.path.basename(path))[0]
    vals = {}
    for e in root.iter("PARAM"):
        pid, v = e.get("id"), float(e.get("value", "0"))
        d = defaults.get(pid)
        if d is None:
            print("  %s: skipped %s (not a parameter in this version)" % (name, pid), file=sys.stderr)
            continue
        v = min(max(v, d["min"]), d["max"])
        if d["kind"] != 0:
            v = round(v)
        if abs(v - d["def"]) > 1e-4 * max(1.0, abs(d["max"] - d["min"])):
            vals[pid] = v

    if root.find("SAMPLE") is not None:
        print("  %s: uses a SAMPLE (%s); ship that sound with TOXN or switch SAMPLE off" % (name, root.find("SAMPLE").get("name")), file=sys.stderr)
    if int(round(vals.get("wt_table", defaults["wt_table"]["def"]))) == USER_TABLE and vals.get("mid_type", 0) >= 1:
        wt = root.find("WAVETABLE")
        print("  %s: plays its own wavetable (%s); ship it as a factory table first" % (name, wt.get("name") if wt is not None else "missing"), file=sys.stderr)

    macros = []
    mx = root.find("MACROS")
    if mx is not None:
        macros = [(int(a.get("macro")), a.get("id"), round(float(a.get("depth", "0.5")), 3)) for a in mx.iter("ASSIGN")]
    same = sorted(macros) == sorted(STANDARD_MACROS) or mx is None

    if category is None:
        category = "TEAROUT" if (vals.get("talk_on", 0) > 0.5 or vals.get("move_on", 0) > 0.5 or vals.get("mangle", 0) > 0) else "808"
    if tag is None:
        t = root.get("tag") or ""
        tag = t if t and not t.startswith("YOUR ") else ("TEAROUT" if category == "TEAROUT" else "808")

    items = ["{ %s, %s }" % (cstr(k), fmt(v)) for k, v in vals.items()]
    lines, cur = [], ""
    for it in items:
        if len(cur) + len(it) > 110:
            lines.append(cur.rstrip())
            cur = ""
        cur += it + ", "
    if cur:
        lines.append(cur.rstrip().rstrip(","))
    if lines:
        lines[-1] = lines[-1].rstrip(",")
    body = ("\n            " + "\n            ".join(lines)) if lines else ""
    out = "        v.push_back ({ %s, %s, %s, {%s }" % (cstr(name), cstr(category), cstr(tag.upper()), body)
    if not same:
        ms = ", ".join("{ %d, %s, %s }" % (m, cstr(i), fmt(d)) for m, i, d in macros)
        out += ",\n            { %s }" % ms
    out += " });"
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("presets", nargs="+")
    ap.add_argument("--category", choices=["808", "TEAROUT"])
    ap.add_argument("--tag")
    ap.add_argument("--defaults", default=os.path.join(HERE, "param_defaults.json"))
    a = ap.parse_args()
    with open(a.defaults) as f:
        defaults = json.load(f)
    for p in a.presets:
        print(convert(p, defaults, a.category, a.tag))


if __name__ == "__main__":
    main()
