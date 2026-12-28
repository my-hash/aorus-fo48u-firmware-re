# Mac writer: engine and app

Status 2026-12-28: the in-place writer installed both patched firmware banks on a real FO48U. The erase-and-rewrite writer,
used only by Restore and as a last-resort repair, has only ever written a blank spare bank (38) on real hardware.

| File | What it is |
|---|---|
| `tools/fo48u_write.c` | The engine: checks, erases, programs and verifies one 64 KB bank |
| `tools/fo48u_sim.h` | Simulated monitor behind the macOS USB calls |
| `tools/test_write.c` | Engine tests (build lines are at the top of each file) |
| `tools/fo48u_inplace.c`, `tools/test_inplace.c` | The no-erase writer that did the real install, and its tests |
| `tools/fo48u_engine.c` | The one helper the app runs: a front door to the reader and both writers |
| `app/` | The Mac app. `app/build.sh test` runs its self-test on a simulated monitor |

The normal engine build refuses to open a monitor. `-DFO48U_CHECK_ONLY` allows `check` alone and blocks the erase,
program and protection-write triggers. `-DFO48U_HARDWARE_UNLOCKED` lifts that.
`fo48u_engine`, which ships in the app, does write to real monitors, but only banks 32 and 33.

## Write sequence (from RFlash.dll, type 2)

1. `6F=80`, wait bit 7. Indirect (`F4` = address, `F5` = data): `9F=06`, `A0=74`.
2. Clear bit 7 of `F2` and `55`, then `55` = (value & 7E) | 80. `56..5C` = 47 00 00 03 36 22 26, `5F=01`.
3. `6A=03 6B=0B 6C=00 62=06 63=50 ED=88 EE=04`.
4. Indirect `9F=10`, register `0A` = (value & F8) | 01. `E3` bit 2 set. Probably the write-protect pin (inference).
5. Unprotect: `60=68 61=01 64=00 60=69`, wait `60` bit 0 clear.
6. Erase: `64=bank 65=00 66=00 60=B8 61=D8 60=B9`, wait, then the chip's CRC must be `DE`.
7. Program: `6D=02 71=FF`. Per 256-byte page: wait `6F` bit 4, `65=page`, four 64-byte writes to `70`, `6F=A0`,
   wait bit 5 clear. Pages that are all `FF` are skipped.
8. Verify by CRC, protect again (`64=FF`, or `BC` for one Macronix chip), `EE=02` to reset.

The vendor code also erases the first bank before anything else, and ignores a page-programming failure until the CRC.

## What the engine adds

- Confirms chip ID, this unit's own bank 1F, and bank 20 against the backup before changing anything.
- Compares the whole old bank with the backup before the first erase.
- Reads the flash address back before every erase and page. In the simulation, removing this let one lost USB
  write erase another bank while still reporting success.
- Reads back every byte. Retries up to 5 sessions. Never resets the monitor while the bank is bad.
- Restores the original protection value; the vendor sets full protection.
- Only banks 32-3A can be written. One engine at a time. It keeps going if the app closes.

## Tests, 2026-12-28

- One fault at each of the 5,277 USB messages of a write, six kinds of fault: 31,668 checks, 0 failures.
- Named cases: wrong chip, wrong monitor, unknown contents, stuck protection, dead link, recover, restore.
- Weakened engines (no verify, no identity check, no address check, no bad-bank flag) were caught. Removing the
  flash-command read-back was not, so the tests do not show that guard is needed.
- App self-test: both firmware sources, wrong files, install, restore, one fix alone, lost cable at 40 points, reopen, recover,
  another monitor, and firmware somebody else changed.

## Check on the real monitor, 2026-12-28 12:26

One session, 24 s, check-only build, bank 32. Passed:

- Entered update mode using the vendor's set-up, including the steps the read tool leaves out.
- Chip ID C8 40 16. Banks 1F and 20 match the backup by checksum; bank 32 matches it byte for byte.
- Flash address registers read back correctly. No erase or program command was sent.
- Protection registers read `FC 00`: block protection is on, so a write must clear it first. Not yet tried.
- The reset was not acknowledged, but the running firmware answered as FO48U F06 ten seconds later.

## First real write, 2026-12-28 12:30-12:32

Bank 38 only (blank, outside both images), with a `-DFO48U_ONLY_BANK=0x38` build that can write no other bank.

| Session | Result | Time |
|---|---|---|
| Test pattern (240 pages of data, 16 blank) | first attempt, every byte read back | 80 s |
| Erase back to blank | first attempt, every byte read back | 33 s |

- Protection cleared from `FC`, and read `FC` again after each write.
- The pattern was still there after the first session ended (checksum 93 at the start of the second).
- After the erase, the other 63 banks matched the backup by checksum. The first session had no time left for that check.
- The reset was not acknowledged either time, but the firmware answered within about 8 s. No unexpected restart.

## Limits

- The simulator is built from the vendor's code and public tools for related chips. It shows the logic holds, not
  that the real chip behaves this way. Only one fault per write was swept.
- Unknown on hardware: what an interrupted write really does, and whether a leftover page buffer survives a new session.
- A full bank write takes about 80 s; an earlier read session restarted by itself after about two minutes.
- `recover` depends on the monitor still accepting USB update mode with a bad bank. That is untested.

## In-place writer, 2026-12-28

`tools/fo48u_inplace.c` programs only the changed bytes, 64 at most per flash command, with no erase. `tools/test_inplace.c`
puts one of eight faults at every USB message: 12,368 runs, 0 failures. Weakened copies (no half-edit flag, no bad-page
check, no resume) were caught. Later the same day two recovery gaps were found by review, reproduced by new tests and fixed: a
bank left erased could not be recovered in a new run, and recovering over a dead link could end in a reset and an all-clear. The full sweep then found a third: if the message
that loads the read command was lost right after an erase, the erase ran again on the neighbouring bank and the tool still said
"verified". `spi_start` now reads the command back before starting it. The in-place writer never erases, except as a last resort. If a page is damaged in a way only an erase can repair, it falls back to `fo48u_write`'s method.

Found on the real monitor: after a new flash address, the first byte read is the last byte of the previous read (12 of 12
samples). `read_start()` in `fo48u_read.c` now starts 16 bytes early and drops them. A reset also reconnects the USB
device, so a program must find the monitor again after one.
