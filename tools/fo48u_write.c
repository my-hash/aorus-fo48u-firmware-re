// fo48u_write: write ONE 64 KB flash bank of a Gigabyte AORUS FO48U from macOS over USB.
//
//   clang -O2 -Wall -Wextra -Wno-unused-function -o fo48u_write fo48u_write.c -framework IOKit -framework CoreFoundation
//
//   fo48u_write check   BACKUP BANK NEW   do everything up to the first change, then reset. Writes no flash.
//   fo48u_write write   BACKUP BANK NEW   erase, program and verify one bank, then reset the monitor.
//   fo48u_write recover BACKUP BANK NEW   the same for a bank that may be half-written: does not need the
//                                         monitor's firmware to answer, and does not check the old contents.
//                                         With BACKUP as NEW it puts the original firmware back.
//
//   BACKUP  the 4 MB backup of THIS monitor (its bank 1F is used to recognise the unit)
//   BANK    flash bank in hex. Only 32 and 33 (the patched ones) and 34-3A (blank, unused) are allowed.
//   NEW     a 64 KB bank, a 31-bank firmware image, or a 4 MB backup; the right 64 KB is picked by size
//
// Exit 0 = verified; 1 = stopped, nothing was changed; 4 = THE BANK IS NOT GOOD: do not cut the power, run recover.
// The monitor is reset only when the bank is proven good or was never touched.
//
// The write sequence follows the vendor's RFlash.dll (docs/protocol-notes.md). Extra to the vendor: identity
// checks, a byte-for-byte read-back, and retries that re-enter update mode. It has written, verified and erased
// spare bank 38 on a real monitor, never a firmware bank. tools/test_write.c shows what the simulation covers.
#define FO48U_NO_MAIN
#ifdef SIM
#include "fo48u_sim.h" // replaces every USB call with a simulated monitor
#endif
#include "fo48u_read.c"
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <fcntl.h>
#include <sys/file.h>

enum { FLASH = 0x400000, ATTEMPTS = 5, UNIT = 0x1F, BOOT = 0x20 };
enum { CHECK, WRITE, RECOVER };                 // mode
enum { GOOD, REFUSED, FAILED };                 // session result

static int touched;       // the bank may no longer hold valid contents
static int unprotected;   // flash protection was switched off
static int sr_restore;    // status register value to put back at the end

#ifdef FO48U_ONLY_BANK // a hardware build that can write this one bank and no other
static int bank_ok(int b) { return b == FO48U_ONLY_BANK; }
#else
static int bank_ok(int b) { return b >= 0x32 && b <= 0x3A; }
#endif

// Single unchecked register write for the few registers fo48u_read refuses. `tries` is 1 where a repeat would not be safe.
static int ww(uint8_t reg, uint8_t val, int tries) {
#ifdef FO48U_CHECK_ONLY // the erase, protection-write and program triggers cannot be sent by this build
    if ((reg == 0x60 && (val == 0xB9 || val == 0x69)) || (reg == 0x6F && val & 0x20) || reg == 0x70) { puts("BLOCKED: check-only build"); abort(); }
#endif
    uint8_t b[2] = {reg, val};
    while (tries--) { if (!i2c_write(ISP, b, 2)) return 0; usleep(5000); }
    return -1;
}
static int rd(uint8_t reg, uint8_t *v) { return i2c_read(ISP, reg, v, 1); }
static int rmw(uint8_t reg, uint8_t keep, uint8_t set) { uint8_t v; return rd(reg, &v) || ww(reg, (uint8_t)((v & keep) | set), 5); }

static int enter_isp(void) { // RFlash 29d0, 2070 (mode 0), 2c60, 1ca0
    static const uint8_t setup[][2] = {{0x56, 0x47}, {0x57, 0x00}, {0x58, 0x00}, {0x59, 0x03}, {0x5A, 0x36}, {0x5B, 0x22}, {0x5C, 0x26}, {0x5F, 0x01},
        {0x6A, 0x03}, {0x6B, 0x0B}, {0x6C, 0x00}, {0x62, 0x06}, {0x63, 0x50}, {0xED, 0x88}, {0xEE, 0x04}};
    uint8_t v;
    if (wr(0x6F, 0x80) || wait_reg(0x6F, 0x80, 0x80, 50)) return -1;
    if (wr(0xF4, 0x9F) || wr(0xF5, 0x06) || wr(0xF4, 0xA0) || wr(0xF5, 0x74)) return -1;
    if (rmw(0xF2, 0x7F, 0) || rmw(0x55, 0x7F, 0) || rmw(0x55, 0x7E, 0x80)) return -1;
    for (size_t i = 0; i < sizeof setup / 2; i++) if (ww(setup[i][0], setup[i][1], 5)) return -1;
    if (ww(0xF4, 0x9F, 5) || ww(0xF5, 0x10, 5) || ww(0xF4, 0x0A, 5) || rd(0xF5, &v)) return -1;
    if (ww(0xF4, 0x0A, 5) || ww(0xF5, (uint8_t)((v & 0xF8) | 1), 5)) return -1;
    return rmw(0xE3, 0xFB, 0x04);
}

