#include "waveform_tft.h"
#include "waveform_capture.h"

#include "hardware/spi.h"
#include "pico/stdlib.h"
#include "lcd.h"

enum { LIVE_DISPLAY_GAIN = 8 };

static uint16_t next_row = DISPLAY_HEIGHT;
static bool enabled;
static bool boot_ramp = true;
static absolute_time_t live_after;

static void init_output(uint pin, bool level)
{
    gpio_init(pin);
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

void waveform_tft_init(void)
{
    init_output(LCD_PIN_CS, true);
    init_output(LCD_PIN_DC, false);
    init_output(LCD_PIN_RESET, true);
    spi_init(LCD_SPI, 2000000);
    spi_set_format(LCD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(LCD_PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(LCD_PIN_MOSI, GPIO_FUNC_SPI);

    sleep_ms(100);
    LCD_Setup();
    if (lcddev.width != DISPLAY_WIDTH || lcddev.height != DISPLAY_HEIGHT) {
        return;
    }

    int16_t samples[DISPLAY_WIDTH];
    for (int32_t x = 0; x < DISPLAY_WIDTH; x++) {
        samples[x] = INT16_MIN + x * UINT16_MAX / (DISPLAY_WIDTH - 1);
    }
    display_draw_waveform(samples, DISPLAY_WIDTH);
    next_row = 0;
    enabled = true;
}

void waveform_tft_step(void)
{
    if (!enabled) {
        return;
    }
    if (next_row < DISPLAY_HEIGHT) {
        LCD_WriteFramebufferRow(next_row, display_get_framebuffer()[next_row]);
        ++next_row;
        if (boot_ramp && next_row == DISPLAY_HEIGHT) {
            boot_ramp = false;
            live_after = make_timeout_time_ms(1500);
        }
        return;
    }
    if (!time_reached(live_after)) {
        return;
    }

    const int16_t *samples = waveform_capture_ready();
    if (samples) {
        int16_t display_samples[WAVEFORM_SAMPLE_COUNT];
        for (size_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
            int32_t scaled = (int32_t)samples[i] * LIVE_DISPLAY_GAIN;
            if (scaled > INT16_MAX) {
                scaled = INT16_MAX;
            } else if (scaled < INT16_MIN) {
                scaled = INT16_MIN;
            }
            display_samples[i] = (int16_t)scaled;
        }
        waveform_capture_release();
        display_draw_waveform(display_samples, WAVEFORM_SAMPLE_COUNT);
        next_row = 0;
    } else {
        waveform_capture_request();
    }
}
