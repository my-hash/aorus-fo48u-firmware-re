// A simulated FO48U behind the macOS HID calls: USB reports in, 4 MB NOR flash behind them.
// Behaviour comes from the vendor's code and public RTD266x tools, NOT from watching this chip being written.
// Assumed, not known: the page buffer survives a new session, protection needs the 1ca0 set-up.
// Seen on the real monitor: chip ID, both protection registers, addresses read back.
#include <IOKit/hid/IOHIDManager.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { F_NONE, F_FAIL, F_LOSTACK, F_SILENT, F_RESTART, F_OUTAGE, F_FLIP, F_PROTECTED, F_DEAD, F_TORN };
static struct {
    uint8_t last, fresh, flash[0x400000], reg[256], page[256], ind[256][256], id[3], reply[192], sr, pg, xfr;
    uint32_t ptr; int fill, isp, busy, resets, fault; long op, at, down;
} S;

static uint8_t sim_crc(uint32_t a, uint32_t e) {
    uint8_t c = 0;
    for (; a <= e && a < sizeof S.flash; a++) { c ^= S.flash[a]; for (int i = 0; i < 8; i++) c = (uint8_t)((c << 1) ^ (c & 0x80 ? 7 : 0)); }
    return c;
}
static void sim_restart(void) { memset(S.reg, 0, 256); memset(S.ind, 0, sizeof S.ind); S.isp = S.fill = S.busy = 0; }
static uint32_t sim_addr(int r) { return (uint32_t)S.reg[r] << 16 | (uint32_t)S.reg[r + 1] << 8 | S.reg[r + 2]; }
static int sim_writable(void) { return !(S.sr & 0x7C) && S.reg[0x62] == 0x06; }

static void sim_command(void) {
    uint32_t a = sim_addr(0x64) & 0x3FFFFF;
    switch (S.reg[0x61]) {
    case 0x9F: memcpy(S.reg + 0x67, S.id, 3); break;
    case 0x05: S.reg[0x67] = S.sr; break;
    case 0x35: S.reg[0x67] = 0; break;
    case 0x03: S.ptr = a; S.fresh = 1; break;
    case 0x01: if (S.fault != F_PROTECTED && (S.reg[0xE3] & 4) && (S.ind[0x10][0x0A] & 7) == 1) S.sr = S.reg[0x64]; break;
    case 0xD8: if (sim_writable()) memset(S.flash + (a & 0x3F0000), 0xFF, 0x10000); break; // even in a wrong command class
    }
    S.busy = 3;
}
static void sim_write(const uint8_t *d, int n) {
    if (!S.isp) { if (n == 2 && d[0] == 0x6F && d[1] & 0x80) { S.isp = 1; S.reg[0x6F] = 0x90; } return; }
    if (d[0] == 0x70) { for (int i = 1; i < n; i++) S.page[S.fill++ & 255] = d[i]; return; }
    if (n != 2) return;
    uint8_t r = d[0], v = d[1];
    if (r == 0x6F) {
        S.reg[r] = 0x90;
        if (v & 4) S.reg[0x75] = sim_crc(sim_addr(0x64), sim_addr(0x72));
        if (v & 0x20) {
            uint32_t a = sim_addr(0x64) & 0x3FFFFF; // register 71 = length - 1; wraps inside the page like real NOR
            // Pessimistic: data that never arrived is programmed as whatever the buffer held before.
            int torn = S.fault == F_TORN && S.op >= S.at, half = (S.reg[0x71] + 1) / 2; // half the bytes, half of the next one, then no link
            if (torn && sim_writable()) { S.flash[(a & 0x3FFF00) | ((a + (uint32_t)half) & 255)] &= S.page[half] | 0x0F; S.fault = F_DEAD; S.at = S.op + 1; }
            for (int i = 0; i <= S.reg[0x71] && sim_writable() && !(torn && i >= half); i++) S.flash[(a & 0x3FFF00) | ((a + (uint32_t)i) & 255)] &= S.page[i];
            if (S.fault == F_FLIP && S.op >= S.at) { S.flash[a] ^= 1; S.fault = F_NONE; }
            S.fill = 0; S.busy = 3;
        }
        return;
    }
    S.reg[r] = v;
    if (r == 0x60 && v & 1) sim_command();
    if (r == 0xEE && v & 2) { S.resets++; sim_restart(); }
    if (r == 0xF4) S.xfr = v;
    if (r == 0xF5) { if (S.xfr == 0x9F) S.pg = v; else S.ind[S.pg][S.xfr] = v; }
}
static uint8_t sim_read(uint8_t r) {
    if (r == 0x70) { // seen on the real monitor: the first byte after a new address is the last one delivered before
        uint8_t b = S.fresh ? S.last : S.flash[S.ptr & 0x3FFFFF];
        S.fresh = 0; S.ptr++; S.last = b; return b;
    }
    if (r == 0xF5) return S.xfr == 0x9F ? S.pg : S.ind[S.pg][S.xfr];
    uint8_t v = S.reg[r];
    if (S.busy && (r == 0x60 || r == 0x6F)) { S.busy--; v |= r == 0x60 ? 1 : 0x24; }
    else if (r == 0x60) v &= 0xFE;
    return v;
}
static int sim_down(void) { return S.fault == F_DEAD && S.op >= S.at ? 1 : S.op < S.down; }

