#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "hardware/dma.h"
#include "hardware/adc.h"
#include "hardware/sync.h"

#include "voices.h"
#include "midi.h"
#include "gpio.h"
#include "pot.h"
#include "i2s_tx.h"

#ifdef SYNTH_TFT
#include "waveform_capture.h"
#include "waveform_tft.h"
#endif

//the maximum number of newpress/newrelease requests that can be handled in one ISR_audioblock run
#define RQ_NEWNOTE_MAX 16
#define RQ_FIFO_SIZE 64

//Data structures list for VOICE ALLOCATION

//audio blocks
uint32_t g_block_A [STEREO_BLOCK_SIZE];
uint32_t g_block_B [STEREO_BLOCK_SIZE];
uint32_t * g_block_CPU; //the block that is currently being generated
uint32_t * g_block_I2S; //the block that is currently being processed by I2S/DMA

uint32_t g_MIDInote_to_phase [128];

Voice_t g_v [NUM_VOICES];

static void apply_wavetable(WavetableMode_t mode)
{
    const uint16_t *table = wavetables[mode];
    for (int i = 0; i < NUM_VOICES; i++) {
        g_v[i].osc_table = table;
    }
}

#ifdef TFT_WAVETABLE_CONSOLE
static volatile WavetableMode_t applied_wavetable = PLAIN_SINE;
static volatile bool wavetable_report_pending = true;

static void service_wavetable_console(void)
{
    static const WavetableMode_t key_modes[] = {
        PLAIN_SINE, PLAIN_TRI, PLAIN_SAW, PLAIN_SQU
    };
    static const char *const names[WTABLE_MODE_COUNT] = {
        [PLAIN_SINE] = "sine", [PLAIN_TRI] = "triangle",
        [PLAIN_SAW] = "sawtooth", [PLAIN_SQU] = "square",
        [AKWF_BW_SIN] = "AKWF sine", [AKWF_BW_SAW] = "AKWF sawtooth",
        [AKWF_BW_TRI] = "AKWF triangle", [AKWF_BW_SQU] = "AKWF square",
        [AKWF_LINEAR] = "AKWF linear", [AKWF_PIANO] = "AKWF piano",
        [AKWF_VIOLIN] = "AKWF violin", [AKWF_THEREMIN] = "AKWF theremin",
        [AKWF_OBOE] = "AKWF oboe", [AKWF_OVERTONE] = "AKWF overtone",
        [AKWF_HVOICE] = "AKWF human voice", [AKWF_EBASS] = "AKWF electric bass"
    };

    if (wavetable_report_pending) {
        uint32_t interrupts = save_and_disable_interrupts();
        WavetableMode_t mode = applied_wavetable;
        wavetable_report_pending = false;
        restore_interrupts(interrupts);
        printf("Waveform: %s\n", names[mode]);
    }

    // Let the audio ISR consume the previous selection before taking another key.
    if (!g_cycle_wt_flag) {
        int key = getchar_timeout_us(0);
        if (key >= '1' && key <= '4') {
            request_wavetable(key_modes[key - '1']);
        }
    }
}
#endif

//********************************************************* */
//local fifo
typedef struct {
    bool status; //true == MIDI_NOTE_ON; false == MIDI_NOTE_OFF
    MidiByte_t notenum;
    MidiByte_t velocity;
} NewRequest_t;

typedef struct{
  volatile NewRequest_t fifo[RQ_FIFO_SIZE];
  volatile uint8_t head;
  volatile uint8_t tail;
} NewRequestRingBuffer_t;

static NewRequestRingBuffer_t s_newRQ_rb;

void init_newrequest_rb(NewRequestRingBuffer_t *rb) {
    rb->head = 0;
    rb->tail = 0;
}

