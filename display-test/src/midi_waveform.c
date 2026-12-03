#include "midi_waveform.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "hardware/uart.h"
#include "lcd.h"
#include "pico/stdlib.h"

enum {
    MIDI_RX_PIN = 5,
    MIDI_BAUD = 31250,
    SAMPLE_RATE = 40000,
    NOTE_OFF = 0x80,
    NOTE_ON = 0x90,
    MIDI_CHANNELS = 16,
    MIDI_NOTES = 128
};

typedef struct {
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
} HeldNote;

// Store each channel/note pair once, oldest first.
static HeldNote held_notes[MIDI_CHANNELS * MIDI_NOTES];
static size_t held_count;
static uint8_t running_status;
static uint8_t pending_note;
static bool waiting_for_velocity;

static void handle_note(uint8_t status, uint8_t note, uint8_t velocity)
{
    uint8_t channel = status & 0x0f;
    bool pressed = (status & 0xf0) == NOTE_ON && velocity != 0;

    for (size_t i = 0; i < held_count; ++i) {
        if (held_notes[i].note == note && held_notes[i].channel == channel) {
            --held_count;
            memmove(&held_notes[i], &held_notes[i + 1],
                    (held_count - i) * sizeof held_notes[0]);
            break;
        }
    }
    if (pressed) {
        held_notes[held_count++] = (HeldNote){channel, note, velocity};
    }

    printf("%s %u %u %u\n", pressed ? "On" : "Off",
           (unsigned)channel + 1, (unsigned)note, (unsigned)velocity);
}

static void decode_byte(uint8_t byte)
{
    // Real-time bytes may appear between any two bytes of a note message.
    if (byte >= 0xf8) {
        return;
    }
    if (byte & 0x80) {
        uint8_t type = byte & 0xf0;
        running_status = (type == NOTE_ON || type == NOTE_OFF) ? byte : 0;
        waiting_for_velocity = false;
        return;
    }
    if (!running_status) {
        return;
    }
    if (waiting_for_velocity) {
        handle_note(running_status, pending_note, byte);
    } else {
        pending_note = byte;
    }
    waiting_for_velocity = !waiting_for_velocity;
}

static void drain_midi(void)
{
    while (uart_is_readable(uart1)) {
        decode_byte((uint8_t)uart_getc(uart1));
    }
}

static void draw_note(HeldNote note)
{
    int16_t samples[DISPLAY_WIDTH] = {0};
    if (note.velocity) {
        const float frequency = 440.0f * exp2f(((int)note.note - 69) / 12.0f);
        const float phase_step = 6.28318530718f * frequency / SAMPLE_RATE;
        const float amplitude = INT16_MAX * (note.velocity / 127.0f);
        for (size_t x = 0; x < DISPLAY_WIDTH; ++x) {
            samples[x] = (int16_t)(amplitude * sinf((float)x * phase_step));
            drain_midi();
        }
    }
    display_draw_waveform(samples, DISPLAY_WIDTH);
    drain_midi();
    LCD_FlushFramebufferWithService(display_get_framebuffer(), drain_midi);
}

void midi_waveform_run(void)
{
    uart_init(uart1, MIDI_BAUD);
    uart_set_format(uart1, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(uart1, false, false);
    uart_set_fifo_enabled(uart1, true);
    gpio_set_function(MIDI_RX_PIN, GPIO_FUNC_UART);

    HeldNote displayed = {0};
    draw_note(displayed);
    for (;;) {
        drain_midi();
        HeldNote active = held_count ? held_notes[held_count - 1] : (HeldNote){0};
        if (active.note != displayed.note || active.velocity != displayed.velocity) {
            draw_note(active);
            displayed = active;
        }
        tight_loop_contents();
    }
}
