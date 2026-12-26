import re, sys
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import getSampleStyleSheet, ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Table, TableStyle,
                                PageBreak, Preformatted, KeepTogether, Image)
from reportlab.platypus.tableofcontents import TableOfContents

readme, icon, out = sys.argv[1], sys.argv[2], sys.argv[3]
ACC = colors.HexColor('#c8781e')
ss = getSampleStyleSheet()
body = ParagraphStyle('b', parent=ss['BodyText'], fontName='Helvetica', fontSize=9.6, leading=13.2, spaceAfter=4)
bul = ParagraphStyle('bul', parent=body, leftIndent=12, bulletIndent=2, spaceAfter=2)
bul2 = ParagraphStyle('bul2', parent=bul, leftIndent=26, bulletIndent=14)
h1 = ParagraphStyle('h1', parent=ss['Heading1'], fontName='Helvetica-Bold', fontSize=18, textColor=ACC, spaceBefore=6, spaceAfter=10)
h2 = ParagraphStyle('h2', parent=ss['Heading2'], fontName='Helvetica-Bold', fontSize=13, textColor=colors.HexColor('#222222'), spaceBefore=10, spaceAfter=5)
cell = ParagraphStyle('c', parent=body, fontSize=8.6, leading=11, spaceAfter=0)
cellb = ParagraphStyle('cb', parent=cell, fontName='Helvetica-Bold')
code = ParagraphStyle('code', fontName='Courier', fontSize=8.5, leading=11, backColor=colors.HexColor('#f2f2f2'), leftIndent=6)

def inline(t):
    t = t.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
    codes = []
    def keep(m): codes.append(m.group(1)); return '\x00%d\x00' % (len(codes) - 1)
    t = re.sub(r'`([^`]+)`', keep, t)
    t = re.sub(r'\*\*([^*]+)\*\*', r'<b>\1</b>', t)
    t = re.sub(r'(?<![\w*])\*([^*\n]+)\*(?![\w*])', r'<i>\1</i>', t)
    t = re.sub(r'\x00(\d+)\x00', lambda m: '<font face="Courier">%s</font>' % codes[int(m.group(1))], t)
    return t

class Doc(BaseDocTemplate):
    def __init__(self, fn, **kw):
        super().__init__(fn, pagesize=A4, leftMargin=20*mm, rightMargin=20*mm, topMargin=20*mm, bottomMargin=18*mm,
                         title='The Workshop - User Manual', author='Umberfield', **kw)
        f = Frame(self.leftMargin, self.bottomMargin, self.width, self.height, id='f')
        self.addPageTemplates([PageTemplate('p', [f], onPage=self.deco)])
    def deco(self, c, d):
        if d.page == 1: return
        c.saveState(); c.setFont('Helvetica', 8); c.setFillColor(colors.grey)
        c.drawString(20*mm, 10*mm, 'The Workshop  |  Umberfield  |  User Manual'); c.drawRightString(A4[0]-20*mm, 10*mm, str(d.page))
        c.setStrokeColor(ACC); c.line(20*mm, A4[1]-14*mm, A4[0]-20*mm, A4[1]-14*mm); c.restoreState()
    def afterFlowable(self, fl):
        if isinstance(fl, Paragraph) and fl.style.name in ('h1', 'h2'):
            self.notify('TOCEntry', (0 if fl.style.name == 'h1' else 1, fl.getPlainText(), self.page))

story = []
# title page
story.append(Spacer(1, 30*mm))
try: story.append(Image(icon, width=55*mm, height=55*mm))
except Exception: pass
story.append(Spacer(1, 12*mm))
story.append(Paragraph('<font size=30 color="#c8781e"><b>The Workshop</b></font>', ParagraphStyle('t', alignment=1, leading=36)))
story.append(Spacer(1, 6*mm))
story.append(Paragraph('User manual for The Workshop and the Umberfield plugins:<br/>The U-Tuner, TheCommander, Oxyde, LevelTheField and SpaceWheel',
                       ParagraphStyle('s', parent=body, alignment=1, fontSize=12, leading=16)))
story.append(Spacer(1, 8*mm))
story.append(Paragraph('Umberfield Audio  ·  VST3 and standalone  ·  Windows, macOS, Linux', ParagraphStyle('s2', parent=body, alignment=1, textColor=colors.grey)))
story.append(PageBreak())
toc = TableOfContents()
toc.levelStyles = [ParagraphStyle('t0', fontName='Helvetica-Bold', fontSize=10.5, leading=15, leftIndent=0),
                   ParagraphStyle('t1', fontName='Helvetica', fontSize=9.2, leading=12.5, leftIndent=14)]
story.append(Paragraph('Contents', h1.clone('hc')))
story.append(toc)
story.append(PageBreak())

