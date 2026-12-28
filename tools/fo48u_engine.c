// fo48u_engine: the one program the Mac app runs. It only adds a front door to the tested reader and writers.
//
//   clang -O2 -Wall -Wextra -Wno-unused-function -o fo48u_engine fo48u_engine.c -framework IOKit -framework CoreFoundation
//
//   list                              is the monitor's USB device there? Sends it nothing.
//   info                              is it an FO48U on F06? Asks the running firmware.
//   dump DIR [BANK]                   copy flash, or one bank, into DIR. Exit 3 = run again for more.
//   status BASE PATCHED               compare the monitor with both images. Changes nothing.
//   write|recover BASE BANK PATCHED   install one bank in place, without an erase (fo48u_inplace.c)
//   restore|rerestore BASE BANK PATCHED   put one original bank back. NEEDS AN ERASE (fo48u_write.c)
//
// BASE and PATCHED are 4 MB images. Banks of BASE that are all FF are unknown or blank and are not compared.
// Exit 0 = done and verified; 1 = stopped, the monitor still has firmware that runs; 4 = do not cut the power.
#define TEST
#include "fo48u_inplace.c"

// Prints one line per patched bank: STATE 32 old|new|part|other
static int status(const uint8_t *base, const uint8_t *pat) {
    int rc = 1, differ = 0, n = 0; uint8_t c;
    if (enter_isp()) { puts("could not enter update mode"); goto end; }
    for (int b = 0; b < 64; b++) {
        const uint8_t *o = base + b * BANK, *p = pat + b * BANK; int blank = 1;
        for (int i = 0; i < BANK && blank; i++) blank = o[i] == 0xFF;
        if (blank) continue;
        if (chip_crc((uint32_t)b << 16, BANK, &c)) { printf("bank %02X: no checksum\n", b); goto end; }
        n++;
        if (!memcmp(o, p, BANK)) { if (c != crc8(0, o, BANK)) { differ++; printf("DIFFERS %02X\n", b); } continue; }
        static uint8_t mix[BANK]; int old = 0, new = 0, bad = plan_edits(o, p);
        memcpy(mix, o, BANK);
        for (int i = 0; i < nedits && !bad; i++) {
            int s = edit_state(b, o, p, edits[i]);
            if (s == E_LINK) goto end;
            if (s == E_NEW) { new++; memcpy(mix + edits[i].at, p + edits[i].at, (size_t)edits[i].n); } else if (s == E_OLD) old++; else bad = 1;
        }
        printf("STATE %02X %s\n", b, bad || c != crc8(0, mix, BANK) ? "other" : !new ? "old" : !old ? "new" : "part");
    }
    printf("%d banks compared, %d differ\n", n, differ);
    rc = 0;
end:
    puts(wr(0xEE, 0x02) ? "Reset not acknowledged; the monitor may already be restarting." : "Reset sent.");
    return rc;
}

static int is_f06(void) { uint8_t r[0x24] = {0}; return !info() && !query(0x38, r) && r[8] == 'F' && r[9] == 0x06; }

int main(int c, char **v) {
    const char *m = c > 1 ? v[1] : ""; char *end = NULL; long bank = -1, nb = 0, np = 0;
    int reads = !strcmp(m, "dump") && (c == 3 || c == 4), compares = !strcmp(m, "status") && c == 4;
    int inplace = !strcmp(m, "write") || !strcmp(m, "recover"), restore = !strcmp(m, "restore") || !strcmp(m, "rerestore");
    int again = !strcmp(m, "recover") || !strcmp(m, "rerestore"), writes = (inplace || restore) && c == 5;
    setvbuf(stdout, NULL, _IOLBF, 0); setvbuf(stderr, NULL, _IOLBF, 0);
    if (writes || (reads && c == 4)) { bank = strtol(v[3], &end, 16); if (!*v[3] || *end || bank < 0 || bank > 0x3F) return 2; }
    if (!reads && !compares && !writes && !(c == 2 && (!strcmp(m, "list") || !strcmp(m, "info")))) { fputs("see the top of fo48u_engine.c\n", stderr); return 2; }
    if (selftest()) return 1;
    if (writes && bank != 0x32 && bank != 0x33) { puts("only the two patched banks can be written"); return 1; }

    uint8_t *base = NULL, *pat = NULL; const uint8_t *new = NULL;
    if (compares || writes) {
        base = load(v[2], &nb); pat = load(v[c - 1], &np);
        if (nb != FLASH || np != FLASH) { puts("both images must be 4 MB"); return 1; }
    }
    // Restoring runs the erase writer with the patched image as "what is there now", so it still refuses unknown contents.
    if (inplace && writes) new = plan_inplace(base, nb, (int)bank, pat + bank * BANK, BANK);
    if (restore && writes) new = plan(pat, np, (int)bank, base, nb);
    if (writes && !new) return 1;

    int lock = -1;
    if (strcmp(m, "list")) {
        lock = open("/tmp/fo48u_write.lock", O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
        if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) { puts("BUSY: another FO48U job is still running."); return 1; }
    }
#ifdef SIM
    static uint8_t blank[FLASH]; memset(blank, 0xFF, FLASH); sim_start(base ? base : blank);
#endif
    if (!strcmp(m, "list")) return find(0) != 0;
    if (find(1)) return 1;
    if (!again && !is_f06()) { puts("Not confirmed as an FO48U on F06. Nothing was changed."); return 1; }
    if (!strcmp(m, "info")) return 0;

    IOPMAssertionID awake;
    if (IOPMAssertionCreateWithName(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOn, CFSTR("FO48U firmware"), &awake) != kIOReturnSuccess) { puts("could not keep the Mac awake"); return 1; }
    if (reads) return dump_bank(v[2], bank);
    signal(SIGINT, SIG_IGN); signal(SIGTERM, SIG_IGN); signal(SIGHUP, SIG_IGN); signal(SIGPIPE, SIG_IGN); // never die half-way
    if (compares) return status(base, pat);
    if (inplace) return run_inplace(again ? RECOVER : WRITE, base, (int)bank, new);
    return run(again ? RECOVER : WRITE, pat, (int)bank, new);
}
