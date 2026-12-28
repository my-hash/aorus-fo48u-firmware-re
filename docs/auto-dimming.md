# Auto-dimming switches (F06), traced 2026-12-28

From static reading of the F06 image. **The USB command below has never been sent.** A patch that clears
the same bits was installed later that day; its effect has not been seen (see patch-f06.md).
Addresses are `bank:address`.

## What the code does

No still-image dimming timer was found in the parts of the scaler firmware read so far. What was
found is three on/off bits the firmware writes to the panel over its internal bus (slave `E0`):

| Routine (stub) | Panel register | Bit |
|---|---|---|
| `13:7813` (`2992`) | `01` | 7 |
| `13:7865` (`2998`) | `01` | 6 |
| `13:7DB4` (`299E`) | `0B` | 4 |

Each reads the register, sets the bit if the argument is 1, otherwise clears it, and writes it back.

**Inference:** these are the panel's dimming limiters (LG calls its still-image and logo dimming TPC
and GSR). Evidence: `E:FE54` sets brightness to 100 and clears all three; `E:FE2F` restores the
user's brightness and sets all three. That fits a calibration mode. No register map was found to
confirm the names or say which bit does what.

## Command already in the firmware

`12:D673` checks one flag (`D183` bit 2, which looks like the DDC/CI setting), then tries group
`C0`/`D0` (`7:6880`) and then group `E0` (`2:E385`). The working model/version queries are group
`E0`, so they pass the same check.

- Group `C0 63`, sub-command `60` (table `7:68D1` -> `7:6A26`) passes its value to all three switches.
- Expected packet to `0x6E`: `51 86 C0 63 00 60 00 <00 off | 01 on> <xor>`. Untested.
- No command that reads these bits back was found.
- Setting all three to 1 may not equal the state before the test, because that state is unknown.

## Persistence

The only caller found that sets the bits to 1, apart from this command, is another command
(`3:587E`). They are panel registers, not a saved setting, so they probably return to the
panel's defaults after a power cycle. A Mac helper would have to resend after each wake.
A permanent version needs a patch that calls the "off" routine at panel start. Not designed yet.

F08 has the same command body at `7:6AC8`.

## Test plan (needs the owner's go-ahead)

1. Without the command, leave a still, bright page up and time how long until it dims.
2. Send "off" once, repeat the same page, compare.
3. Power-cycle and repeat, to see whether the setting survives.

Risk: these limiters protect the OLED. Turning them off raises the chance of burn-in.
