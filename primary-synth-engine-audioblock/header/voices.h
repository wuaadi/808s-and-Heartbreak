#ifndef VOICES_H
#define VOICES_H

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "pico/stdlib.h"

//******************************************** */


#define ENV_WAVETABLE_SIZE 256
#define NUM_VOICES 16 //size of voice array
#define AUDIOBLOCK_SIZE 64
#define STEREO_BLOCK_SIZE 2*AUDIOBLOCK_SIZE

#define AKWF_WAVETABLE_SIZE 256

#define DMA_CHANNEL 0
#define DMA_IRQ DMA_IRQ_0 

//*************************************************
//Envelope
typedef enum {
  ENV_STATE_OFF,
  ENV_STATE_ATTACK,
  ENV_STATE_DECAY,
  ENV_STATE_SUSTAIN,
  ENV_STATE_RELEASE
} EnvState_t;
//***************************************************** */

typedef struct {
    //
    bool pressed;
    //osc wavetable
    const uint16_t *osc_table;
    uint8_t notenum;
    //osc params
    uint32_t phase_acc;
    uint32_t phase_inc;
    uint8_t velocity;
    //envelope parameters
    uint32_t env_idx;
    uint8_t a_inc, d_inc, r_inc;
    uint32_t s_level;
    //more envelope stuff
    EnvState_t env_state;
    uint16_t env_level;
    uint16_t env_amp_latch;
    //voice stealing
    uint32_t age;
    
} Voice_t;

extern Voice_t g_v [NUM_VOICES];
extern uint32_t g_block_A [2*AUDIOBLOCK_SIZE];
extern uint32_t g_block_B [2*AUDIOBLOCK_SIZE];
extern uint32_t * g_block_CPU; //the block that is currently being generated
extern uint32_t * g_block_I2S; //the block that is currently being processed by I2S/DMA
extern uint32_t g_MIDInote_to_phase [128];

/************************************************ */
//ISR Declarations
void ISR_audioblock();
void ISR_midi ();
void ISR_pot(void);

//************************************************** */
//audio.c function declarations
void init_audioblocks();
void swap_audioblocks();
void init_dma();
void init_AUDIO();

//*************************************************
extern const uint16_t env_a_table[256];
extern const uint16_t env_dr_table[256];
//***************************************************** */

#endif