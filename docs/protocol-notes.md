# Aorus FO48U firmware RE notes

## Package layout
- `AORUS_FO48U_F06_220819.zip` -> 7z SFX (title "GameCtrl") -> runs `FWUPD\UpdFW_RTK.exe`
- `FWUPD/`:
  - `UpdFW_RTK.exe` - .NET GUI, P/Invokes `fnNewFlashBIOS` from RFlash.dll, and
    `RTK_Get_MultiHID`/`RTK_HID_Close`/`RTK_HID_i2cread`/`RTK_HID_i2cwrite`/`RTK_Open_mutiHID`
    from RTKCmd_x64.dll (that second set is likely for device detection/pre-checks, not confirmed).
  - `RFlash.dll` - native x86-64, exports fnFlashBIOS / fnNewFlashBIOS / fnRFlash.
    Implements the flash erase/write/verify loop on top of RtHIDlib's raw
    HID_i2cwrite/HID_i2cread/Open_mutiHID/Close_HID/Get_mutiHID/Put_mutiHID.
    64KB block loop confirmed in fnNewFlashBIOS (0x180003740).
  - `RtHIDlib.dll` - native x86-64, implements the actual USB-HID transport.
    Exports of interest: HID_readflash, HID_writeflash, HID_erasesparebank,
    HID_verifyupdatefw, HID_i2cwrite, HID_i2cread, HID_i2cread2, HID_reset2flash,
    HID_handshakeauth[2]/HID_handshakeauthforce[2], HID_vdcmdenable,
    HID_getctnidsninfo/HID_setctnidsninfo, HID_gethubversion, HID_geticstatus,
    HID_enablehighclockmode, Open_HID/Open_HID_SN/Open_mutiHID/Close_HID/Status_HID.
  - `RTKCmd_x64.dll` - native x86-64, broader monitor-control surface
    (GetOSDDisplayTime/SetOSDDisplayTime, GetPBPDisplaySW/SetPBPDisplaySW, etc).
    No static import from RtHIDlib.dll found -- may load it dynamically, or
    duplicate the transport itself. Not yet disassembled in depth.
  - `F06.bin` - 2,031,616 bytes. **Raw 8051 machine code** (confirmed via opcode
    patterns: 90xx MOV DPTR,#data16 / E0 MOVX A,@DPTR / F0 MOVX @DPTR,A / A3 INC DPTR
    / 12xxxx LCALL / 02xxxx LJMP / 22 RET). Not compressed/encrypted, not a
    filesystem image. Plaintext strings found: `FW :F06     20220525` and
    `Panel : LG LE48AOD EPA4` (confirms LG 48" OLED panel, same family as LG C-series
    OLED TVs). No plaintext OSD label table found (ASBL/ASC/etc. are not stored as
    greppable strings) -- behavior is presumably hardcoded logic / register tables.
  - `upd.xml` - model=FO48U, fw=F06.bin, exe=rtk.

## Open_HID(vid, vid_or_mask, ...)  [RtHIDlib.dll @ 0x180008a50]
Standard Windows HID device enumeration:
SetupDiGetClassDevsW -> SetupDiEnumDeviceInterfaces -> SetupDiGetDeviceInterfaceDetailA
-> CreateFileA -> HidD_GetAttributes, then compares VendorID/ProductID (passed in via
arg1=rcx word, arg2=rdx word) against the opened device's attributes.
**VID/PID constants not yet located** -- need to find the call site that invokes
Open_HID/Open_mutiHID with literal VID/PID values (likely in UpdFW_RTK.exe's .NET
managed code, or in RTKCmd_x64.dll). This confirms the update interface is a
**standard USB-HID device** -> portable to macOS via IOHIDManager / hidapi, no
Windows-specific driver tricks involved (no WinUSB/custom kernel driver observed yet).

## HID_i2cwrite(buf, len<=0x80, slaveAddrOrChannel, flag)  [RtHIDlib.dll @ 0x180008270]
Builds a fixed 0x141 (321)-byte global request buffer at 0x18026c100 (zeroed first),
then sends it in ONE `HidD_SetOutputReport(handle, &buf, reportLen)` call, where
reportLen = cached HID OutputReportByteLength from the device's capabilities
(obtained at Open_HID time, stored in the global device-info struct at offset +0x10).

