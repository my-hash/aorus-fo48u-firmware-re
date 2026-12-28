#!/usr/bin/env python3
"""Run the original and patched F06 code side by side in a small 8051 emulator. No monitor involved.

usage: python3 -I test_patch.py F06.bin
The panel bus, the settings save and the timer/message calls are stand-ins, so this proves the logic, not the hardware.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu51 import Cpu
from build_patch import build, PATCHES
import build_patch

src = open(sys.argv[1], "rb").read()
new = build(src)


# ---- 1. brightness write + dimming switches
def brightness(img, regs, read_ok=True, level=0x64):
    c = Cpu(img); regs = dict(regs); bus = []
    for a in range(0xC000, 0xE000): c.x[a] = (a * 7 + 3) & 255      # recognisable junk everywhere
    before = bytes(c.x)
    def buf(s, p): assert s.x[p] == 1; return s.x[p + 1] << 8 | s.x[p + 2]
    def wr(s):
        assert s.R(7) == 0xE0 and s.x[0xC7CA] == 1
        regs[s.R(3)] = s.x[buf(s, 0xC7CB)]; bus.append(("W", s.R(3), regs[s.R(3)])); s.C = 1
    def rd(s):
        assert s.R(7) == 0xE0 and s.x[0xC853] == 1
        bus.append(("R", s.R(3)))
        if read_ok: s.x[buf(s, 0xC854)] = regs[s.R(3)]
        s.C = int(read_ok)
    c.hooks[(0, 0x0835)] = wr; c.hooks[(0, 0xFA82)] = rd
    c.W(7, level); c.call(0x13, 0x7F86)
    return regs, bus, {a for a in range(65536) if c.x[a] != before[a]}, c.maxsp, c.i[0x59], c.SP

for v in range(256):
    start = {0x01: v, 0x0B: v ^ 0xA5, 0x16: 0}
    r0, b0, x0, sp0, f0, _ = brightness(src, start)
    r1, b1, x1, sp1, f1, end = brightness(new, start)
    assert r0 == {0x01: v, 0x0B: v ^ 0xA5, 0x16: 0x64}
    assert r1 == {0x01: v & 0x3F, 0x0B: (v ^ 0xA5) & 0xEF, 0x16: 0x64}
    assert b1[0] == b0[0] and f0 == f1 == 0 and end == 0x80
    assert ("W", 1, v & 0x3F) in b1 or not v & 0xC0                  # no needless writes
    assert len([b for b in b1 if b[0] == "W"]) == 1 + bool(v & 0xC0) + bool((v ^ 0xA5) & 0x10)
    assert x1 - x0 <= set(range(0xC69A, 0xC6A5)) | set(range(0xC853, 0xC858)), sorted(map(hex, x1 - x0))
r, b, *_ = brightness(new, {1: 0xD5, 0x0B: 0x3F}, read_ok=False)
assert [e for e in b if e[0] == "W"] == [("W", 0x16, 0x64)] and r[1] == 0xD5 and r[0x0B] == 0x3F
print("dimming: 256 register values ok, failed read writes nothing, extra stack %d bytes, extra scratch %s"
      % (sp1 - sp0, " ".join("%04X" % a for a in sorted(x1 - x0))))


# ---- 2. the once-a-minute panel-care routine
def minute(c, hours, last, pending, mins=0x3B):
    x = c.x; x[0xD13D], x[0xD13E], x[0xD13F] = hours >> 8, hours & 255, mins
    x[0xD12E], x[0xD12F], x[0xD12D] = last >> 8, last & 255, pending
    x[0xD639] = x[0xD385] = x[0xD35B] = 0
    c.ev = []; c.call(0x12, 0xAF59)
    return dict(hours=x[0xD13D] << 8 | x[0xD13E], mins=x[0xD13F], pending=x[0xD12D],
                saves=c.ev.count("save"), popup=0x27 in c.ev, rearm=0x0B in c.ev, last=x[0xD12E] << 8 | x[0xD12F])

def cpu(img):
    c = Cpu(img)
    c.hooks[(0x12, 0xFBC9)] = lambda s: s.ev.append("save")
    c.hooks[0x2AC4] = lambda s: s.ev.append(s.R(5))
    c.hooks[(0x12, 0xFB9F)] = lambda s: s.ev.append("fb9f")
    return c

a, z = cpu(src), cpu(new); seen = dict(short=0, long=0, popup=0)
cases = [(h, max(0, h - d), p) for h in list(range(0, 60)) + list(range(1490, 1510)) + [2998, 2999, 3000, 4499, 65533]
         for d in (0, 1, 3, 4, 5, 34, 35, 36, 37, 200) for p in (0, 1, 2, 3, 0x40)]
for h, last, p in cases:
    o, n = minute(a, h, last, p), minute(z, h, last, p)
    assert n["pending"] == p and not n["popup"] and n["saves"] <= o["saves"]
    assert all(o[k] == n[k] for k in ("hours", "mins", "last", "rearm")) and n["rearm"]
    seen["short"] += (o["pending"] & ~p) & 1; seen["long"] += bool((o["pending"] & ~p) & 2); seen["popup"] += o["popup"]
assert all(seen.values()), seen
print("panel care: %d cases; original queued short %d, long %d, reminder %d; patched 0, 0, 0; counters identical"
      % (len(cases), seen["short"], seen["long"], seen["popup"]))


# ---- 3. turning off: stock starts a pending clean instead (remote and USB dead meanwhile), patched just turns off
def turn_off(img, state, pending):
    c = Cpu(img); c.x[0xD8F9] = state << 4 | 0xF; c.x[0xD12D] = pending
    for k in ((7, 0xF4CD), (7, 0xEE7A), (7, 0xFC03)): c.hooks[k] = lambda s: None
    c.call(0x13, 0x5960)                                             # the auto power-off timer event
    return c.x[0xD35E], c.x[0xD8F9] & 0xF, c.x[0xD12D]                # clean event, requested power state, flags
for state in (2, 3):
    for p in (0, 1, 2, 3):
        assert turn_off(src, state, p) == ((0x1F, 0xF, p) if p & 2 else (0x1E, 0xF, p) if p else (0, 1, 0)), (state, p)
        assert turn_off(new, state, p) == (0, 1, p), (state, p)
assert src[0xB340:0xB376] == new[0xB340:0xB376]                      # the menu's own start-clean code is untouched
# ---- 4. no signal: stock hides the message and asks for sleep (power state 3), patched does neither
def no_signal(img, event, d180, still_none):
    c = Cpu(img); c.x[0xD8F9] = 0x2F; c.x[0xD180] = d180; c.x[0xD35E] = event; log = []
    c.hooks[(0x12, 0xD24B)] = lambda s: log.append("hide")
    c.hooks[(4, 0xFEF2)] = lambda s: log.append("arm %02X" % s.R(5))
    c.hooks[(3, 0xFA34)] = lambda s: setattr(s, "C", still_none)
    c.call(0x12, 0x92F3)
    return log, c.x[0xD8F9] & 0xF, c.x[0xD35E]
for d180 in (0, 1):
    assert no_signal(src, 5, d180, 1) == (["hide", "arm 07"], 0xF, 0)
    assert no_signal(src, 6, d180, 1) == (["hide"], 3, 0)
    assert no_signal(new, 5, d180, 1) == (["arm 07"], 0xF, 0) and no_signal(new, 6, d180, 1) == ([], 0xF, 0)
assert no_signal(src, 5, 1, 0) == no_signal(src, 6, 1, 0) == ([], 0xF, 0)
for ev in (5, 6): assert no_signal(new, ev, 1, 0) == ([], 0xF, 0)
assert no_signal(new, 6, 0, 0) == ([], 0xF, 0)
print("no signal: stock hides the message and sleeps, patched leaves it up and stays awake")
allowed = {(b << 16 | a) + i for b, a, o, _, _ in PATCHES for i in range(len(o) // 2)}
assert len(src) == len(new) and all(src[i] == new[i] for i in range(len(src)) if i not in allowed)
print("turning off: stock starts a pending clean, patched turns off; every byte outside the patch is unchanged")
# ---- 5. an interruption after any single flash command leaves firmware that still runs these paths
import itertools
assert all(n & ~o == 0 for o, n in zip(src, new))                    # nothing needs an erase
order = sorted(PATCHES, key=lambda p: (p[0], set(p[2]) != {"f"}, p[1]))  # the order fo48u_inplace.c writes them in
for k in range(len(PATCHES) + 1):
    part = bytearray(src)
    for bk, ad, _, n, _ in order[:k]: part[bk << 16 | ad:(bk << 16 | ad) + len(n) // 2] = bytes.fromhex(n)
    regs = brightness(part, {1: 0xD5, 0x0B: 0x3F, 0x16: 0})[0]
    assert regs[0x16] == 0x64 and regs[1] in (0xD5, 0x15) and regs[0x0B] in (0x3F, 0x2F)
    m = cpu(part)
    for h, last, p in cases[::7]:
        o, n = minute(a, h, last, p), minute(m, h, last, p)
        assert all(o[q] == n[q] for q in ("hours", "mins", "last", "rearm")) and n["pending"] & p == p and not n["pending"] & ~o["pending"]
    for state, p in itertools.product((2, 3), range(4)): assert turn_off(part, state, p)[0] in (0, 0x1E, 0x1F)
    for ev, d, z_ in itertools.product((5, 6), (0, 1), (0, 1)): assert no_signal(part, ev, d, z_)[2] == 0
print("interrupted after any of the %d steps: every path still runs and returns" % len(PATCHES))
