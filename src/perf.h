#ifndef GB9288_PERF_H
#define GB9288_PERF_H
#if defined(GB_PROFILE_PHASES) || defined(GB_PROFILE_FINE_CLOCK)
#ifdef GB_PROFILE_PHASES
#define PEANUT_GB_PERF_PHASES 1
typedef struct {uint32_t timer,ppu,background,sprites,pack,timer_calls,halt_calls,iterations,fast_halts,bg_calls,bg_data_misses,bg_key_misses,bg_map_misses;} GbPhaseTimes;
static GbPhaseTimes gb_phase;
#endif
#if defined(GB_PROFILE_FINE_CLOCK) && !defined(GB_HOST)
static uint32_t gb_phase_clock_period=1,gb_phase_clock_last,gb_phase_clock_clamps;
static void gb_phase_clock_init(void){
    /* Read the running OS timer. Do not change its clock or counter. */
    if(*(const volatile uint8_t *)0x40149==15&&*(const volatile uint16_t *)0x48192==292&&
            *(const volatile uint8_t *)0x40181==0&&*(const volatile uint8_t *)0x40180==0x27){
        gb_phase_clock_period=293;
        gb_phase_clock_last=*(const volatile uint32_t *)0x02319e08*293u+*(const volatile uint16_t *)0x48194;
    }
}
#endif
static uint32_t gb_phase_tick(void){
#ifdef GB_HOST
    return 0;
#else
    uint32_t tick;
    __asm__ volatile("":::"memory");
#ifdef GB_PROFILE_FINE_CLOCK
    if(gb_phase_clock_period>1){
        uint32_t before,after,counter;
        do{before=*(const volatile uint32_t *)0x02319e08;counter=*(const volatile uint16_t *)0x48194;after=*(const volatile uint32_t *)0x02319e08;}while(before!=after);
        tick=after*gb_phase_clock_period+counter;
        /* The hardware counter can roll over just before its ISR updates
         * the OS tick. Hold that short interval until the ISR catches up. */
        if((int32_t)(tick-gb_phase_clock_last)<0){gb_phase_clock_clamps++;return gb_phase_clock_last;}
        gb_phase_clock_last=tick;return tick;
    }
#endif
    tick=*(const volatile uint32_t *)0x02319e08;
    __asm__ volatile("":::"memory");return tick;
#endif
}
#endif
#ifdef GB_PROFILE_PHASES
#define GB_PHASE_START(name) uint32_t name=gb_phase_tick()
#define GB_PHASE_ADD(member,start) (gb_phase.member+=gb_phase_tick()-(start))
#else
#define GB_PHASE_START(name)
#define GB_PHASE_ADD(member,start) ((void)0)
#endif
#endif
