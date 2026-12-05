#ifndef GB9288_TIMING_H
#define GB9288_TIMING_H
#include <stdint.h>
enum { GB_PHASE_PER_FRAME=400*70224, GB_MAX_CATCHUP=2 };

/* Preserve the fractional phase across wakeups. Limit stalls and catch-up. */
static inline unsigned gb_advance_frame_phase(uint32_t *phase,uint32_t elapsed,
        uint32_t max_elapsed,uint32_t per_tick,uint32_t per_frame){
    unsigned frames=0;
    if(elapsed>max_elapsed)elapsed=max_elapsed;
    *phase+=elapsed*per_tick;
    if(*phase>4u*per_frame)*phase=4u*per_frame;
    while(*phase>=per_frame&&frames<GB_MAX_CATCHUP){
        *phase-=per_frame;frames++;
    }
    return frames;
}

/* 400 normalized ticks/sec, each GB frame takes 70224 clocks at 4194304 Hz. */
static inline unsigned gb_frames_due(uint32_t *phase,uint32_t elapsed){
    return gb_advance_frame_phase(phase,elapsed,80,4194304u,GB_PHASE_PER_FRAME);
}

#ifdef GB_ENABLE_FINE_PACING
/* 40 Timer 2 periods/sec, 293 counts each. Reduce the ratio by 128 so
 * bounded deltas and catch-up phase fit in a single 32-bit word. */
enum { GB_FINE_CLOCK_HZ=40*293, GB_FINE_PHASE_PER_FRAME=GB_FINE_CLOCK_HZ*70224/128,
       GB_FINE_PHASE_PER_TICK=4194304/128 };
static inline unsigned gb_fine_frames_due(uint32_t *phase,uint32_t elapsed){
    return gb_advance_frame_phase(phase,elapsed,GB_FINE_CLOCK_HZ/5,GB_FINE_PHASE_PER_TICK,GB_FINE_PHASE_PER_FRAME);
}

static inline unsigned gb_fine_ticks_left(uint32_t phase,uint32_t elapsed){
    if(phase>=GB_FINE_PHASE_PER_FRAME)return 0;
    unsigned ticks=(GB_FINE_PHASE_PER_FRAME-phase)/GB_FINE_PHASE_PER_TICK;
    return ticks>elapsed?ticks-elapsed:0;
}
#endif
#endif
