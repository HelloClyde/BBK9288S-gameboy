#ifndef GB9288_APU_H
#define GB9288_APU_H

/* DMG voices sampled at a fixed rate. Register and divider events are applied
 * on the emulated clock, independently of the LCD and the playback task. */
enum { GB_APU_RATE=8000, GB_APU_DIV_PERIOD=8192, GB_APU_BATCH_MAX=(GB_APU_RATE+511)/512 };

typedef struct {
    uint32_t phase,step;
    uint16_t length,frequency_key;
    int16_t low,high;
    uint8_t volume,envelope,gain,duty;
} GbApuVoice;

typedef struct {
    GbApuVoice voice[4];
    int16_t pulse_level[2][8],wave_digit[16],wave_level[32];
    uint16_t sweep_period,noise;
    uint8_t active,sequence,sweep_ticks,sweep_active,sweep_decreased;
    int32_t dc;
} GbApu;

static unsigned gb_apu_period(const uint8_t *io,unsigned voice){
    unsigned low=0x13+voice*5;
    return io[low]|(io[low+1]&7u)<<8;
}

static void gb_apu_frequency(GbApu *apu,const uint8_t *io,unsigned voice){
    GbApuVoice *v=&apu->voice[voice];
    unsigned frequency=voice==3?io[0x22]:gb_apu_period(io,voice);
    if(v->frequency_key==frequency+1)return;
    v->frequency_key=(uint16_t)(frequency+1);
    if(voice==3){
        unsigned ratio=frequency&7u;
        unsigned clocks=ratio?ratio*16u:8u;
        v->step=((uint32_t)((1ull<<38)/GB_APU_RATE)/clocks)>>(frequency>>4);
    }else{
        uint32_t base=(uint32_t)((1ull<<44)/GB_APU_RATE);
        if(voice==2)base>>=1;
        v->step=(base/(2048-frequency))<<5;
    }
}

static void gb_apu_pulse_levels(GbApu *apu,unsigned channel){
    const GbApuVoice *voice=&apu->voice[channel];
    unsigned duty=voice->duty;
    for(unsigned phase=0;phase<8;phase++,duty<<=1)
        apu->pulse_level[channel][phase]=(duty&0x80u)?voice->high:voice->low;
}

static void gb_apu_levels(GbApu *apu,unsigned channel){
    GbApuVoice *voice=&apu->voice[channel];
    voice->low=(int16_t)(-15*(int)voice->gain);
    voice->high=(int16_t)((2*(int)voice->volume-15)*(int)voice->gain);
    if(channel<2)gb_apu_pulse_levels(apu,channel);
}

static inline void gb_apu_wave_byte(GbApu *apu,unsigned index,unsigned value){
    apu->wave_level[2*index]=apu->wave_digit[value>>4];
    apu->wave_level[2*index+1]=apu->wave_digit[value&15u];
}

static void gb_apu_wave_levels(GbApu *apu,const uint8_t *io){
    unsigned level=(io[0x1c]>>5)&3u;
    for(unsigned i=0;i<16;i++){
        int digit=level?i>>(level-1):0;
        apu->wave_digit[i]=(int16_t)((digit*2-15)*apu->voice[2].gain);
    }
    for(unsigned i=0;i<16;i++)gb_apu_wave_byte(apu,i,io[0x30+i]);
}

static void gb_apu_panning(GbApu *apu,const uint8_t *io){
    unsigned left=((io[0x24]>>4)&7u)+1,right=(io[0x24]&7u)+1,pans=io[0x25];
    for(unsigned voice=0;voice<4;voice++,pans>>=1){
        unsigned gain=((pans&16u)?left:0)+((pans&1u)?right:0);
        if(gain==apu->voice[voice].gain)continue;
        apu->voice[voice].gain=(uint8_t)gain;
        gb_apu_levels(apu,voice);
        if(voice==2)gb_apu_wave_levels(apu,io);
    }
}

static const uint8_t gb_apu_duty[4]={0x01,0x81,0x87,0x7e};

static unsigned gb_apu_sweep(GbApu *apu,uint8_t *io,unsigned update){
    unsigned shift=io[0x10]&7u,period=apu->sweep_period,distance=period>>shift;
    if(io[0x10]&8u){period-=distance;apu->sweep_decreased=1;}
    else period+=distance;
    if(period>=2048){apu->active&=~1u;return 0;}
    if(update){
        apu->sweep_period=(uint16_t)period;
        io[0x13]=(uint8_t)period;
        io[0x14]=(uint8_t)((io[0x14]&0xf8u)|(period>>8));
        gb_apu_frequency(apu,io,0);
    }
    return 1;
}