// Point the flash controller at one page and prove it took. A write the bridge acknowledges but loses would
// otherwise leave an old address in place, and the next erase would hit the wrong bank.
static int aim(int bank, int page) {
    for (int t = 0; t < 5; t++) {
        uint8_t a, b, c;
        if (!ww(0x64, (uint8_t)bank, 5) && !ww(0x65, (uint8_t)page, 5) && !ww(0x66, 0, 5) && !rd(0x64, &a) && !rd(0x65, &b) && !rd(0x66, &c)
            && a == bank && b == page && c == 0) return 0;
    }
    return -1;
}
static int arm(uint8_t class, uint8_t opcode) { // load a flash command without starting it, and prove it took
    for (int t = 0; t < 5; t++) {
        uint8_t v;
        if (!ww(0x60, class, 5) && !ww(0x61, opcode, 5) && !rd(0x61, &v) && v == opcode) return 0;
    }
    return -1;
}

static int read_status(uint8_t opcode, uint8_t *v) { // command class 2 (read), one byte back
    return arm(0x42, opcode) || ww(0x60, 0x43, 5) || wait_reg(0x60, 1, 0, 600) || rd(0x67, v);
}
static int write_status(uint8_t v) { // RFlash 1e30
    return arm(0x68, 0x01) || ww(0x64, v, 5) || ww(0x60, 0x69, 5) || wait_reg(0x60, 1, 0, 600);
}

static int erase_bank(int bank) { // RFlash 1320
    uint8_t c;
    if (!bank_ok(bank)) abort();
    if (arm(0xB8, 0xD8) || aim(bank, 0)) return -1;
    touched = 1; // from here on the monitor must not be reset until the bank is proven good
    if (ww(0x60, 0xB9, 5) || wait_reg(0x60, 1, 0, 2500) || chip_crc((uint32_t)bank << 16, BANK, &c)) return -1;
    return c == 0xDE ? 0 : -1; // CRC-8 of 64 KB of FF
}

static int program_bank(int bank, const uint8_t *p) { // RFlash 2a30
    if (!bank_ok(bank)) abort();
    if (ww(0x6D, 0x02, 5) || ww(0x71, 0xFF, 5)) return -1;
    for (int page = 0; page < 256; page++, p += 256) {
        if (page % 16 == 0) { printf("PROGRESS %d\n", page * 100 / 256); fflush(stdout); }
        int blank = 1;
        for (int i = 0; i < 256; i++) blank &= p[i] == 0xFF;
        if (blank) continue;
        if (wait_reg(0x6F, 0x10, 0x10, 100) || aim(bank, page)) return -1;
        for (int i = 0; i < 256; i += 64) { // no retry: a repeat could load the page buffer twice
            uint8_t b[65] = {0x70};
            memcpy(b + 1, p + i, 64);
            if (i2c_write(ISP, b, sizeof b)) return -1;
        }
        if (ww(0x6F, 0xA0, 1) || wait_reg(0x6F, 0x20, 0, 600)) return -1;
    }
    return 0;
}

static int verify(int bank, const uint8_t *want) { // every byte, not only the checksum
    static uint8_t buf[BANK];
    if (read_bank((uint32_t)bank << 16, buf)) return -1;
    return memcmp(buf, want, BANK) ? -1 : 0;
}

// Report only: did any other bank change? Stops early so the session stays short.
static void check_others(const uint8_t *full, int bank, time_t t0) {
    int n = 0, bad = 0;
    for (int i = 0; i < 64 && time(NULL) - t0 < 75; i++) {
        uint8_t c;
        if (i == bank) continue;
        if (chip_crc((uint32_t)i << 16, BANK, &c)) { printf("bank %02X: no checksum\n", i); break; }
        n++;
        if (c != crc8(0, full + i * BANK, BANK)) { bad++; printf("bank %02X DIFFERS from the backup\n", i); }
    }
    printf("other banks: %d of 63 compared, %d differ\n", n, bad);
}

