// fo48u_read: READ-ONLY access to a Gigabyte AORUS FO48U from macOS over USB.
//
//   clang -O2 -Wall -Wextra -o fo48u_read fo48u_read.c -framework IOKit -framework CoreFoundation
//
//   fo48u_read selftest        offline checks, touches no hardware
//   fo48u_read list            find the monitor's USB control device, sends it nothing
//   fo48u_read info            ask the running firmware for its model and version
//   fo48u_read counters        ask it for panel hours and panel-clean counters
//   fo48u_read dump DIR        back up flash into DIR, one verified 64 KB file per bank. PAUSES THE
//                              MONITOR and resets it afterwards. One run lasts about a minute and
//                              keeps what it verified; run again to continue. Exit 0 = all banks
//                              saved, 3 = more to do, 1 = error.
//
// Runs are short on purpose: on 2026-12-28 an FO48U restarted by itself about two minutes after
// entering ISP mode. The cause is not known.
//
// There is deliberately no erase, program or unlock path. Every scaler register write goes through
// isp_write_allowed(), which rejects anything not needed for reading.
// Protocol: docs/protocol-notes.md.
#include <IOKit/hid/IOHIDManager.h>
#include <CoreFoundation/CoreFoundation.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <string.h>
#include <unistd.h>

enum { VID = 0x0BDA, PID = 0x1100, ISP = 0x94, DDC = 0x6E, BANK = 0x10000, BLOCK = 4096, SESSION_SECONDS = 55 };

static IOHIDDeviceRef dev;
static size_t out_len, in_len;
static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s; stop = 1; }

static int isp_write_allowed(uint8_t reg, uint8_t val) {
    static uint8_t xfr; // last indirect address selected through 0xF4
    switch (reg) {
    case 0x64: case 0x65: case 0x66:            // flash address
    case 0x72: case 0x73: case 0x74: return 1;  // CRC end address
    case 0x60: return val == 0x46 || val == 0x47;  // "read" command class only
    case 0x61: return val == 0x9F || val == 0x03;  // read chip ID, read data
    case 0x6A: return val == 0x03;                 // read opcode
    case 0x6B: return val == 0x0B;                 // fast-read opcode
    case 0x6C: return val == 0x00;
    case 0x6F: return val == 0x80 || val == 0x84;  // enter ISP; start CRC. 0xA0 (program) refused
    case 0xED: return val == 0x88;
    case 0xEE: return val == 0x04 || val == 0x02;  // vendor setup; reset
    case 0xF4: if (val != 0x9F && val != 0xA0) return 0; xfr = val; return 1;
    case 0xF5: return (xfr == 0x9F && val == 0x06) || (xfr == 0xA0 && val == 0x74);
    default: return 0;
    }
}

static uint8_t crc8(uint8_t c, const uint8_t *p, size_t n) { // poly 0x07, as the chip computes it
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (uint8_t)((c << 1) ^ (c & 0x80 ? 0x07 : 0)); }
    return c;
}

static int i2c_write(uint8_t addr, const uint8_t *data, uint8_t n) {
    uint8_t b[1024] = {0x40, 0xC6};
    if (out_len > sizeof b || 64u + n > out_len) return -1;
    b[6] = n; b[8] = addr; b[10] = 0x80;
    memcpy(b + 64, data, n);
    return IOHIDDeviceSetReport(dev, kIOHIDReportTypeOutput, 0, b, (CFIndex)out_len) == kIOReturnSuccess ? 0 : -1;
}

static int i2c_read(uint8_t addr, uint8_t sub, uint8_t *data, uint8_t n) {
    uint8_t b[1024] = {0x40, 0xD6}, r[1024] = {0};
    if (out_len > sizeof b || in_len > sizeof r || n > in_len) return -1;
    b[2] = sub; b[6] = n; b[8] = addr; b[9] = 1; b[10] = 0x80;
    if (IOHIDDeviceSetReport(dev, kIOHIDReportTypeOutput, 0, b, (CFIndex)out_len) != kIOReturnSuccess) return -1;
    CFIndex got = (CFIndex)in_len;
    if (IOHIDDeviceGetReport(dev, kIOHIDReportTypeInput, 0, r, &got) != kIOReturnSuccess || got < n) return -1;
    memcpy(data, r, n);
    return 0;
}

