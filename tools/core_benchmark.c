/* Whole-window timing avoids per-frame quantization at the native 40 Hz. */
#include "../src/emulator.h"
#include "../tests/state_digest.h"
#include "checkpoint.h"
#include "benchmark_scenes.h"
#ifdef GB_HOST
#include <assert.h>
#endif
typedef struct {
    uint32_t magic,version,done,error,frames,steps,core_ticks,wall_ticks;
    uint32_t state_digest,image_digest,rendered,cache_misses,clock_before,clock_after;
} CoreBenchmark;
volatile CoreBenchmark core_benchmark,warm_benchmarks[2];
volatile uint32_t benchmark_preload_bytes;
#ifdef GB_PROFILE_RENDER_COUNTS
volatile uint32_t benchmark_render_counts[3][10];
#endif
#ifdef GB_PROFILE_HALT_REUSE
volatile uint32_t benchmark_halt_counts[3][3];
#endif
#if defined(PEANUT_GB_NATIVE_CPU) && defined(GB_ENABLE_NATIVE_BLOCKS)
volatile uint32_t benchmark_native_blocks[3][6];
#endif
#ifdef PEANUT_GB_NATIVE_CPU
volatile uint32_t benchmark_native_cpu_stats[3][4],benchmark_native_cpu_mode=2;
volatile uint32_t benchmark_native_decode_stats[3][2];
volatile uint32_t benchmark_native_event_stats[3];
volatile uint32_t benchmark_native_decode_address,benchmark_native_decode_pages;
#endif
#ifdef PEANUT_GB_NATIVE_JIT
volatile uint32_t benchmark_jit_stats[3][4];
#endif
#ifdef GB_PROFILE_PHASES
volatile uint32_t benchmark_phase_ticks[3][5];
volatile uint32_t benchmark_event_counts[3][4];
#endif
#ifdef GB_PROFILE_FINE_CLOCK
volatile uint32_t benchmark_fine_core[3];
volatile uint32_t benchmark_phase_period,benchmark_phase_clamps;
#endif
#ifdef GB_HOST
static uint32_t benchmark_tick(void){return 0;}
static unsigned benchmark_power(void){return 0;}
#else
static uint32_t benchmark_tick(void){return *(const volatile uint32_t *)0x02319e08;}
static unsigned benchmark_power(void){return *(const volatile uint8_t *)0x40180;}
#endif
static void benchmark_run(volatile CoreBenchmark *r,unsigned frames,unsigned walking){
#ifdef GB_PROFILE_HALT_REUSE
    uint32_t halt_before[3];
    memcpy(halt_before,gb_halt_render_counts,sizeof(halt_before));
#endif
#if defined(PEANUT_GB_NATIVE_CPU) && defined(GB_ENABLE_NATIVE_BLOCKS)
    uint32_t block_before[4];
    memcpy(block_before,&gb_native_block_stats,sizeof(block_before));
#endif
#ifdef GB_PROFILE_RENDER_COUNTS
    uint32_t render_before[10];memcpy(render_before,gb_render_counts,sizeof(render_before));
#endif
#ifdef PEANUT_GB_NATIVE_CPU
    uint32_t native_before[4];memcpy(native_before,&gb_native_cpu_stats,sizeof(native_before));
    uint32_t decode_before[2]={gb_native_decode_hits,gb_native_decode_misses};
    uint32_t native_event_before=gb_native_event_calls;
#endif
#ifdef PEANUT_GB_NATIVE_JIT
    uint32_t jit_before[4];memcpy(jit_before,&gb_jit_stats,sizeof(jit_before));
#endif
#ifdef GB_PROFILE_PHASES
    GbPhaseTimes before=gb_phase;
#endif
    unsigned i,start,t,last_yield,yield_ticks=0,render_start=rendered_frame_count,miss_start=cache_misses;
#if defined(GB_PROFILE_FINE_CLOCK) && !defined(GB_HOST)
    unsigned fine_start=gb_phase_tick(),fine_yields=0;
#endif
    memset((void *)r,0,sizeof(*r));r->magic=0x47424231;r->version=2;
    r->clock_before=benchmark_power();start=last_yield=benchmark_tick();
    for(i=0;i<frames;i++){
        unsigned keys=walking?benchmark_walk_keys(i):0;
        if(!emulator_frame((uint8_t)keys)){r->error=2;break;}
        r->frames++;r->steps+=frame_steps;
#ifndef GB_HOST
        tpDL_GUITable->ResetAutoCloseTimer();
        if(benchmark_tick()-last_yield>=4){
#ifdef GB_PROFILE_FINE_CLOCK
            unsigned fine_before=gb_phase_tick();
#endif
            t=benchmark_tick();tpDL_ROS33Table->ros33_dly_tsk(1);
            last_yield=benchmark_tick();yield_ticks+=last_yield-t;
#ifdef GB_PROFILE_FINE_CLOCK
            fine_yields+=gb_phase_tick()-fine_before;
#endif
        }
#endif
    }
    r->wall_ticks=benchmark_tick()-start;r->core_ticks=r->wall_ticks-yield_ticks;
#if defined(GB_PROFILE_FINE_CLOCK) && !defined(GB_HOST)
    benchmark_fine_core[r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2]=gb_phase_tick()-fine_start-fine_yields;
#endif
    r->state_digest=state_digest();r->image_digest=game_image_digest();
    r->rendered=rendered_frame_count-render_start;r->cache_misses=cache_misses-miss_start;
    r->clock_after=benchmark_power();r->done=r==&core_benchmark?0:1;
#ifdef GB_PROFILE_HALT_REUSE
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    for(unsigned field=0;field<3;field++)benchmark_halt_counts[scene][field]=gb_halt_render_counts[field]-halt_before[field];}
#endif
#if defined(PEANUT_GB_NATIVE_CPU) && defined(GB_ENABLE_NATIVE_BLOCKS)
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    const uint32_t *now=(const uint32_t *)&gb_native_block_stats;
    for(unsigned field=0;field<4;field++)benchmark_native_blocks[scene][field]=now[field]-block_before[field];
    benchmark_native_blocks[scene][4]=gb_block_used*2;
    benchmark_native_blocks[scene][5]=gb_block_arena_words*2;}
