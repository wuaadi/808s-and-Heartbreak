#include <stdio.h>

#include "pico/stdlib.h"

#include "audio_pwm.h"
#include "effects.h"
#include "i2s_rx.h"
#ifdef POSTFX_TFT
#include "postfx_tft.h"
#endif

int main(void) {
    stdio_init_all();

    printf("Secondary effects engine starting...\n");

    init_effects();
    init_i2s_rx();
    init_audio();
#ifdef POSTFX_TFT
    postfx_tft_init();
#endif

    printf("PIO I2S receiver initialized\n");
    printf("PWM audio initialized on GP22\n");
#if defined(POSTFX_BYPASS_DELAY)
    printf("Live I2S, delay bypassed\n");
#elif defined(POSTFX_TFT)
    printf("Live I2S with echo\n");
#else
    printf("Testing echo effect\n");
#endif

    while (true) {
#ifdef POSTFX_TFT
        postfx_tft_step();
#endif
        tight_loop_contents();
    }
}