static int wr(uint8_t reg, uint8_t val) {
    if (!isp_write_allowed(reg, val)) { fprintf(stderr, "REFUSED register write %02X=%02X\n", reg, val); abort(); }
    uint8_t b[2] = {reg, val};
    for (int t = 0; t < 5; t++) { if (!i2c_write(ISP, b, 2)) return 0; usleep(5000); } // every allowed write is safe to repeat
    return -1;
}

static int wait_reg(uint8_t reg, uint8_t mask, uint8_t want, int tries) {
    uint8_t v = 0;
    while (tries--) { if (!i2c_read(ISP, reg, &v, 1) && (v & mask) == want) return 0; usleep(2000); }
    return -1;
}

static int set_addr(uint32_t a) { return wr(0x64, a >> 16 & 0xFF) || wr(0x65, a >> 8 & 0xFF) || wr(0x66, a & 0xFF); }

static int spi_start(uint8_t opcode, uint32_t addr) {
    // Prove the command took before starting it. If this write were lost, whatever the controller held before would run
    // instead, and after an erase that is another erase, aimed at the address given here.
    for (int t = 0; t < 5; t++) {
        uint8_t v;
        if (wr(0x60, 0x46) || wr(0x61, opcode) || i2c_read(ISP, 0x61, &v, 1) || v != opcode) continue;
        return set_addr(addr) || wr(0x60, 0x47) || wait_reg(0x60, 1, 0, 600);
    }
    return -1;
}

// Start reading flash at addr. Measured 2026-12-28: the first byte after a new address can be the last byte of the
// previous read, so start 16 bytes early and drop them. (Below 16 this wraps to the end of the flash and back to 0.)
static int read_start(uint32_t addr) {
    uint8_t skip[16];
    return spi_start(0x03, (addr - 16) & 0x3FFFFF) || i2c_read(ISP, 0x70, skip, sizeof skip);
}

static int chip_crc(uint32_t start, uint32_t len, uint8_t *crc) {
    uint32_t e = start + len - 1;
    return set_addr(start) || wr(0x72, e >> 16 & 0xFF) || wr(0x73, e >> 8 & 0xFF) || wr(0x74, e & 0xFF)
        || wr(0x6F, 0x84) || wait_reg(0x6F, 4, 0, 1500) || i2c_read(ISP, 0x75, crc, 1);
}

static int query(uint8_t code, uint8_t r[0x24]) { // vendor "get" request answered by the running firmware
    uint8_t q[0x24] = {0x51, 0x83, 0x01, 0xE0, code};
    q[5] = q[0] ^ q[1] ^ q[2] ^ q[3] ^ q[4];
    for (int t = 0; t < 3; t++) {
        if (i2c_write(DDC, q, sizeof q)) return -1;
        usleep(150000);
        if (i2c_read(DDC, 0x51, r, 0x24)) return -1;
        usleep(150000);
        if (r[0] && r[3] != 0x50) return 0;
    }
    return 1;
}

static void show(const char *name, const uint8_t *r, size_t n) {
    printf("%-8s", name);
    for (size_t i = 0; i < n; i++) printf(" %02x", r[i]);
    printf("  |");
    for (size_t i = 0; i < n; i++) putchar(r[i] >= 32 && r[i] < 127 ? r[i] : '.');
    puts("|");
}

static size_t prop(IOHIDDeviceRef d, CFStringRef k) {
    CFTypeRef v = IOHIDDeviceGetProperty(d, k); int n = 0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberIntType, &n);
    return (size_t)n;
}

