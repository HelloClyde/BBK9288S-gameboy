/* Bounded hardware measurement through the production window, scheduler and
 * LCD submit path. Checkpoint input is read-only and emulated RAM is discarded. */
#include "../tests/state_digest.h"
#include "checkpoint.h"
#include "benchmark_scenes.h"

#ifndef GB_BENCHMARK_STATE_PATH
#define GB_BENCHMARK_STATE_PATH "A:\\gb9288-goal-states.bin"
#endif

typedef struct {
    uint32_t magic,version,done,error,frames,steps,core_ticks,wall_ticks;
    uint32_t state_digest,image_digest,rendered,cache_misses,clock_before,clock_after;
} UiBenchmarkScene;

enum { UI_BENCH_MESSAGE, UI_BENCH_READY, UI_BENCH_SLEEP, UI_BENCH_WAIT_TYPES };
enum { UI_BENCH_CORE, UI_BENCH_PRESENT, UI_BENCH_WORK_TYPES };
typedef struct { uint32_t calls, units; } UiBenchmarkWait;
typedef struct {
    uint32_t clock_hz,elapsed,phase,due,discarded,max_queued,max_slice,pending;
} UiBenchmarkPacing;

volatile UiBenchmarkScene core_benchmark,warm_benchmarks[2];
volatile uint32_t benchmark_fine_core[3],benchmark_phase_period,benchmark_phase_clamps;
volatile uint32_t benchmark_ui_presented[3],benchmark_ui_submissions[3],benchmark_preload_bytes;
volatile uint32_t benchmark_ui_lcd[3][3];
volatile UiBenchmarkWait benchmark_ui_waits[3][UI_BENCH_WAIT_TYPES];
volatile UiBenchmarkWait benchmark_ui_work[3][UI_BENCH_WORK_TYPES];
volatile UiBenchmarkWait benchmark_ui_message[3][2];
volatile UiBenchmarkPacing benchmark_ui_pacing[3];
#ifdef GB_PACED_LOOKAHEAD
typedef struct {uint32_t frames,forced_presentations;} UiBenchmarkLookahead;
volatile UiBenchmarkLookahead benchmark_ui_lookahead[3];
#endif
#if defined(GB_NATIVE_IDLE_DECODE) && defined(GB_FINE_GAME_CLOCK)
typedef struct {
    uint32_t first_address,last_address,slices,units,max_slice,completed_frame,used_deadline;
} UiBenchmarkPrime;
volatile UiBenchmarkPrime benchmark_ui_prime[3];
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
typedef struct {uint32_t bank,completed_frame;} UiBenchmarkSwitchPrime;
volatile UiBenchmarkSwitchPrime benchmark_ui_switch_prime[3];
#endif
#endif
static IoFile *gb_ui_benchmark_snapshots;
static unsigned gb_ui_benchmark_scene;
static uint32_t gb_ui_benchmark_fine_start,gb_ui_benchmark_ros_start,gb_ui_benchmark_pacing_start;
#ifdef GB_BENCHMARK_FRAME_TIMES
#ifndef GB_BENCHMARK_TIMED_SCENE
#define GB_BENCHMARK_TIMED_SCENE 1
#endif
#if GB_BENCHMARK_TIMED_SCENE<0 || GB_BENCHMARK_TIMED_SCENE>2
#error GB_BENCHMARK_TIMED_SCENE must identify cartridge start, opening or walking
#endif
enum { UI_BENCH_FRAME_TIME_SLOTS=GB_BENCHMARK_TIMED_SCENE==0?GB_BENCHMARK_CART_FRAMES:GB_BENCHMARK_WARM_FRAMES };
static volatile UiBenchmarkScene *gb_ui_benchmark_result(void);
#endif
#if defined(GB_IDLE_VIDEO_PRIME) && defined(GB_FINE_GAME_CLOCK)
typedef struct { uint32_t slices,units,scanned,prepared,max_slice,used_deadline; } UiBenchmarkVideoPrime;
volatile UiBenchmarkVideoPrime benchmark_ui_video_prime[3];
#ifdef GB_BENCHMARK_FRAME_TIMES
volatile uint32_t benchmark_ui_video_prime_frames[UI_BENCH_FRAME_TIME_SLOTS];
volatile uint8_t benchmark_ui_video_prime_keys[UI_BENCH_FRAME_TIME_SLOTS];
#endif
static void gb_ui_benchmark_video_prime(uint32_t elapsed,unsigned available,unsigned scanned,unsigned prepared){
    volatile UiBenchmarkVideoPrime *sample=&benchmark_ui_video_prime[gb_ui_benchmark_scene];
    sample->slices++;
    sample->units+=elapsed;
    sample->scanned+=scanned;
    sample->prepared+=prepared;
    if(elapsed>sample->max_slice)sample->max_slice=elapsed;
    if(elapsed>=available)sample->used_deadline++;
#ifdef GB_BENCHMARK_FRAME_TIMES
    if(gb_ui_benchmark_scene==GB_BENCHMARK_TIMED_SCENE){
        unsigned frame=gb_ui_benchmark_result()->frames;
        if(frame&&frame<=UI_BENCH_FRAME_TIME_SLOTS){
            benchmark_ui_video_prime_frames[frame-1]+=elapsed;
            benchmark_ui_video_prime_keys[frame-1]=(uint8_t)packed_palette_key;
        }
    }
#endif
}
#endif
#if GB_BENCHMARK_WARM_FRAMES>120
enum { UI_BENCH_INTERVAL_FRAMES=120, UI_BENCH_INTERVAL_SLOTS=10 };
typedef struct { uint32_t frames,units,presented,pending,discarded; } UiBenchmarkInterval;
volatile UiBenchmarkInterval benchmark_ui_intervals[2][UI_BENCH_INTERVAL_SLOTS];
static unsigned gb_ui_benchmark_interval,gb_ui_benchmark_interval_end;
#endif
#ifdef GB_BENCHMARK_DETAIL_FRAMES
enum { UI_BENCH_DETAIL_SLOTS=(GB_BENCHMARK_WARM_FRAMES+GB_BENCHMARK_DETAIL_FRAMES-1)/GB_BENCHMARK_DETAIL_FRAMES };
typedef struct {
    uint32_t frames,units,core_units,present_units,presented,pending,discarded;
} UiBenchmarkDetail;
typedef struct {
    uint32_t idle_message,due_message,ready_queue,sleep,prime;
} UiBenchmarkDetailWaits;
volatile const uint32_t benchmark_ui_detail_slots=UI_BENCH_DETAIL_SLOTS;
volatile UiBenchmarkDetail benchmark_ui_detail[UI_BENCH_DETAIL_SLOTS];
volatile UiBenchmarkDetailWaits benchmark_ui_detail_waits[UI_BENCH_DETAIL_SLOTS];
static unsigned gb_ui_benchmark_detail_index,gb_ui_benchmark_detail_end;
#endif
#ifdef GB_BENCHMARK_FRAME_TIMES
typedef struct {
    uint32_t started,completed,presented,core_units;
    uint16_t queued_at_start,queued_at_end;
} UiBenchmarkFrameTime;
volatile const uint32_t benchmark_ui_frame_time_slots=UI_BENCH_FRAME_TIME_SLOTS;
volatile const uint32_t benchmark_ui_frame_time_scene=GB_BENCHMARK_TIMED_SCENE;
volatile UiBenchmarkFrameTime benchmark_ui_frame_times[UI_BENCH_FRAME_TIME_SLOTS];
volatile uint32_t benchmark_ui_frame_clock_hz;
static uint32_t gb_ui_benchmark_frame_origin;

