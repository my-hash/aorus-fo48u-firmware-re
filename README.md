# Aorus FO48U firmware reverse engineering

Personal reverse-engineering project to understand and (eventually) patch the
Gigabyte/Aorus FO48U monitor's firmware (version F06, 2022-08-19), with the goal
of adding user-toggleable options to disable two panel-protection behaviors that
the manufacturer has not addressed since 2022:

1. **ASBL (Automatic Static Brightness Limiter)** -- the screen aggressively
   auto-dims after a few minutes of relatively unchanged content. Flagged by
   RTINGS as a desktop-use problem (coding, reading, spreadsheets, browsing).
2. **Pixel-clean / panel-protection prompts** -- unwanted prompts to run panel
   refresh cycles, sometimes immediately after power-on, or unreliable behavior
   during standby.

This monitor uses an LG 48" OLED panel (`LG LE48AOD EPA4`), the same panel family
used in LG's C-series OLED TVs, driven by a Realtek scaler chip.

## Status (2026-12-28)

Three patches for F06 are **installed on the owner's monitor**, written from a Mac over USB-C:

- No signal: the message stays up instead of the monitor going to sleep. Seen working.
- Panel cleans and the reminder: never queued. Shown in an emulator, not yet on the monitor.
- Auto-dimming: the switches believed to control it are cleared. Effect not yet seen on the monitor.

Still open:

- The remote/input-switch freeze: cause never found, no patch targets it directly.
- A start after full loss of mains power has not been confirmed with the patches installed.
- Recovery of a monitor whose firmware does not start is untested.
- macOS last listed the FO48U only as a USB device, not as a display. Cause unknown.
- Flash bank 38 (blank from the factory) still holds practice data.

Details and evidence: [docs/patch-f06.md](docs/patch-f06.md).

## Why this repo has no firmware binaries in it

The original firmware package (`AORUS_FO48U_F06_220819.zip`, from Gigabyte's own
site) and everything extracted from it (`F06.bin`, the Windows updater .exe, its
DLLs) are **proprietary vendor files**, not our own work, and are intentionally
**not** committed here. Only our own analysis, notes, and (eventually) any custom
tooling/patches we write ourselves live in this repo. See `.gitignore`.

If you're following along: download the firmware yourself from Gigabyte's support
page for the FO48U and keep it outside this repo.

## Risk notes

- Flashing a monitor's scaler firmware carries real brick risk. The vendor's own
  tool supports a "spare bank" and a post-write verify step, which helps, but no
  public recovery procedure was found if a patched image is written successfully
  but doesn't boot/behave correctly.
- Entering any service menu, or modifying firmware, will very likely void the
  monitor's warranty.
- Nothing in this repo should be flashed to a monitor without first dumping and
  safely backing up the original, unmodified firmware.

## Layout

- `docs/protocol-notes.md` -- reverse-engineered USB-HID update protocol
  (request/response byte layouts, ISP register map as far as it's known).
- `docs/service-menu-research.md` -- what we found researching the non-firmware
  service-menu alternative, and why it's not sufficient on its own.
- `docs/patch-f06.md` -- what the patches change, how they were tested and installed, what is unproven.
- `docs/mac-writer.md`, `docs/panel-protection.md`, `docs/auto-dimming.md` -- the writer and the two features.
- `tools/build_patch.py`, `tools/test_patch.py`, `tools/emu51.py` -- build the patched image and test it in an 8051 emulator.
- `tools/fo48u_read.c` (read-only), `tools/fo48u_inplace.c`, `tools/fo48u_write.c` -- talk to the monitor from macOS.
- `tools/fo48u_state.c`, `fo48u_health.c`, `fo48u_cycle.c` -- diagnostics; none writes flash, the last two reset the monitor.
- `tools/fo48u_factory_reset.c` -- erases the owner's settings and counters. Not a test tool.
- `tools/analysis/` -- one-off reverse-engineering scripts, kept as they were used.
- `app/` -- SwiftUI front end, simulation only, still pinned to the superseded v3 image.
