# Panel protection logic (F06), traced 2026-12-28

From static reading and emulation of the F06 image, plus read-only counter queries on the monitor.
Addresses are `bank:address`; variables are XDATA.

## State

| Variable | Meaning |
|---|---|
| `D13D:D13E` | total panel hours (16-bit, big-endian) |
| `D13F` | minutes within the hour |
| `D12E:D12F` | total hours at the last finished clean |
| `D12D` bit 0 / bit 1 | short clean pending / long clean pending |
| `D130:D131` / `D132:D133` | count of short / long cleans |
| `D380:D381` | minutes waited in the long sequence |

## Rules (minute tick, `12:AF9C`; hourly part from `12:AFE0`)

- Hours since last clean >= 4: set bit 0 (`12:B002`).
- Total hours a multiple of 1500 (`05DC`), and above the last-clean value: set bit 1 (`12:B021`-`B039`).
- Hours since last clean >= 36 (`24`): "Please turn off the power for panel protection" pop-up, at
  most once an hour (`12:B066` -> timer `27` -> `13:59B1`).

`12:F3E6` turns a pending flag into event `1F` (long, checked first) or `1E` (short) instead of switching off.
Callers: the power button (`6:A77B`), the timed switch-off (`13:596B`), `12:F84E`, and the USB commands (`2:F8AF`).
Power state is `D8F9` (high nibble current, low nibble requested): 1 off, 2 on, 3 sleep.

- Short (`12:951E`): pop-up `1E`, run, clear bit 0, store hours, count +1.
- Long (`12:9553`): pop-up `1F` ("will reboot in .. hour"), then a wait of 60 one-minute ticks, then
  `12:CA90` shows "processing" and "finished", clears bit 1, stores hours, count +1.
- The long flag is only cleared on that finished path, so interrupting it should leave it pending.

## Why this can look like a dead monitor (strong suspect, not reproduced)

- Measured 2026-12-28, 13:47 and 13:48: 5291 hours, short pending 0, short done 142, **long pending 1**, long done 3.
- The clean waits in `6:CE49`, a loop of 100 ms busy waits inside the main program. It watches only the panel's
  "done" line and the monitor's own buttons. The remote and USB are not handled while it runs.
- Emulated length if the panel never signals "done": 320 s for the first wait, 150 s for the long clean's last step.
- An interrupted long clean stays pending, so it returns at the next switch-off.
- Unknown: whether the panel ever signals "done", and whether slow HDMI switching is this fault or another one.

## Built-in factory reset (sent once, 2026-12-28 13:55, with the owner's yes)

- Result: reply `6E 86 C0 63 00 03 00 E0`. About 12 s later: hours 5291 -> 0, short done 142 -> 0, long pending 1 -> 0,
  long done 3 -> 0, input byte still 1. Tool: `tools/fo48u_factory_reset.c`.
- Not checked yet: whether it survives a power cycle, which menu settings changed, whether the freeze is gone.

- Service command group `C0`, op `63`, code `03`, value 0: `7:695C` -> `7:C42B`. Packet to `0x6E`: `51 86 C0 63 00 03 00 00 19`. A service-menu entry (`B:ABF7`) runs the counter part too.
- **It is a full factory reset, not only a counter reset.** `7:C439` calls `12:BB43`, which marks a reset in progress
  (`D35E`=1D, `D15F` bit 3), reloads the user settings, including loops over 2 and 10 stored entries, and saves them. A
  first emulation skipped that routine and missed this. The same routine is reached from `12:74C6`.
- Emulated with `12:BB43` and the hardware and save calls stubbed: zeroes hours, minutes, both pending flags, last-clean hours and both
  counts. Within `D100`-`D6FF` it also changes three service bytes: `D63F` to 0, `D639` bits 1 and 2 off, `D64E` bit 0 off.
  What `D63F` and `D639` control is not known. The settings rewritten by `12:BB43` come on top of this.
- `5:F9DC` also zeroes a second stored copy of the counters, with retries.
- It does not undo panel wear. In stock, the next long clean would then be due at 1500 hours; short ones stay at every 4.

## Commands the running firmware accepts

Handler `2:E3E4`, prefix `E0`, the same path as the working model/version queries.

- Read (`01 E0 <code>`): `7F` total hours, `80` short pending, `81` short count, `82` long pending,
  `83` long count.
- Write (`03 E0 <code> hi lo`): `80` or `82` with low byte `02` sets that flag and calls `12:F3E6`
  at once, i.e. starts a clean on demand. No command to clear a flag was found in this table.

## Options

1. No flash: a Mac scheduler reads the counters and starts cleans off-hours. It cannot stop the
   1500-hour rule from setting its flag.
2. Patch: see `patch-f06.md`. Installed on one monitor.

F08 has the same tests at `D:CAA6`, `D:CAD3`, `D:CB18`.

## Open

- Whether the panel's own electronics start compensation independently of this code.
- Whether the protection cycle seen after the second read session was the 1500-hour rule. Reading
  `7F`, `82` and `83` afterwards can support or weaken that.
