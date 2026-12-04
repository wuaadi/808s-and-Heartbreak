#include "tft_dma_test.h"

#include <string.h>

#include "hardware/dma.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"
#include "voices.h"

#ifdef TFT_WAVEFORM_TEST
#include "waveform_snapshot.h"

#ifndef TFT_WAVEFORM_SPI_HZ
#define TFT_WAVEFORM_SPI_HZ 2000000u
#endif
#endif

enum {
    TFT_SCK_PIN = 18,
    TFT_MOSI_PIN = 19,
    TFT_CS_PIN = 17,
    TFT_DC_PIN = 16,
    TFT_RESET_PIN = 20,
    TFT_DMA_CHANNEL = 1,
#ifdef TFT_WAVEFORM_TEST
    PANEL_WIDTH = 320,
    PANEL_HEIGHT = 240,
    WINDOW_X = 20,
    WINDOW_Y = 72,
    WINDOW_WIDTH = 280,
    WINDOW_HEIGHT = 96
#else
    WINDOW_X = 112,
    WINDOW_Y = 96,
    WINDOW_WIDTH = 96,
    WINDOW_HEIGHT = 48
#endif
};

_Static_assert(TFT_DMA_CHANNEL != DMA_CHANNEL, "TFT and audio require separate DMA channels");

// The panel expects the high byte of each RGB565 pixel first.
static uint8_t pixels[WINDOW_HEIGHT][WINDOW_WIDTH][2];
static dma_channel_config pixel_dma_config;
static bool transfer_active;
#ifdef TFT_WAVEFORM_TEST
// Available in the debugger without starting a serial console.
static volatile uint32_t waveform_spi_actual_hz;
static volatile uint32_t waveform_transfer_us;
static volatile uint32_t waveform_redraw_interval_us;
static uint32_t transfer_started_us;
static bool have_transfer_start;
#else
enum { BAR_COUNT = 3, UPDATE_INTERVAL_MS = 1000 };
static bool reversed;
static absolute_time_t next_update;
#endif

