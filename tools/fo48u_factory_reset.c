// fo48u_factory_reset: sends the FO48U's own service factory reset ONCE. Wipes the menu settings, panel hours
// and clean counters. No flash programming. See docs/panel-protection.md.
//   clang -O2 -Wall -Wextra -o fo48u_factory_reset fo48u_factory_reset.c -framework IOKit -framework CoreFoundation
//   fo48u_factory_reset --wipe-all-settings
#define FO48U_NO_MAIN
#include "fo48u_read.c"

int main(int c, char **v) {
    (void)on_signal; (void)dump; (void)selftest;
    if (c != 2 || strcmp(v[1], "--wipe-all-settings")) { fprintf(stderr, "usage: %s --wipe-all-settings\n", v[0]); return 2; }
    uint8_t p[0x24] = {0x51, 0x86, 0xC0, 0x63, 0x00, 0x03, 0x00, 0x00}, r[0x24] = {0};
    p[8] = DDC; for (int i = 0; i < 8; i++) p[8] ^= p[i];
    if (p[8] != 0x19) { puts("checksum self-check failed; nothing sent"); return 1; }
    if (find(1) || info() || counters()) { puts("Monitor not confirmed; nothing sent."); return 1; }
    int e = i2c_write(DDC, p, sizeof p); // once only: never retried, even on error
    puts(e ? "SENT ONCE, USB reported an error; it may still have arrived." : "SENT ONCE, USB accepted it.");
    usleep(300000);
    if (!i2c_read(DDC, 0x51, r, sizeof r)) show("reply", r, sizeof r); else puts("no reply read");
    return e ? 1 : 0;
}
