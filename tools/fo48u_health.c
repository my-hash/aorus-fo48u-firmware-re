#define TEST
#define FO48U_CHECK_ONLY
#include "fo48u_write.c"
int main(int c, char **v) { // HEALTH BACKUP IMAGE BANK38: compares chip checksums, writes nothing to flash
    long a, b, d; const uint8_t *full = load(v[1], &a), *img = load(v[2], &b), *b38 = load(v[3], &d); time_t t0 = time(NULL); uint8_t id[3] = {0}, s = 0, k; int bad = 0, n = 0;
    if (find(1)) return 1;
    int e = enter_isp(); printf("enter update mode: %s\n", e ? "FAILED" : "ok");
    if (e) return 1;
    e = spi_start(0x9F, 0) || rd(0x67, id) || rd(0x68, id + 1) || rd(0x69, id + 2); printf("flash id %d: %02X %02X %02X\n", e, id[0], id[1], id[2]);
    if (!read_status(0x05, &s)) printf("protection %02X\n", s);
    for (int j = 0; j < 64 && time(NULL) - t0 < 55; j++) {
        int i = (j + 0x20) & 63; // the running image first
        const uint8_t *w = (i == 0x32 || i == 0x33) ? img + (i - 0x20) * BANK : i == 0x38 ? b38 : full + i * BANK;
        if (chip_crc((uint32_t)i << 16, BANK, &k)) { printf("bank %02X no checksum\n", i); break; }
        n++; if (k != crc8(0, w, BANK)) { bad++; printf("bank %02X is %02X, expected %02X\n", i, k, crc8(0, w, BANK)); }
    }
    printf("%d banks compared, %d wrong, %lds\n", n, bad, (long)(time(NULL) - t0));
    if (!read_bank(0x33u << 16, (uint8_t *)img + b - BANK)) printf("bank 33 read back in full: %s\n", memcmp(img + b - BANK, img + 0x13 * BANK, BANK) ? "DIFFERS from the patch" : "matches the patch");
    printf("reset: %s\n", wr(0xEE, 0x02) ? "not acknowledged" : "sent"); return 0;
}