static void gb_apu_trigger(GbApu *apu,uint8_t *io,unsigned channel){
    unsigned base=0x10+channel*5;
    GbApuVoice *voice=&apu->voice[channel];
    unsigned dac=channel==2?(io[base]&128u):(io[base+2]&0xf8u);
    if(dac)apu->active|=1u<<channel;
    else apu->active&=~(1u<<channel);
    if(!voice->length){
        voice->length=channel==2?256:64;
        if((io[base+4]&64u)&&(apu->sequence&1u))voice->length--;
    }
    voice->volume=io[base+2]>>4;
    voice->envelope=io[base+2]&7u;
    if(channel<2)voice->duty=gb_apu_duty[io[base+1]>>6];
    gb_apu_levels(apu,channel);
    gb_apu_frequency(apu,io,channel);
    if(channel>=2)voice->phase=0;
    if(channel==3)apu->noise=0x7fff;
    if(channel==0){
        unsigned pace=(io[0x10]>>4)&7u;
        apu->sweep_period=(uint16_t)gb_apu_period(io,0);
        apu->sweep_ticks=(uint8_t)(pace?pace:8);
        apu->sweep_active=(uint8_t)(pace||(io[0x10]&7u));
        apu->sweep_decreased=0;
        if(io[0x10]&7u)gb_apu_sweep(apu,io,0);
    }
}

static void gb_apu_reset(GbApu *apu,uint8_t *io){
    memset(apu,0,sizeof(*apu));
    gb_apu_panning(apu,io);
    /* Muted runs keep the last register writes. Restart the voices that
     * have a trigger recorded so enabling sound during play starts at once. */
    if(io[0x26]&128u)for(unsigned channel=0;channel<4;channel++){
        if((io[0x26]&(1u<<channel))||(io[0x14+channel*5]&128u))gb_apu_trigger(apu,io,channel);
    }
}

static unsigned gb_apu_read(const GbApu *apu,const uint8_t *io,unsigned reg){
    static const uint8_t read_mask[23]={
        0x80,0x3f,0,0xff,0xbf, 0xff,0x3f,0,0xff,0xbf,
        0x7f,0xff,0x9f,0xff,0xbf, 0xff,0xff,0,0,0xbf, 0,0,0x70
    };
    if(reg>=0x30)return io[reg];
    if(reg>=0x27)return 255;
    if(reg==0x26)return 0x70u|(io[reg]&128u)|apu->active;
    return io[reg]|read_mask[reg-0x10];
}

static void gb_apu_write(GbApu *apu,uint8_t *io,unsigned reg,unsigned value){
    if(reg>=0x30){
        io[reg]=(uint8_t)value;
        gb_apu_wave_byte(apu,reg-0x30,value);
        return;
    }
    if(reg==0x26){
        if((io[reg]&128u)&&!(value&128u)){
            memset(io+0x10,0,0x16);
            apu->active=apu->sweep_active=0;
            for(unsigned i=0;i<4;i++)apu->voice[i].phase=0;
            gb_apu_panning(apu,io);
        }else if(!(io[reg]&128u)&&(value&128u))apu->sequence=0;
        io[reg]=(uint8_t)(value&128u);
        return;
    }
    if(reg>=0x27)return;
    unsigned powered=io[0x26]&128u;
    if(reg>=0x24){
        if(powered&&io[reg]!=value){io[reg]=(uint8_t)value;gb_apu_panning(apu,io);}
        return;
    }
    unsigned channel=(reg-0x10)/5,part=reg-(0x10+channel*5),old=io[reg];
    GbApuVoice *voice=&apu->voice[channel];
    if(part==1)voice->length=(uint16_t)(channel==2?256-value:64-(value&63u));
    if(!powered)return;
    io[reg]=(uint8_t)value;
    if(part==1&&channel<2){
        unsigned duty=gb_apu_duty[value>>6];
        if(voice->duty!=duty){voice->duty=(uint8_t)duty;gb_apu_pulse_levels(apu,channel);}
    }
    if(reg==0x1c&&old!=value)gb_apu_wave_levels(apu,io);
    if((channel==2&&part==0&&!(value&128u))||(channel!=2&&part==2&&!(value&0xf8u)))
        apu->active&=~(1u<<channel);
    if(reg==0x10&&(old&8u)&&!(value&8u)&&apu->sweep_decreased)apu->active&=~1u;
    if(part==3&&channel!=3)gb_apu_frequency(apu,io,channel);
    if(reg==0x22)gb_apu_frequency(apu,io,3);
    if(part==4){
        if((apu->sequence&1u)&&(value&64u)&&!(old&64u)&&voice->length&&!--voice->length)
            apu->active&=~(1u<<channel);
        if(value&128u)gb_apu_trigger(apu,io,channel);
        else if(channel!=3)gb_apu_frequency(apu,io,channel);
    }
}

