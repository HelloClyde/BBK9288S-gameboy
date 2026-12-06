#define GB_HOST 1
#define GB_ENABLE_AUDIO 1
#include "../src/emulator.h"
#include <assert.h>

static void test_voices(void){
    for(unsigned channel=0;channel<4;channel++){
        uint8_t io[256]={0};
        GbApu apu;
        gb_apu_reset(&apu,io);
        gb_apu_write(&apu,io,0x26,0x80);
        gb_apu_write(&apu,io,0x24,0x77);
        gb_apu_write(&apu,io,0x25,0x11u<<channel);
        unsigned base=0x10+channel*5;
        gb_apu_write(&apu,io,base,0x80);
        gb_apu_write(&apu,io,base+1,0x80);
        gb_apu_write(&apu,io,base+2,channel==2?0x20:0xf0);
        gb_apu_write(&apu,io,base+3,channel==3?0x34:0xd6);
        if(channel==2)for(unsigned i=0;i<16;i++)gb_apu_write(&apu,io,0x30+i,0xf0);
        gb_apu_write(&apu,io,base+4,0x86);
        assert((gb_apu_read(&apu,io,0x26)&15u)==1u<<channel);
        int low=0,high=0;
        for(unsigned i=0;i<512;i++){
            int16_t sample;
            gb_apu_samples(&apu,io,&sample,1);
            if(sample<low)low=sample;
            if(sample>high)high=sample;
        }
        assert(low<-1000&&high>1000);
        gb_apu_write(&apu,io,0x26,0);
        assert(gb_apu_read(&apu,io,0x26)==0x70);
        assert(io[0x24]==0 && io[0x25]==0 && (channel!=2||io[0x30]==0xf0));
    }
}

static int16_t reference_sample(GbApu *apu,const uint8_t *io){
    int mix=0;
    for(unsigned channel=0;channel<4;channel++){
        if(!(apu->active&(1u<<channel)))continue;
        GbApuVoice *voice=&apu->voice[channel];
        voice->phase+=voice->step;
        if(channel<2){
            unsigned bit=0x80u>>(voice->phase>>29);
            mix+=(voice->duty&bit)?voice->high:voice->low;
        }else if(channel==2){
            unsigned position=voice->phase>>27,value=io[0x30+(position>>1)];
            unsigned digit=(position&1u)?value&15u:value>>4,level=(io[0x1c]>>5)&3u;
            mix+=((int)(level?digit>>(level-1):0)*2-15)*voice->gain;
        }else{
            apu->noise=(uint16_t)gb_apu_noise_advance(apu->noise,voice->phase>>16,io[0x22]&8u);
            voice->phase&=65535u;
            mix+=(apu->noise&1u)?voice->low:voice->high;
        }
    }
    int sample=mix-(apu->dc>>9);
    apu->dc+=sample;
    return (int16_t)(sample*16);
}

static void test_mixed_batches(void){
    uint8_t io[256]={0};
    GbApu apu;
    gb_apu_reset(&apu,io);
    gb_apu_write(&apu,io,0x26,0x80);
    gb_apu_write(&apu,io,0x25,255);
    for(unsigned channel=0;channel<4;channel++){
        unsigned base=0x10+channel*5;
        gb_apu_write(&apu,io,base,0x80);
        gb_apu_write(&apu,io,base+2,channel==2?0x20:0xa9);
        gb_apu_write(&apu,io,base+3,0xcb);
        gb_apu_write(&apu,io,base+4,0x86);
    }
    for(unsigned run=0;run<256;run++){
        gb_apu_write(&apu,io,0x24,run&0x77);
        gb_apu_write(&apu,io,0x11,run&0xc0);
        gb_apu_write(&apu,io,0x16,(run&3u)<<6);
        gb_apu_write(&apu,io,0x1c,(run&3u)<<5);
        gb_apu_write(&apu,io,0x22,run);
        gb_apu_write(&apu,io,0x30+(run&15u),run);
        apu.active=(uint8_t)(run>>4);
        gb_apu_clock(&apu,io);
        unsigned count=1+run%GB_APU_BATCH_MAX;
        for(unsigned constant=0;constant<2;constant++){
            GbApu mixed=apu;
            if(constant){
                mixed.voice[3].volume=0;gb_apu_levels(&mixed,3);
                mixed.voice[run&1u].volume=0;gb_apu_levels(&mixed,run&1u);
            }
            GbApu reference=mixed;
            int16_t output[GB_APU_BATCH_MAX];
            gb_apu_samples(&mixed,io,output,count);
            for(unsigned i=0;i<count;i++)assert(output[i]==reference_sample(&reference,io));
            assert(mixed.dc==reference.dc&&mixed.noise==reference.noise);
            for(unsigned channel=0;channel<4;channel++)assert(mixed.voice[channel].phase==reference.voice[channel].phase);
            if(!constant)apu=mixed;
        }
    }
}

static void test_noise(void){
    for(unsigned narrow=0;narrow<2;narrow++)for(unsigned initial=1;initial<32768;initial+=379){
        unsigned state=initial;
        for(unsigned count=0;count<=72;count++){
            assert(gb_apu_noise_advance(initial,count,narrow)==state);
            if(!narrow)assert(gb_apu_noise_wide_advance(initial,count)==state);
            unsigned bit=(state^(state>>1))&1u;
            state=(state>>1)|(bit<<14);
            if(narrow)state=(state&~64u)|(bit<<6);
        }
    }
}

