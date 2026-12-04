#include "waveform_snapshot.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>

static void test_signed_unpacking(void)
{
    for (int32_t sample = INT16_MIN; sample <= INT16_MAX; ++sample) {
        uint32_t word = (uint32_t)(uint16_t)sample << 15;
        assert(waveform_unpack_sample(word) == sample);
        assert(waveform_unpack_sample(word | UINT32_C(0x80007FFF)) == sample);
    }
}

static void test_snapshot(void)
{
    uint32_t stereo[2 * WAVEFORM_BLOCK_FRAMES] = {0};

    waveform_snapshot_capture_block(stereo);
    assert(waveform_snapshot_ready() == NULL);

    for (uint32_t take = 0; take < 2; ++take) {
        waveform_snapshot_request();
        for (size_t offset = 0; offset < WAVEFORM_SAMPLE_COUNT; offset += WAVEFORM_BLOCK_FRAMES) {
            assert(waveform_snapshot_ready() == NULL);
            for (size_t frame = 0; frame < WAVEFORM_BLOCK_FRAMES; ++frame) {
                stereo[2 * frame] = take * WAVEFORM_SAMPLE_COUNT + (uint32_t)(offset + frame);
                stereo[2 * frame + 1] = UINT32_MAX;
            }
            waveform_snapshot_capture_block(stereo);
        }

        const uint32_t *snapshot = waveform_snapshot_ready();
        assert(snapshot != NULL);
        stereo[0] = UINT32_MAX;
        waveform_snapshot_capture_block(stereo);
        assert(waveform_snapshot_ready() == snapshot);
        for (uint32_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
            assert(snapshot[i] == take * WAVEFORM_SAMPLE_COUNT + i);
        }
    }
}

int main(void)
{
    test_signed_unpacking();
    test_snapshot();
    puts("Waveform snapshot tests passed");
    return 0;
}
