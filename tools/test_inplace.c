// Tests for fo48u_inplace against the simulated monitor: one fault at every USB message, every kind of fault.
//   clang -O2 -Wall -Wextra -Wno-unused-function -DSIM -DTEST -o test_inplace test_inplace.c -framework IOKit -framework CoreFoundation
//   test_inplace BACKUP PATCHED K N      1/Nth of the sweep, both banks
#include "fo48u_inplace.c"
static uint8_t *full, *img; static int fails, runs, fell, codes[5];

// After every USB message, on whatever is in flash at that moment: is each edit wholly old or wholly new?
static int runnable(int bank, const uint8_t *new) {
    const uint8_t *f = S.flash + bank * BANK, *old = full + bank * BANK;
    static uint8_t w[BANK]; memcpy(w, old, BANK);
    for (int i = 0; i < nedits; i++) if (!memcmp(f + edits[i].at, new + edits[i].at, (size_t)edits[i].n)) memcpy(w + edits[i].at, new + edits[i].at, (size_t)edits[i].n);
    return !memcmp(w, f, BANK);
}
int main(int c, char **v) {
    long nf, ni; if (c != 5) return 2;
    full = load(v[1], &nf); img = load(v[2], &ni);
    if (!freopen("/dev/null", "w", stdout)) return 2;
    static const int kinds[] = {F_FAIL, F_LOSTACK, F_SILENT, F_RESTART, F_OUTAGE, F_FLIP, F_DEAD, F_TORN};
    for (int bank = 0x32; bank <= 0x33; bank++) {
        const uint8_t *new = plan_inplace(full, nf, bank, img, ni); if (!new) { fprintf(stderr, "FAIL plan\n"); return 1; }
        size_t a = (size_t)bank * BANK;
        sim_init(full); if (find(1) || run_inplace(CHECK, full, bank, new) || memcmp(S.flash, full, FLASH) || S.sr != 0xFC) { fails++; fprintf(stderr, "FAIL check\n"); }
        sim_init(full); find(1); int ok = !run_inplace(WRITE, full, bank, new) && !memcmp(S.flash + a, new, BANK) && S.sr == 0xFC && S.resets == 1;
        long ops = S.op; if (!ok) { fails++; fprintf(stderr, "FAIL clean write\n"); }
        sim_init(full); S.flash[a + edits[0].at] ^= 0xFF; S.flash[a + edits[0].at] |= 1; find(1); if (run_inplace(WRITE, full, bank, new) == 0) { fails++; fprintf(stderr, "FAIL odd contents\n"); }
        // Recover in a new process: a bank left erased is rewritten, and a dead link never leads to a reset or an all-clear.
        sim_init(full); memset(S.flash + a, 0xFF, BANK); find(1); if (run_inplace(RECOVER, full, bank, new) || memcmp(S.flash + a, new, BANK)) { fails++; fprintf(stderr, "FAIL recover an erased bank\n"); }
        sim_init(full); S.flash[a + edits[0].at] = new[edits[0].at] | (full[a + edits[0].at] & 0x0F); S.fault = F_DEAD; S.at = 1; find(1); if (run_inplace(RECOVER, full, bank, new) != 4 || S.resets) { fails++; fprintf(stderr, "FAIL recover over a dead link\n"); }
        for (long i = atol(v[3]); i <= ops; i += atol(v[4])) for (int k = 0; k < 8; k++) {
            sim_init(full); S.fault = kinds[k]; S.at = i + 1; find(1);
            int rc = run_inplace(WRITE, full, bank, new), good = !memcmp(S.flash + a, new, BANK); const char *why = NULL;
            if (memcmp(S.flash, full, a) || memcmp(S.flash + a + BANK, full + a + BANK, FLASH - a - BANK)) why = "another bank changed";
            else if (rc == 0 && !good) why = "said verified, is not";
            else if (rc == 1 && !runnable(bank, new)) why = "stopped with a half edit";
            else if (S.resets && !runnable(bank, new)) why = "reset with a half edit";
            else if (kinds[k] < F_DEAD && !good && !(rc == 1 && !memcmp(S.flash, full, FLASH))) why = "one fault stopped the write";
            if (!why && rc == 4) { // what the message promises: running it again, as a new process, finishes the job
                S.fault = F_NONE; find(1);
                if (run_inplace(RECOVER, full, bank, new) || memcmp(S.flash + a, new, BANK)) why = "running it again did not finish";
            }
            runs++; fell += damaged; codes[rc & 7 ? rc : 0]++; if (why && fails++ < 20) fprintf(stderr, "FAIL bank %02X fault %d at %ld: %s (exit %d)\n", bank, k, i, why, rc);
        }
        fprintf(stderr, "bank %02X: %ld messages per write, %d edits\n", bank, ops, nedits);
    }
    fprintf(stderr, "%d runs, %d failures, %d needed the erase fallback, exits 0:%d 1:%d 4:%d\n", runs, fails, fell, codes[0], codes[1], codes[4]);
    return fails != 0;
}
