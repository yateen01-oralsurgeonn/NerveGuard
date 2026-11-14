#!/usr/bin/env python3
"""Build the NerveGuard demo-video storyboard sheet from REAL project data and outputs.
Stdlib only. Writes storyboard.html next to this file; screenshot it to storyboard.png with headless Chrome.
usage: python make_storyboard.py <path-to-NerveGuard-repo>"""
import csv, html, os, sys

REPO = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Dr Yatin\Desktop\NerveGuard"
OUT = os.path.dirname(os.path.abspath(__file__))
W, H = 640, 360
BG, FG, DIM, RED, GRN, AMB, BLU = "#0d1117", "#e6edf3", "#7d8590", "#ff4d4f", "#3fb950", "#d29922", "#58a6ff"

def esc(s): return html.escape(s)

def frame(inner, label=""):
    return (f'<svg viewBox="0 0 {W} {H}" width="{W}" height="{H}" xmlns="http://www.w3.org/2000/svg" '
            f'style="background:{BG};font-family:Consolas,monospace">{inner}'
            + (f'<text x="12" y="{H-10}" fill="{DIM}" font-size="11">{esc(label)}</text>' if label else "")
            + "</svg>")

def terminal(lines, title, hl=()):
    y, out = 52, [f'<rect x="0" y="0" width="{W}" height="30" fill="#161b22"/>',
                  f'<circle cx="16" cy="15" r="5" fill="{RED}"/><circle cx="32" cy="15" r="5" fill="{AMB}"/><circle cx="48" cy="15" r="5" fill="{GRN}"/>',
                  f'<text x="66" y="20" fill="{DIM}" font-size="13">{esc(title)}</text>']
    for ln in lines:
        col = FG
        for key, c in hl:
            if key in ln: col = c
        out.append(f'<text x="14" y="{y}" fill="{col}" font-size="13">{esc(ln)}</text>')
        y += 20
    return "".join(out)

# ---------- real data ----------
nerve = [tuple(map(float, r)) for r in csv.reader(open(os.path.join(REPO, "build", "nerve.csv")))]
breach = list(csv.DictReader(open(os.path.join(REPO, "build", "latency_breach.csv"))))

# F1 hook: side view (x, z) of the synthetic nerve and the tool descending
def f1():
    xs = [p[0] for p in nerve]; zs = [p[2] for p in nerve]
    sx = lambda x: 60 + x / 40.0 * 520
    sz = lambda z: 300 - (z + 9) / 13.0 * 260
    pts = " ".join(f"{sx(p[0]):.1f},{sz(p[2]):.1f}" for p in nerve)
    mid = nerve[100]
    tip_z = mid[2] + 2.0
    s = [f'<rect x="40" y="{sz(-4.5):.0f}" width="560" height="{sz(-9)-sz(-4.5):.0f}" fill="#2a2016" opacity="0.8"/>',
         f'<text x="48" y="{sz(-4.5)+16:.0f}" fill="#a07850" font-size="12">bone (synthetic)</text>',
         f'<polyline points="{pts}" fill="none" stroke="{RED}" stroke-width="12" stroke-linecap="round" opacity="0.85"/>',
         f'<text x="{sx(24):.0f}" y="{sz(-8)+34:.0f}" fill="{RED}" font-size="14">nerve (synthetic centreline)</text>',
         f'<line x1="{sx(mid[0]):.1f}" y1="{sz(mid[2]+10):.1f}" x2="{sx(mid[0]):.1f}" y2="{sz(tip_z):.1f}" stroke="{FG}" stroke-width="3" stroke-dasharray="6 5"/>',
         f'<polygon points="{sx(mid[0])-9:.1f},{sz(tip_z)-14:.1f} {sx(mid[0])+9:.1f},{sz(tip_z)-14:.1f} {sx(mid[0]):.1f},{sz(tip_z):.1f}" fill="{FG}"/>',
         f'<circle cx="{sx(mid[0]):.1f}" cy="{sz(mid[2]):.1f}" r="{(sz(mid[2])-sz(tip_z)):.1f}" fill="none" stroke="{AMB}" stroke-width="2" stroke-dasharray="4 4"/>',
         f'<text x="{sx(mid[0])+16:.0f}" y="{sz(tip_z)+4:.0f}" fill="{AMB}" font-size="14">2.0 mm</text>',
         f'<text x="{sx(mid[0])+16:.0f}" y="{sz(mid[2]+10)+10:.0f}" fill="{FG}" font-size="14">drill tip (simulated)</text>',
         f'<text x="320" y="44" fill="{FG}" font-size="24" text-anchor="middle" font-family="Segoe UI,Arial" font-weight="bold">What if the drill could stop itself?</text>']
    return frame("".join(s), "real data: build/nerve.csv + the breach path from sim/sim.py")

