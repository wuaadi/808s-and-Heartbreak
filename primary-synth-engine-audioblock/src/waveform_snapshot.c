#include "waveform_snapshot.h"

#include <stdatomic.h>
#include <stddef.h>

static uint32_t snapshot[WAVEFORM_SAMPLE_COUNT];
static size_t samples_copied;
// Main and the ISR run on the same core. Signal fences order buffer access
// around the volatile state transitions without masking audio interrupts.
static volatile enum {
    SNAPSHOT_IDLE,
    SNAPSHOT_CAPTURING,
    SNAPSHOT_READY
} state;

void waveform_snapshot_request(void)
{
    if (state == SNAPSHOT_CAPTURING) {
        return;
    }
    samples_copied = 0;
    atomic_signal_fence(memory_order_release);
    state = SNAPSHOT_CAPTURING;
}

const uint32_t *waveform_snapshot_ready(void)
{
    if (state != SNAPSHOT_READY) {
        return NULL;
    }
    atomic_signal_fence(memory_order_acquire);
    return snapshot;
}

void waveform_snapshot_capture_block(const uint32_t *stereo_words)
{
    if (state != SNAPSHOT_CAPTURING) {
        return;
    }
    atomic_signal_fence(memory_order_acquire);

    for (size_t frame = 0; frame < WAVEFORM_BLOCK_FRAMES; ++frame) {
        snapshot[samples_copied + frame] = stereo_words[2 * frame];
    }
    samples_copied += WAVEFORM_BLOCK_FRAMES;
    if (samples_copied == WAVEFORM_SAMPLE_COUNT) {
        atomic_signal_fence(memory_order_release);
        state = SNAPSHOT_READY;
    }
}

int16_t waveform_unpack_sample(uint32_t word)
{
    int32_t sample = (word >> 15) & UINT16_MAX;
    if (sample > INT16_MAX) {
        sample -= 65536;
    }
    return (int16_t)sample;
}
