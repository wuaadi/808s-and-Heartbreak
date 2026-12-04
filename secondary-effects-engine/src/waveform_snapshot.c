#include "waveform_snapshot.h"

#include <stdatomic.h>
#include <stddef.h>

static int16_t snapshot[WAVEFORM_SAMPLE_COUNT];
static size_t samples_copied;
// The main loop and IRQ run on the same core. Compiler fences order access
// around the handoff without masking interrupts.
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

const int16_t *waveform_snapshot_ready(void)
{
    if (state != SNAPSHOT_READY) {
        return NULL;
    }
    atomic_signal_fence(memory_order_acquire);
    return snapshot;
}

void waveform_snapshot_capture_sample(int16_t sample)
{
    if (state != SNAPSHOT_CAPTURING) {
        return;
    }
    atomic_signal_fence(memory_order_acquire);
    snapshot[samples_copied++] = sample;
    if (samples_copied == WAVEFORM_SAMPLE_COUNT) {
        atomic_signal_fence(memory_order_release);
        state = SNAPSHOT_READY;
    }
}
