#!/usr/bin/env python3
"""Build a patched FO48U F06 image from your own copy of the vendor file. Never talks to a monitor.

usage: python3 -I build_patch.py F06.bin OUT.bin
"""
import hashlib, sys

F06_SHA256 = "3ac6f4c0fdd70b506f8bcd3497cb8f9d115d425af4cf999a5997b802802bf1fc"
HOOK = 0x9A00  # unused (FF) space in bank 13, at an address the entry jump can reach by clearing bits only

# Brightness writer: the entry jumps here, this runs the original, then turns the dimming switches off.
# It uses only the brightness writer's own scratch (C69A-C69C): the vendor's three switch
# routines use C688-C68D, which callers further up may still be holding.
_SUB = HOOK + 30
_ARGS = _SUB + 43
HOOK_CODE = bytes.fromhex(
    "90c69aef127f8a"      # the two instructions the jump replaced, then the rest of the original
    "7859766f"            # bus setting the original uses while it writes
    "7f017d3f12%04x"      # panel register 01: clear bits 7 and 6
    "7f0b7def12%04x"      # panel register 0B: clear bit 4
    "e47859f622"          # bus setting back to 0
    # _SUB: R7 = register, R5 = bits to keep
    "90c69aeff0" "90c69cedf0"
    "12%04x" "1280dc"     # read the register
    "5018"                # read failed: write nothing
    "90c69be0fc" "90c69ce05c"
    "6c" "600b"           # already clear: write nothing
    "6c" "90c69bf0"
    "12%04x" "028025"     # write it back
    "%s"
    # _ARGS: one byte at C69B, register number from C69A
    "90c69ae0ff" "7e00" "7b01" "7ac6" "799b" "7d01" "22"
    % (_SUB, _SUB, _ARGS, _ARGS, "22"))
assert len(HOOK_CODE) == _ARGS + 16 - HOOK

# Every edit only turns 1 bits into 0 bits, so flash can take it in place, without an erase. Each line is one flash
# command, in this order, and the firmware is runnable after every one of them.
# (bank, address, expected bytes, new bytes, why)
PATCHES = [
    (0x12, 0xF3EA, "ff", "e4", "turning off never starts a pending 1500-hour clean"),
    (0x12, 0xF3F8, "ef", "e4", "turning off never starts a pending 4-hour clean"),
    (0x12, 0xB007, "f012fbc9", "00000000", "never queue the 4-hour clean"),
    (0x12, 0xB039, "f012fbc9", "00000000", "never queue the 1500-hour clean"),
    (0x12, 0xB083, "122ac4", "000000", "never show the 36-hour reminder"),
    (0x12, 0x93B3, "4003", "0000", "no signal: never go to sleep because of it"),
    (0x12, 0x93AD, "0a", "00", "no signal: the same, other path"),
    (0x12, 0x9385, "12d24b", "000000", "no signal: keep the message up instead of hiding it"),
    (0x12, 0x939A, "12d24b", "000000", "no signal: the same, other path"),
    (0x13, HOOK, "ff" * len(HOOK_CODE), HOOK_CODE.hex(), "code that turns the dimming switches off (unused until the next line)"),
    (0x13, 0x7F86, "90c69aef", "0002%04x" % HOOK, "brightness writer: go through that code"),
]


def crc8(data):
    c = 0
    for x in data:
        c ^= x
        for _ in range(8):
            c = ((c << 1) ^ 7) & 0xFF if c & 0x80 else c << 1
    return c


def build(src):
    if hashlib.sha256(src).hexdigest() != F06_SHA256:
        raise SystemExit("not the F06 image this patch was written for")
    out = bytearray(src)
    for bank, addr, old, new, why in PATCHES:
        old, new = bytes.fromhex(old), bytes.fromhex(new)
        p = bank << 16 | addr
        if len(old) != len(new) or out[p:p + len(old)] != old:
            raise SystemExit("unexpected bytes at %X:%04X (%s)" % (bank, addr, why))
        if any(n & ~o for o, n in zip(old, new)):
            raise SystemExit("%X:%04X would need an erase (%s)" % (bank, addr, why))
        out[p:p + len(new)] = new
    return bytes(out)


if __name__ == "__main__":
    if sys.argv[1:] == ["--list"]:  # for the app: offset in the 4 MB flash, old bytes, new bytes
        for bank, addr, old, new, why in PATCHES:
            print("%X %s %s" % ((bank + 0x20) << 16 | addr, old, new))
        sys.exit()
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    src = open(sys.argv[1], "rb").read()
    out = build(src)
    with open(sys.argv[2], "xb") as f:
        f.write(out)
    for b in range(len(out) >> 16):
        a, z = src[b << 16:(b + 1) << 16], out[b << 16:(b + 1) << 16]
        if a != z:
            print("bank %02X: %d bytes changed, CRC %02X -> %02X" % (b, sum(x != y for x, y in zip(a, z)), crc8(a), crc8(z)))
    print("sha256", hashlib.sha256(out).hexdigest())
