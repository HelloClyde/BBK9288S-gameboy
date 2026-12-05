#ifndef GB9288_AUDIO_H
#define GB9288_AUDIO_H
#include "gb_apu.h"

enum {
    GB_AUDIO_QUEUE=2048,
    GB_AUDIO_BLOCK=GB_APU_RATE/40,
    GB_AUDIO_TARGET=4*GB_AUDIO_BLOCK,
    GB_AUDIO_START=7*GB_AUDIO_BLOCK
};

typedef struct {
    GbApu apu;
    uint32_t clocks,rendered;
    unsigned div_phase,sample_phase;
    volatile unsigned head,tail;
    unsigned speed,fraction;
    int16_t queue[GB_AUDIO_QUEUE];
#ifndef GB_HOST
    AUDIOHANDLE handle;
    uint32_t deadline;
    unsigned block_ready,block_sent,signal,pull;
    int16_t block[GB_AUDIO_BLOCK];
#endif
} GbAudio;

static GbAudio *gb_audio;
static int sound_enabled;

static inline int gb9288_audio_enabled(struct gb_s *g){
    return gb_audio&&g==&gb;
}

static inline void gb9288_audio_count(struct gb_s *g,uint_fast32_t clocks){
    if(gb9288_audio_enabled(g))gb_audio->clocks+=(uint32_t)clocks;
}

static __attribute__((noinline)) void gb_audio_render(struct gb_s *g){
    GbAudio *sound=gb_audio;
    uint32_t now=sound->clocks;
#ifdef PEANUT_GB_BATCH_TIMING
    now+=(uint32_t)g->timer_pending;
#endif
    uint32_t elapsed=now-sound->rendered;
    if(!elapsed)return;
    sound->rendered=now;
    unsigned head=sound->head;
    unsigned room=GB_AUDIO_QUEUE-(head-sound->tail);
    while(elapsed){
        unsigned slice=GB_APU_DIV_PERIOD-sound->div_phase;
        if(slice>elapsed)slice=elapsed;
        /* 8000 / 4194304 reduces exactly to 125 / 65536. */
        unsigned units=sound->sample_phase+slice*125u;
        unsigned samples=units>>16;
        sound->sample_phase=units&65535u;
        if(samples){
            unsigned queued=samples<room?samples:room;
            unsigned start=head&(GB_AUDIO_QUEUE-1),first=GB_AUDIO_QUEUE-start;
            if(first>queued)first=queued;
            if(first)gb_apu_samples(&sound->apu,g->hram_io,sound->queue+start,first);
            if(first<queued)gb_apu_samples(&sound->apu,g->hram_io,sound->queue,queued-first);
            if(queued<samples){
                int16_t discard[GB_APU_BATCH_MAX];
                gb_apu_samples(&sound->apu,g->hram_io,discard,samples-queued);
            }
            head+=queued;
            room-=queued;
        }
        sound->div_phase+=slice;
        if(sound->div_phase==GB_APU_DIV_PERIOD){sound->div_phase=0;gb_apu_clock(&sound->apu,g->hram_io);}
        elapsed-=slice;
    }
    /* The game publishes new samples. The audio task owns the read index
     * and may preempt the game while it is writing this buffer. */
    __asm__ volatile("" ::: "memory");
    sound->head=head;
}

static unsigned gb9288_audio_read(struct gb_s *g,unsigned reg){
    /* Only NR52 exposes clocked channel state. Sweep changes frequency bits
     * that read back as ones, and our wave RAM reads return the stored byte. */
    if(reg==0x26)gb_audio_render(g);
    return gb_apu_read(&gb_audio->apu,g->hram_io,reg);
}

static void gb9288_audio_write(struct gb_s *g,unsigned reg,unsigned value){
    gb_audio_render(g);
    gb_apu_write(&gb_audio->apu,g->hram_io,reg,value);
}

static void gb9288_audio_reset_divider(struct gb_s *g){
    gb_audio_render(g);
    if(gb_audio->div_phase&4096u)gb_apu_clock(&gb_audio->apu,g->hram_io);
    gb_audio->div_phase=g->counter.div_count;
}

static void gb_audio_suspend(void){
    if(!gb_audio)return;
#ifndef GB_HOST
    if(gb_audio->handle>0){
        AudioStop(gb_audio->handle);
        AudioClose(gb_audio->handle);
        gb_audio->handle=0;
    }
    gb_audio->pull=0;
    gb_audio->block_sent=0;
    gb_audio->block_ready=0;
#endif
    gb_audio->speed=256;
    gb_audio->fraction=0;
    gb_audio->tail=gb_audio->head;
}

static int gb_audio_prepare(void){
    if(!sound_enabled||gb_audio)return 1;
#ifdef GB_HOST
    GbAudio *sound=malloc(sizeof(*sound));
#else
    GbAudio *sound=bb9288_malloc(sizeof(*sound));
#endif
    if(!sound||sound==(void *)(intptr_t)-1)return 0;
#ifdef PEANUT_GB_BATCH_TIMING
    __gb_sync_timers(&gb);
#endif
    memset(sound,0,sizeof(*sound));
    sound->div_phase=((gb.hram_io[IO_DIV]&31u)<<8)|gb.counter.div_count;
    gb_apu_reset(&sound->apu,gb.hram_io);
    sound->speed=256;
    gb_audio=sound;
    return 1;
}

static void gb_audio_release(void){
    if(!gb_audio)return;
    gb_audio_suspend();
#ifdef GB_HOST
    free(gb_audio);
#else
    bb9288_free(gb_audio);
#endif
    gb_audio=NULL;
}

