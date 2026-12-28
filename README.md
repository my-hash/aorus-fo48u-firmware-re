# FO48U Fixer

A Mac app that patches the firmware of the Gigabyte **AORUS FO48U** monitor over USB-C. Gigabyte's own updater only runs on Windows,
and the newest firmware I found on its support pages is F06, from 2022.

**[Download the app](https://github.com/my-hash/aorus-fo48u-firmware-re/releases/latest)** (macOS 14 or later, Apple silicon)

![The app, ready to install](docs/images/ready.png)

> **This can permanently damage your monitor.** The patch is installed on **one** real FO48U so far, put there with an earlier
> command-line version of the same writer. **The app itself has only been tested on a simulated monitor.** It is unofficial, not from Gigabyte,
> will probably void your warranty, and removes features that protect the screen from burn-in. There is no known way to rescue a
> monitor whose firmware no longer starts. If that isn't a risk you accept, please don't use it.

## What it changes

| Fix | What you get | Seen on a real monitor? |
|---|---|---|
| No Signal stays on | The monitor stops going to sleep when an input has no picture. The message stays until you pick another input. | **Yes**, checked for about a minute |
| No forced panel cleans | The 4-hour and 1500-hour cleans, and the 36-hour "turn off the power" reminder, are never queued. | Not yet, only in an emulator |
| No auto-dimming | Clears three switches believed to dim a still picture. | Not yet |

**It does not fix the remote or input switching freezing.** I looked for the cause and didn't find it.

**The screen stays lit with no signal**, also when your computer sleeps. Switch the monitor off yourself, or burn-in gets more likely.

## Before you start

- An FO48U running firmware **F06**. The app checks, and refuses anything else.
- A USB-C cable that carries data, plugged **straight into the Mac**, not through a hub.
- Another screen for your Mac. The FO48U goes dark while the app works.
- Steady power. Don't start during a storm or on a loose plug.

## Install the fixes

1. Download **FO48U-Fixer.dmg** from the [latest release](https://github.com/my-hash/aorus-fo48u-firmware-re/releases/latest), open it and drag the app to Applications.
2. Switch the monitor on, connect it by USB-C, and set its input to **TYPE-C**. "No signal" is fine.
3. Open the app. Step 1 should say **FO48U with F06 firmware found**.
4. Get the original firmware, either way:
   - **From Gigabyte (about 2 minutes).** Download the F06 firmware from [Gigabyte's support page](https://www.aorus.com/monitors/aorus-fo48u/support) and drop the .zip on the window. There's no need to unpack it.
   - **From your monitor (about 40 minutes).** Press **Copy From Monitor**. The screen goes dark and returns many times. You can stop and continue later.
5. Choose your fixes, tick the warning, and press **Install**. Leave the cable and the power alone until it says it's finished, about two minutes.

Press **Save a Copy** and keep that file somewhere safe. **Don't post it online:** one part of it belongs to your monitor alone and may hold private keys.

## If something goes wrong

| What you see | What to do |
|---|---|
| Monitor not found | Try another USB-C cable, no hub, monitor on, input on TYPE-C. See [USB-C and HDMI](docs/usb-c-and-hdmi.md). |
| "It isn't answering" | Wait two minutes. If it's still quiet, switch it off and on with its own button, then press Try Again. |
| "Stopped safely" | The monitor still has working firmware. Press Check Again, then Install again. |
| **"The write didn't finish"** | **Don't unplug it or switch it off.** Check the cable and press **Recover**, as often as needed. |
| You want the original back | Press **Restore Original**. It has to erase first, which takes longer and has **not been tried on a real monitor's firmware**. |

Still stuck? [Open an issue](https://github.com/my-hash/aorus-fo48u-firmware-re/issues) and paste the text under **Details**. Never attach firmware files.

## How it stays careful

- It only accepts F06 that matches Gigabyte's file exactly, and only writes a result that matches the version that was tested.
- Before writing, it checks the model, the version, the flash chip and that this is the same monitor the saved copy came from.
- Installing never erases anything. It changes 113 bytes in 12 small steps, and the emulated firmware kept working after every one of them.
- Every change is read back. Both writers were tested with simulated faults at every USB message: 45,072 runs, no failures.
- A simulator is not the real chip. Those tests show the logic is sound, not that nothing can go wrong.

No Gigabyte firmware is in this project or in the app. You supply your own copy.

## Read more

- [USB-C and HDMI: what went wrong and what worked](docs/usb-c-and-hdmi.md)
- [What each patch changes, and what is unproven](docs/patch-f06.md)
- [How the panel cleans work](docs/panel-protection.md) and [the dimming switches](docs/auto-dimming.md)
- [The writers and their tests](docs/mac-writer.md) and [the USB protocol](docs/protocol-notes.md)
- [The hidden service menu](docs/service-menu-research.md)
- [Building it yourself](docs/building.md)

## Licence

[MIT](LICENSE) for everything in this repository. Gigabyte's firmware is Gigabyte's. AORUS and Gigabyte are their owners' trademarks.