def f2():
    s = [f'<rect x="0" y="0" width="{W}" height="{H}" fill="#1b2430"/>',
         f'<circle cx="320" cy="140" r="58" fill="#2d3a4a"/><rect x="232" y="205" width="176" height="110" rx="70" fill="#2d3a4a"/>',
         f'<text x="320" y="146" fill="{DIM}" font-size="15" text-anchor="middle">YOU, to camera</text>',
         f'<text x="320" y="166" fill="{DIM}" font-size="12" text-anchor="middle">(record yourself, normal light)</text>',
         f'<rect x="0" y="282" width="{W}" height="48" fill="#000" opacity="0.6"/>',
         f'<text x="24" y="304" fill="{FG}" font-size="17" font-family="Segoe UI,Arial" font-weight="bold">Dr. Yatin Shinde, BDS</text>',
         f'<text x="24" y="322" fill="{DIM}" font-size="13" font-family="Segoe UI,Arial">dentist, India  |  no clinic name, contact or reg. no. on screen (DCI)</text>']
    return frame("".join(s))

def f3():
    box = lambda x, y, w, h, c, t1, t2="", t3="": (
        f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="#161b22" stroke="{c}" stroke-width="2"/>'
        f'<text x="{x+w/2}" y="{y+24}" fill="{c}" font-size="14" text-anchor="middle" font-weight="bold">{esc(t1)}</text>'
        f'<text x="{x+w/2}" y="{y+44}" fill="{FG}" font-size="12" text-anchor="middle">{esc(t2)}</text>'
        f'<text x="{x+w/2}" y="{y+62}" fill="{DIM}" font-size="12" text-anchor="middle">{esc(t3)}</text>')
    s = [f'<text x="320" y="30" fill="{FG}" font-size="18" text-anchor="middle" font-family="Segoe UI,Arial" font-weight="bold">Linux draws it. QNX guards it.</text>',
         box(20, 60, 180, 78, BLU, "Linux host", "AR / tracking (sim.py)", "tool x,y,z @ 1 kHz"),
         f'<line x1="200" y1="99" x2="250" y2="99" stroke="{FG}" stroke-width="2" marker-end="url(#a)"/>',
         f'<text x="225" y="90" fill="{DIM}" font-size="11" text-anchor="middle">UDP</text>',
         f'<rect x="250" y="50" width="370" height="290" rx="10" fill="none" stroke="{GRN}" stroke-dasharray="6 4"/>',
         f'<text x="435" y="70" fill="{GRN}" font-size="13" text-anchor="middle">QNX 8.0 (QEMU)</text>',
         box(270, 82, 330, 70, FG, "io thread  SCHED_FIFO 200", "recvfrom -> MsgSend"),
         f'<line x1="435" y1="152" x2="435" y2="176" stroke="{FG}" stroke-width="2" marker-end="url(#a)"/>',
         f'<text x="445" y="170" fill="{AMB}" font-size="11">fixed-priority channel</text>',
         box(270, 178, 330, 86, RED, "safety thread  SCHED_FIFO 250", "distance to nerve < 2.0 mm  |  bad input", "no packet for 20 ms (watchdog)"),
         f'<line x1="435" y1="264" x2="435" y2="290" stroke="{RED}" stroke-width="2" marker-end="url(#a)"/>',
         f'<text x="435" y="310" fill="{RED}" font-size="14" text-anchor="middle" font-weight="bold">LATCHED CUT-OFF (simulated GPIO)</text>',
         box(20, 200, 180, 78, AMB, "gfx renderer", "4 threads, all CPUs", "then crashes: SIGSEGV"),
         f'<defs><marker id="a" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto"><path d="M0,0 L8,4 L0,8 z" fill="{FG}"/></marker></defs>']
    return frame("".join(s), "architecture as built (qnx/guardd.c, qnx/gfx.c, sim/sim.py)")

