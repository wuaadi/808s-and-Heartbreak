#ifndef WAVEFORM_CAPTURE_H
#define WAVEFORM_CAPTURE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WAVEFORM_SAMPLE_COUNT 320

// Foreground requests, reads and releases. A ready pointer is valid until release.
bool waveform_capture_request(void);
const int16_t *waveform_capture_ready(void);
void waveform_capture_release(void);

// Audio ISR supplies consecutive blocks of interleaved left/right words.
void waveform_capture_block(const uint32_t *words, size_t frames);

#endif
