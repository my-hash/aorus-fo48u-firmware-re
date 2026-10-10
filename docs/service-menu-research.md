# Service menu research (non-firmware alternative)

Before committing to firmware patching, we checked whether the monitor's hidden
service menu already exposes a way to disable ASBL (auto-dimming) or the
pixel-refresh/panel-protection prompts, since that would be a zero-risk
alternative to modifying firmware.

## Findings (from a HardForum thread specifically about this monitor model)

**Temporary dimming-pause trick (unverified community report):**
- Unplug the monitor's power cord.
- Press and hold "up" on the joystick nub.
- While holding, plug the power cord back in.
- A "P" entry appears. This pauses auto-dimming -- but **only until the monitor is
  power-cycled again**. Not a persistent fix.

**Persistent ASBL disable:**
- Confirmed to exist on the **LG C1 TV** (same OLED panel family), accessible via
  a service menu -- but doing so "sets a flag and gives you a warning" that voids
  the LG C1's warranty.
- Whether the Gigabyte/Aorus FO48U has the same persistent option, under its own
  service menu, is **unconfirmed** -- nobody in the thread got a definitive answer,
  and one poster noted the FO48U's service menu "differs" from the LG C1's.
- A separate, different "config menu" was reported to *not* void warranty, but it's
  unclear if it's the same menu or has the same ASBL toggle.

**Pixel refresh / panel protection (APCS/AOCS):**
- No toggle found at all. One user saw "Panel Usage Time", "APCS sending time", and
  "AOCS" counters in the OSD, but could not find the "TSS" entry referenced by the
  manual, and got no reply when asking about it.
- Unplugging the monitor during panel protection triggers a ~1 hour warning message.

## Conclusion
The service-menu path does not give a complete, persistent, zero-risk fix for either
issue:
- Auto-dimming: only a temporary pause (reset every power cycle), OR an unconfirmed
  persistent toggle that (on the sibling LG C1 panel, at least) voids warranty.
- Pixel refresh prompts: no known toggle exists via the service menu at all.

This is why we proceeded to the firmware-level investigation (see
[protocol-notes.md](./protocol-notes.md)) -- it's the only path found so far that
could plausibly fix both issues persistently.

## Sources
- HardForum: "Gigabyte AORUS FO48U 48" 4K 120Hz OLED" thread (pages 12-13 at time of
  research, October 2026) -- https://hardforum.com/threads/gigabyte-aorus-fo48u-48-4k-120hz-oled.2011874/
- RTINGS review of the Gigabyte AORUS FO48U OLED -- notes the auto-dimming as a
  desktop-use issue -- https://rtings.com/monitor/reviews/gigabyte/aorus-fo48u-oled
