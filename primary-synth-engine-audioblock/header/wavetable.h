#ifndef WAVETABLE_H
#define WAVETABLE_H

#include <stdint.h>



#include "AKWF-c/AKWF_bw_sin/AKWF_sin_0001.h"
#include "AKWF-c/AKWF_bw_saw/AKWF_saw_0001.h"
#include "AKWF-c/AKWF_bw_tri/AKWF_tri_0001.h"
#include "AKWF-c/AKWF_bw_squ/AKWF_squ_0001.h"
#include "AKWF-c/AKWF_linear/AKWF_linear_0001.h"
#include "AKWF-c/AKWF_piano/AKWF_piano_0001.h"
#include "AKWF-c/AKWF_violin/AKWF_violin_0001.h"
#include "AKWF-c/AKWF_theremin/AKWF_theremin_0001.h"
#include "AKWF-c/AKWF_oboe/AKWF_oboe_0001.h"
#include "AKWF-c/AKWF_overtone/AKWF_overtone_0001.h"
#include "AKWF-c/AKWF_hvoice/AKWF_hvoice_0001.h"
#include "AKWF-c/AKWF_ebass/AKWF_ebass_0001.h"

extern const uint16_t PLAIN_sin[256];
extern const uint16_t PLAIN_saw[256];
extern const uint16_t PLAIN_tri[256];
extern const uint16_t PLAIN_squ[256];
#endif