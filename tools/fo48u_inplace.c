// fo48u_inplace: patch one FO48U flash bank WITHOUT erasing it. Only turns 1 bits into 0 bits, a few bytes at a time,
// so an interruption leaves either the old or the new bytes of one small edit, and firmware that still runs.
//
//   clang -O2 -Wall -Wextra -Wno-unused-function -o fo48u_inplace fo48u_inplace.c -framework IOKit -framework CoreFoundation
//   fo48u_inplace check|write|recover BACKUP BANK NEW      (arguments and exit codes as in fo48u_write.c)
// recover = write, for a monitor left in update mode, where the firmware cannot say what model it is.
//
// If an edit goes wrong in a way only an erase can repair, it falls back to fo48u_write's erase-and-rewrite.
#ifndef TEST
#define TEST // leaves out fo48u_write's main
#define INPLACE_MAIN
#endif
#include "fo48u_write.c"

typedef struct { int at, n; } Edit;
static Edit edits[64]; static int nedits;

// Changed bytes, joined when up to 3 unchanged bytes lie between them, split at pages and at one USB message.
// Edits into blank space go first: that is new code nothing jumps to yet.
static int plan_edits(const uint8_t *old, const uint8_t *new) {
    nedits = 0;
    for (int blank = 1; blank >= 0; blank--)
        for (int i = 0; i < BANK; i++) {
            if (old[i] == new[i]) continue;
            int e = i + 1;
            for (int j = e; j < BANK && j - e < 4; j++) if (old[j] != new[j]) e = j + 1;
            int all = 1; for (int j = i; j < e; j++) all &= old[j] == 0xFF;
            for (int p = i; p < e && all == blank;) {
                int n = e - p; if (n > 256 - (p & 255)) n = 256 - (p & 255); if (n > 64) n = 64;
                if (!all && n != e - i) { printf("the edit at %04X does not fit one flash command\n", i); return -1; }
                if (nedits == 64) return -1;
                edits[nedits++] = (Edit){p, n}; p += n;
            }
            i = e - 1;
        }
    return 0;
}
static const uint8_t *plan_inplace(const uint8_t *full, long nfull, int bank, const uint8_t *img, long nimg) {
    if (nfull != FLASH || !bank_ok(bank)) { puts("BACKUP must be 4 MB and BANK one this build may write"); return NULL; }
    long off = nimg == BANK ? 0 : nimg == 31L * BANK ? (bank - 0x20L) * BANK : -1;
    if (off < 0 || off + BANK > nimg) { puts("NEW must be 64 KB or 31 banks"); return NULL; }
    const uint8_t *new = img + off, *old = full + bank * BANK; int diff = 0;
    for (int i = 0; i < BANK; i++) { diff += new[i] != old[i]; if (new[i] & ~old[i]) { printf("%04X would need an erase\n", i); return NULL; } }
    if (!diff || diff > 256 || crc8(0, new, BANK) == crc8(0, old, BANK)) { printf("%d bytes differ: wrong file?\n", diff); return NULL; }
    if (plan_edits(old, new)) return NULL;
    printf("bank %02X: %d bytes in %d edits, nothing erased\n", bank, diff, nedits);
    return new;
}

static int read_at(int bank, int at, uint8_t *p, int n) {
    if (read_start((uint32_t)bank << 16 | (uint32_t)at)) return -1;
    for (int i = 0; i < n; i += 64) if (i2c_read(ISP, 0x70, p + i, (uint8_t)(n - i < 64 ? n - i : 64))) return -1;
    return 0;
}
// Read a page twice; only two equal copies count, so a read error is never taken for damage.
static int read_page(int bank, int at, uint8_t p[256]) {
    uint8_t q[256];
    for (int t = 0; t < 4; t++) if (!read_at(bank, at & 0xFF00, p, 256) && !read_at(bank, at & 0xFF00, q, 256) && !memcmp(p, q, 256)) return 0;
    return -1;
}
enum { E_OLD, E_NEW, E_PART, E_BAD, E_LINK };
static int edit_state(int bank, const uint8_t *old, const uint8_t *new, Edit e) { // looks at the whole page around it
    uint8_t p[256]; int base = e.at & 0xFF00, is_old = 1, is_new = 1;
    if (read_page(bank, e.at, p)) return E_LINK;
    for (int i = 0; i < 256; i++) {
        if (p[i] & ~old[base + i] || new[base + i] & ~p[i]) return E_BAD; // a bit is set or cleared that never should be
        if (base + i >= e.at && base + i < e.at + e.n) { is_old &= p[i] == old[base + i]; is_new &= p[i] == new[base + i]; }
    }
    return is_new ? E_NEW : is_old ? E_OLD : E_PART;
}
static int reg_set(uint8_t reg, uint8_t v) { uint8_t r; for (int t = 0; t < 5; t++) if (!ww(reg, v, 5) && !rd(reg, &r) && r == v) return 0; return -1; }