def md(text, top_as_h1=True):
    lines = text.split('\n'); i = 0; para = []
    def flush():
        if para: story.append(Paragraph(inline(' '.join(para)), body)); para.clear()
    while i < len(lines):
        ln = lines[i]
        if ln.startswith('# '):
            flush(); i += 1; continue           # document title: on the cover
        if ln.startswith('## '):
            flush(); story.append(Paragraph(inline(ln[3:]), h1)); i += 1; continue
        if ln.startswith('### '):
            flush(); story.append(Paragraph(inline(ln[4:]), h2)); i += 1; continue
        if ln.startswith('|'):
            flush(); rows = []
            while i < len(lines) and lines[i].startswith('|'):
                cells = [c.strip() for c in lines[i].strip().strip('|').split('|')]
                if not all(re.fullmatch(r'-+', c) for c in cells): rows.append(cells)
                i += 1
            data = [[Paragraph(inline(c), cellb if r == 0 or j == 0 else cell) for j, c in enumerate(row)] for r, row in enumerate(rows)]
            t = Table(data, colWidths=[38*mm, None], repeatRows=1)
            t.setStyle(TableStyle([('BACKGROUND', (0, 0), (-1, 0), colors.HexColor('#f4e3cf')), ('GRID', (0, 0), (-1, -1), 0.4, colors.HexColor('#cccccc')),
                                   ('VALIGN', (0, 0), (-1, -1), 'TOP'), ('ROWBACKGROUNDS', (0, 1), (-1, -1), [colors.white, colors.HexColor('#faf7f2')])]))
            story.append(t); story.append(Spacer(1, 4)); continue
        m = re.match(r'^(\s*)\* (.*)', ln)
        if m:
            flush(); depth = len(m.group(1)); item = m.group(2); i += 1
            while i < len(lines) and lines[i].strip() and not re.match(r'^\s*\* ', lines[i]) and not lines[i].startswith(('#', '|')) and lines[i].startswith(' '):
                item += ' ' + lines[i].strip(); i += 1
            story.append(Paragraph(inline(item), bul2 if depth >= 2 else bul, bulletText='•')); continue
        if ln.startswith('    ') and ln.strip():
            flush(); block = []
            while i < len(lines) and (lines[i].startswith('    ') or not lines[i].strip()):
                block.append(lines[i][4:]); i += 1
            story.append(Preformatted('\n'.join(block).rstrip(), code)); story.append(Spacer(1, 4)); continue
        if not ln.strip(): flush(); i += 1; continue
        para.append(ln.strip()); i += 1
    flush()

INTRO = """## Getting started
### Installing (Windows)
Run **TheWorkshop-Setup.exe** (from the GitHub Actions *TheWorkshop-installer* artefact). Windows SmartScreen warns because the installer is not signed: choose *More info*, then *Run anyway*. The installer offers:
* **VST3 plugin** (always installed) into *Common Files / VST3*, with the scanner and pack installer helpers.
* **Standalone application**: The Workshop as its own program.
* **The U-Tuner**, **TheCommander**, **Oxyde**, **LevelTheField** and **SpaceWheel** have their own installers (*TheUTuner-Setup.exe*, *TheCommander-Setup.exe*, *Oxyde-Setup.exe*, *LevelTheField-Setup.exe*, *SpaceWheel-Setup.exe*), each built in its own repo.
* **Desktop shortcuts** (a tick box on the *Additional tasks* page) for every standalone app you install, and this manual in the Start menu.
### First run
* Open **The Workshop** from the desktop or the Start menu. In the standalone app, open *Options / Audio settings* and pick your audio interface, its sample rate (48 kHz for NAM captures) and which channels are inputs 1 and 2. ASIO and WASAPI exclusive mode are supported where available.
* In a DAW, rescan plugins and insert **The Workshop** (manufacturer *Umberfield Audio*) on a mono or stereo track.
* Click **+ Add effect** to build a chain, or open **TheVirtualPatchbay** to lay out lanes. Save the result with **Save rig**.
"""