static void gb_ui_benchmark_frame_started(uint32_t tick){
    if(gb_ui_benchmark_scene!=GB_BENCHMARK_TIMED_SCENE)return;
    unsigned frame=gb_ui_benchmark_result()->frames;
    if(frame>=UI_BENCH_FRAME_TIME_SLOTS)return;
    volatile UiBenchmarkFrameTime *sample=&benchmark_ui_frame_times[frame];
    sample->started=tick-gb_ui_benchmark_frame_origin;
    sample->core_units=benchmark_ui_work[GB_BENCHMARK_TIMED_SCENE][UI_BENCH_CORE].units;
    sample->queued_at_start=(uint16_t)pending_frames;
}

static void gb_ui_benchmark_frame_presented(uint32_t tick){
    if(gb_ui_benchmark_scene!=GB_BENCHMARK_TIMED_SCENE)return;
    unsigned frame=gb_ui_benchmark_result()->frames;
#ifdef GB_PACED_LOOKAHEAD
    if(fine_game_clock&&frame_active)frame++;
#endif
    if(frame&&frame<=UI_BENCH_FRAME_TIME_SLOTS)
        benchmark_ui_frame_times[frame-1].presented=tick-gb_ui_benchmark_frame_origin;
}
#endif

static void resume_game(void);

static void gb_ui_benchmark_wait(unsigned kind,uint32_t started){
    volatile UiBenchmarkWait *sample=&benchmark_ui_waits[gb_ui_benchmark_scene][kind];
    sample->calls++;
    sample->units+=gb_phase_tick()-started;
}