static void init_output(uint pin, bool level)
{
    gpio_init(pin);
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

// The caller holds CS low across commands and their parameters.
static void write_command(uint8_t command, const uint8_t *parameters, size_t count)
{
    gpio_put(TFT_DC_PIN, false);
    spi_write_blocking(spi0, &command, 1);
    gpio_put(TFT_DC_PIN, true);
    if (count != 0) {
        spi_write_blocking(spi0, parameters, count);
    }
}

static void init_panel(void)
{
    // Power, display, and gamma settings from the bench ILI9341 panel.
    static const struct {
        uint8_t command;
        uint8_t count;
        uint8_t parameters[15];
    } setup[] = {
        {0xCF, 3, {0x00, 0xD9, 0x30}},
        {0xED, 4, {0x64, 0x03, 0x12, 0x81}},
        {0xE8, 3, {0x85, 0x10, 0x7A}},
        {0xCB, 5, {0x39, 0x2C, 0x00, 0x34, 0x02}},
        {0xF7, 1, {0x20}},
        {0xEA, 2, {0x00, 0x00}},
        {0xC0, 1, {0x21}},
        {0xC1, 1, {0x12}},
        {0xC5, 2, {0x39, 0x37}},
        {0xC7, 1, {0xAB}},
        {0x36, 1, {0x68}}, // Landscape, BGR panel order.
        {0x3A, 1, {0x55}}, // RGB565 over the serial interface.
        {0xB1, 2, {0x00, 0x1B}},
        {0xB6, 2, {0x0A, 0xA2}},
        {0xF2, 1, {0x00}},
        {0x26, 1, {0x01}},
        {0xE0, 15, {0x0F, 0x23, 0x1F, 0x0B, 0x0E, 0x08, 0x4B, 0xA8,
                    0x3B, 0x0A, 0x14, 0x06, 0x10, 0x09, 0x00}},
        {0xE1, 15, {0x00, 0x1C, 0x20, 0x04, 0x10, 0x08, 0x34, 0x47,
                    0x44, 0x05, 0x0B, 0x09, 0x2F, 0x36, 0x0F}}
    };

    sleep_ms(100);
    gpio_put(TFT_RESET_PIN, false);
    sleep_ms(100);
    gpio_put(TFT_RESET_PIN, true);
    sleep_ms(50);

    gpio_put(TFT_CS_PIN, false);
    for (size_t i = 0; i < sizeof setup / sizeof setup[0]; ++i) {
        write_command(setup[i].command, setup[i].parameters, setup[i].count);
    }
    write_command(0x11, NULL, 0); // Sleep out.
    gpio_put(TFT_CS_PIN, true);
    sleep_ms(120);
    gpio_put(TFT_CS_PIN, false);
    write_command(0x29, NULL, 0); // Display on.
    gpio_put(TFT_CS_PIN, true);
}

static void set_window_axis(uint8_t command, uint16_t first, uint16_t last)
{
    const uint8_t range[] = {
        (uint8_t)(first >> 8), (uint8_t)first,
        (uint8_t)(last >> 8), (uint8_t)last
    };
    write_command(command, range, sizeof range);
}

static void begin_pixel_write(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
    gpio_put(TFT_CS_PIN, false);
    set_window_axis(0x2A, x, x + width - 1);
    set_window_axis(0x2B, y, y + height - 1);
    write_command(0x2C, NULL, 0); // Memory write. Leave D/C high for pixels.
}

#ifdef TFT_WAVEFORM_TEST
static void clear_panel(void)
{
    // Reuse the start of the zero-initialized graph buffer for every panel row.
    const uint8_t *black_row = (const uint8_t *)&pixels;
    const size_t row_bytes = PANEL_WIDTH * sizeof pixels[0][0];

    begin_pixel_write(0, 0, PANEL_WIDTH, PANEL_HEIGHT);
    for (int y = 0; y < PANEL_HEIGHT; ++y) {
        spi_write_blocking(spi0, black_row, row_bytes);
    }
    gpio_put(TFT_CS_PIN, true);
}
#endif

void tft_dma_test_init(void)
{
    dma_channel_claim(TFT_DMA_CHANNEL);
    pixel_dma_config = dma_channel_get_default_config(TFT_DMA_CHANNEL);
    channel_config_set_transfer_data_size(&pixel_dma_config, DMA_SIZE_8);
    channel_config_set_read_increment(&pixel_dma_config, true);
    channel_config_set_write_increment(&pixel_dma_config, false);
    channel_config_set_dreq(&pixel_dma_config, spi_get_dreq(spi0, true));

    init_output(TFT_CS_PIN, true);
    init_output(TFT_DC_PIN, true);
    init_output(TFT_RESET_PIN, true);
    spi_init(spi0, 2000000);
    gpio_set_function(TFT_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(TFT_MOSI_PIN, GPIO_FUNC_SPI);
    init_panel();
#ifdef TFT_WAVEFORM_TEST
    // init_panel() ends with a blocking SPI write and CS deasserted.
    waveform_spi_actual_hz = spi_set_baudrate(spi0, TFT_WAVEFORM_SPI_HZ);
    clear_panel();
    waveform_snapshot_request();
#else
    next_update = get_absolute_time();
#endif
}

#ifdef TFT_WAVEFORM_TEST
static int waveform_row(uint32_t word)
{
    // Compensate for the mixer's four-bit attenuation in the display only.
    const int center = WINDOW_HEIGHT / 2;
    const int scale_height = 24; // Preserve the original pixels per sample unit.
    const int gain = 16;
    int row = center - waveform_unpack_sample(word) * gain * scale_height / 32768;
    if (row < 0) {
        return 0;
    }
    if (row >= WINDOW_HEIGHT) {
        return WINDOW_HEIGHT - 1;
    }
    return row;
}

static void draw_waveform(const uint32_t *samples)
{
    memset(pixels, 0, sizeof pixels);
    int previous_row = waveform_row(samples[0]);
    for (size_t x = 0; x < WINDOW_WIDTH; ++x) {
        size_t index = x * (WAVEFORM_SAMPLE_COUNT - 1) / (WINDOW_WIDTH - 1);
        int row = waveform_row(samples[index]);
        int top = row < previous_row ? row : previous_row;
        int bottom = row > previous_row ? row : previous_row;
        for (int y = top; y <= bottom; ++y) {
            pixels[y][x][0] = 0xFF;
            pixels[y][x][1] = 0xFF;
        }
        previous_row = row;
    }
}
#else
static void fill_bars(void)
{
    static const uint16_t colors[BAR_COUNT] = {0xF800, 0x07E0, 0x001F};

    for (size_t x = 0; x < WINDOW_WIDTH; ++x) {
        size_t bar = x / (WINDOW_WIDTH / BAR_COUNT);
        uint16_t color = colors[reversed ? BAR_COUNT - 1 - bar : bar];
        pixels[0][x][0] = (uint8_t)(color >> 8);
        pixels[0][x][1] = (uint8_t)color;
    }
    for (size_t y = 1; y < WINDOW_HEIGHT; ++y) {
        memcpy(pixels[y], pixels[0], sizeof pixels[0]);
    }
}
#endif

void tft_dma_test_step(void)
{
    if (transfer_active) {
        // The SPI FIFO can still hold bytes after DMA has finished.
        if (dma_channel_is_busy(TFT_DMA_CHANNEL) || spi_is_busy(spi0)) {
            return;
        }
#ifdef TFT_WAVEFORM_TEST
        waveform_transfer_us = time_us_32() - transfer_started_us;
#endif
        gpio_put(TFT_CS_PIN, true);
        // Discard the unused receive data from the transmit-only transfer.
        while (spi_is_readable(spi0)) {
            (void)spi_get_hw(spi0)->dr;
        }
        spi_get_hw(spi0)->icr = SPI_SSPICR_RORIC_BITS;
        transfer_active = false;
    }

#ifdef TFT_WAVEFORM_TEST
    const uint32_t *samples = waveform_snapshot_ready();
    if (samples == NULL) {
        return;
    }
    draw_waveform(samples);
    waveform_snapshot_request();
#else
    if (!time_reached(next_update)) {
        return;
    }
    fill_bars();
    reversed = !reversed;
    next_update = make_timeout_time_ms(UPDATE_INTERVAL_MS);
#endif
    begin_pixel_write(WINDOW_X, WINDOW_Y, WINDOW_WIDTH, WINDOW_HEIGHT);
    transfer_active = true;
#ifdef TFT_WAVEFORM_TEST
    dma_channel_configure(TFT_DMA_CHANNEL, &pixel_dma_config, &spi_get_hw(spi0)->dr,
                          pixels, sizeof pixels, false);
    uint32_t previous_start_us = transfer_started_us;
    transfer_started_us = time_us_32();
    dma_channel_start(TFT_DMA_CHANNEL);
    if (have_transfer_start) {
        waveform_redraw_interval_us = transfer_started_us - previous_start_us;
    }
    have_transfer_start = true;
#else
    dma_channel_configure(TFT_DMA_CHANNEL, &pixel_dma_config, &spi_get_hw(spi0)->dr,
                          pixels, sizeof pixels, true);
#endif
}
