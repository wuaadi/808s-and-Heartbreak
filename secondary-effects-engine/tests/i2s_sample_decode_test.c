#include <assert.h>
#include <stdio.h>

#include "i2s_sample_decode.h"

int main(void)
{
    for (int32_t sample = INT16_MIN; sample <= INT16_MAX; ++sample) {
        // Primary packs bits 30:15. The receiver skips bit 31 and grabs
        // those 16 bits, ignoring the 15 pad bits and the following slot.
        uint32_t slot = ((uint32_t)(uint16_t)sample << 15) | UINT32_C(0x80007FFF);
        uint32_t fifo_word = UINT32_C(0xDEAD0000) | ((slot >> 15) & UINT16_MAX);
        assert(i2s_decode_sample(fifo_word) == sample);
    }
    puts("I2S signed sample decoding passed");
    return 0;
}