static void test_fixed_rate_playback(void){
    const unsigned tails[]={12,13,GB_AUDIO_QUEUE-8,UINT32_MAX-99};
    for(unsigned pass=0;pass<sizeof(tails)/sizeof(tails[0]);pass++){
        GbAudio sound={0};
        int16_t output[GB_AUDIO_BLOCK];
        sound.tail=tails[pass];
        sound.head=sound.tail+GB_AUDIO_BLOCK-1;
        for(unsigned i=0;i<GB_AUDIO_BLOCK;i++)
            sound.queue[(sound.tail+i)&(GB_AUDIO_QUEUE-1)]=(int16_t)(-650+(int)i*16);
        unsigned underruns=gb_audio_stats.underrun_samples;
        assert(!gb_audio_fill(&sound,output,GB_AUDIO_BLOCK));
        for(unsigned i=0;i<GB_AUDIO_BLOCK;i++)assert(output[i]==0);
        assert(sound.tail==tails[pass]);
        assert(gb_audio_stats.underrun_samples==underruns+GB_AUDIO_BLOCK);

        sound.head++;
        assert(gb_audio_fill(&sound,output,GB_AUDIO_BLOCK));
        for(unsigned i=0;i<GB_AUDIO_BLOCK;i++)assert(output[i]==-650+(int)i*16);
        assert(sound.tail==sound.head);
        assert(gb_audio_stats.underrun_samples==underruns+GB_AUDIO_BLOCK);
    }
}

static void test_slow_playback(void){
    GbAudio sound={0};
    int16_t output[GB_AUDIO_BLOCK];
    sound.head=GB_AUDIO_QUEUE-8;
    sound.tail=sound.head;
    unsigned underruns=gb_audio_stats.underrun_samples;
    unsigned silence=0;
    for(unsigned block=0;block<80;block++){
        unsigned limit=sound.head+GB_AUDIO_BLOCK/3;
        while(sound.head!=limit){
            sound.queue[sound.head&(GB_AUDIO_QUEUE-1)]=(int16_t)(1000+(sound.head&255));
            sound.head++;
        }
        unsigned tail=sound.tail;
        unsigned available=sound.head-tail;
        unsigned signal=gb_audio_fill(&sound,output,GB_AUDIO_BLOCK);
        if(available>=GB_AUDIO_BLOCK){
            assert(signal&&sound.tail==tail+GB_AUDIO_BLOCK);
            for(unsigned i=0;i<GB_AUDIO_BLOCK;i++)assert(output[i]==1000+(int)((tail+i)&255));
        }else{
            assert(!signal&&sound.tail==tail);
            for(unsigned i=0;i<GB_AUDIO_BLOCK;i++)assert(output[i]==0);
            silence+=GB_AUDIO_BLOCK;
        }
        assert(sound.head-sound.tail<GB_AUDIO_BLOCK);
    }
    assert(silence>0&&gb_audio_stats.underrun_samples==underruns+silence);
    sound.tail=sound.head;
    assert(!gb_audio_fill(&sound,output,GB_AUDIO_BLOCK));
    assert(gb_audio_stats.underrun_samples==underruns+silence+GB_AUDIO_BLOCK);
    for(unsigned i=0;i<GB_AUDIO_BLOCK;i++)assert(output[i]==0);
}

int main(void){
    test_voices();test_noise();test_mixed_batches();test_fixed_rate_playback();test_slow_playback();
    assert(!sound_enabled&&!gb_audio&&emulator_open(NULL)&&!gb_audio);
    assert(emulator_set_sound(1)&&gb_audio);
    __gb_write(&gb,0xff26,0);
    __gb_write(&gb,0xff26,0x80);
    __gb_write(&gb,0xff11,0xbf);
    __gb_write(&gb,0xff12,0xf0);
    __gb_write(&gb,0xff13,0xd6);
    __gb_write(&gb,0xff14,0xc6);
    assert((__gb_read(&gb,0xff26)&1u)!=0);

    unsigned initial=gb_audio->head;
    gb_audio->div_phase=0;
    gb_audio->apu.sequence=0;
    __gb_advance_timers(&gb,GB_APU_DIV_PERIOD);
    assert((__gb_read(&gb,0xff26)&1u)==0);
    assert(gb_audio->head-initial==15||gb_audio->head-initial==16);
    gb_audio->div_phase=4096;
    gb_audio->apu.sequence=2;
    __gb_write(&gb,0xff04,0);
    assert(gb_audio->apu.sequence==3&&gb_audio->div_phase<256);

    initial=gb_audio->head;
    gb_audio->sample_phase=0;
    for(unsigned i=0;i<16;i++){
        gb9288_audio_count(&gb,4194304/16);
        gb_audio_render(&gb);
        gb_audio->tail=gb_audio->head;
    }
    assert(gb_audio->head-initial==GB_APU_RATE);
    gb9288_audio_count(&gb,4194304);
    gb_audio_render(&gb);
    assert(gb_audio->head-gb_audio->tail==GB_AUDIO_QUEUE);
    unsigned full_head=gb_audio->head,full_tail=gb_audio->tail;
    int16_t first=gb_audio->queue[full_tail&(GB_AUDIO_QUEUE-1)];
    gb9288_audio_count(&gb,GB_APU_DIV_PERIOD);
    gb_audio_render(&gb);
    assert(gb_audio->head==full_head&&gb_audio->tail==full_tail);
    assert(gb_audio->queue[full_tail&(GB_AUDIO_QUEUE-1)]==first);
    gb_audio_suspend();
    assert(gb_audio->head==gb_audio->tail);
    assert(emulator_set_sound(0)&&!gb_audio&&emulator_frame(0));
    emulator_close();
    puts("PASS: default mute, all four APU voices, divider clocks, PCM rate, queue and live audio toggle");
    return 0;
}
