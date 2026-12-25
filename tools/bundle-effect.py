#!/usr/bin/env python3
"""Puts an Umberfield plugin into The Workshop (and so into Modular DAW), or updates one that is already there.

    python tools/bundle-effect.py ../PreAmble --blurb "Eleven preamps in one"
    python tools/bundle-effect.py ../PreAmble                 (later, to take over its changes)

Copies the plugin's Source folder, the assets it compiles in and its JUCE-free tests to Source/effects/<id>, leaves out
createPluginFilter (The Workshop has its own), and writes effect.txt the first time. The build then finds it by itself.
A repository that holds several plugins with one CMakeLists.txt needs the plugin's folder, and the folder they share:

    python tools/bundle-effect.py ../UmberfieldPedals --source umber --shared common --id burntumber --blurb "..."

Names that another effect uses too (classes and namespaces, but for the shared ufx) get the effect's id in front, so
that two plugins can't mix in one program.
The Workshop's own changes to an effect are overwritten, so make changes in the plugin's repository and run this again.
"""
import argparse, pathlib, re, shutil, sys

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("repo", type=pathlib.Path, help="the plugin's repository")
ap.add_argument("--id", help="folder name and id in saved rigs (default: the project name in lower case); never change it later")
ap.add_argument("--name", help="name in the menu (default: the plugin's own name)")
ap.add_argument("--blurb", help="one line for the menu; needed the first time")
ap.add_argument("--category", help="its group in the menu, from the list in Source/EffectFactory.h")
ap.add_argument("--source", default="Source", help="the folder with the plugin's code (default: Source)")
ap.add_argument("--shared", help="a folder of code that the repository's plugins share")
a = ap.parse_args()

root = pathlib.Path(__file__).resolve().parent.parent
cmake = (a.repo / "CMakeLists.txt").read_text(encoding="utf-8")
project = re.search(r"project\s*\(\s*(\w+)", cmake).group(1)
fx = a.id or project.lower()
if not re.fullmatch(r"[a-z0-9]+", fx):
    sys.exit("The id can only have small letters and digits.")
dest = root / "Source" / "effects" / fx

sources = {}                   # where each file goes, and what is in it
several = a.source != "Source"
for folder, to in ((a.source, "."), (a.shared, a.shared)):
    if folder:
        for p in sorted((a.repo / folder).glob("*") if several else (a.repo / folder).rglob("*")):
            if p.suffix in (".h", ".cpp") and p.name != "StandaloneApp.cpp":    # the standalone program's window
                sources[pathlib.Path(to) / p.relative_to(a.repo / folder)] = p.read_text(encoding="utf-8")
if a.shared:
    sources = {q: s.replace(f'"../{a.shared}/', f'"{a.shared}/') for q, s in sources.items()}
    used, new = set(), {q for q in sources if q.parts[0] != a.shared}
    while new:                 # only the shared files this plugin includes, and the .cpp beside a header it includes
        used |= new
        names = {n for q in new for n in re.findall(r'#include "(?:[\w.]+/)*(\w+)\.h"', sources[q])}
        new = {q for q in sources if q.stem in names} - used
    sources = {q: s for q, s in sources.items() if q in used}
everything = "\n".join(sources.values())
entry = re.search(r"createPluginFilter\s*\(\s*\)\s*\{\s*return\s+new\s+(\w+)", everything)
if not entry:
    sys.exit("No createPluginFilter() { return new ...; } found, so I can't tell which class the plugin is.")
cls = entry.group(1)

# A pedal is a shared class around its circuit: createPluginFilter() { return new ProcessorFor<umber::Circuit> (Spec { ... }); }
# Here it becomes a class of its own, in the PluginProcessor.h the build looks for.
if cls == "ProcessorFor":
    for q, s in sources.items():
        m = re.search(r"juce::AudioProcessor\* JUCE_CALLTYPE createPluginFilter\(\)\s*\{\s*return new ProcessorFor<([\w:]+)> \((.*)\);\s*\}\s*$", s, re.S)
        if m:
            cls = re.search(r'Spec \{ "([^"]+)"', m.group(2)).group(1).replace(" ", "") + "Processor"
            own_header = re.search(r'#include "(\w+Dsp\.h)"', s).group(1)
            sources[q] = s[:m.start()] + f"{cls}::{cls}() : ProcessorFor ({m.group(2)}) {{}}\n"
            sources[q] = sources[q].replace(f'#include "{own_header}"', '#include "PluginProcessor.h"')
            sources[pathlib.Path("PluginProcessor.h")] = (f'#pragma once\n#include "{a.shared}/Processor.h"\n#include "{own_header}"\n\n'
                f"class {cls} final : public pedal::ProcessorFor<{m.group(1)}>\n{{\npublic:\n    {cls}();\n}};\n")
            break
    sources = {q: s.replace("class ProcessorFor final :", "class ProcessorFor :") for q, s in sources.items()}

