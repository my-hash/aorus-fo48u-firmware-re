// Tests for fo48u_write against the simulated monitor. No USB calls are compiled in.
//   clang -O2 -Wall -Wextra -Wno-unused-function -DSIM -DTEST -o test_write test_write.c -framework IOKit -framework CoreFoundation
//   test_write BACKUP PATCHED            named cases
//   test_write BACKUP PATCHED K N        1/Nth of the sweep: one fault at every USB message of a write, every kind
#include "fo48u_write.c"
#include <fcntl.h>
static uint8_t *full, *img; static int fails, runs;

static int same(const uint8_t *want, int bank) { return !memcmp(S.flash + bank * BANK, want, BANK); }
static int others_intact(int bank) {
    size_t a = (size_t)bank * BANK, b = a + BANK;
    return !memcmp(S.flash, full, a) && !memcmp(S.flash + b, full + b, FLASH - b);
}
// The promises in the header of fo48u_write.c, checked after every single run.
static void judge(const char *name, int rc, int bank, const uint8_t *new, int expect) {
    const uint8_t *old = full + bank * BANK; const char *why = NULL;
    if (!others_intact(bank)) why = "ANOTHER BANK CHANGED";
    else if (rc == 0 && !same(new, bank)) why = "said verified, but it is not";
    else if (rc == 1 && !same(old, bank)) why = "said nothing changed, but it did";
    else if (S.resets && !same(old, bank) && !same(new, bank)) why = "reset with a bad bank";
    else if (rc != 0 && rc != 1 && rc != 4) why = "unknown exit code";
    else if (expect >= 0 && rc != expect) why = "unexpected exit code";
    runs++; if (why) { fails++; fprintf(stderr, "FAIL %s: %s (exit %d, op %ld)\n", name, why, rc, S.at); }
    else if (expect >= 0) fprintf(stderr, "ok   %s (exit %d)\n", name, rc);
}
static int go(int mode, int bank, const uint8_t *new) { return find(1) ? 1 : run(mode, full, bank, new); }

int main(int c, char **v) {
    long nf, ni; if (c != 3 && c != 5) return 2;
    full = load(v[1], &nf); img = load(v[2], &ni);
    fcntl(1, F_SETFD, 0); if (!freopen("/dev/null", "w", stdout)) return 2;
    static uint8_t bad[BANK]; memset(bad, 0x55, BANK);
    static const int kinds[] = {F_FAIL, F_LOSTACK, F_SILENT, F_RESTART, F_OUTAGE, F_FLIP};
    static const char *names[] = {"failed message", "lost acknowledgement", "silently lost write", "monitor restart", "restart and outage", "flipped bit"};
    const uint8_t *n32 = plan(full, nf, 0x32, img, ni), *n33 = plan(full, nf, 0x33, img, ni);
    if (!n32 || !n33) { fprintf(stderr, "FAIL plan refused the real patch\n"); return 1; }
    if (c == 5) {
        sim_init(full); go(WRITE, 0x32, n32); long ops = S.op;
        for (long i = atol(v[3]); i <= ops; i += atol(v[4])) for (int k = 0; k < 6; k++) {
            sim_init(full); S.fault = kinds[k]; S.at = i + 1;
            int rc = go(WRITE, 0x32, n32); judge(names[k], rc, 0x32, n32, -1);
            if (rc == 4) { S.fault = F_NONE; S.isp = 0; S.resets = 0; judge("recover after", go(RECOVER, 0x32, n32), 0x32, n32, -1); if (!same(n32, 0x32)) fails++; }
        }
        fprintf(stderr, "%d runs, %d failures, %ld messages per write\n", runs, fails, ops); return fails != 0;
    }
#define CASE(name, mode, bank, new, expect, setup) do { sim_init(full); setup; judge(name, go(mode, bank, new), bank, new, expect); } while (0)
    CASE("check changes nothing", CHECK, 0x32, n32, 0 * 1, memcpy(S.flash + 0x32 * BANK, n32, BANK));
    sim_init(full); if (go(CHECK, 0x32, n32) || memcmp(S.flash, full, FLASH) || S.sr != 0xFC) { fails++; fprintf(stderr, "FAIL check altered something\n"); }
    CASE("write bank 32", WRITE, 0x32, n32, 0, ); if (S.sr != 0xFC || S.resets != 1) { fails++; fprintf(stderr, "FAIL protection not restored or not one reset\n"); }
    CASE("write bank 33", WRITE, 0x33, n33, 0, );
    CASE("rewrite a bank with its own contents", WRITE, 0x32, full + 0x32 * BANK, 0, );
    CASE("already patched", WRITE, 0x32, n32, 0, memcpy(S.flash + 0x32 * BANK, n32, BANK));
    CASE("blank spare bank", WRITE, 0x38, bad, 0, );
    CASE("protection will not clear", WRITE, 0x32, n32, 1, S.fault = F_PROTECTED);
    CASE("different flash chip", WRITE, 0x32, n32, 1, S.id[2] = 0x17);
    CASE("recover a half-written bank", RECOVER, 0x32, n32, 0, memset(S.flash + 0x32 * BANK, 0xFF, 0x8000));
    CASE("put the original back", RECOVER, 0x32, full + 0x32 * BANK, 0, memcpy(S.flash + 0x32 * BANK, n32, BANK));
    sim_init(full); S.fault = F_DEAD; S.at = 4000; judge("link dies for good", go(WRITE, 0x32, n32), 0x32, n32, 4);
    if (S.resets) { fails++; fprintf(stderr, "FAIL reset after a dead link\n"); }
    S.fault = F_NONE; judge("then recover", go(RECOVER, 0x32, n32), 0x32, n32, 0);
    // another monitor, and a bank that is neither old nor new: nothing may change
    sim_init(full); S.flash[UNIT * BANK + 5] ^= 1; static uint8_t snap[FLASH]; memcpy(snap, S.flash, FLASH);
    if (go(WRITE, 0x32, n32) != 1 || memcmp(snap, S.flash, FLASH)) { fails++; fprintf(stderr, "FAIL another monitor was accepted\n"); }
    sim_init(full); memcpy(S.flash + 0x32 * BANK, bad, BANK); memcpy(snap, S.flash, FLASH);
    if (go(WRITE, 0x32, n32) != 1 || memcmp(snap, S.flash, FLASH)) { fails++; fprintf(stderr, "FAIL unknown bank contents were overwritten\n"); }
    // refused before any monitor is involved
    if (plan(full, nf, 0x20, img, ni) || plan(full, nf, 0x1F, img, ni) || plan(full, nf, 0x3B, img, ni) || plan(full, 100, 0x32, img, ni)
        || plan(full, nf, 0x32, img, 12345) || plan(full, nf, 0x32, bad, BANK) || plan(img, nf, 0x32, img, ni)) { fails++; fprintf(stderr, "FAIL plan accepted a bad request\n"); }
    fprintf(stderr, "%s\n", fails ? "named cases FAILED" : "named cases ok"); return fails != 0;
}
