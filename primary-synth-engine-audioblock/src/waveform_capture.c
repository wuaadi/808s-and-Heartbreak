#include "waveform_capture.h"

#include <stdatomic.h>

enum { IDLE, REQUESTED, READY };
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "capture state must be lock-free in the ISR");

static atomic_uint state = IDLE;
static int16_t snapshot[WAVEFORM_SAMPLE_COUNT];
static size_t written;

bool waveform_capture_request(void)
{
    if (atomic_load_explicit(&state, memory_order_relaxed) != IDLE) {
        return false;
    }
    atomic_store_explicit(&state, REQUESTED, memory_order_release);
    return true;
}

const int16_t *waveform_capture_ready(void)
{
    return atomic_load_explicit(&state, memory_order_acquire) == READY ? snapshot : NULL;
}

void waveform_capture_release(void)
{
    atomic_store_explicit(&state, IDLE, memory_order_release);
}

void waveform_capture_block(const uint32_t *words, size_t frames)
{
    if (atomic_load_explicit(&state, memory_order_acquire) != REQUESTED) {
        return;
    }

    size_t remaining = WAVEFORM_SAMPLE_COUNT - written;
    size_t count = frames < remaining ? frames : remaining;
    for (size_t i = 0; i < count; i++) {
        uint32_t bits = (words[2 * i] >> 15) & UINT16_MAX;
        int32_t sample = (int32_t)bits;
        if (bits & 0x8000u) {
            sample -= 0x10000;
        }
        snapshot[written++] = (int16_t)sample;
    }
    if (written == WAVEFORM_SAMPLE_COUNT) {
        written = 0;
        atomic_store_explicit(&state, READY, memory_order_release);
    }
}
