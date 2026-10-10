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
