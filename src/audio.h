#ifndef GB9288_AUDIO_H
#define GB9288_AUDIO_H
#include "gb_apu.h"

enum {
    GB_AUDIO_QUEUE=2048,
    GB_AUDIO_BLOCK=GB_APU_RATE/40,
    GB_AUDIO_START=7*GB_AUDIO_BLOCK
};

typedef struct {
    GbApu apu;
    uint32_t clocks,rendered;
    unsigned div_phase,sample_phase;
    volatile unsigned head,tail;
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

static __attribute__((noinline)) void gb_audio_render_at(struct gb_s *g,uint32_t now){
    GbAudio *sound=gb_audio;
    uint32_t elapsed=now-sound->rendered;
    if(!elapsed)return;
    sound->rendered=now;
    if(elapsed<GB_APU_DIV_PERIOD-sound->div_phase){
        unsigned units=sound->sample_phase+elapsed*125u;
        if(units<65536u){
            sound->div_phase+=elapsed;
            sound->sample_phase=units;
            return;
        }
    }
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

static inline uint32_t gb_audio_time(const struct gb_s *g){
#ifdef PEANUT_GB_BATCH_TIMING
    return gb_audio->clocks+(uint32_t)g->timer_pending;
#else
    (void)g;
    return gb_audio->clocks;
#endif
}

static void gb_audio_render(struct gb_s *g){
    gb_audio_render_at(g,gb_audio_time(g));
}

static unsigned gb9288_audio_read(struct gb_s *g,unsigned reg){
    /* Only NR52 exposes clocked channel state. Sweep changes frequency bits
     * that read back as ones, and our wave RAM reads return the stored byte. */
    if(reg==0x26)gb_audio_render(g);
    return gb_apu_read(&gb_audio->apu,g->hram_io,reg);
}

/* Some APU writes leave the generated signal exactly as it was.
 * The sample clock can advance at the next sound event or frame boundary. */
static void gb_audio_write_at(struct gb_s *g,unsigned reg,unsigned value,uint32_t time){
    unsigned power=g->hram_io[0x26]&128u;
    if(reg>=0x24){
        if(reg<0x26&&(!power||g->hram_io[reg]==value))return;
        if(reg==0x26&&power==(value&128u)){g->hram_io[0x26]=(uint8_t)power;return;}
        if((reg>=0x27&&reg<0x30)||(reg>=0x30&&g->hram_io[reg]==value))return;
    }else if(!power&&reg!=0x11&&reg!=0x16&&reg!=0x1b&&reg!=0x20)return;
    gb_audio_render_at(g,time);
    gb_apu_write(&gb_audio->apu,g->hram_io,reg,value);
}

static void gb9288_audio_write(struct gb_s *g,unsigned reg,unsigned value){
    gb_audio_write_at(g,reg,value,gb_audio_time(g));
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

static unsigned gb_audio_copy(int16_t *out,const int16_t *source,unsigned count){
    unsigned signal=0;
    if(count>=2&&!(((uintptr_t)out|(uintptr_t)source)&3u)){
        typedef uint32_t PcmPair __attribute__((__may_alias__));
        PcmPair *destination=(PcmPair *)out;
        const PcmPair *input=(const PcmPair *)source;
        for(unsigned pairs=count/2;pairs;pairs--){
            uint32_t pair=*input++;
            *destination++=pair;
            signal|=pair;
        }
        out=(int16_t *)destination;
        source=(const int16_t *)input;
        count&=1u;
    }
    while(count--){
        int16_t sample=*source++;
        *out++=sample;
        signal|=(uint16_t)sample;
    }
    return signal;
}

/* Keep the source sample rate. Hold a partial block for the next request
 * and supply silence in the current block while the emulator catches up. */
static unsigned gb_audio_fill(GbAudio *sound,int16_t *out,unsigned count){
    unsigned head=sound->head,cursor=sound->tail;
    __asm__ volatile("" ::: "memory");
    if(head-cursor<count){
        memset(out,0,count*sizeof(*out));
        gb_audio_stats.underrun_samples+=count;
        return 0;
    }
    unsigned start=cursor&(GB_AUDIO_QUEUE-1),first=GB_AUDIO_QUEUE-start;
    if(first>count)first=count;
    unsigned signal=gb_audio_copy(out,sound->queue+start,first);
    if(first<count)signal|=gb_audio_copy(out+first,sound->queue,count-first);
    __asm__ volatile("" ::: "memory");
    sound->tail=cursor+count;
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