static int session(int mode, const uint8_t *full, int bank, const uint8_t *new) {
    const uint8_t *old = full + bank * BANK;
    time_t t0 = time(NULL);
    uint8_t id[3] = {0}, s1 = 0, s2 = 0, after = 0, c = 0;
    if (enter_isp()) { puts("could not enter update mode"); return FAILED; }
    if (spi_start(0x9F, 0) || rd(0x67, id) || rd(0x68, id + 1) || rd(0x69, id + 2)) return FAILED;
    printf("flash chip ID %02X %02X %02X\n", id[0], id[1], id[2]);
    if (id[0] != 0xC8 || id[1] != 0x40 || id[2] != 0x16) { puts("not the flash chip this tool was written for"); return REFUSED; }
    const int who[] = {UNIT, BOOT};
    for (int i = 0; i < 2; i++) {
        if (chip_crc((uint32_t)who[i] << 16, BANK, &c)) return FAILED;
        if (c != crc8(0, full + who[i] * BANK, BANK)) { printf("bank %02X does not match the backup: wrong backup, wrong monitor, or a bad link\n", who[i]); return REFUSED; }
    }
    if (read_status(0x05, &s1) || read_status(0x35, &s2) || chip_crc((uint32_t)bank << 16, BANK, &c)) return FAILED;
    uint8_t co = crc8(0, old, BANK), cn = crc8(0, new, BANK);
    printf("this is the backed-up monitor; protection registers %02X %02X; bank %02X checksum %02X (backup %02X, new %02X)\n", s1, s2, bank, c, co, cn);
    if (mode == CHECK) {
        if (aim(bank, 0x5A) || aim(bank, 0)) { puts("the flash address does not read back, so an erase could not be aimed safely"); return REFUSED; }
        if (verify(bank, c == co ? old : new)) { puts("the bank holds neither the backup nor the new contents"); return REFUSED; }
        return GOOD;
    }
    if (c == cn && memcmp(old, new, BANK) && !verify(bank, new)) { puts("the bank already holds the new contents"); return GOOD; }
    if (!touched && verify(bank, old)) { puts("the bank holds neither the backup nor the new contents; use recover if a write was interrupted"); return REFUSED; }
    if (!touched) sr_restore = s1 & 0xFC;
    unprotected = 1;
    if (write_status(0) || read_status(0x05, &after)) return FAILED;
    if (after & 0x7D) { printf("flash protection did not clear (%02X)\n", after); return REFUSED; }

    puts("erasing"); fflush(stdout);
    if (erase_bank(bank)) { puts("erase failed"); return FAILED; }
    puts("programming"); fflush(stdout);
    if (program_bank(bank, new)) { puts("programming failed"); return FAILED; }
    puts("reading every byte back"); fflush(stdout);
    if (verify(bank, new)) { puts("the bank does not match"); return FAILED; }
    if (write_status((uint8_t)sr_restore)) puts("note: flash protection was not switched back on");
    if (!read_status(0x35, &after) && after != s2) printf("note: second protection register changed from %02X to %02X\n", s2, after);
    if (!read_status(0x05, &after)) printf("protection register now %02X\n", after);
#ifdef FO48U_ONLY_BANK
    check_others(full, bank, t0);
#else
    (void)check_others; (void)t0;
#endif
    return GOOD;
}

static int run(int mode, const uint8_t *full, int bank, const uint8_t *new) {
    int r = FAILED;
    touched = mode == RECOVER; unprotected = 0; sr_restore = 0xFC; // vendor default: fully protected
    for (int a = 1; a <= ATTEMPTS && r != GOOD; a++) {
        time_t t = time(NULL);
        printf("attempt %d of %d\n", a, ATTEMPTS);
        for (int i = 0; a > 1 && i < 24; i++) { sleep(5); if (dev) IOHIDDeviceClose(dev, kIOHIDOptionsTypeNone); dev = NULL; if (!find(1)) break; }
        if (dev) r = session(mode, full, bank, new);
        printf("session took %lds\n", (long)(time(NULL) - t));
        if (!touched) break;
    }
    if (r != GOOD && touched) {
        printf("\nBANK %02X IS NOT GOOD, so the monitor was not reset.\nDo NOT unplug it or switch it off. Run recover with the same files.\n", bank);
        return 4;
    }
    if (unprotected && !touched && write_status((uint8_t)sr_restore)) puts("note: flash protection was not switched back on");
    puts(wr(0xEE, 0x02) ? "Reset not acknowledged; the monitor may already be restarting. Check with fo48u_read info." : "Reset sent.");
    puts(r != GOOD ? "Stopped. Nothing was changed." : mode == CHECK ? "Check passed. Nothing was changed." : "Bank written and verified.");
    return r == GOOD ? 0 : 1;
}

