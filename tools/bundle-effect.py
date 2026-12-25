#!/usr/bin/env python3
"""Puts an Umberfield plugin into The Workshop (and so into Modular DAW), or updates one that is already there.

    python tools/bundle-effect.py ../PreAmble --blurb "Eleven preamps in one"
    python tools/bundle-effect.py ../PreAmble                 (later, to take over its changes)

Copies the plugin's Source folder, the assets it compiles in and its JUCE-free tests to Source/effects/<id>, leaves out
createPluginFilter (The Workshop has its own), and writes effect.txt the first time. The build then finds it by itself.
The Workshop's own changes to an effect are overwritten, so make changes in the plugin's repository and run this again.
"""
import argparse, pathlib, re, shutil, sys

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("repo", type=pathlib.Path, help="the plugin's repository")
ap.add_argument("--id", help="folder name and id in saved rigs (default: the project name in lower case); never change it later")
ap.add_argument("--name", help="name in the menu (default: the plugin's own name)")
ap.add_argument("--blurb", help="one line for the menu; needed the first time")
ap.add_argument("--category", help="its group in the menu, from the list in Source/EffectFactory.h")
a = ap.parse_args()

root = pathlib.Path(__file__).resolve().parent.parent
cmake = (a.repo / "CMakeLists.txt").read_text(encoding="utf-8")
project = re.search(r"project\s*\(\s*(\w+)", cmake).group(1)
fx = a.id or project.lower()
if not re.fullmatch(r"[a-z0-9]+", fx):
    sys.exit("The id can only have small letters and digits.")
dest = root / "Source" / "effects" / fx

sources = {p: p.read_text(encoding="utf-8") for p in sorted((a.repo / "Source").rglob("*")) if p.suffix in (".h", ".cpp")}
everything = "\n".join(sources.values())
entry = re.search(r"createPluginFilter\s*\(\s*\)\s*\{\s*return\s+new\s+(\w+)", everything)
if not entry:
    sys.exit("No createPluginFilter() { return new ...; } found, so I can't tell which class the plugin is.")
cls = entry.group(1)

manifest = dest / "effect.txt"
if manifest.exists():
    text = manifest.read_text(encoding="utf-8")
    text = re.sub(r"(?m)^class:.*$", f"class: {cls}", text)
    for key, value in (("name", a.name), ("blurb", a.blurb), ("category", a.category)):
        if value and not re.search(rf"(?m)^{key}:", text):
            text += f"{key}: {value}\n"
        elif value:
            text = re.sub(rf"(?m)^{key}:.*$", lambda _: f"{key}: {value}", text)
else:
    if not a.blurb:
        sys.exit("This one is new: give it a --blurb for the menu.")
    if dest.exists():
        sys.exit(f"{dest} is there already, without an effect.txt. Pick another --id.")
    own = re.search(r'getName\s*\(\s*\)\s*const\s*(?:override)?\s*\{\s*return\s*"([^"]+)"', everything)
    orders = [int(m.group(1)) for f in (root / "Source" / "effects").glob("*/effect.txt")
              if (m := re.search(r"(?m)^order:\s*(\d+)", f.read_text(encoding="utf-8")))]
    text = f"id: {fx}\nclass: {cls}\nname: {a.name or (own.group(1) if own else project)}\ncategory: {a.category or 'Other'}\norder: {max(orders, default=0) + 10}\nblurb: {a.blurb}\n"

# files compiled in with juce_add_binary_data
data = re.search(r"juce_add_binary_data\s*\(\s*(\w+)(.*?)\)", cmake, re.S)
assets = []
if data:
    ns = re.search(r"NAMESPACE\s+(\w+)", data.group(2))
    header = re.search(r"HEADER_NAME\s+(\S+)", data.group(2))
    ns = ns.group(1) if ns else "BinaryData"
    if ns == "BinaryData" or (header.group(1) if header else "BinaryData.h") != ns + ".h":
        sys.exit("Give the plugin's binary data its own NAMESPACE, and a HEADER_NAME of <namespace>.h, so it can't mix with another's.")
    assets = [a.repo / s for s in re.search(r"SOURCES(.*)", data.group(2), re.S).group(1).split()]
    text = re.sub(r"(?m)^data:.*\n", "", text) + f"data: {ns}\n"

if dest.exists():              # start clean, so files the plugin no longer has go away
    shutil.rmtree(dest)
dest.mkdir(parents=True)
for p, s in sources.items():
    s = re.sub(r"(?m)^.*createPluginFilter\s*\(\s*\).*\n?", "", s)
    # Several plugins draw their panel with a namespace called look. In one program those would mix, so each gets its own.
    s = re.sub(r"\bnamespace look\b", f"namespace {fx}look", s)
    s = re.sub(r"\blook::", f"{fx}look::", s)
    if re.fullmatch(r'\s*#include "PluginProcessor.h"\s*', s) and p.suffix == ".cpp":
        continue                               # a file that only held createPluginFilter
    q = dest / p.relative_to(a.repo / "Source")
    q.parent.mkdir(parents=True, exist_ok=True)
    q.write_text(s, encoding="utf-8", newline="\n")
if assets:
    (dest / "assets").mkdir()
    for f in assets + sorted((a.repo / "assets").glob("*OFL*.txt")):
        shutil.copy(f, dest / "assets")
for p in sorted((a.repo / "tests").glob("*.cpp")):
    s = p.read_text(encoding="utf-8")
    if "juce" not in s.lower().replace("juce-free", ""):
        (dest / "tests").mkdir(exist_ok=True)
        s = s.replace('"../Source/', '"../')
        (dest / "tests" / p.name).write_text(s, encoding="utf-8", newline="\n")
manifest.write_text(text, encoding="utf-8", newline="\n")
print(f"{dest.relative_to(root)}:\n{text}")
