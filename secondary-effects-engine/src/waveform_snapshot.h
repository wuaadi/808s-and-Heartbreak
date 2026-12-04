#ifndef WAVEFORM_SNAPSHOT_H
#define WAVEFORM_SNAPSHOT_H

#include <stdint.h>

enum { WAVEFORM_SAMPLE_COUNT = 320 };

// Main loop only. A ready snapshot remains valid until the next request.
void waveform_snapshot_request(void);
const int16_t *waveform_snapshot_ready(void);

// Audio ISR only. Called with one final post-effects sample.
void waveform_snapshot_capture_sample(int16_t sample);

#endif