static uint8_t *load(const char *path, long *n) {
    uint8_t *p = malloc(FLASH + 1); FILE *f = fopen(path, "rb");
    if (!f || !p) { perror(path); exit(2); }
    *n = (long)fread(p, 1, FLASH + 1, f);
    if (ferror(f)) { perror(path); exit(2); }
    fclose(f); return p;
}

// Everything that can be refused without a monitor. Returns the 64 KB to write, or NULL.
static const uint8_t *plan(const uint8_t *full, long nfull, int bank, const uint8_t *img, long nimg) {
    if (nfull != FLASH) { puts("BACKUP must be the 4 MB backup"); return NULL; }
    if (!bank_ok(bank)) { puts("only banks 32-3A may be written"); return NULL; }
    long off = nimg == BANK ? 0 : nimg == 31L * BANK ? (bank - 0x20L) * BANK : nimg == FLASH ? (long)bank * BANK : -1;
    if (off < 0) { puts("NEW must be 64 KB, 31 banks or 4 MB"); return NULL; }
    const uint8_t *new = img + off, *old = full + bank * BANK;
    int diff = 0, used = 0;
    for (int i = 0; i < BANK; i++) { diff += new[i] != old[i]; used |= old[i] != 0xFF; }
    if (used == (bank >= 0x34)) { puts("BACKUP does not look like an FO48U on F06"); return NULL; }
    if (used && diff > 256) { printf("NEW differs from the backup in %d bytes; a patch changes at most 256. Wrong file?\n", diff); return NULL; }
    if (diff && crc8(0, new, BANK) == crc8(0, old, BANK)) { puts("NEW and the backup share a checksum, so they could not be told apart"); return NULL; }
    printf("bank %02X: %d bytes differ from the backup\n", bank, diff);
    return new;
}

#ifndef TEST
int main(int c, char **v) {
    int mode = c != 5 ? -1 : !strcmp(v[1], "check") ? CHECK : !strcmp(v[1], "write") ? WRITE : !strcmp(v[1], "recover") ? RECOVER : -1;
    char *end; long nf, ni, bank = c == 5 ? strtol(v[3], &end, 16) : 0;
    if (mode < 0 || !*v[3] || *end || bank < 0 || bank > 0x3F) { fprintf(stderr, "usage: %s check|write|recover BACKUP BANK NEW\n", v[0]); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    const uint8_t *full = load(v[2], &nf), *img = load(v[4], &ni), *new = plan(full, nf, (int)bank, img, ni);
    if (!new) return 1;
#ifdef FO48U_CHECK_ONLY
    if (mode != CHECK) { puts("LOCKED: this build can only run check."); return 1; }
#elif !defined SIM && !defined FO48U_HARDWARE_UNLOCKED && !defined FO48U_ONLY_BANK
    puts("LOCKED: this build cannot touch a real monitor. Build with -DFO48U_HARDWARE_UNLOCKED once docs/patch-f06.md allows it.");
    return 1;
#endif
    int lock = open("/tmp/fo48u_write.lock", O_CREAT | O_RDWR | O_NOFOLLOW, 0600); // held until exit; an engine outlives a closed app
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) { puts("Another flash is still running, so this one did not start."); return 1; }
#ifdef SIM
    sim_start(full);
#endif
    uint8_t r[0x24] = {0};
    if (find(1)) return 1;
    if (mode != RECOVER && (info() || query(0x38, r) || r[8] != 'F' || r[9] != 0x06)) { puts("Not confirmed as an FO48U on F06. Nothing was changed."); return 1; }
    signal(SIGINT, SIG_IGN); signal(SIGTERM, SIG_IGN); signal(SIGHUP, SIG_IGN); signal(SIGPIPE, SIG_IGN); // never die half-way
    IOPMAssertionID awake;
    if (IOPMAssertionCreateWithName(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOn, CFSTR("FO48U flash write"), &awake) != kIOReturnSuccess) { puts("could not keep the Mac awake"); return 1; }
    return run(mode, full, (int)bank, new);
}
#endif