Buffer layout (offsets relative to the 321-byte buffer):
```
0x00        : 0x00               (report id / always 0 observed)
0x01-0x02   : 0x40, 0xC6         (FIXED constant -- "0xC640" little-endian; protocol
                                   tag/opcode for this command, not caller-supplied)
0x03-0x06   : 0x00 (reserved)
0x07        : length             (caller's len arg, data byte count, max 0x80)
0x08        : 0x00 (reserved)
0x09        : slaveAddrOrChannel (caller's arg3; seen as 0x94/148 in the one call site
                                   traced so far -- NOT confirmed to vary)
0x0A        : 0x00 (padding, high byte of that field)
0x0B        : flag | 0x80         (caller's arg4, bit7 forced set)
0x0C-0x40   : 0x00 (reserved/padding, 53 bytes)
0x41..      : caller's payload bytes, length = `length` field above
rest        : 0x00 padding to fill 321 bytes total
```
Caller convention observed (from RFlash.dll's internal read-modify-write-register
helper @ 0x180002f30): payload = [regAddr, newValue] (2 bytes), length=2,
slaveAddrOrChannel=0x94, flag=0 -> classic single-register I2C-style write:
"write byte `newValue` to register `regAddr`".

Return value: 0 on success (HidD_SetOutputReport returned nonzero), 0xFFFFFFFF on
failure (GetLastError captured into device-info struct +0x20).

## HID_i2cread(addr, subcmd_or_flag, outBuf, len, extraA, extraB, timeoutOrOpt)
[RtHIDlib.dll @ 0x180007dc0]
Same 321-byte global buffer, mirrored construction, confirms the hypothesis:

```
0x00        : 0x00               (report id)
0x01-0x02   : 0x40, 0xD6         (FIXED constant "0xD640" -- READ opcode tag,
                                   vs WRITE's "0xC640". Confirms offset1-2 is an
                                   opcode/command-type tag, not an address.)
0x03        : addr byte0 (bits 0-7)     of arg1 (rcx) -- a literal numeric address,
0x04        : addr byte1 (bits 8-15)       NOT a pointer (unlike i2cwrite's rcx,
0x05        : addr byte2 (bits 16-23)      which IS a pointer to caller-built bytes)
0x06        : addr byte3 (bits 24-31, normally 0 -- addr is effectively 24-bit)
0x07        : length (arg4/r9b)
0x08        : 0x00 (reserved)
0x09        : extraA (arg_160h, stack param -- fixed-ish caller constant, same role
               as i2cwrite's "slaveAddrOrChannel", likely 0x94 again, unconfirmed)
0x0A        : arg2 (rdx) -- sub-command/mode byte (differs from i2cwrite, where
               this position was always 0 padding)
0x0B        : extraB (arg_168h) | 0x80
0x0C-0x40   : padding (copied from uninitialized stack -- irrelevant for a read
               request; the device presumably ignores this region)
0x41..0x140 : padding (same, irrelevant for the request)
```

Sent via the same single-buffer mechanism (stores buffer ptr into the shared
device-info struct, then calls fcn.1800044c0 which -- inferred, not yet directly
disassembled -- performs HidD_SetOutputReport(request) + a Get report call to
retrieve the response, then copies `length` bytes into the caller's output buffer
`outBuf` (original arg3)).

