#include <assert.h>
#include <stddef.h>
#include <stdio.h>

#include "audio_config.h"
#include "effects.h"
#include "waveform_snapshot.h"

int main(void)
{
    const int16_t impulse = -12000;
    const size_t echo_index = 10;

    init_effects();
    assert(apply_delay(impulse) == impulse);
    for (size_t i = 1; i < DELAY_SAMPLES - echo_index; ++i) {
        assert(apply_delay(0) == 0);
    }

    waveform_snapshot_request();
    for (size_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
        assert(waveform_snapshot_ready() == NULL);
        waveform_snapshot_capture_sample(apply_delay(0));
    }

    const int16_t *samples = waveform_snapshot_ready();
    assert(samples != NULL);
    waveform_snapshot_capture_sample(12345);
    assert(waveform_snapshot_ready() == samples);
    for (size_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
        assert(samples[i] == (i == echo_index ? impulse / 2 : 0));
    }
    waveform_snapshot_request();
    assert(waveform_snapshot_ready() == NULL);

#ifdef POSTFX_TFT
    // A disconnected link invalidates the echo without clearing the delay
    // buffer inside the interrupt. Old samples must not return on reconnect.
    reset_delay_history();
    for (size_t i = 0; i <= DELAY_SAMPLES; ++i) {
        assert(apply_delay(0) == 0);
    }
#endif

    puts("Post-effects snapshot tests passed");
    return 0;
}