SEP = """## The separate plugins
The U-Tuner, TheCommander, Oxyde, LevelTheField and SpaceWheel also come on their own as VST3 plugins and standalone apps, each from its own repo and installer (SpaceWheel is described in its own chapter above). They are the same code as the versions inside The Workshop, so settings sound identical. Each window scales with its corner handle and has the same preset bar, sharing its preset folder with the built-in version.
### The U-Tuner
* The big display shows the note, octave and cents; the needle and colour show how close you are.
* **Reference pitch**: A = 430 to 444 Hz with the slider, or 1 Hz steps with - / +. **440** resets.
* **OUTPUT: THRU / MUTE**: THRU keeps the audio playing while you tune (listen); MUTE silences the output while tuning, like a stage tuner pedal.
### TheCommander (FET compander)
* **Mode**: *Compress* (the FET compressor), *Expand* (the downward expander) or *Compand* (both: loud parts held down, quiet parts pushed down).
* **Ratio buttons** 2:1, 4:1, 8:1, 12:1, 20:1 and **ALL** (all buttons in: a hard, slamming ratio with extra drive and grit).
* **Input** drives the signal into the compressor; **Threshold** sets where it starts; **Attack** 20 us to 0.8 ms; **Release** 50 ms to 1.1 s (it recovers faster from short, deep peaks, as an FET does).
* **Colour** adds the FET's harmonic grain, more as gain reduction grows. **Mix** blends the dry signal for parallel compression. **Output** sets the final level.
* **Expander**: **Threshold**, **Ratio** (1:1 to 1:8) and **Range** (the most it can turn down).
* **SC HPF** keeps low end out of the detector so bass does not pump; **Stereo link** makes both sides move together.
* The **gain reduction** meter shows 0 to -30 dB; IN and OUT show the peaks.
### Oxyde (vintage tape)
* **Machine** styles: *Swiss Studio* (precise studio master, tight lows, high headroom), *Swiss Compact* (semi-pro compact deck, a touch brighter), *Japanese Deck* (1970s home reel-to-reel, warm, softer top, more wow), *Japanese Hi-Fi* (late-70s hi-fi, bright, saturates early) and *American Broadcast* (big tube-era machine, fat head bump, round saturation). They are characters, not copies of any maker's machine.
* **Tape speed** 3.75, 7.5, 15 or 30 ips: slower tape moves the head bump down, rolls off the top earlier and adds hiss and wow; faster tape has more headroom, extended top and tighter bass.
* **Drive** pushes the tape (with **Auto gain** on, the output follows so you hear the colour, not just more level). **Bias**: under-biased (left) is brighter and grittier, over-biased (right) darker and cleaner.
* **Head bump**, **Wow**, **Flutter** and **Hiss** scale the machine's own amounts (100 % = as the machine). **Mix** and **Output** finish it.
* Oxyde has a fixed latency of 4 ms, reported to the host (and compensated inside The Workshop).
### LevelTheField (32-band parametric)
* Every one of the 32 bands has a **type**: *Bell*, *Analog Bell* (narrows as you push it, like a console EQ), *Low Shelf*, *High Shelf*, *High Pass* and *Low Pass* (6, 12, 18, 24, 36 or 48 dB per octave, with Q for resonance), *Notch*, *Band Pass* and *Tilt* (a seesaw around its frequency).
* Each band has a **channel**: *Stereo*, *Mid* ((L + R) / 2), *Side* ((L - R) / 2, never touches the mono sum), *Left* or *Right*.
* On the curve: **double-click** empty space to add a band there, **drag** a point to set frequency and gain (hold **Shift** for fine moves), use the **mouse wheel** to change the width (Q), and **double-click** a point to switch it off. The blue curve is the stereo / mid result, the orange curve the side result.
* Below the curve: pick a band (or click its point), then set **On**, **Type**, **Channel**, **Slope**, **Freq**, **Gain** and **Width (Q)**. **Output** trims the overall level.
"""

TROUBLE = """## Troubleshooting
* **No sound in the standalone app**: check *Options / Audio settings* (device, input channels) and the **Input** selector at the top of the window. The Tuner mutes while tuning unless OUTPUT is set to THRU.
* **A lane is silent**: open its **In** menu in TheVirtualPatchbay; a lane with no cable in is disconnected. Check M (mute) and S (solo) on the other lanes.
* **Panning lost when B and C go into D**: switch **POST** on for B and C so their pan travels with the send.
* **A VST3 plugin is missing**: run *Scan for VST3 plugins*. A plugin that crashed or did not answer within 60 seconds is listed in *AppData / Roaming / The Workshop / VST3 Scan / scan-blacklist.txt*; remove its line to try again.
* **Your DAW lists the plugin under a new maker**: it is now registered under **Umberfield Audio**; existing sessions find it as before.
* **SmartScreen warning**: the installer and pack installers are unsigned; choose *More info / Run anyway*.
"""

md(INTRO)
rd = open(readme, encoding='utf-8').read()
for sec in ('## Manual', '## Build', '## Layout'):
    if sec in rd:
        a = rd.index(sec); b = rd.find('\n## ', a + 3)
        rd = rd[:a] + (rd[b + 1:] if b >= 0 else '')
rd = rd.replace('\n\nOne program with', '\n\n## Overview\nOne program with', 1)
md(rd)
md(SEP)
md(TROUBLE)
d = Doc(out)
d.multiBuild(story)