static int eq_newrequest_rb (NewRequestRingBuffer_t *rb, NewRequest_t req) { //COMPLETE
    //overwrites oldest byte in case of overflow
    uint16_t next_head = (rb->head + 1) & (RQ_FIFO_SIZE-1); //equivalent to % RQ_FIFO_SIZE
    if (next_head != rb->tail) {
        rb->fifo[rb->head] = req;
        rb->head = next_head;
        return 0;
    } else {
        // Buffer is full: incoming byte is dropped
        return 1;
    }
}

static NewRequest_t dq_newrequest_rb (NewRequestRingBuffer_t *rb) {
    NewRequest_t event = rb->fifo[rb->tail];
    rb->tail = (uint8_t)((rb->tail + 1u) & (RQ_FIFO_SIZE - 1u));
    return event;
}

//********************************************************* */

//*********************************************************
//Function declarations
void newpress (uint8_t notenum, uint8_t velocity);
void newrelease (uint8_t notenum);
void voice_allocation();
void env_update (Voice_t *v);
void init_midi_phase_table(uint32_t *table);

void render_block (uint32_t * arg_block);
void format_for_pio(uint32_t * arr);
void init_set_priorities(void);
void reset_voices();

//*******************************************************
//audio block generation ISR
void ISR_audioblock (void) { //COMPLETE
    //Triggered by DMA IRQ flag
    dma_channel_acknowledge_irq0(DMA_CHANNEL);

    //swap which buffer DMA reads
    swap_audioblocks();
    //reconfig DMA write address after swapping
    dma_channel_set_read_addr
    (
        DMA_CHANNEL, //same dma channel 0
        g_block_I2S, //reassign pointer after swap
        true //trigger DMA on new block
    );
    //generates 64-sample audio block on per-voice block basis
    render_block(g_block_CPU);
#ifdef SYNTH_TFT
    waveform_capture_block(g_block_CPU, AUDIOBLOCK_SIZE);
#endif
}

//************************************************************
//main loop
int main (void) {
#ifdef TFT_WAVETABLE_CONSOLE
    stdio_init_all();
#endif
    apply_wavetable(PLAIN_SINE);
    init_newrequest_rb(&s_newRQ_rb);
    init_GPIO();
#ifdef SYNTH_TFT
    waveform_tft_init();
#endif
    init_set_priorities();
    init_midi_phase_table(g_MIDInote_to_phase);
    init_MIDI();
    init_POT();
    init_AUDIO();
    for (;;) {
        voice_allocation();
#ifdef TFT_WAVETABLE_CONSOLE
        service_wavetable_console();
#endif
#ifdef SYNTH_TFT
        waveform_tft_step();
#endif
    }
} //main()

//************************************************************** */
//FUNCTION LIST FOR VOICE alloca

void newpress (uint8_t notenum, uint8_t velocity) { //complete
    //variables to keep track of:
    int age_oldest = 0;
    int idx_target = -1;
    bool found_duplicate = 0;
    for (int i=0; i<NUM_VOICES; i++) {
        //a. if same note is already playing, restart it
        if (g_v[i].notenum == notenum && g_v[i].pressed == true) {
            idx_target = i;
            found_duplicate = 1;
        }
        g_v[i].age++; //unconditionally increment all voice ages
    }
    if (!found_duplicate) {
        for (int i=0; i<NUM_VOICES; i++) {
            //b. search for unused voice
            if (g_v[i].env_state == ENV_STATE_OFF) {
                idx_target = i;
                break;
            }
            //c. if unable, use oldest voice
            if (g_v[i].age >= age_oldest) {
                age_oldest = g_v[i].age;
                idx_target = i;
            }
        } //for
    }
    
    //turn on the target voice
    if (idx_target >= 0) {
        g_v[idx_target].env_idx = 0;
        g_v[idx_target].phase_acc = 0;
        g_v[idx_target].notenum = notenum;
        g_v[idx_target].velocity = velocity;
        g_v[idx_target].phase_inc = g_MIDInote_to_phase [notenum];
        g_v[idx_target].pressed = true;
        g_v[idx_target].age = 0;
        g_v[idx_target].env_state = ENV_STATE_ATTACK;
        //envelope params
        g_v[idx_target].a_inc = g_env_params.a_inc;
        g_v[idx_target].d_inc = g_env_params.d_inc;
        g_v[idx_target].s_level = g_env_params.s_level;
        g_v[idx_target].r_inc = g_env_params.r_inc;

    }
} //newpress