def global_classes(text):
    """Names of the classes that are outside every namespace, but for ones only named in passing."""
    text = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])\'', "", text, flags=re.S)
    found, depth = set(), 0
    for m in re.finditer(r"[{}]|\b(?:class|struct)\s+(\w+)\s*(?:final\s*)?(?=[:{])", text):
        if m.group(0) == "{": depth += 1
        elif m.group(0) == "}": depth -= 1
        elif depth == 0: found.add(m.group(1))
    return found

def namespaces(text):
    return set(re.findall(r"(?m)^namespace (\w+)", text)) - {"ufx"}

theirs = set().union(*(namespaces(f.read_text(encoding="utf-8")) for f in (root / "Source" / "effects").rglob("*")
                       if f.suffix in (".h", ".cpp") and dest not in f.parents and "tests" not in f.parts))
clashing = {"look", "amp", "pedal"} | (theirs & set().union(*(namespaces(s) for s in sources.values())))
others = set().union(*(global_classes(f.read_text(encoding="utf-8")) for f in (root / "Source").rglob("*")
                       if f.suffix in (".h", ".cpp") and dest not in f.parents and "tests" not in f.parts))
mine = set().union(*(global_classes(s) for s in sources.values()))
taken = sorted((mine & others) - {cls})
if cls in others:
    sys.exit(f"The class {cls} is in The Workshop already. Give the plugin's class another name.")

def separate(s):
    """Gives names that other effects use too the effect's id in front."""
    for ns in sorted(clashing):
        s = re.sub(rf"\bnamespace {ns}\b", f"namespace {fx}{ns}", s)
        s = re.sub(rf"\b{ns}::", f"{fx}{ns}::", s)
    for c in taken:
        s = re.sub(rf'(?<![\w:."]){c}\b', fx.capitalize() + c, s)
        s = re.sub(rf"\b{fx.capitalize()}{c}::{c}\b", f"{fx.capitalize()}{c}::{fx.capitalize()}{c}", s)
    return s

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
blocks = list(re.finditer(r"juce_add_binary_data\s*\(\s*(\w+)(.*?)\)", cmake, re.S))
if several:                    # only what this plugin's own line links
    line = re.search(rf"(?m)^\w+\s*\(\s*\w+\s+{a.source}\s.*$", cmake)
    blocks = [b for b in blocks if line and re.search(rf"\bLIBS\b.*\b{b.group(1)}\b", line.group(0))]
data = blocks[0] if blocks else None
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
for path, s in sources.items():
    s = re.sub(r"(?m)^.*createPluginFilter\s*\(\s*\).*\n?", "", s)
    s = separate(s)
    if re.fullmatch(r'\s*#include "PluginProcessor.h"\s*', s) and path.suffix == ".cpp":
        continue                               # a file that only held createPluginFilter
    q = dest / path
    q.parent.mkdir(parents=True, exist_ok=True)
    q.write_text(s, encoding="utf-8", newline="\n")
if assets:
    (dest / "assets").mkdir()
    licences = [f for f in sorted({*(a.repo / "assets").rglob("*OFL*.txt"), *(g for x in assets for g in x.parent.glob("*OFL*.txt"))})
                if not several or any(x.name.startswith(f.name.split("-")[0]) for x in assets)]
    for f in assets + licences:
        shutil.copy(f, dest / "assets")
for f in a.repo.glob("FONTS-LICENSE.txt"):      # fonts that are in the code
    shutil.copy(f, dest)
for p in sorted((a.repo / "tests").glob("*.cpp")):
    s = p.read_text(encoding="utf-8")
    if several and set(re.findall(r'"\.\./(\w+)/', s)) != {a.source}:
        continue                               # it tests other plugins as well
    if "juce" not in re.sub("juce-free|without juce", "", s.lower()):
        (dest / "tests").mkdir(exist_ok=True)
        s = separate(s.replace(f'"../{a.source}/', '"../'))
        (dest / "tests" / p.name).write_text(s, encoding="utf-8", newline="\n")
manifest.write_text(text, encoding="utf-8", newline="\n")
print(f"{dest.relative_to(root)}:\n{text}")