static int find(int open) {
    int v = VID, p = PID;
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, CFSTR(kIOHIDVendorIDKey), CFNumberCreate(NULL, kCFNumberIntType, &v));
    CFDictionarySetValue(q, CFSTR(kIOHIDProductIDKey), CFNumberCreate(NULL, kCFNumberIntType, &p));
    IOHIDManagerSetDeviceMatching(m, q);
    CFSetRef set = IOHIDManagerCopyDevices(m);
    CFIndex n = set ? CFSetGetCount(set) : 0;
    printf("%ld device(s) at %04X:%04X\n", (long)n, VID, PID);
    if (!n) return -1;
    IOHIDDeviceRef d[16];
    if (n > 16) return -1;
    CFSetGetValues(set, (const void **)d);
    for (CFIndex i = 0; i < n; i++)
        printf("  usage page 0x%zx, output report %zu bytes, input report %zu bytes\n", prop(d[i], CFSTR(kIOHIDPrimaryUsagePageKey)),
               prop(d[i], CFSTR(kIOHIDMaxOutputReportSizeKey)), prop(d[i], CFSTR(kIOHIDMaxInputReportSizeKey)));
    if (!open) return 0;
    if (n != 1) { fprintf(stderr, "Need exactly one; unplug other Realtek monitors.\n"); return -1; }
    dev = d[0]; out_len = prop(dev, CFSTR(kIOHIDMaxOutputReportSizeKey)); in_len = prop(dev, CFSTR(kIOHIDMaxInputReportSizeKey));
    IOReturn e = IOHIDDeviceOpen(dev, kIOHIDOptionsTypeNone);
    if (e != kIOReturnSuccess) { fprintf(stderr, "open failed: 0x%x\n", e); return -1; }
    return 0;
}

static int info(void) {
    uint8_t r[0x24] = {0};
    int e = query(0x5E, r); // GetSocModel
    if (e) { fprintf(stderr, "no model reply (%d)\n", e); show("raw", r, sizeof r); return -1; }
    show("model", r, sizeof r);
    int is_fo48u = memmem(r, sizeof r, "FO48U", 5) != NULL;
    memset(r, 0, sizeof r);
    if (!query(0x38, r)) show("version", r, sizeof r); // GetFirmwareVer
    return is_fo48u ? 0 : 1;
}

static int counters(void) { // same kind of request as info; F06 handlers 2:ECE8-ED22 only read a variable
    static const struct { uint8_t code; const char *name; } q[] = {
        {0x03, "current input (raw byte)"}, {0x7F, "panel hours"}, {0x80, "short clean pending"},
        {0x81, "short cleans done"}, {0x82, "long clean pending"}, {0x83, "long cleans done"}};
    int bad = 0;
    for (size_t i = 0; i < sizeof q / sizeof *q; i++) {
        uint8_t r[0x24] = {0};
        if (query(q[i].code, r) || r[4] != 0xE0 || r[5] != q[i].code) { printf("%-26s no valid reply\n", q[i].name); bad = 1; continue; }
        printf("%-26s %u (0x%04X)\n", q[i].name, r[8] << 8 | r[9], r[8] << 8 | r[9]);
    }
    return bad;
}

static int read_bank(uint32_t base, uint8_t *p) {
    for (int t = 1; t <= 3; t++) {
        uint32_t chunk = t == 1 ? (in_len < 192 ? (uint32_t)in_len : 192) : 64; // fall back to small reads
        uint8_t want = 0, got = 0;
        int bad = 0;
        for (uint32_t o = 0; o < BANK && !bad && !stop; o += BLOCK)
            for (int u = 0; u < 3; u++) { // a failed read restarts its block from a fresh address
                bad = read_start(base + o);
                for (uint32_t i = 0; i < BLOCK && !bad; i += chunk)
                    bad = i2c_read(ISP, 0x70, p + o + i, (uint8_t)(BLOCK - i < chunk ? BLOCK - i : chunk));
                if (!bad || stop) break;
                usleep(5000);
            }
        if (stop) return -1;
        if (!bad) { bad = chip_crc(base, BANK, &want) ? 2 : 0; got = crc8(0, p, BANK); }
        if (!bad && got == want) return 0;
        printf("bank %02X attempt %d failed: error %d, checksum read %02X chip %02X\n", base >> 16, t, bad, got, want);
        if (bad) return -1; // the link itself failed; retrying here only burns session time
    }
    return -1;
}

static int save(const char *path, const uint8_t *p, size_t n) { // write aside, then rename, so a bank file is never partial
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { perror(tmp); return -1; }
    int bad = fwrite(p, 1, n, f) != n;
    bad |= fclose(f) != 0;
    if (bad || rename(tmp, path)) { perror(path); return -1; }
    return 0;
}

