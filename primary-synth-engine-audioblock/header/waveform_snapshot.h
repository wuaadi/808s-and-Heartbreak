#ifndef WAVEFORM_SNAPSHOT_H
#define WAVEFORM_SNAPSHOT_H

#include <stdint.h>

enum {
    WAVEFORM_BLOCK_FRAMES = 64,
    WAVEFORM_SAMPLE_COUNT = 5 * WAVEFORM_BLOCK_FRAMES
};

// Main loop only. Request at startup or after consuming the ready snapshot.
void waveform_snapshot_request(void);
// The returned snapshot remains valid until the next request.
const uint32_t *waveform_snapshot_ready(void);

// Audio ISR only. Called after rendering one interleaved stereo block.
void waveform_snapshot_capture_block(const uint32_t *stereo_words);
int16_t waveform_unpack_sample(uint32_t word);

#endif
