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

## Status (as of this writing)

- **Service-menu route investigated and found insufficient** -- see
  [docs/service-menu-research.md](docs/service-menu-research.md). There's a
  temporary, non-persistent dimming-pause trick, and an unconfirmed/risky
  persistent toggle on the sibling LG C1 TV platform, but nothing confirmed and
  persistent for the FO48U itself, and nothing at all for the pixel-refresh
  prompts.
- **Firmware package reverse-engineered at the protocol level** -- see
  [docs/protocol-notes.md](docs/protocol-notes.md). The vendor's Windows-only
  firmware updater turns out to be a straightforward USB-HID protocol, which
  means a macOS-native replacement tool should be buildable without needing
  Windows at all.
- **Not yet started:** disassembling the actual firmware binary (F06.bin, raw
  8051 machine code) to locate the ASBL timer / pixel-refresh prompt logic. The
  protocol work above is just the delivery mechanism (how to safely read/write
  firmware from a Mac) -- the actual behavior we want to change lives in the 8051
  code itself.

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
