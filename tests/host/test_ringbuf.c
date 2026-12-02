/* tests/host/test_ringbuf.c - the input queue, including counter wrap. */
#include <stdio.h>
#include <stdint.h>
#include "ringbuf.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

int main(void)
{
    uint8_t store[8], b = 0;
    struct ringbuf rb;
    rb_init(&rb, store, sizeof store);

    CHECK(rb_empty(&rb) && !rb_full(&rb) && rb_count(&rb) == 0);
    CHECK(rb_get(&rb, &b) == 0);                 /* nothing to read  */

    for (int i = 0; i < 8; i++)
        CHECK(rb_put(&rb, (uint8_t)('a' + i)));
    CHECK(rb_full(&rb) && rb_count(&rb) == 8);
    CHECK(rb_put(&rb, 'X') == 0);                /* full: dropped    */

    CHECK(rb_get(&rb, &b) && b == 'a');          /* FIFO order       */
    CHECK(rb_get(&rb, &b) && b == 'b');
    CHECK(rb_put(&rb, 'i') && rb_put(&rb, 'j')); /* reuses the slots */
    CHECK(!rb_put(&rb, 'k'));
    int ok = 1;
    for (int i = 2; i < 10; i++)
        if (!rb_get(&rb, &b) || b != 'a' + i) ok = 0;
    CHECK(ok);
    CHECK(rb_empty(&rb));

    /* Start the counters just below 2^32: they wrap during the test. */
    rb.head = rb.tail = 0xFFFFFFFCu;
    for (int i = 0; i < 6; i++)
        CHECK(rb_put(&rb, (uint8_t)i));
    CHECK(rb.head == 2 && rb_count(&rb) == 6);   /* wrapped, still 6 */
    ok = 1;
    for (int i = 0; i < 6; i++)
        if (!rb_get(&rb, &b) || b != i) ok = 0;
    CHECK(ok && rb_empty(&rb));

    /* Long random-ish run against a simple model. */
    uint32_t model_in = 0, model_out = 0;
    ok = 1;
    for (uint32_t step = 0; step < 100000; step++) {
        if ((step * 2654435761u) >> 30 != 0) {   /* ~75 %: put */
            if (rb_put(&rb, (uint8_t)model_in)) model_in++;
            else if (model_in - model_out != 8) ok = 0;
        } else if (rb_get(&rb, &b)) {
            if (b != (uint8_t)model_out++) ok = 0;
        }
        if (rb_count(&rb) != model_in - model_out) ok = 0;
    }
    CHECK(ok);

    printf("ringbuf: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
