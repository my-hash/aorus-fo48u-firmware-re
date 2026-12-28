#define FO48U_NO_MAIN
#include "fo48u_read.c"
int main(void) { // sends no register writes at all: only reads at the update-mode address, then the normal model question
    if (find(1)) return 1;
    for (int k = 0; k < 4; k++) {
        const uint8_t regs[] = {0x6F, 0x60, 0x64, 0x65, 0x66, 0xEE, 0xED}; printf("t%d ", k);
        for (size_t i = 0; i < sizeof regs; i++) { uint8_t v = 0; int e = i2c_read(ISP, regs[i], &v, 1); printf(" %02X=%s%02X", regs[i], e ? "ERR " : "", v); }
        puts(""); usleep(700000);
    }
    uint8_t r[0x24] = {0}; int e = query(0x5E, r); printf("query %d\n", e); show("model", r, sizeof r); return 0;
}