static unsigned sim_pause_us;
static IOReturn sim_set(IOHIDDeviceRef d, IOHIDReportType t, CFIndex id, const uint8_t *b, CFIndex len) {
    (void)d; (void)t; (void)id;
    S.op++; if (sim_pause_us) usleep(sim_pause_us);
    int hit = S.at == S.op, lost = 0;
    if (hit && S.fault == F_RESTART) sim_restart();
    if (hit && S.fault == F_OUTAGE) { sim_restart(); S.down = S.op + 40; }
    if (sim_down() || (hit && S.fault == F_FAIL)) return kIOReturnError;
    if (len != 192 || b[0] != 0x40 || b[10] != 0x80) return kIOReturnBadArgument;
    if (b[1] == 0xC6) {
        lost = hit && S.fault == F_SILENT;
        if (b[8] == 0x94 && !lost) sim_write(b + 64, b[6]);
        if (b[8] == 0x6E) S.reg[0] = b[64 + 4];
        return hit && S.fault == F_LOSTACK ? kIOReturnError : kIOReturnSuccess;
    }
    memset(S.reply, 0, 192);
    if (b[8] == 0x94 && S.isp) for (int i = 0; i < b[6]; i++) S.reply[i] = sim_read(b[2]);
    if (b[8] == 0x6E && !S.isp) { S.reply[0] = 0x6E; memcpy(S.reply + 8, S.reg[0] == 0x38 ? "F\x06" : "FO48U", 5); }
    return kIOReturnSuccess;
}
static IOReturn sim_get(IOHIDDeviceRef d, IOHIDReportType t, CFIndex id, uint8_t *b, CFIndex *len) {
    (void)d; (void)t; (void)id;
    if (sim_down()) return kIOReturnError;
    memcpy(b, S.reply, (size_t)*len); return kIOReturnSuccess;
}
static CFTypeRef sim_prop(void) { static int n = 192; return CFNumberCreate(NULL, kCFNumberIntType, &n); }
static CFSetRef sim_devices(void) { const void *v = CFSTR("sim"); return CFSetCreate(NULL, &v, 1, &kCFTypeSetCallBacks); }
static int sim_wait(void) { return S.op += 5, 0; } // time passes, so an outage ends

static void sim_init(const uint8_t *image) {
    memset(&S, 0, sizeof S); memcpy(S.flash, image, sizeof S.flash);
    S.sr = 0xFC; /* read from the real monitor 2026-12-28 */ memcpy(S.id, "\xC8\x40\x16", 3);
}

// For the app: the simulated flash lives in the file FO48U_SIM_FLASH between runs, starting as the backup.
// FO48U_SIM_FAULT=dead:N cuts the link for good at USB message N; torn:N also leaves an edit half done.
// FO48U_SIM_US sets the pause per USB message (500).
static void sim_save(void) {
    const char *p = getenv("FO48U_SIM_FLASH"); FILE *f = p ? fopen(p, "wb") : NULL;
    if (f) { fwrite(S.flash, 1, sizeof S.flash, f); fclose(f); }
}
static inline void sim_start(const uint8_t *image) {
    const char *p = getenv("FO48U_SIM_FLASH"), *e = getenv("FO48U_SIM_FAULT"); FILE *f = p ? fopen(p, "rb") : NULL;
    sim_init(image); sim_pause_us = getenv("FO48U_SIM_US") ? (unsigned)atoi(getenv("FO48U_SIM_US")) : 500;
    if (f) { if (fread(S.flash, 1, sizeof S.flash, f) != sizeof S.flash) memcpy(S.flash, image, sizeof S.flash); fclose(f); }
    if (e && !strncmp(e, "dead:", 5)) { S.fault = F_DEAD; S.at = atol(e + 5); }
    if (e && !strncmp(e, "torn:", 5)) { S.fault = F_TORN; S.at = atol(e + 5); }
    puts("SIMULATION: no monitor is involved."); atexit(sim_save);
}

#define IOHIDDeviceSetReport sim_set
#define IOHIDDeviceGetReport sim_get
#define IOHIDDeviceGetProperty(d, k) sim_prop()
#define IOHIDDeviceOpen(d, o) kIOReturnSuccess
#define IOHIDDeviceClose(d, o) ((void)0)
#define IOHIDManagerCreate(a, o) NULL
#define IOHIDManagerSetDeviceMatching(m, q) ((void)(m), CFRelease(q))
#define IOHIDManagerCopyDevices(m) sim_devices()
#define usleep(us) ((void)0)
#define sleep(s) sim_wait()