**Key implication confirmed**: i2cread's address is a literal up-to-24-bit value
(fits exactly a 2MB/0x1F0000 flash image's 21-bit address space) passed by value.
i2cwrite's "buf" argument is just an opaque payload pointer -- the caller is
responsible for prepending whatever address bytes the target command needs inside
that payload themselves (as seen in the RFlash RMW helper, which built a 2-byte
`[regAddr, data]` payload for a short 8-bit-addressed register write). So bulk
flash WRITES likely go through a *different, not-yet-traced* call path that builds
a payload of the form `[addrB0, addrB1, addrB2, data...]` before calling
HID_i2cwrite with a larger length -- need to check the other 4 untraced
i2cwrite/i2cread call sites in RFlash.dll (0x18000236e, 0x18000282a, 0x180002c07,
0x18000335f) to find the actual 64KB block write path and confirm this.

## Register-level read-modify-write helper [RFlash.dll @ 0x180002f30]
Signature: fn(regAddr: u8, setMaskA: u8, setMaskB: u8) -> bool? (exact arg semantics
not fully pinned down). Behavior:
1. HID_i2cread(ecx=regAddr, dl=1, r8=&localByte, r9=1) -- read 1 byte at regAddr.
2. retry loop: compares (readByte & maskA) against maskB, retries up to 100x with
   Sleep(2ms) between attempts if mismatch (status-bit polling pattern) -- wait, this
   was actually in a DIFFERENT function (0x180002e86-ish, the Sleep-loop one); the
   read-modify-write fn at 0x180002f30 is simpler: read byte, compute newValue via
   AND/OR against caller-supplied bitmasks (rsp+0x78 / rsp+0x80 originally -- i.e.
   args 4/5), write back via HID_i2cwrite([regAddr, newValue], len=2, 0x94, 0).
This pattern (read-register / modify bits / write-register, addr+value as a 2-byte
payload at slave 0x94) is very likely how individual control bits -- possibly
including flash write-enable, ISP mode entry, busy/status bits, and *potentially*
runtime feature toggles like ASBL -- are manipulated. Need to enumerate which
register addresses are used where, and for what purpose, to tell "ISP/flash-only"
registers apart from anything that might reach OSD/panel-feature state.

## Call sites of HID_i2cwrite/HID_i2cread within RFlash.dll (thunks at 0x180031ce4 /
0x180031cea):
- 0x18000236e (i2cwrite), 0x18000282a (i2cread), 0x180002c07 (i2cwrite),
  0x180002f86 (i2cread), 0x180002ff5 (i2cwrite), 0x18000335f (i2cread)
- Only 0x180002f86/0x180002ff5 (the RMW helper above) fully traced so far.
  The other four are in different wrapper functions -- not yet examined.

## ISP "set target address" sequence [RFlash.dll, helper @ 0x180002300, called from
caller around 0x1800221x-0x1800228x]
A plain "write one byte to one register" helper: builds payload=[regAddr, value],
len=2, channel=0x94 (148, same global constant byte seen everywhere), calls
HID_i2cwrite. The caller invokes it repeatedly with **fixed literal register
addresses 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5F** (ASCII 'X','Y','Z','[','\\','_'),
writing sequential bytes from a caller-supplied 4-byte value (likely a 32-bit, or
24-bit-meaningful, target flash address being loaded LSB-first into registers
0x58-0x5B) followed by fixed/derived values at 0x5C and 0x5F (possibly a
command/mode byte and a length or bank-select byte). This is almost certainly the
"**load ISP target address, then issue command**" sequence used before each
erase/read/write-block operation. Exact semantics of 0x5C/0x5F unconfirmed.

This establishes that there's a real, enumerable **memory-mapped-register style ISP
command interface** (registers in the 0x50-0x60 range at least) layered on top of
the raw i2cwrite/i2cread primitives -- not just arbitrary opaque payloads. Fully
reverse-engineering every register (unlock keys, erase-sector trigger, busy/status
poll bit, bank-select) by further static reading has diminishing returns from here;
the efficient next step is empirical: build the minimal macOS tool for Open_HID +
HID_i2cwrite/i2cread, connect the real monitor, and observe actual register
read/write behavior directly (e.g. read known-safe status registers, read back a
flash block and diff against F06.bin) rather than keep guessing blind from x86
disassembly.

## Open questions / next steps
1. Disassemble HID_i2cread implementation (mirror of i2cwrite) to confirm read protocol.
   (Done -- see above.)
2. Find literal VID/PID used in Open_HID/Open_mutiHID calls (check UpdFW_RTK.exe IL,
   or RTKCmd_x64.dll, or other call sites in RFlash.dll/UpdFW_RTK managed code).
   In progress -- next step is to connect the real monitor via USB to a Mac and
   identify it directly via `ioreg`/`system_profiler` rather than keep digging
   through the .NET IL.
3. Trace the other 4 i2cwrite/i2cread call sites in RFlash.dll to map out the full
   erase/write/verify/status-poll register sequence used during flashing.
4. Once protocol is confirmed, write a macOS tool (Python + hidapi, or small C
   program against IOHIDManager) replicating Open_HID + HID_i2cwrite/read, and use
   it to safely dump the live firmware (read-only) as a first validation step
   before ever attempting a write.
5. Separately: disassemble F06.bin (8051) starting from the reset vector to find the
   ASBL dimming-timer and ASC/pixel-refresh prompt logic. This is the actual
   behavior we want to patch; the PC-side protocol work above is just the delivery
   mechanism (and a way to safely back up / eventually flash a patched image without
   needing Windows).

