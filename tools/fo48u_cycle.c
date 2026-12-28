#define TEST
#define FO48U_CHECK_ONLY
#include "fo48u_write.c"
static char ask(void) { uint8_t r[0x24] = {0}; int e = query(0x5E, r); return e < 0 ? 'x' : memmem(r, sizeof r, "FO48U", 5) ? 'A' : r[0] == 0x6E && r[3] == 0x6E ? '6' : '?'; }
static void watch(int sec) { time_t t = time(NULL); while (time(NULL) - t < sec) { putchar(ask()); fflush(stdout); usleep(600000); } puts(""); }
int main(int c, char **v) { // cycle N SECONDS: enter update mode, reset, then ask for the model until SECONDS pass. Writes nothing to flash.
    setvbuf(stdout, NULL, _IOLBF, 0); if (find(1)) return 1;
    printf("before: "); watch(atoi(v[3]));
    for (int i = 0; i < atoi(v[1]); i++) {
        int e = enter_isp(); usleep(300000); int w = wr(0xEE, 0x02); usleep(2500000);
        printf("reset %d (enter %s, ack %s): ", i + 1, e ? "FAILED" : "ok", w ? "no" : "yes"); watch(atoi(v[2]));
    }
    return 0;
}
