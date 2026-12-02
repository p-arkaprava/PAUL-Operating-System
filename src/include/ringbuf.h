/* src/include/ringbuf.h - a lock-free byte queue for ONE producer and ONE
 * consumer (here: the keyboard interrupt puts, the kernel gets).
 *
 *        tail (next to read)          head (next to write)
 *          v                            v
 *   [ . . . a b c d e . . . . . . . . . ]      count = head - tail
 *
 * head and tail only ever COUNT UP; the slot is (counter % size). With
 * unsigned arithmetic, head - tail stays correct even after the counters
 * wrap past 2^32. The size must be a power of two so "% size" is just
 * "& (size - 1)" and stays consistent across that wrap.
 *
 * Why it is safe without locks: only the producer writes head, only the
 * consumer writes tail, and each side publishes its counter AFTER the data
 * it covers is in place. The compiler barriers stop GCC reordering those
 * steps. (One CPU, one producer, one consumer. More of either needs locks.)
 */
#ifndef PAULOS_RINGBUF_H
#define PAULOS_RINGBUF_H

#include <stdint.h>

struct ringbuf {
    uint8_t          *data;
    uint32_t          size;    /* power of two */
    volatile uint32_t head;    /* written only by the producer */
    volatile uint32_t tail;    /* written only by the consumer */
};

#define RB_BARRIER() __asm__ volatile ("" ::: "memory")

static inline void rb_init(struct ringbuf *rb, uint8_t *storage, uint32_t size)
{
    rb->data = storage;
    rb->size = size;
    rb->head = rb->tail = 0;
}

static inline uint32_t rb_count(const struct ringbuf *rb)
{
    return rb->head - rb->tail;
}

static inline int rb_empty(const struct ringbuf *rb) { return rb->head == rb->tail; }
static inline int rb_full(const struct ringbuf *rb)  { return rb_count(rb) == rb->size; }

/* Producer side. Returns 0 (and drops the byte) if the buffer is full. */
static inline int rb_put(struct ringbuf *rb, uint8_t byte)
{
    if (rb_full(rb))
        return 0;
    rb->data[rb->head & (rb->size - 1)] = byte;
    RB_BARRIER();              /* data first ...                    */
    rb->head = rb->head + 1;   /* ... then announce it              */
    return 1;
}

/* Consumer side. Returns 0 if there was nothing to read. */
static inline int rb_get(struct ringbuf *rb, uint8_t *out)
{
    if (rb_empty(rb))
        return 0;
    *out = rb->data[rb->tail & (rb->size - 1)];
    RB_BARRIER();              /* read the data first ...           */
    rb->tail = rb->tail + 1;   /* ... then free the slot            */
    return 1;
}

#endif