def f4():
    pts, cut = [], None
    for r in breach[::20]:
        seq, d = int(r["seq"]), float(r["dist_mm"])
        pts.append(f"{40 + seq / 5000 * 360:.1f},{220 - d / 10.5 * 180:.1f}")
    s = [f'<text x="20" y="28" fill="{FG}" font-size="15" font-weight="bold">./run.sh breach  (real output)</text>',
         f'<line x1="40" y1="40" x2="40" y2="220" stroke="{DIM}"/><line x1="40" y1="220" x2="400" y2="220" stroke="{DIM}"/>',
         f'<line x1="40" y1="{220 - 2/10.5*180:.1f}" x2="400" y2="{220 - 2/10.5*180:.1f}" stroke="{AMB}" stroke-dasharray="5 4"/>',
         f'<text x="404" y="{224 - 2/10.5*180:.1f}" fill="{AMB}" font-size="11">2.0 mm</text>',
         f'<polyline points="{" ".join(pts)}" fill="none" stroke="{BLU}" stroke-width="2.5"/>',
         f'<line x1="{40 + 4444/5000*360:.1f}" y1="40" x2="{40 + 4444/5000*360:.1f}" y2="220" stroke="{RED}" stroke-width="2"/>',
         f'<text x="{40 + 4444/5000*360 - 4:.1f}" y="52" fill="{RED}" font-size="12" text-anchor="end">cut-off, packet 4444</text>',
         f'<text x="44" y="236" fill="{DIM}" font-size="11">distance to nerve (mm) over 5 s, from build/latency_breach.csv</text>',
         terminal([], "")[0:0]]
    lines = ["guardd: safety thread started at SCHED_FIFO priority 250",
             "CUTOFF (proximity): latched at seq=4444, distance=2.00 mm,",
             "        decision latency=2.5 us (< 20000 us target: YES)",
             "watchdog (20 ms): 0 expiry(ies)",
             "safety thread priority while handling packets: 250..250"]
    y = 268
    for ln in lines:
        col = RED if "CUTOFF" in ln or "decision" in ln else FG
        s.append(f'<text x="20" y="{y}" fill="{col}" font-size="12">{esc(ln)}</text>'); y += 17
    return frame("".join(s))

def f5():
    return frame(terminal([
        "$ ./run_isolation.sh",
        "=== graphics saturating all CPUs, crashes at 2 s",
        "gfx: 4 render threads busy",
        "gfx: simulated renderer bug - writing to NULL now",
        "gfx exit status=139 (139/11 = SIGSEGV)",
        "",
        "CUTOFF (proximity): latched at seq=4444, distance=2.00 mm,",
        "        decision latency=3.2 us",
        "watchdog (20 ms): 0 expiry(ies)",
        "",
        "-> renderer dead, CPUs saturated: cut-off still at packet 4444"],
        "isolation demo (real output)", [("SIGSEGV", AMB), ("NULL", AMB), ("CUTOFF", RED), ("decision", RED), ("->", GRN)]))

