#ifndef GB9288_PROFILE_H
#define GB9288_PROFILE_H
/* Optional hardware diagnostics. Production and host builds have no timers
 * in the hot path; the instrumented build stops itself after 30 seconds. */
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
typedef struct {
    uint32_t magic,version,active,start_tick,elapsed_ticks;
    uint32_t frame_calls,frame_ticks,rom_ticks,rom_misses;
    uint32_t pack_ticks,present_ticks,steps,max_frame_ticks,loops;
    uint32_t rendered,presented,submits,clock_error,delay_result,psr;
} GbProfile;
static volatile GbProfile gb_profile,gb_profile_runs[2];
static unsigned profile_stage;
static uint32_t profile_tick(void){
    SYSTIME time;int result=tpDL_ROS33Table->ros33_get_tim(&time);
    if(result){gb_profile.clock_error=(uint32_t)result;return 0;}
    return time.ltime;
}
static void profile_begin(void){
    memset((void *)&gb_profile,0,sizeof(gb_profile));
    gb_profile.magic=0x47504232;gb_profile.version=2;
    gb_profile.active=1;gb_profile.start_tick=profile_tick();
    {unsigned psr;__asm__ volatile("ld.w %0, %%psr":"=r"(psr)::"memory");gb_profile.psr=psr;}
}
#define PROFILE_START(name) uint32_t name=profile_tick()
#define PROFILE_ADD(field,start) (gb_profile.field+=profile_tick()-(start))
#else
#define PROFILE_START(name)
#define PROFILE_ADD(field,start) ((void)0)
#endif
#endif