## Tooling installed during analysis (via brew, on macOS)
- p7zip (to extract the 7z SFX)
- radare2 (for PE/x86-64 disassembly)

## Update path traced end to end (2026-12-28)

From static analysis of the F06 updater. See "First live contact" below for what has been tried on a monitor.

**Device.** `UpdFW_RTK.exe` opens VID `0x0BDA`, PID `0x1100` and matches the model string `FO48U`.
`upd.xml` gives type `2`, so the call is `fnNewFlashBIOS(2, handle, 0x0BDA, 0x1100, 0, "F06.bin")`.
RFlash.dll imports only open/close and `HID_i2cread` / `HID_i2cwrite` from RtHIDlib. It sends no
unlock or signature step. Reports go out with `HidD_SetOutputReport` and come back with
`HidD_GetInputReport`. The slave address is `0x94`.

**Order of operations** (RFlash.dll offsets):

| Step | Where | What |
|---|---|---|
| Enter ISP | `0x29d0` | `6F=80`, wait for bit 7; indirect `F4/F5`: `9F=06`, `A0=74` |
| Set-up | `0x2070`, `0x2c60` | registers `F2`, `55`-`5C`, `5F`; SPI opcodes in `62`, `63`, `6A`-`6C`; `ED`, `EE` |
| Type 2 only | `0x1ca0` | indirect page `10` reg `0A`, and `E3` bit 2 (probably the flash write-protect pin) |
| Chip ID | `0x1a90` | SPI `9F`; special case for `C2 20 16` whose `5A` (SFDP) read returns `15` |
| Unprotect | `0x1e30` | SPI status register = `00` |
| Erase 64 KB | `0x1320` | SPI `D8`, then checks the bank's CRC is `DE` (all `FF`) |
| Program | `0x2a30` | 256-byte pages through port `70`, `6F=A0`; all-`FF` pages skipped |
| Verify | `0x2750` | hardware CRC-8 over the bank (`64-66` start, `72-74` end, `6F` bit 2, result `75`) |
| Finish | `0x3a78` | re-protect, then `EE=02` (reset) |

**Address.** Type 2 sets a bank offset of `0x20`, so the 31 image banks go to flash
`0x200000`-`0x3EFFFF`. The updater does not touch `0x000000`-`0x1FFFFF` or anything from `0x3F0000` up.
What lives there is unknown (settings, panel hours, calibration or a second image are all possible), so
a backup must cover the whole chip, not just the image area.

**Failure behaviour.** The image's bank 0 is erased first and written last. If an update stops
part-way, bank 0 stays blank. No erase or program error is retried.

**Only integrity check found in the updater:** CRC-8 (poly `07`, init `00`) per bank. Whether the
monitor's boot code checks anything else is not known.

**Queries answered by the running firmware**, sent to `0x6E` as `51 83 01 E0 <code> <xor>` in a
36-byte write, then read back from sub-address `51`: model `5E`, firmware version `38`, product ID `16`.

**Reading flash.** The vendor tool never reads flash back. The register set matches Realtek's
RTD266x ISP interface, whose SPI read is documented in the public ghent360/RTD-2660-Programmer
project (`60=46`, `61=03`, address, `60=47`, then read port `70`). That it works on the RTD2718 is an
assumption until tried. `tools/fo48u_read.c` checks each bank against the chip's own CRC.

**Recovery (inference, untested).** The USB bridge looks like a separate Realtek hub chip, and ISP is
entered by register writes instead of a firmware command. If both hold, a scaler with bad firmware
could still be reflashed over USB. Do not rely on this until it is demonstrated.

**No unlock from the app either.** All 27 method bodies in `UpdFW_RTK.exe` were scanned for calls to
external functions. `StopISP` and `StopDDC` are declared but never called. The flash path only
releases and closes the device, then calls `fnNewFlashBIOS`.

## First live contact (2026-12-28)

Read-only. No erase, program or unlock command was sent.

