#ifndef I2S_SAMPLE_DECODE_H
#define I2S_SAMPLE_DECODE_H

#include <stdint.h>

// Left-shifting the 16 captured bits puts them in FIFO bits 15:0.
static inline int16_t i2s_decode_sample(uint32_t fifo_word)
{
    int32_t sample = fifo_word & UINT16_MAX;
    return (int16_t)(sample > INT16_MAX ? sample - 65536 : sample);
}

#endif