static void gb_ui_benchmark_message(uint32_t started,int game_work_due){
    uint32_t elapsed=gb_phase_tick()-started;
    volatile UiBenchmarkWait *total=&benchmark_ui_waits[gb_ui_benchmark_scene][UI_BENCH_MESSAGE];
    volatile UiBenchmarkWait *classified=&benchmark_ui_message[gb_ui_benchmark_scene][game_work_due];
    total->calls++;
    total->units+=elapsed;
    classified->calls++;
    classified->units+=elapsed;
}

static uint32_t gb_ui_benchmark_work(unsigned kind,uint32_t started){
    volatile UiBenchmarkWait *sample=&benchmark_ui_work[gb_ui_benchmark_scene][kind];
    volatile UiBenchmarkPacing *pacing=&benchmark_ui_pacing[gb_ui_benchmark_scene];
    uint32_t finished=gb_phase_tick(),elapsed=finished-started;
    sample->calls++;
    sample->units+=elapsed;
    if(kind==UI_BENCH_CORE&&elapsed>pacing->max_slice)pacing->max_slice=elapsed;
    return finished;
}

static void gb_ui_benchmark_queued(unsigned due,unsigned queued){
    volatile UiBenchmarkPacing *pacing=&benchmark_ui_pacing[gb_ui_benchmark_scene];
    pacing->due+=due;
    if(queued>GB_UI_PENDING_FRAMES)pacing->discarded+=queued-GB_UI_PENDING_FRAMES;
    if(queued>pacing->max_queued)pacing->max_queued=queued;
}

static void gb_ui_benchmark_fail(unsigned error){
    core_benchmark.error=error;
    quit_requested=1;
}

static volatile UiBenchmarkScene *gb_ui_benchmark_result(void){
    return gb_ui_benchmark_scene?warm_benchmarks+gb_ui_benchmark_scene-1:&core_benchmark;
}

static unsigned gb_ui_benchmark_limit_reached(void){
    return gb_ui_benchmark_result()->frames>=(gb_ui_benchmark_scene?GB_BENCHMARK_WARM_FRAMES:GB_BENCHMARK_CART_FRAMES);
}

#ifdef GB_PACED_LOOKAHEAD
static void gb_ui_benchmark_started_ahead(void){
    benchmark_ui_lookahead[gb_ui_benchmark_scene].frames++;
}

static void gb_ui_benchmark_forced_presentation(void){
    benchmark_ui_lookahead[gb_ui_benchmark_scene].forced_presentations++;
}
#endif

#if defined(GB_NATIVE_IDLE_DECODE) && defined(GB_FINE_GAME_CLOCK)
static void gb_ui_benchmark_prime(uint32_t elapsed,unsigned available){
    volatile UiBenchmarkPrime *prime=benchmark_ui_prime+gb_ui_benchmark_scene;
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    volatile UiBenchmarkSwitchPrime *switched=benchmark_ui_switch_prime+gb_ui_benchmark_scene;
    switched->bank=gb_native_prime_bank;
    if(prime->last_address<GB_NATIVE_SWITCH_PRIME_END&&gb_native_prime_address>=GB_NATIVE_SWITCH_PRIME_END)
        switched->completed_frame=gb_ui_benchmark_result()->frames;
#endif
    if(prime->last_address<GB_NATIVE_FIXED_ROM_BYTES&&gb_native_prime_address>=GB_NATIVE_FIXED_ROM_BYTES)
        prime->completed_frame=gb_ui_benchmark_result()->frames;
    prime->last_address=gb_native_prime_address;
    prime->slices++;
    prime->units+=elapsed;
    if(elapsed>prime->max_slice)prime->max_slice=elapsed;
    if(elapsed>=available)prime->used_deadline++;
}
#endif