static int program_edit(int bank, const uint8_t *new, Edit e) { // one command, one data message
    if (!bank_ok(bank) || e.n < 1 || e.n > 64 || (e.at & 255) + e.n > 256) abort();
    if (reg_set(0x6D, 0x02) || reg_set(0x71, (uint8_t)(e.n - 1)) || wait_reg(0x6F, 0x10, 0x10, 100)) return -1;
    if (reg_set(0x64, (uint8_t)bank) || reg_set(0x65, (uint8_t)(e.at >> 8)) || reg_set(0x66, (uint8_t)e.at)) return -1;
    uint8_t b[65] = {0x70}; memcpy(b + 1, new + e.at, (size_t)e.n);
    if (i2c_write(ISP, b, (uint8_t)(e.n + 1))) return -1; // not started yet, so nothing has changed
    return ww(0x6F, 0xA0, 1) || wait_reg(0x6F, 0x20, 0, 600) ? -1 : 0;
}

static int partial, damaged; // an edit is half done; a bit only an erase can repair
static int session_inplace(int mode, const uint8_t *full, int bank, const uint8_t *new) {
    const uint8_t *old = full + bank * BANK; uint8_t id[3] = {0}, s1 = 0, v = 0, c = 0; time_t t0 = time(NULL);
    if (enter_isp()) { puts("could not enter update mode"); return FAILED; }
    if (spi_start(0x9F, 0) || rd(0x67, id) || rd(0x68, id + 1) || rd(0x69, id + 2)) return FAILED;
    if (id[0] != 0xC8 || id[1] != 0x40 || id[2] != 0x16) { puts("not the flash chip this tool was written for"); partial = 0; return REFUSED; }
    const int who[] = {UNIT, BOOT};
    for (int i = 0; i < 2; i++) {
        if (chip_crc((uint32_t)who[i] << 16, BANK, &c)) return FAILED;
        if (c != crc8(0, full + who[i] * BANK, BANK)) { printf("bank %02X does not match the backup\n", who[i]); partial = 0; return REFUSED; } // another monitor
    }
    if (read_status(0x05, &s1) || chip_crc((uint32_t)bank << 16, BANK, &c)) return FAILED;
    printf("this is the backed-up monitor; protection %02X; bank %02X checksum %02X (old %02X, new %02X)\n", s1, bank, c, crc8(0, old, BANK), crc8(0, new, BANK));
    if (!unprotected) sr_restore = s1 & 0xFC;
    int todo = 0, half = 0;
    for (int i = 0; i < nedits; i++) {
        int s = edit_state(bank, old, new, edits[i]);
        if (s == E_LINK) return FAILED;
        if (s == E_BAD) { printf("unexpected contents near %04X\n", edits[i].at); damaged = unprotected || mode == RECOVER; return damaged ? FAILED : REFUSED; }
        todo += s != E_NEW; half += s == E_PART;
    }
    partial = half > 0;
    if (!todo && c == crc8(0, new, BANK)) { puts("the bank already holds the new contents"); partial = 0; return GOOD; }
    if (todo == nedits && !half && c != crc8(0, old, BANK)) { puts("the bank does not match the backup"); return unprotected ? FAILED : REFUSED; }
    if (mode == CHECK) return GOOD;
    unprotected = 1;
    if (write_status(0) || read_status(0x05, &v)) return FAILED;
    if (v & 0x7D) { printf("flash protection did not clear (%02X)\n", v); return REFUSED; }
    for (int i = 0; i < nedits; i++)
        for (int t = 0;; t++) {
            int s = edit_state(bank, old, new, edits[i]);
            if (s == E_LINK) return FAILED;
            if (s == E_BAD) { printf("edit %d at %04X damaged its page\n", i + 1, edits[i].at); damaged = 1; return FAILED; }
            partial = s == E_PART;
            if (s == E_NEW) { printf("edit %d of %d at %04X ok, %lds\n", i + 1, nedits, edits[i].at, (long)(time(NULL) - t0)); break; }
            if (t == 4) return FAILED;
            partial = 1; // unknown until it is read back
            if (program_edit(bank, new, edits[i])) usleep(20000);
        }
    if (chip_crc((uint32_t)bank << 16, BANK, &c)) return FAILED;
    if (c != crc8(0, new, BANK)) { printf("final checksum %02X is wrong\n", c); damaged = 1; return FAILED; }
    return GOOD;
}