#endif
#ifdef GB_PROFILE_RENDER_COUNTS
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2,j;
    for(j=0;j<10;j++)benchmark_render_counts[scene][j]=gb_render_counts[j]-render_before[j];}
#endif
#ifdef PEANUT_GB_NATIVE_CPU
    benchmark_native_decode_address=(uint32_t)(uintptr_t)gb_native_decoded;
    benchmark_native_decode_pages=gb_native_decode_mask+1;
#endif
#ifdef PEANUT_GB_NATIVE_CPU
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    benchmark_native_cpu_stats[scene][0]=gb_native_cpu_stats.calls-native_before[0];
    benchmark_native_cpu_stats[scene][1]=gb_native_cpu_stats.instructions-native_before[1];}
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    benchmark_native_cpu_stats[scene][2]=gb_native_cpu_stats.cold_calls-native_before[2];
    benchmark_native_cpu_stats[scene][3]=gb_native_cpu_stats.cold_instructions-native_before[3];}
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    benchmark_native_decode_stats[scene][0]=gb_native_decode_hits-decode_before[0];
    benchmark_native_decode_stats[scene][1]=gb_native_decode_misses-decode_before[1];
    benchmark_native_event_stats[scene]=gb_native_event_calls-native_event_before;}
#endif
#ifdef PEANUT_GB_NATIVE_JIT
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2,j;
    const uint32_t *now=(const uint32_t *)&gb_jit_stats;
    for(j=0;j<4;j++)benchmark_jit_stats[scene][j]=now[j]-jit_before[j];}
#endif
#ifdef GB_PROFILE_PHASES
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    benchmark_phase_ticks[scene][0]=gb_phase.timer-before.timer;
    benchmark_phase_ticks[scene][1]=gb_phase.ppu-before.ppu;
    benchmark_phase_ticks[scene][2]=gb_phase.background-before.background;
    benchmark_phase_ticks[scene][3]=gb_phase.sprites-before.sprites;
    benchmark_phase_ticks[scene][4]=gb_phase.pack-before.pack;}
    {unsigned scene=r==&core_benchmark?0:r==&warm_benchmarks[0]?1:2;
    benchmark_event_counts[scene][0]=gb_phase.timer_calls-before.timer_calls;
    benchmark_event_counts[scene][1]=gb_phase.halt_calls-before.halt_calls;
    benchmark_event_counts[scene][2]=gb_phase.iterations-before.iterations;
    benchmark_event_counts[scene][3]=gb_phase.fast_halts-before.fast_halts;}
#endif
}
#ifdef GB_HOST
int main(int argc,char **argv){
    unsigned i;FILE *f=NULL;assert(argc==3&&emulator_open(argv[1]));
    benchmark_run(&core_benchmark,GB_BENCHMARK_CART_FRAMES,0);f=fopen(argv[2],"rb");assert(f);
    for(i=0;i<2;i++){assert(checkpoint_read(f));benchmark_run(&warm_benchmarks[i],GB_BENCHMARK_WARM_FRAMES,i==1);}
    assert(!fclose(f));
    printf("{\"scenes\":[");
    for(i=0;i<3;i++){
        volatile CoreBenchmark *r=i?&warm_benchmarks[i-1]:&core_benchmark;
        printf("%s{\"frames\":%u,\"steps\":%u,\"state_digest\":%u,\"image_digest\":%u,\"rendered\":%u}",i?",":"",r->frames,r->steps,r->state_digest,r->image_digest,r->rendered);
    }
    printf("]}\n");emulator_close();return 0;
}
#else
#ifndef GB_BENCH_STATES
#define GB_BENCH_STATES "A:\\gb9288-goal-states.bin"
#endif
T_WORD App_Main(void){
    unsigned i;IoFile *f;
    core_benchmark.magic=0x47424231;core_benchmark.version=2;
    if(!emulator_open("A:\\\xbf\xda\xb4\xfc\xd1\xfd\xb9\xd6\xba\xec.gb")){
        core_benchmark.error=1;core_benchmark.done=1;return 0;
    }
    benchmark_preload_bytes=preloaded_bytes;
#ifdef GB_PROFILE_FINE_CLOCK
    gb_phase_clock_init();
    benchmark_phase_period=gb_phase_clock_period;
#endif
    benchmark_run(&core_benchmark,GB_BENCHMARK_CART_FRAMES,0);core_benchmark.done=0;
    f=io_open(GB_BENCH_STATES,"rb");
    if(!io_valid(f))core_benchmark.error=3;
    else{
        for(i=0;i<2;i++){
            if(!checkpoint_read(f)){core_benchmark.error=4;break;}
            benchmark_run(&warm_benchmarks[i],GB_BENCHMARK_WARM_FRAMES,i==1);
            if(warm_benchmarks[i].error){core_benchmark.error=5;break;}
        }
        io_close(f);
    }
#ifdef GB_PROFILE_FINE_CLOCK
    benchmark_phase_clamps=gb_phase_clock_clamps;
#endif
    emulator_close();core_benchmark.done=1;return 0;
}
#include "../src/runtime.c"
#endif