static void gb_ui_benchmark_prepare_run(void){
    volatile UiBenchmarkScene *result=gb_ui_benchmark_result();
    result->magic=0x47424231;
    result->version=2;
    result->clock_before=*(const volatile uint8_t *)0x40180;
    resume_game();
#if defined(GB_NATIVE_IDLE_DECODE) && defined(GB_FINE_GAME_CLOCK)
    benchmark_ui_prime[gb_ui_benchmark_scene].first_address=gb_native_prime_address;
    benchmark_ui_prime[gb_ui_benchmark_scene].last_address=gb_native_prime_address;
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    benchmark_ui_switch_prime[gb_ui_benchmark_scene].bank=gb_native_prime_bank;
#endif
#endif
    memset((void *)benchmark_ui_work[gb_ui_benchmark_scene],0,sizeof(benchmark_ui_work[0]));
    benchmark_ui_pacing[gb_ui_benchmark_scene].clock_hz=400;
    gb_ui_benchmark_pacing_start=last_clock;
#if GB_BENCHMARK_WARM_FRAMES>120
    gb_ui_benchmark_interval=0;
    gb_ui_benchmark_interval_end=UI_BENCH_INTERVAL_FRAMES;
#endif
#ifdef GB_BENCHMARK_DETAIL_FRAMES
    gb_ui_benchmark_detail_index=0;
    gb_ui_benchmark_detail_end=GB_BENCHMARK_DETAIL_FRAMES;
#endif
#ifdef GB_FINE_GAME_CLOCK
    if(fine_game_clock){
        benchmark_ui_pacing[gb_ui_benchmark_scene].clock_hz=GB_FINE_CLOCK_HZ;
        gb_ui_benchmark_pacing_start=last_game_clock;
    }
#endif
    gb_ui_benchmark_ros_start=*(const volatile uint32_t *)0x02319e08;
    gb_ui_benchmark_fine_start=gb_phase_tick();
#ifdef GB_BENCHMARK_FRAME_TIMES
    if(gb_ui_benchmark_scene==GB_BENCHMARK_TIMED_SCENE){
        gb_ui_benchmark_frame_origin=gb_ui_benchmark_fine_start;
        benchmark_ui_frame_clock_hz=40;
#ifdef GB_PROFILE_FINE_CLOCK
        benchmark_ui_frame_clock_hz*=gb_phase_clock_period;
#endif
#ifdef GB_FINE_GAME_CLOCK
        if(fine_game_clock){
            benchmark_ui_frame_clock_hz=GB_FINE_CLOCK_HZ;
            gb_ui_benchmark_frame_origin=gb_ui_benchmark_pacing_start;
        }
#endif
    }
#endif
}

static void gb_ui_benchmark_start(void){
    core_benchmark.magic=0x47424231;
    core_benchmark.version=2;
    gb_phase_clock_init();
    benchmark_phase_period=gb_phase_clock_period;
    if(!emulator_open("A:\\\xbf\xda\xb4\xfc\xd1\xfd\xb9\xd6\xba\xec.gb")){
        gb_ui_benchmark_fail(1);
        return;
    }
    benchmark_preload_bytes=preloaded_bytes;
    gb_ui_benchmark_snapshots=io_open(GB_BENCHMARK_STATE_PATH,"rb");
    if(!io_valid(gb_ui_benchmark_snapshots)){
        gb_ui_benchmark_fail(3);
        return;
    }
#ifdef GB_BENCHMARK_START_STATE
    if(!checkpoint_read(gb_ui_benchmark_snapshots)){
        gb_ui_benchmark_fail(4);
        return;
    }
#endif
    gb_ui_benchmark_prepare_run();
}

static uint8_t gb_ui_benchmark_keys(void){
    return gb_ui_benchmark_scene==2?benchmark_walk_keys(frame_count):0;
}

static void gb_ui_benchmark_frame(uint32_t finished){
    volatile UiBenchmarkScene *result=gb_ui_benchmark_result();
#ifdef GB_BENCHMARK_FRAME_TIMES
    if(gb_ui_benchmark_scene==GB_BENCHMARK_TIMED_SCENE&&result->frames<UI_BENCH_FRAME_TIME_SLOTS){
        volatile UiBenchmarkFrameTime *sample=&benchmark_ui_frame_times[result->frames];
        sample->completed=finished-gb_ui_benchmark_frame_origin;
        sample->core_units=benchmark_ui_work[GB_BENCHMARK_TIMED_SCENE][UI_BENCH_CORE].units-sample->core_units;
        sample->queued_at_end=(uint16_t)pending_frames;
    }
#else
    (void)finished;
#endif
    result->frames++;
    result->steps+=frame_steps;
}

