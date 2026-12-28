# Building it yourself

You need Xcode 26 or later. There are no other dependencies.

| Command | What it does |
|---|---|
| `app/build.sh` | Builds `build/FO48U Fixer.app` for your own Mac |
| `app/build.sh test FIRMWARE.zip UNIT.bin PICTURES` | Runs the app's self-test on a simulated monitor and saves screenshots. `UNIT.bin` is any 64 KB file |
| `app/build.sh release PROFILE` | Signs, notarizes and packs the DMG. Needs a Developer ID certificate |
| `python3 -I tools/build_patch.py F06.bin OUT.bin` | Makes the patched image and nothing else |
| `python3 -I tools/test_patch.py F06.bin` | Runs the patched routines in an 8051 emulator, about 15 seconds |

The writer's own tests are in `tools/test_inplace.c` and `tools/test_write.c`, with build lines at the top of each. They need a 4 MB copy
of your monitor's firmware, so they can't run on GitHub.

`tools/build_patch.py` holds the only list of changes. The app gets its list from there when it is built, and refuses to
write anything whose SHA-256 isn't the tested one. Changing a patch means testing it again and updating `patchedSHA` in `app/Firmware.swift`.

**Never commit firmware.** `.gitignore` blocks `.bin`, `.exe`, `.dll` and `.zip`. Never publish flash bank `1F`: it belongs to one monitor.