static int dump_bank(const char *dir, long only) { // only = -1 for every bank
    struct stat st; char path[1024];
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) { fprintf(stderr, "%s is not a directory\n", dir); return 1; }
    if (info()) { fprintf(stderr, "Not confirmed as an FO48U; stopping before anything is paused.\n"); return 1; }
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal);
    static uint8_t buf[BANK]; uint8_t id[3] = {0};
    int rc = 1, done = 0, had = 0; uint32_t banks = 0;
    time_t t0 = time(NULL);
    puts("Pausing the monitor for reading.");
    if (wr(0x6F, 0x80) || wait_reg(0x6F, 0x80, 0x80, 50)) { puts("could not enter ISP mode"); goto end; }
    if (wr(0xF4, 0x9F) || wr(0xF5, 0x06) || wr(0xF4, 0xA0) || wr(0xF5, 0x74) || wr(0x6A, 0x03) || wr(0x6B, 0x0B)
        || wr(0x6C, 0x00) || wr(0xED, 0x88) || wr(0xEE, 0x04)) goto end;
    if (spi_start(0x9F, 0) || i2c_read(ISP, 0x67, id, 1) || i2c_read(ISP, 0x68, id + 1, 1) || i2c_read(ISP, 0x69, id + 2, 1)) goto end;
    printf("flash chip ID %02X %02X %02X\n", id[0], id[1], id[2]);
    if (id[2] < 0x15 || id[2] > 0x18) { puts("unexpected flash size code; stopping"); goto end; }
    banks = (1u << id[2]) / BANK;
    rc = 0;
    for (uint32_t k = 0; k < banks; k++) {
        if (only >= 0 && k != (uint32_t)only) continue;
        snprintf(path, sizeof path, "%s/bank_%02X.bin", dir, k);
        if (!stat(path, &st) && st.st_size == BANK) { had++; continue; }
        if (stop || time(NULL) - t0 >= SESSION_SECONDS) { rc = 3; break; }
        if (read_bank(k * BANK, buf) || save(path, buf, BANK)) { rc = 1; break; }
        done++;
        printf("bank %02X ok, %lds\n", k, (long)(time(NULL) - t0)); fflush(stdout);
    }
end:
    puts(wr(0xEE, 0x02) ? "Reset not acknowledged. The monitor may already be restarting; check with info. If it does not return, unplug mains power for 30 seconds."
                        : "Reset sent.");
    printf("%d saved now, %d already saved, %u in total\n", done, had, banks);
    return rc;
}

static int dump(const char *dir) { return dump_bank(dir, -1); }

static int selftest(void) {
    static uint8_t ff[BANK]; memset(ff, 0xFF, sizeof ff);
    int bad = crc8(0, ff, BANK) != 0xDE; // the vendor tool expects 0xDE from an erased bank
    static const uint8_t no[][2] = {{0x6F, 0xA0}, {0x60, 0xB8}, {0x60, 0xB9}, {0x60, 0x68}, {0x60, 0x69}, {0x61, 0xD8}, {0x61, 0xC7},
        {0x61, 0x01}, {0x61, 0x02}, {0x61, 0x06}, {0x61, 0x20}, {0x6D, 0x02}, {0x70, 0x00}, {0x71, 0xFF}, {0x62, 0x06}, {0x63, 0x50}};
    for (size_t i = 0; i < sizeof no / 2; i++) bad |= isp_write_allowed(no[i][0], no[i][1]);
    bad |= isp_write_allowed(0xF5, 0x10);
    puts(bad ? "selftest FAILED" : "selftest ok");
    return bad;
}

#ifndef FO48U_NO_MAIN // tools/fo48u_write.c reuses the functions above
int main(int c, char **v) {
    if (c == 2 && !strcmp(v[1], "selftest")) return selftest();
    if (c == 2 && !strcmp(v[1], "list")) return find(0) != 0;
    if (c == 2 && !strcmp(v[1], "info")) return find(1) || info();
    if (c == 2 && !strcmp(v[1], "counters")) return find(1) || info() || counters();
    if (c == 3 && !strcmp(v[1], "dump")) return selftest() || find(1) ? 1 : dump(v[2]);
    fprintf(stderr, "usage: %s selftest | list | info | counters | dump DIR\n", v[0]);
    return 2;
}
#endif