void newrelease (uint8_t notenum) { //complete
    //search for note with same notenumber, release it
    for (int i=0; i<NUM_VOICES; i++) {
        if (g_v[i].notenum == notenum && g_v[i].pressed == true) {
            g_v[i].env_idx = 0;
            g_v[i].pressed = false;
            g_v[i].env_state = ENV_STATE_RELEASE;
            g_v[i].env_amp_latch = g_v[i].env_level;
            break;
        }
    }
} //newrelease

void voice_allocation() { //COMPLETE
    //handles a single midi message
    if (g_midi_rb.head == g_midi_rb.tail) 
        return;
    //1. dequeues MIDI buffer
    MidiNote_t l_midinote = dq_midi_rb(&g_midi_rb);
    MidiByte_t l_MIDIstatus = l_midinote.event;
    MidiByte_t l_MIDInotenumber = l_midinote.number;
    MidiByte_t l_MIDIvelocity = l_midinote.velocity;
    //2. decodes phase increment
    if (l_MIDIstatus == MIDI_NOTE_ON)  
        eq_newrequest_rb (&s_newRQ_rb, (NewRequest_t){.status = true, .notenum = l_MIDInotenumber, .velocity=l_MIDIvelocity});
        //newpress (l_MIDInotenumber, l_MIDIvelocity);
    else if (l_MIDIstatus == MIDI_NOTE_OFF)
        eq_newrequest_rb (&s_newRQ_rb, (NewRequest_t){.status = false, .notenum = l_MIDInotenumber, .velocity=l_MIDIvelocity});
        //newrelease (l_MIDInotenumber);
    return;
}


void env_update (Voice_t *v) { //complete
    ///update voice according to FSM
    //new voice, new release already handled by voice_allocation() in main()
    uint16_t level;
    switch (v->env_state) {
        case ENV_STATE_OFF:
            v->env_idx = 0;
            level= 0;
            break;
        case ENV_STATE_ATTACK:
            level = env_a_table[v->env_idx];
            v->env_idx += v->a_inc;
            if (v->env_idx >= ENV_WAVETABLE_SIZE) {
            v->env_idx = 0;
            v->env_state = ENV_STATE_DECAY;
            }
            break;
        case ENV_STATE_DECAY: {
            uint32_t drop = UINT16_MAX - v->s_level;
            level = UINT16_MAX - ((drop * (env_dr_table[v->env_idx])) >> 16);
            v->env_idx += v->d_inc;
            if (v->env_idx >= ENV_WAVETABLE_SIZE) {
            v->env_idx = 0;
            v->env_state = ENV_STATE_SUSTAIN;
            }
            break;
        }
        case ENV_STATE_SUSTAIN:
            level = v->s_level;
            break;
        case ENV_STATE_RELEASE:
            level = ((uint32_t)v->env_amp_latch * env_dr_table[v->env_idx]) >> 16;
            v->env_idx += v->r_inc;
            if (v->env_idx >= ENV_WAVETABLE_SIZE) {
            v->env_idx = 0;
            v->env_state = ENV_STATE_OFF;
            }
            break;
    } //switch

    v->env_level = (level * v->velocity) >> 7;
    // >> 7 same as /128, scaling by max velocity value
} //env_update

