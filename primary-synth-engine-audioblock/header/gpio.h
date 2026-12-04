#ifndef GPIO_H
#define GPIO_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>


#define SAMPLE_RATE 40000 //change to 48KHz later

// ---- Bottom Side: Envelope Controls (ADC) ---------------------------
#define MCU0_WAVETABLE_BTN_PIN  39  // Wavetable cycle button

#define MCU0_ATTACK_POT_PIN     40  // ADC0
#define MCU0_ATTACK_POT_ADC     0
#define MCU0_DECAY_POT_PIN      41  // ADC1
#define MCU0_DECAY_POT_ADC      1
#define MCU0_SUSTAIN_POT_PIN    42  // ADC2
#define MCU0_SUSTAIN_POT_ADC    2
#define MCU0_RELEASE_POT_PIN    43  // ADC3
#define MCU0_RELEASE_POT_ADC    3

// ---- Left Side: MIDI Input (UART1) ----------------------------------
#define MCU0_MIDI_UART          uart1
#define MCU0_MIDI_RX_PIN        5   // From optocoupler output
#define MCU0_MIDI_BAUD          31250

// ---- Right Side: Inter-MCU I2S Output (PIO) -------------------------
#define MCU0_I2S_BCLK_PIN       29  // Bit clock
#define MCU0_I2S_LRCLK_PIN      30  // Frame clock
#define MCU0_I2S_DOUT_PIN       31  // Data out

// Initialize pins before starting the UART and PIO peripherals.
void init_GPIO(void);

#endif