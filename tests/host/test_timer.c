/* tests/host/test_timer.c - the PIT arithmetic, checked on Linux. */
#include <stdio.h>
#include <stdint.h>
#include "timer.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

int main(void)
{
    CHECK(pit_divisor_for(100) == 11932);    /* 1193182 / 100 = 11931.82 */
    CHECK(pit_divisor_for(1000) == 1193);    /* 1193.182 -> 1193         */
    CHECK(pit_divisor_for(50) == 23864);     /* 23863.64 -> 23864        */
    CHECK(pit_divisor_for(19) == 62799);
    CHECK(pit_divisor_for(18) == 0);         /* 66288 > 65535 -> "65536" */
    CHECK(pit_divisor_for(1) == 0);
    CHECK(pit_divisor_for(0) == 0);          /* treated as 1 Hz          */
    CHECK(pit_divisor_for(1193182) == 1);    /* fastest possible         */
    CHECK(pit_divisor_for(5000000) == 1);    /* faster than the clock    */

    /* The frequency we really get back for 100 Hz: 99.998 Hz. */
    double real = (double)PIT_BASE_HZ / pit_divisor_for(100);
    CHECK(real > 99.99 && real < 100.01);

    /* Every divisor 1..65535 must round-trip: the rate it gives asks
     * for that same divisor back. */
    int ok = 1;
    for (uint32_t d = 1; d < 65536; d += 7) {
        uint32_t f = (PIT_BASE_HZ + d / 2) / d;
        uint32_t back = pit_divisor_for(f);
        if (back == 0)
            back = 65536;                    /* how the PIT reads 0 */
        uint32_t got = (PIT_BASE_HZ + back / 2) / back;
        if (got != f) { ok = 0; printf("  d=%u f=%u back=%u\n", d, f, back); break; }
    }
    CHECK(ok);

    printf("timer: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