void init_midi_phase_table(uint32_t *table) { //complete
    for (int n = 0; n < 128; n++) {
        // stndard MIDI note-to-frequency formula used A4 = note 69 = 440 hz
        double freq = 440.0f * powf(2.0f, (float)(n - 69) / 12.0f);
        
        // calculate 32-bit fixed-point phase increment
        // general formula: phase_inc = round(f * wavetable_size * 2^franctional precusion size)

        double phase_inc_double = (freq * AKWF_WAVETABLE_SIZE * powf(2, 24)) / SAMPLE_RATE;
        //high 8 bits are index, lower for fractional interpolation (unused)
        table[n] = (uint32_t)phase_inc_double;
    }
}

//***************************************************************** */
//FX LIST FOR AUDIOBLOCK ISR

void render_block (uint32_t * arg_block) { //COMPLETE; test w audio

    if (g_cycle_wt_flag) {
        WavetableMode_t mode = wtable_mode;
        apply_wavetable(mode);
#ifdef TFT_WAVETABLE_CONSOLE
        applied_wavetable = mode;
        wavetable_report_pending = true;
#endif
        g_cycle_wt_flag = false;
    }

    for (int i=0; i < RQ_NEWNOTE_MAX; i++) {
        //handle newpress/newrelease requests
        if (s_newRQ_rb.head == s_newRQ_rb.tail) //if fifo empty
            break;
        NewRequest_t rq = dq_newrequest_rb(&s_newRQ_rb);

        if (rq.status)
            newpress(rq.notenum, rq.velocity);
        else
            newrelease(rq.notenum);
    }
    
    if (g_kill_all_voices_flag) {
        g_kill_all_voices_flag = false;
        reset_voices();
    }

    //treat as signed during mixing to handle negative sums
    int32_t *ab = (int32_t *) arg_block;
    //1. clear block
    for (int k=0; k < STEREO_BLOCK_SIZE; k++) 
        ab[k] = 0;

    //2. sum active voices
    for (int j=0;  j< NUM_VOICES; j++) {
        Voice_t *v = &g_v[j];

        //update envelope
        env_update(v);
        if (v->env_state == ENV_STATE_OFF) continue;
        for (int i=0; i<STEREO_BLOCK_SIZE ; i += 2) {
            //do all generation for each sample
            v->phase_acc += v->phase_inc;
            int32_t s = (int32_t)v->osc_table[v->phase_acc >> 24] - 32768; //subtract dc offset; choose only top 8 index bits from phase

            //aduio summing for left channel
            int32_t sample_val = (s * (int32_t)(v->env_level >> 1)) >> 15; //total right-shift = 16  
            ab[i] += sample_val;

            //duplicate into r channel
            ab[i+1] = sample_val;    
        } //if
    }//for
    format_for_pio (arg_block);
} //render_block

void format_for_pio(uint32_t * arr) { //COMPLETE
    //handles scaling for sum, shifting for pio output

    int32_t *s_arr = (int32_t *)arr;

    for (int i=0; i<STEREO_BLOCK_SIZE; i++) { //
        s_arr[i] >>= 4; //shift down to make it fit
        //clamp out of bound values
        if (s_arr[i] > INT16_MAX) s_arr[i] = INT16_MAX;
        else if (s_arr[i] < INT16_MIN) s_arr[i] = INT16_MIN;
        uint32_t shifted = ((uint32_t)s_arr[i]) << 15;
        //format according to i2s_tx.pio: bit 31, 14-0 unused, bits 30-15 hold signed 16-bit sample

        //unsigned shifting
        arr[i] = shifted;
    }
} //format_for_pio

void init_set_priorities(void) { //COMPLETE
    //TODO: measure worst-case MIDI ISR and block generation ISR.
    irq_set_priority(MIDI_IRQ, 0x00); // MIDI is most important
    irq_set_priority(DMA_IRQ,   0x40); //then audio block generation (takes a while)
    irq_set_priority(POT_IRQ,     0xC0); // pot least important
}

void reset_voices () {
    for (int i=0; i < NUM_VOICES; i++)
        g_v[i].env_state = ENV_STATE_OFF;
}