def f6():
    return frame(terminal([
        "$ ./run.sh nan        # one corrupted reading at packet 2500",
        "CUTOFF (bad input): latched at seq=2500, distance=0.00 mm,",
        "        decision latency=1.9 us",
        "BAD INPUT: 1 packet(s) had non-finite coordinates",
        "",
        "$ ./run.sh dropout    # tracker silent for 200 ms",
        "CUTOFF (watchdog): no input for 20 ms after seq=2499;",
        "        measured silence when it fired = 20.3 ms",
        "",
        "$ ./run.sh safe",
        "CUTOFF: not triggered   watchdog: 0 expiry(ies)"],
        "fail-safe: bad data and silence both cut off (real output)", [("CUTOFF (", RED), ("decision", RED), ("measured", RED), ("not triggered", GRN)]))

def f7():
    return frame(terminal([
        "$ tools/ab-priority.sh",
        "===== FIXED_PRIO=0   (QNX default channel)",
        "safety thread priority while handling packets: 200..200",
        "",
        "===== FIXED_PRIO=1   (_NTO_CHF_FIXED_PRIORITY)",
        "safety thread priority while handling packets: 250..250",
        "",
        "A QNX server thread runs at its CLIENT's priority by",
        "default. Our 'priority 250' safety thread was really",
        "running at 200. One channel flag fixed it - and now",
        "guardd proves its own priority on every run."],
        "the QNX lesson: priority inheritance (real output)", [("200..200", AMB), ("250..250", GRN)]))

def f8():
    rows = [("", "baseline", "all CPUs busy"), ("runs", "30", "26"), ("packets", "149,718", "129,885"),
            ("p99", "30.8 us", "9.0 us"), ("worst packet", "1.8 ms", "9.9 ms"),
            ("packets > 20 ms", "0", "0"), ("cut-off decision, worst", "12.2 us", "3.9 us")]
    s = [f'<text x="320" y="32" fill="{FG}" font-size="17" text-anchor="middle" font-family="Segoe UI,Arial" font-weight="bold">Honest numbers (docs/TIMING_STUDY.md)</text>']
    y = 70
    for i, (a, b, c) in enumerate(rows):
        col = DIM if i == 0 else FG
        if a.startswith("packets > 20"): col = GRN
        s += [f'<text x="40" y="{y}" fill="{col}" font-size="14">{esc(a)}</text>',
              f'<text x="380" y="{y}" fill="{col}" font-size="14" text-anchor="end">{esc(b)}</text>',
              f'<text x="580" y="{y}" fill="{col}" font-size="14" text-anchor="end">{esc(c)}</text>']
        y += 30
    s.append(f'<text x="320" y="{y+8}" fill="{AMB}" font-size="13" text-anchor="middle">QEMU emulator timings, not hardware. Rare ms-scale tails exist:</text>')
    s.append(f'<text x="320" y="{y+26}" fill="{AMB}" font-size="13" text-anchor="middle">behaviour shown, not a hard-real-time guarantee.</text>')
    return frame("".join(s))

def f9():
    s = [f'<text x="320" y="120" fill="{FG}" font-size="34" text-anchor="middle" font-family="Segoe UI,Arial" font-weight="bold">NerveGuard</text>',
         f'<text x="320" y="160" fill="{BLU}" font-size="18" text-anchor="middle" font-family="Segoe UI,Arial">Linux draws it. QNX guards it.</text>',
         f'<text x="320" y="210" fill="{FG}" font-size="14" text-anchor="middle">github.com/yateen01-oralsurgeonn/NerveGuard  (public at submission)</text>',
         f'<text x="320" y="236" fill="{DIM}" font-size="13" text-anchor="middle">QNX SDP 8.0  |  QEMU  |  C + Python  |  open-source licence</text>',
         f'<text x="320" y="300" fill="{AMB}" font-size="13" text-anchor="middle">Simulation only. Synthetic data. Not a medical device.</text>']
    return frame("".join(s))

