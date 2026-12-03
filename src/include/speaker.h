/* src/include/speaker.h - the PC speaker (Day 32). */
#ifndef PAULOS_SPEAKER_H
#define PAULOS_SPEAKER_H

#include <stdint.h>

void speaker_tone(uint32_t hz);            /* start a square wave       */
void speaker_off(void);
void speaker_beep(uint32_t hz, uint32_t ms);   /* tone, wait, off (needs IRQs) */

#endif
