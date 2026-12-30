#pragma once
#include <stdint.h>
#define LLFX_FS 8388608
static inline int32_t llfx_audio_sample(float v){ if(v>=LLFX_FS-1)return LLFX_FS-1; if(v<=-LLFX_FS)return -LLFX_FS; return (int32_t)v; }
static inline const uint8_t* llfx_parameter_data(const uint8_t* p){ return p; }
static inline unsigned llfx_bits(const uint8_t *v, unsigned bit, unsigned width){ unsigned w=v[bit/8],s=bit%8+width; if(s>8)w|=(unsigned)v[bit/8+1]<<8; if(s>16)w|=(unsigned)v[bit/8+2]<<16; return (w>>(bit%8))&((1u<<width)-1); }
extern "C" unsigned tb_bpm; unsigned tb_bpm=120;
static inline unsigned llfx_master_bpm(const uint8_t*){ return tb_bpm; }
#include <string.h>
#ifndef HOST_CLOCK
#define HOST_CLOCK
enum { LLFX_BEAT_PHASE=0, LLFX_RETRIG_SEQ=0, LLFX_FOOT_DOWN=1 }; extern "C" unsigned tb_foot; unsigned tb_foot=0; static inline unsigned llfx_foot_held(const uint8_t*,unsigned){return tb_foot;}
extern "C" uint32_t tb_phase; uint32_t tb_phase=0;
static inline uint32_t llfx_clock_word(const uint8_t*, unsigned){ return tb_phase; }
#endif