SHOTS = [  # (time, title, what happens on screen, planned voice line - his own words to confirm)
    ("0:00-0:12", "Hook", f1(), "Animated: the drill tip descends toward the red nerve; the 2 mm ring lights up, everything stops.",
     "\"What if the drill could stop itself, two millimetres before the nerve?\""),
    ("0:12-0:30", "Who + the problem", f2(), "You to camera. Lower third: name + BDS only.",
     "\"I'm a dentist. In lower wisdom-tooth surgery and implants, a nerve to the lip runs just below the roots. One slip and the patient can lose feeling in the lip and chin.\" [your wording]"),
    ("0:30-0:50", "Architecture", f3(), "Diagram builds left to right: Linux sees, QNX decides, cut-off latches.",
     "\"Heavy graphics run on Linux. The life-or-death decision runs on QNX: a priority-250 safety thread with one job.\""),
    ("0:50-1:15", "Live: breach", f4(), "Screen recording of ./run.sh breach; the distance line falls, red line at packet 4444.",
     "\"Here the simulated drill walks toward the nerve. At two millimetres, cut-off: in microseconds, inside QNX.\""),
    ("1:15-1:40", "Isolation", f5(), "./run_isolation.sh: CPUs pegged, renderer crashes with SIGSEGV, cut-off still fires.",
     "\"Now I crash the graphics on purpose while it eats every CPU. The safety thread doesn't even notice.\""),
    ("1:40-1:55", "Fail-safe", f6(), "Quick cuts: nan run, dropout run, safe run.",
     "\"Corrupted reading? Cut off. Tracker goes silent for 20 milliseconds? Cut off. Safe path? It stays out of the way.\""),
    ("1:55-2:15", "The QNX lesson", f7(), "A/B output side by side: 200..200 vs 250..250.",
     "\"We caught our own bug: QNX lends a server thread its client's priority. One flag fixed it, and the code now proves its own priority every run.\""),
    ("2:15-2:35", "Honest numbers", f8(), "The table, emulator label on screen the whole time.",
     "\"Nearly 280,000 packets: none near our 20 millisecond budget. It's an emulator, so these are behaviours, not guarantees.\""),
    ("2:35-2:50", "Close", f9(), "End card. Hold 3 s. No music with lyrics; synthesised bed or silence.",
     "\"Linux draws it. QNX guards it. NerveGuard.\""),
]

cells = []
for i, (t, title, svg, screen, voice) in enumerate(SHOTS, 1):
    cells.append(f'''<div class="cell"><div class="num">{i}</div>{svg}
<div class="cap"><b>{esc(t)} &nbsp; {esc(title)}</b><br><span class="scr">{esc(screen)}</span><br><span class="vo">VO: {esc(voice)}</span></div></div>''')

page = f'''<!doctype html><html><head><meta charset="utf-8"><title>NerveGuard storyboard</title>
<style>body{{margin:0;background:#f4f1ea;font-family:Segoe UI,Arial}}h1{{margin:18px 24px 4px;font-size:26px}}
.sub{{margin:0 24px 14px;color:#555;font-size:14px}}.grid{{display:grid;grid-template-columns:repeat(3,640px);gap:22px;padding:0 24px 24px}}
.cell{{position:relative;background:#fff;border:1px solid #ccc}}.cell svg{{display:block}}
.num{{position:absolute;top:6px;right:8px;background:#ff4d4f;color:#fff;font-weight:bold;border-radius:12px;padding:2px 9px;font-size:14px}}
.cap{{padding:8px 10px 10px;font-size:13px;line-height:1.35;height:96px}}.scr{{color:#333}}.vo{{color:#7a3e00}}</style></head><body>
<h1>NerveGuard - QNX Global Hackathon demo video - storyboard v1</h1>
<div class="sub">Target 2:50 (rule: under 3:00, public YouTube, English, no copyrighted music). Frames 4-8 use real output and data from the repo; voice lines are drafts for YOUR words. Simulation only, synthetic data.</div>
<div class="grid">{"".join(cells)}</div></body></html>'''
open(os.path.join(OUT, "storyboard.html"), "w", encoding="utf-8").write(page)
print("wrote", os.path.join(OUT, "storyboard.html"))