static volatile struct {
    uint32_t writes,bytes,signal_blocks,underrun_samples,max_write,write_units,callbacks;
} gb_audio_stats;

/* Match playback to the emulation rate while retaining some queued sound
 * for uneven frame times. One consumer runs at a time. */
static unsigned gb_audio_fill(GbAudio *sound,int16_t *out,unsigned count){
    unsigned head=sound->head,cursor=sound->tail;
    __asm__ volatile("" ::: "memory");
    unsigned available=head-cursor,step=sound->speed;
    if(available<GB_AUDIO_TARGET-160&&step>64)step-=4;
    if(available>GB_AUDIO_TARGET+160&&step<272)step+=4;
    sound->speed=step;
    if(!available){
        memset(out,0,count*sizeof(*out));
        gb_audio_stats.underrun_samples+=count;
        return 0;
    }
    unsigned phase=sound->fraction,signal=0,limit=available<<8;
    /* A slow frame can leave less source audio than this request needs.
     * Stretch that audio across the request and retain an interpolation point. */
    if(phase+count*step>=limit)step=(limit-1-phase)/count;
    unsigned start=cursor&(GB_AUDIO_QUEUE-1),end=(phase+count*step)>>8;
    if(end+1<available&&start+end+1<GB_AUDIO_QUEUE){
        const int16_t *span=sound->queue+start;
        for(unsigned i=0;i<count;i++){
            unsigned index=phase>>8;
            int sample=span[index],next=span[index+1];
            sample+=((next-sample)*(int)(phase&255u))>>8;
            phase+=step;
            out[i]=(int16_t)sample;
            signal|=(unsigned)sample;
        }
        cursor+=phase>>8;
        phase&=255u;
    }else{
        /* The buffer wraps or the last sample has no interpolation partner. */
        for(unsigned i=0;i<count;i++){
            int sample=sound->queue[cursor&(GB_AUDIO_QUEUE-1)];
            if(phase&&head-cursor>1){
                int next=sound->queue[(cursor+1)&(GB_AUDIO_QUEUE-1)];
                sample+=((next-sample)*(int)phase)>>8;
            }
            phase+=step;
            cursor+=phase>>8;
            phase&=255u;
            out[i]=(int16_t)sample;
            signal|=(unsigned)sample;
        }
    }
    __asm__ volatile("" ::: "memory");
    sound->tail=cursor;
    sound->fraction=phase;
    return signal;
}

#ifndef GB_HOST
static long gb_audio_request(void *buffer,long length){
    GbAudio *sound=gb_audio;
    unsigned bytes=sizeof(sound->block);
    if(length<=0||!sound)return 0;
    if((unsigned long)length<bytes)bytes=(unsigned)length&~1u;
    if(!bytes)return 0;
    if(gb_audio_fill(sound,buffer,bytes/2))gb_audio_stats.signal_blocks++;
    gb_audio_stats.callbacks++;
    gb_audio_stats.bytes+=bytes;
    return bytes;
}

static __attribute__((noinline)) int gb_audio_service(void){
    GbAudio *sound=gb_audio;
    if(!sound||sound->pull)return 1;
    if(!sound->handle){
        if(sound->head-sound->tail<GB_AUDIO_START)return 1;
        if(!tpDL_AudioTable||!tpDL_AudioTable->Open||
                !tpDL_AudioTable->Stop||!tpDL_AudioTable->Close)return 0;
        AUDIOOPENPARAM open={0};
        /* The firmware's mixer stream builds the PCM header and calls us
         * from its audio task as the board decoder needs more input. */
        open.Type=AOT_MIX;open.Mode=AOM_PLAYBACK;open.SamplingRate=GB_APU_RATE;
        open.DataReqProc=gb_audio_request;
        AUDIOHANDLE handle=AudioOpen(&open);
        if(handle>0){sound->handle=handle;sound->pull=1;return 1;}
        if(!tpDL_AudioTable->Write)return 0;
        open.Type=AOT_PCM;open.Mode=AOM_PLAYBACK|AOM_MEMORY;open.SamplingRate=GB_APU_RATE;
        open.DataReqProc=NULL;
        handle=AudioOpen(&open);
        if(handle<=0)return 0;
        sound->handle=handle;
        sound->deadline=gb_phase_tick();
    }
    uint32_t now=gb_phase_tick(),period=gb_phase_clock_period;
    if((int32_t)(now-sound->deadline)<0)return 1;
    if(!sound->block_ready){
        sound->signal=gb_audio_fill(sound,sound->block,GB_AUDIO_BLOCK);
        sound->block_ready=1;
    }
    unsigned remaining=sizeof(sound->block)-sound->block_sent;
    uint32_t start=gb_phase_tick();
    long bytes=AudioWrite(sound->handle,(const uint8_t *)sound->block+sound->block_sent,remaining);
    uint32_t finished=gb_phase_tick(),elapsed=finished-start;
    gb_audio_stats.writes++;
    gb_audio_stats.write_units+=elapsed;
    if(elapsed>gb_audio_stats.max_write)gb_audio_stats.max_write=elapsed;
    if(bytes<0||(unsigned long)bytes>remaining)return 0;
    gb_audio_stats.bytes+=(uint32_t)bytes;
    sound->block_sent+=(unsigned)bytes;
    if((unsigned)bytes==remaining){
        if(sound->signal)gb_audio_stats.signal_blocks++;
        sound->block_sent=0;
        sound->block_ready=0;
        sound->deadline+=period;
        if((int32_t)(finished-sound->deadline)>(int32_t)period)sound->deadline=finished;
    }else if(!bytes)sound->deadline=finished+period;
    return 1;
}
#endif

#endif
