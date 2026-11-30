#ifndef I2S_TX_H
#define I2S_TX_H

#include <stdint.h>
#define I2S_PIO pio0
#define I2S_SM 0

// Two 32-bit channel slots plus PIO setup cycles between slots.
#define I2S_FRAME_INSTRUCTIONS 133.0f

void init_i2s_tx(void);
void i2s_tx_write_sample(int16_t sample);

#endif
