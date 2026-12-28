# USB-C and HDMI: what went wrong and what worked

Written from one FO48U and one Mac Studio (M2 Ultra) on 2026-12-28. Where a cause isn't known, it says so.

## The short version

- **The firmware travels over USB, so USB-C is the only connection that matters here.** HDMI only ever carried the picture.
- Trying to keep an HDMI picture and the USB-C link working together cost most of the day. **Leaving HDMI out and using USB-C
  alone is what worked.** Every read and write that succeeded was done that way.
- You don't need a picture on the FO48U. "TYPE-C, no signal" on its screen is fine. Watch the app on another screen.

## What we ran into

| Problem | What we found |
|---|---|
| Rainbow or green picture over HDMI | A bad HDMI cable. The monitor's own menus looked fine, which pointed away from the panel. Another cable fixed it. |
| Monitor slow or stuck when switching HDMI inputs, then ignoring its remote | Happens with stock firmware. Cause not found, and not fixed by this project. |
| Monitor "disappeared" from USB | Check the port first. More than once something else, such as a USB hub, was in the port the monitor had used. |
| Monitor on USB for data, but not listed as a display on the Mac | Not solved. The cable, the port or the monitor could be the cause. It did not stop the firmware work. |
| The panel-protection message appeared and the monitor was unusable for an hour | It appeared during the reading sessions. Whether reading caused it isn't known. We waited it out. |
| Monitor restarted by itself about two minutes into a long read | Cause not found. The app reads for about a minute, lets the monitor rest, then carries on. |
| Monitor silent for over a minute after the first patched section was written | Update mode still opened, and the next restart brought it back. It hasn't happened again. Cause not known. |

## If your Mac can't see the monitor

1. Take everything else off that cable: no hub, no dock, no adapter.
2. Switch the monitor on and set its input to TYPE-C.
3. Swap the USB-C cable. A cable that only charges carries no data.
4. Try another USB-C port on the Mac.
5. Switch the monitor off and on with its own button, wait 30 seconds, and look again.

To check without the app, open **System Information > USB**. The monitor shows up as **HID Device** with vendor ID `0x0bda` and product ID `0x1100`.