- Model query returned `FO48U`; version query returned `F` + `06`, so this monitor runs F06.
- Flash chip ID `C8 40 16`: 4 MB (`C8` is GigaDevice's maker code).
- The RTD266x-style SPI read works on this scaler: banks `00`-`03` matched the chip's own CRC-8.
  They were not kept, because the first version of the tool deleted its output on failure.
- During bank `04` every command began to fail, including the reset. The whole USB hub then
  re-enumerated and the monitor answered queries again without help. It had been in ISP mode for
  roughly two minutes. The cause is unknown; a watchdog is one untested possibility.
- The first 32 bytes read from bank `04` (before the restart, not CRC-checked) look like an 8051 vector
  table, `02 4d 2e 02 50 0f 02 4a 2c`, and differ from both F06 (`02 4c e6 ...`) and F08 (`02 4e 0c ...`). The lower
  2 MB may therefore hold another firmware image. Unconfirmed.

**This blocks flashing.** A restart part-way through an update would leave bank 0 of the image blank.
The vendor tool sends set-up writes that the read tool leaves out (`0x2070`: `F2`, `55`-`5C`, `5F`; and
`0x1ca0`: `E3` bit 2). Whether any of them affects the restart is untested. That has to be understood, and long ISP
sessions shown to be stable, before anything is written.

**Second dropout, also unexplained:** a minute or two after recovering, the monitor's USB hub vanished again
for at least 40 seconds and then returned, while the tool was not in ISP mode. Someone pressing power, the monitor
going to standby without a video signal, or an after-effect of the first restart would all fit.

### Second session (2026-12-28 08:48)

- Banks `00` and `01` read in 46 s (23 s each, 192-byte reads), matched the chip CRC-8 and were saved.
- The reset write returned an error, but the monitor left USB at once and answered as FO48U F06 about
  3 s later. That fits the reset taking effect before it was acknowledged; not proven.
- **The lower 2 MB does hold other firmware, at least in banks `00`-`01`.** Both begin with an 8051
  vector table that differs from F06 and F08. Compared byte for byte at the same position, bank `00`
  is 49% identical to F06 bank 0 and 17% to F08 bank 0. Its version and purpose (older copy, fallback,
  factory image) are unknown.

### Backup run (2026-12-28 09:54-10:15), incomplete

- 47 of 64 banks saved (`00`-`2E`), 3 per session, each matching the chip CRC-8. Missing: `2F`-`3F`.
- After session 14 the monitor answered at 10:15:38, then failed the follow-up check (`no model reply`,
  all-zero input report). The loop stopped itself. At 10:15:54 the HID device was still listed on USB.
  Cause unknown. The owner saw "No signal" between earlier sessions; the Mac was not listing the FO48U as a display.
- Before the run (morning of the same day) the monitor had shown its panel-protection message, after
  session 2. Cause also unknown.
- Banks `20`-`2E` are byte-identical to stock F06 banks `00`-`0E` (15 of 15).
- Banks `00`-`13` hold a second image, neither F06 nor F08. `14`-`1E` are blank (all `FF`).
  `1F` holds 11 data areas. Nine (`0000`-`5000`, `A000`-`C000`) start with the EDID header (the
  display description a computer reads over each input). `8000` and `9000` look random and are unidentified;
  they may be per-unit keys, so never publish this bank. The vendor updater does not write it.

### Backup finished (2026-12-28 12:05-12:15): all 64 banks

- Banks `2F`-`3F` saved in 6 sessions with a 30 s pause after each one. No dropout. Every bank matched the chip CRC-8.
- The monitor answered as FO48U F06 afterwards (12:15:35).
- **Banks `20`-`3E` are byte-identical to stock F06, all 31.** Bank `3F` is blank.
- Joined image, 4 MB: SHA-256 `4ce2149c86412a93234e40c600030d7ade99e5dd51d7c825ae95431fe84ac0cd`.
- Bank `34`, the third target in the lower image's start-up code, is blank. There is no third image there.
- The dropout after session 14 of the first run is still unexplained. One clean run does not rule it out.

### How the start-up choice reads (static analysis only, never tested on hardware)

- Lower image: main reads `FFFF`; if zero it calls `13:81B7` -> `13:85C9` -> `13:74F2`. That reads two bytes
  at flash bank `20` offset `F8FE` and compares them with a constant at `13:5643` (`AA 55`).
- Match: `0:FA54` -> `0:6000` writes `20` to `FFFF`, then calls address 0, so the upper image starts.
  No match: the code carries on without switching.
- The upper image has the same code (F06 `13:815A`, `13:7550`, constant at `13:5814`).
- The "image check" hooks return 0 without checking anything: F06 `1:FEFD`, `13:8500`; lower image
  `5:FEFB`, `13:8666`. No image validation has been found, which is not proof that none exists.
- Hypothesis for a safer flash: clear the marker first, write it back last, so an interrupted update
  would start the lower image. Needs proof that the lower image runs and still accepts USB ISP.
