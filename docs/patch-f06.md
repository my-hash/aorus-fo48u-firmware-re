# Patched F06: no auto-dim, no forced panel cleans, No Signal stays on screen

Status 2026-12-28 14:31 (Mac time): **both banks are installed: 12 (no-signal, panel-clean) and 13 (dimming).** Banks are
numbered within the image here; in flash they are 32 and 33. Whether the
dimming edit really stops the dimming has not been seen. After bank 12 went in, the owner reported
these work on the monitor: off/on with the remote, the no-signal message still showing on an empty HDMI 1 after a minute, and
switching back to USB-C with the remote. Not yet seen on hardware: that cleans stay off (emulator only).
Start from mains power loss: not confirmed. At 14:26 on 2026-12-28 the monitor left USB for about 8 s, came back and answered
normally (input 1, all counters 0), but whether it was unplugged at the wall or only switched off was not established.
The owner chose to stop testing there.

- Build: `python3 -I tools/build_patch.py F06.bin OUT.bin` (refuses any other source file, and any edit that needs an erase)
- Test: `python3 -I tools/test_patch.py F06.bin` (about 15 s)
- Install: `tools/fo48u_inplace.c`, see below
- Local copy (gitignored): `firmware/patched/F06_inplace_v4.bin`,
  sha256 `b72e8a92bb1024d5e21fd92f54daa2ddd276aea5ba501fa43e6ef89cf5751a14`
- Superseded, do not flash: `F06_nodim_noclean.bin` and `F06_nodim_noclean_v3.bin` (they need a bank erase).

## What changes

`PATCHES` in `tools/build_patch.py` is the exact list. Every edit only turns 1 bits into 0 bits.

| Where | Effect |
|---|---|
| `12:F3EA`, `12:F3F8` | switching off just switches off; a pending clean never starts by itself |
| `12:B007`, `12:B039` | the 4-hour and 1500-hour cleans are never queued, and nothing extra is saved |
| `12:B083` | the 36-hour "turn off the power" reminder never shows |
| `12:9385`, `12:939A` | no signal: the message is not hidden |
| `12:93AD`, `12:93B3` | no signal: the monitor does not go to sleep because of it |
| `13:9A00`, `13:7F86` | brightness writer also clears panel register 01 bits 7, 6 and 0B bit 4 (installed, effect not seen) |

Bank CRC: 12 `BD` -> `3A`, 13 `F9` -> `5F`.

## Design choices

- The clean branches are skipped whole. Blanking only the "due" bit would have made the monitor save
  its settings every hour, because the bit would never read as already set.
- The new routine does not call the vendor's three switch routines. They use scratch `C688`-`C68D`, which
  many other routines also use. Whether one of those is ever active during a brightness write was not traced. It uses the brightness writer's own `C69A`-`C69C`, plus the
  panel-read routine's `C853`-`C857`. That those last bytes are free here is inferred from how the compiler
  lays out scratch memory, not proven.
- If a panel read fails, nothing is written. If the bits are already clear, nothing is written.
- Not changed: hour counters, the clean sequence, and the menu's own start-clean code (`0:B340`-`B375`, bytes
  compared). The USB start-clean commands now only set the flag, because they start it through `12:F3E6`.
- Tested in the emulator: with any pending flags, the timed switch-off (`13:5960`) starts a clean in stock and just
  switches off when patched; the two no-signal steps hide the message and ask for sleep in stock, and do neither when patched.

## Limits

- That the three bits are the auto-dimmers is an inference (see auto-dimming.md). Test the USB "off"
  command first: if it does not stop the dimming, this part of the patch will not either.
- They are cleared on each brightness write. If the panel turns dimming on again without one, dimming returns.
  Leaving the factory calibration mode turns the switches back on until the next brightness write.
- With no signal the panel stays lit with the message until a signal arrives or it is switched off, also when the
  computer sleeps. That adds burn-in risk. The menu's Auto Power OFF timer is separate code and is not changed.
- That the message clears when a signal returns is inferred: stock has the same situation during its first 5 s. Not
  tested on the monitor.
- The panel's own electronics may start compensation by themselves. Unknown.
- The emulator stands in for the panel bus, the timers and the settings save. It proves logic, not hardware.

## Flash gate: all of these before any write

Bank 12 was written with 1 and 5 unmet, on the owner's yes given on condition that the risk was judged acceptable. Reason:
without an erase, stopping between edits leaves the patched routines working in the emulator (the whole firmware was not emulated). 6 only concerns bank 13, which was first held back, then installed on the owner's word with 1, 5 and 6 unmet.

1. OPEN. Cause of the monitor's restarts during our USB sessions understood, or shown not to happen in update mode.
2. DONE 2026-12-28. All 64 banks backed up, each matching the chip's own CRC.
3. DONE 2026-12-28. Live image banks compared with F06.bin: all 31 identical, so the patch base is what is really installed.
4. PARTLY. Start-up code read: no image check found. The lower 2 MB holds a second image; whether it runs and accepts USB
   update mode is untested. See `protocol-notes.md`.
5. OPEN. Update mode did open once while the firmware was not answering (below), but no dead image was tested. A recovery path that works with a dead image (USB update mode or an SPI clip), tested, not assumed.
6. OPEN, blocks bank 13. USB "off" command tried and seen to stop the dimming. NOT MET: the owner chose to install without this
   test on 2026-12-28. The command was never sent. That day macOS did not list the FO48U as a display.
7. DONE 2026-12-28. Mac writer wrote, verified and erased blank bank 38 on the real monitor (`mac-writer.md`). This replaced
   the plan to rewrite a firmware bank with its own contents, which would have put working firmware at risk.
8. DONE. The owner's yes for the flash itself.

## Installed 2026-12-28

1. Rehearsed on spare bank 38: practice data written, then 12 edits in place, 16 s, first attempt, every byte read back.
2. Bank 32 (flash) = bank 12: 22 bytes in 9 edits, 11 s, first attempt. All 64 banks then matched by checksum and bank 32 byte for byte.
3. After that write the firmware did not answer: every reply byte was `6E` for over a minute. Update mode still opened, and the
   next reset brought it back. **Cause unknown.** Five further resets all answered (25 of 25 questions).
   Whether stock firmware does this too is not known.
4. Bank 33 (flash) = bank 13, 14:29: 91 bytes in 3 edits, 5 s, first attempt. The monitor answered at the first check about
   10 s later, with no silent spell. All 64 banks then matched by checksum and bank 33 byte for byte. It restarted normally again.

Bank 38 still holds the practice data. Nothing in the firmware is known to use it. Undoing bank 12 or 13 needs an 80 s
erase and rewrite in `tools/fo48u_write.c`.
