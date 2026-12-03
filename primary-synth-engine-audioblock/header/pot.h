#ifndef POT_H
#define POT_H

#include "voices.h"

//*******************************************************************************
#define POT_ADC_MAX 4095u
#define POT_IRQ TIMER0_IRQ_0
#define ALARM_NUM 0
//microseconds between interrupts
#define POT_PERIOD_US 500


typedef struct {
    uint8_t a_inc;
    uint8_t d_inc;
    uint8_t r_inc;
    uint32_t s_level;
} EnvParams_t;

typedef enum {
    PLAIN_SINE, PLAIN_SAW, PLAIN_TRI, PLAIN_SQU,
    AKWF_BW_SIN, AKWF_BW_SAW, AKWF_BW_TRI, AKWF_BW_SQU,
    AKWF_LINEAR, AKWF_PIANO, AKWF_VIOLIN, AKWF_THEREMIN,
    AKWF_OBOE, AKWF_OVERTONE, AKWF_HVOICE, AKWF_EBASS,
    WTABLE_MODE_COUNT
} WavetableMode_t;

extern volatile EnvParams_t g_env_params;

extern volatile bool g_cycle_wt_flag;

extern const uint16_t *const wavetables[WTABLE_MODE_COUNT];

extern volatile WavetableMode_t wtable_mode;

extern uint8_t cycle_wtable_matrix;

//***********************************************************************
//functions list

//Initialization functions
void init_POT();
uint8_t pot_to_increment(uint16_t reading);
EnvParams_t pot_decode(uint16_t a, uint16_t d, uint16_t s, uint16_t r);
void pot_adc_init(void);
bool debounce_wavetable();
void request_wavetable(WavetableMode_t mode);
void cycle_wavetable();


#endif // POT_H