static void gb_ui_benchmark_progress(void){
    volatile UiBenchmarkScene *result=gb_ui_benchmark_result();
    uint32_t elapsed=*(const volatile uint32_t *)0x02319e08-gb_ui_benchmark_ros_start;
    if(clock_failed||core_fault||elapsed>40*60){
        gb_ui_benchmark_fail(5);
        return;
    }
#if GB_BENCHMARK_WARM_FRAMES>120
    if(gb_ui_benchmark_scene&&result->frames>=gb_ui_benchmark_interval_end&&
            gb_ui_benchmark_interval<UI_BENCH_INTERVAL_SLOTS){
        volatile UiBenchmarkInterval *sample=&benchmark_ui_intervals[gb_ui_benchmark_scene-1][gb_ui_benchmark_interval++];
        sample->frames=result->frames;
        sample->units=gb_phase_tick()-gb_ui_benchmark_fine_start;
        sample->presented=game_present_count;
        sample->pending=pending_frames;
        sample->discarded=benchmark_ui_pacing[gb_ui_benchmark_scene].discarded;
        gb_ui_benchmark_interval_end+=UI_BENCH_INTERVAL_FRAMES;
    }
#endif
#ifdef GB_BENCHMARK_DETAIL_FRAMES
    if(gb_ui_benchmark_scene==1&&gb_ui_benchmark_detail_index<UI_BENCH_DETAIL_SLOTS&&
            (result->frames>=gb_ui_benchmark_detail_end||result->frames==GB_BENCHMARK_WARM_FRAMES)){
        unsigned index=gb_ui_benchmark_detail_index++;
        volatile UiBenchmarkDetail *sample=&benchmark_ui_detail[index];
        sample->frames=result->frames;
        sample->units=gb_phase_tick()-gb_ui_benchmark_fine_start;
        sample->core_units=benchmark_ui_work[1][UI_BENCH_CORE].units;
        sample->present_units=benchmark_ui_work[1][UI_BENCH_PRESENT].units;
        sample->presented=game_present_count;
        sample->pending=pending_frames;
        sample->discarded=benchmark_ui_pacing[1].discarded;
        volatile UiBenchmarkDetailWaits *waits=&benchmark_ui_detail_waits[index];
        waits->idle_message=benchmark_ui_message[1][0].units;
        waits->due_message=benchmark_ui_message[1][1].units;
        waits->ready_queue=benchmark_ui_waits[1][UI_BENCH_READY].units;
        waits->sleep=benchmark_ui_waits[1][UI_BENCH_SLEEP].units;
#if defined(GB_NATIVE_IDLE_DECODE) && defined(GB_FINE_GAME_CLOCK)
        waits->prime=benchmark_ui_prime[1].units;
#endif
        gb_ui_benchmark_detail_end+=GB_BENCHMARK_DETAIL_FRAMES;
    }
#endif
    if(!gb_ui_benchmark_limit_reached())return;
#ifdef GB_PACED_LOOKAHEAD
    if(fine_game_clock&&(frame_ahead||rendered_frame_count!=last_presented_frame))return;
#endif
    benchmark_fine_core[gb_ui_benchmark_scene]=gb_phase_tick()-gb_ui_benchmark_fine_start;
    volatile UiBenchmarkPacing *pacing=&benchmark_ui_pacing[gb_ui_benchmark_scene];
#ifdef GB_FINE_GAME_CLOCK
    pacing->elapsed=(fine_game_clock?last_game_clock:last_clock)-gb_ui_benchmark_pacing_start;
#else
    pacing->elapsed=last_clock-gb_ui_benchmark_pacing_start;
#endif
    pacing->phase=phase;
    pacing->pending=pending_frames;
    result->wall_ticks=result->core_ticks=elapsed;
    result->rendered=rendered_frame_count;
    result->cache_misses=cache_misses;
    result->clock_after=*(const volatile uint8_t *)0x40180;
    benchmark_ui_presented[gb_ui_benchmark_scene]=game_present_count;
    benchmark_ui_submissions[gb_ui_benchmark_scene]=video_submit_count;
    unsigned matched=0;
    while(matched<GB_VIDEO_GAME_BYTES&&LCD_VRAM[matched]==complete_frame[matched])matched++;
    benchmark_ui_lcd[gb_ui_benchmark_scene][0]=LCD_MODE&0x17u;
    benchmark_ui_lcd[gb_ui_benchmark_scene][1]=GB_VIDEO_GAME_BYTES;
    benchmark_ui_lcd[gb_ui_benchmark_scene][2]=matched;
    result->state_digest=state_digest();
    result->image_digest=game_image_digest();
    if(gb_ui_benchmark_scene)result->done=1;
    if(++gb_ui_benchmark_scene==3){
        quit_requested=1;
        return;
    }
    if(!checkpoint_read(gb_ui_benchmark_snapshots)){
        gb_ui_benchmark_fail(4);
        return;
    }
    gb_ui_benchmark_prepare_run();
}

static void gb_ui_benchmark_finish(void){
    if(io_valid(gb_ui_benchmark_snapshots))io_close(gb_ui_benchmark_snapshots);
    benchmark_phase_clamps=gb_phase_clock_clamps;
    core_benchmark.done=1;
}
