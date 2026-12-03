/* src/drivers/speaker.c - beeps through the PC speaker (Day 32).
 *
 * The speaker is a 1981 design: a paper cone that is either pushed out
 * or pulled in. PIT CHANNEL 2 (channel 0 is our 100 Hz timer) generates
 * a square wave, and bit 0 of port 0x61 gates it to the speaker (bit 1
 * connects the speaker). Frequency = 1193182 Hz / divisor, the same
 * arithmetic as the timer.
 *
 * In QEMU you hear it only with an audio backend:  make run-sound */
#include "io.h"
#include "speaker.h"
#include "timer.h"

#define PIT_CH2      0x42
#define PIT_COMMAND  0x43
#define PIT_CMD_CH2_SQUARE 0xB6        /* channel 2, lo/hi byte, mode 3 */
#define SPEAKER_PORT 0x61

void speaker_tone(uint32_t hz)
{
    uint16_t div = pit_divisor_for(hz);
    outb(PIT_COMMAND, PIT_CMD_CH2_SQUARE);
    outb(PIT_CH2, (uint8_t)(div & 0xFF));
    outb(PIT_CH2, (uint8_t)(div >> 8));
    outb(SPEAKER_PORT, inb(SPEAKER_PORT) | 0x03);
}

void speaker_off(void)
{
    outb(SPEAKER_PORT, inb(SPEAKER_PORT) & (uint8_t)~0x03);
}

void speaker_beep(uint32_t hz, uint32_t ms)
{
    if (hz)
        speaker_tone(hz);
    timer_sleep_ms(ms);
    speaker_off();
}