static void gb_apu_clock(GbApu *apu,uint8_t *io){
    if(!(io[0x26]&128u))return;
    unsigned stage=apu->sequence;
    apu->sequence=(uint8_t)((stage+1)&7u);
    if(!(stage&1u))for(unsigned i=0;i<4;i++){
        GbApuVoice *voice=&apu->voice[i];
        if((io[0x14+i*5]&64u)&&voice->length&&!--voice->length)apu->active&=~(1u<<i);
    }
    if((stage&3u)==2&&apu->sweep_active&&apu->sweep_ticks&&!--apu->sweep_ticks){
        unsigned pace=(io[0x10]>>4)&7u;
        apu->sweep_ticks=(uint8_t)(pace?pace:8);
        if(pace&&(io[0x10]&7u)&&gb_apu_sweep(apu,io,1))gb_apu_sweep(apu,io,0);
    }
    if(stage==7)for(unsigned i=0;i<4;i++){
        if(i==2||!(apu->active&(1u<<i)))continue;
        GbApuVoice *voice=&apu->voice[i];
        unsigned envelope=io[0x12+i*5];
        if(voice->envelope&&!--voice->envelope&&(envelope&7u)){
            int next=voice->volume+((envelope&8u)?1:-1);
            if((unsigned)next<=15){voice->volume=(uint8_t)next;voice->envelope=envelope&7u;gb_apu_levels(apu,i);}
        }
    }
}

static inline __attribute__((always_inline)) unsigned gb_apu_noise_step(unsigned state,unsigned count,unsigned narrow){
    unsigned mask=(1u<<count)-1,feedback=(state^(state>>1))&mask;
    state=(state>>count)|(feedback<<(15-count));
    if(narrow)state=(state&~(mask<<(7-count)))|(feedback<<(7-count));
    return state;
}

static unsigned gb_apu_noise_advance(unsigned state,unsigned count,unsigned narrow){
    /* Six steps fit in the shorter feedback lane without reusing a new bit. */
    while(count>=6){state=gb_apu_noise_step(state,6,narrow);count-=6;}
    switch(count){
    case 1:return gb_apu_noise_step(state,1,narrow);
    case 2:return gb_apu_noise_step(state,2,narrow);
    case 3:return gb_apu_noise_step(state,3,narrow);
    case 4:return gb_apu_noise_step(state,4,narrow);
    case 5:return gb_apu_noise_step(state,5,narrow);
    default:return state;
    }
}

static inline __attribute__((always_inline)) int gb_apu_tone_level(
        const int16_t *levels,uint32_t phase,unsigned phase_shift){
#ifdef GB_HOST
    return levels[phase>>phase_shift];
#else
    /* C33 shifts at most eight bits per instruction. Rotate the high
     * phase bits straight into the low byte as a halfword offset. */
    unsigned offset=phase;
    __asm__("rl %0, %1" : "+r"(offset) : "i"(33-phase_shift) : "cc");
    offset&=(1u<<(33-phase_shift))-2u;
    return *(const int16_t *)((const uint8_t *)levels+offset);
#endif
}

static inline int16_t gb_apu_filter(int32_t *dc,int mix){
    int sample=mix-(*dc>>9);
    *dc+=sample;
    return (int16_t)(sample*16);
}

static inline __attribute__((always_inline)) void gb_apu_tone_samples(GbApuVoice *voice,
        const int16_t *levels,unsigned phase_shift,int16_t *out,unsigned count,int add,int32_t *dc){
    uint32_t phase=voice->phase,step=voice->step;
    int32_t offset=dc?*dc:0;
    for(unsigned i=0;i<count;i++){
        phase+=step;
        int level=gb_apu_tone_level(levels,phase,phase_shift);
        if(add)level+=out[i];
        out[i]=dc?gb_apu_filter(&offset,level):(int16_t)level;
    }
    voice->phase=phase;
    if(dc)*dc=offset;
}

/* The caller ends each batch at a register write or divider event. Phase
 * increments and output levels stay constant within that batch. */
static void gb_apu_samples(GbApu *apu,const uint8_t *io,int16_t *out,unsigned count){
    unsigned active=apu->active;
    /* Filter in the final voice's pass when it is the wave or noise. */
    if(active==4){gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,0,&apu->dc);return;}
    if(active&1u)gb_apu_tone_samples(&apu->voice[0],apu->pulse_level[0],29,out,count,0,NULL);
    else memset(out,0,count*sizeof(*out));
    if(active&2u)gb_apu_tone_samples(&apu->voice[1],apu->pulse_level[1],29,out,count,1,NULL);
    if(active&4u){
        if(!(active&8u)){
            gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,1,&apu->dc);
            return;
        }
        gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,1,NULL);
    }
    int32_t dc=apu->dc;
    if(active&8u){
        GbApuVoice *voice=&apu->voice[3];
        unsigned phase=voice->phase,step=voice->step,noise=apu->noise,narrow=io[0x22]&8u;
        int low=voice->low,high=voice->high;
        for(unsigned i=0;i<count;i++){
            phase+=step;
            if(phase>=65536u)noise=gb_apu_noise_advance(noise,phase>>16,narrow);
            phase&=65535u;
            out[i]=gb_apu_filter(&dc,out[i]+((noise&1u)?low:high));
        }
        voice->phase=phase;
        apu->noise=(uint16_t)noise;
    }else for(unsigned i=0;i<count;i++)out[i]=gb_apu_filter(&dc,out[i]);
    apu->dc=dc;
}

#endif