static int run_inplace(int mode, const uint8_t *full, int bank, const uint8_t *new) {
    int r = FAILED; touched = unprotected = damaged = 0;
    partial = mode == RECOVER; // an earlier run may have left half an edit; assume so until the bank has been read
    for (int a = 1; a <= ATTEMPTS && r != GOOD && !damaged; a++) {
        printf("attempt %d of %d\n", a, ATTEMPTS);
        for (int i = 0; a > 1 && i < 24; i++) { sleep(5); if (dev) IOHIDDeviceClose(dev, kIOHIDOptionsTypeNone); dev = NULL; if (!find(1)) break; }
        if (dev) r = session_inplace(mode, full, bank, new);
        if (r == REFUSED) break;
    }
    if (damaged) { // the erase route, already proven on bank 38; keeps retrying and never resets with a bad bank
        puts("falling back to erase and rewrite"); int keep = sr_restore; r = run(RECOVER, full, bank, new); (void)keep; return r;
    }
    if (partial) { puts("AN EDIT MAY BE HALF DONE, so the monitor was not reset. Do NOT switch it off. Run this again with recover."); return 4; }
    if (unprotected && write_status((uint8_t)sr_restore)) puts("note: flash protection was not switched back on");
    uint8_t v; if (!read_status(0x05, &v)) printf("protection register now %02X\n", v);
    puts(wr(0xEE, 0x02) ? "Reset not acknowledged; the monitor may already be restarting." : "Reset sent.");
    puts(r != GOOD ? "Stopped. Every edit is either fully old or fully new." : mode == CHECK ? "Check passed. Nothing was changed." : "All edits written and verified.");
    return r == GOOD ? 0 : 1;
}

#ifdef INPLACE_MAIN
int main(int c, char **v) {
    int mode = c != 5 ? -1 : !strcmp(v[1], "check") ? CHECK : !strcmp(v[1], "write") ? WRITE : !strcmp(v[1], "recover") ? RECOVER : -1;
    char *end; long nf, ni, bank = c == 5 ? strtol(v[3], &end, 16) : 0;
    if (mode < 0 || !*v[3] || *end || bank < 0 || bank > 0x3F) { fprintf(stderr, "usage: %s check|write|recover BACKUP BANK NEW\n", v[0]); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    const uint8_t *full = load(v[2], &nf), *img = load(v[4], &ni), *new = plan_inplace(full, nf, (int)bank, img, ni);
    if (!new) return 1;
#if !defined SIM && !defined FO48U_HARDWARE_UNLOCKED && !defined FO48U_ONLY_BANK
    if (mode != CHECK) { puts("LOCKED: this build can only run check."); return 1; }
#endif
    int lock = open("/tmp/fo48u_write.lock", O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) { puts("Another flash is still running, so this one did not start."); return 1; }
#ifdef SIM
    sim_start(full);
#endif
    uint8_t r[0x24] = {0};
    if (find(1)) return 1;
    if (mode != RECOVER && (info() || query(0x38, r) || r[8] != 'F' || r[9] != 0x06)) { puts("Not confirmed as an FO48U on F06. Nothing was changed."); return 1; }
    signal(SIGINT, SIG_IGN); signal(SIGTERM, SIG_IGN); signal(SIGHUP, SIG_IGN); signal(SIGPIPE, SIG_IGN);
    IOPMAssertionID awake;
    if (IOPMAssertionCreateWithName(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOn, CFSTR("FO48U flash write"), &awake) != kIOReturnSuccess) { puts("could not keep the Mac awake"); return 1; }
    return run_inplace(mode, full, (int)bank, new);
}
#endif
