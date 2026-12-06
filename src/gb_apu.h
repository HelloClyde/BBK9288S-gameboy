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
#ifdef GB_ENABLE_APU_LEVEL_CACHE
    /* Derived from the voice levels. This byte occupies snapshot padding. */
    uint8_t varying;
#endif
    int32_t dc;
} GbApu;

#if defined(GB_ENABLE_NATIVE_APU_MIX) && !defined(GB_HOST)
/* Both kernels keep the tone phases and DC filter resident in C33 registers. */
_Static_assert(sizeof(GbApuVoice)==20&&offsetof(GbApuVoice,step)==4&&
    offsetof(GbApuVoice,low)==12&&offsetof(GbApuVoice,high)==14&&
    offsetof(GbApu,pulse_level)==80&&offsetof(GbApu,wave_level)==144&&
    offsetof(GbApu,noise)==210&&offsetof(GbApu,dc)==220,"C33 mixer layout");
extern void gb_apu_three_native(GbApu *,int16_t *,unsigned);
extern void gb_apu_four_native(GbApu *,int16_t *,unsigned);
__asm__(
    ".text\n"
    ".balign 4\n"
    ".globl gb_apu_three_native\n"
    ".type gb_apu_three_native,@function\n"
    "gb_apu_three_native:\n"
    "pushn %r3\n"
    "ld.w %r0, %r6\n"
    "ld.w %r1, [%r0]\n"
    "ext 20\n"
    "ld.w %r2, [%r0]\n"
    "ext 40\n"
    "ld.w %r3, [%r0]\n"
    "ext 4\n"
    "ld.w %r9, [%r0]\n"
    "ext 24\n"
    "ld.w %r10, [%r0]\n"
    "ext 44\n"
    "ld.w %r11, [%r0]\n"
    "ext 220\n"
    "ld.w %r6, [%r0]\n"
    "cmp %r8, 0\n"
    "jreq .Lgb_apu_three_native_end\n"
    ".Lgb_apu_three_native_sample:\n"
    "add %r1, %r9\n"
    "ld.w %r14, %r1\n"
    "rl %r14, 4\n"
    "and %r14, 14\n"
    "add %r14, %r0\n"
    "ext 80\n"
    "ld.h %r14, [%r14]\n"
    "add %r2, %r10\n"
    "ld.w %r13, %r2\n"
    "rl %r13, 4\n"
    "and %r13, 14\n"
    "add %r13, %r0\n"
    "ext 96\n"
    "ld.h %r13, [%r13]\n"
    "add %r14, %r13\n"
    "add %r3, %r11\n"
    "ld.w %r13, %r3\n"
    "rl %r13, 6\n"
    "ext 0\n"
    "and %r13, -2\n"
    "add %r13, %r0\n"
    "ext 144\n"
    "ld.h %r13, [%r13]\n"
    "add %r14, %r13\n"
    "ld.w %r13, %r6\n"
    "sra %r13, 8\n"
    "sra %r13, 1\n"
    "sub %r14, %r13\n"
    "add %r6, %r14\n"
    "sll %r14, 4\n"
    "sub %r8, 1\n"
    "jrne.d .Lgb_apu_three_native_sample\n"
    "ld.h [%r7]+, %r14\n"
    ".Lgb_apu_three_native_end:\n"
    "ld.w [%r0], %r1\n"
    "ext 20\n"
    "ld.w [%r0], %r2\n"
    "ext 40\n"
    "ld.w [%r0], %r3\n"
    "ext 220\n"
    "ld.w [%r0], %r6\n"
    "popn %r3\n"
    "ret\n"
    ".size gb_apu_three_native,.-gb_apu_three_native\n"
    ".text\n"
    ".balign 4\n"
    ".globl gb_apu_four_native\n"
    ".type gb_apu_four_native,@function\n"
    "gb_apu_four_native:\n"
    "pushn %r3\n"
    "ld.w %r0, %r6\n"
    "ld.w %r1, [%r0]\n"
    "ext 20\n"
    "ld.w %r2, [%r0]\n"
    "ext 40\n"
    "ld.w %r3, [%r0]\n"
    "ext 4\n"
    "ld.w %r9, [%r0]\n"
    "ext 24\n"
    "ld.w %r10, [%r0]\n"
    "ext 44\n"
    "ld.w %r11, [%r0]\n"
    "ext 220\n"
    "ld.w %r6, [%r0]\n"
    "ext 60\n"
    "ld.w %r4, [%r0]\n"
    "ext 64\n"
    "ld.w %r12, [%r0]\n"
    "ext 210\n"
    "ld.uh %r5, [%r0]\n"
    "cmp %r8, 0\n"
    "jreq .Lgb_apu_four_native_end\n"
    ".Lgb_apu_four_native_sample:\n"
    "add %r4, %r12\n"
    "ld.w %r13, %r4\n"
    "srl %r13, 8\n"
    "srl %r13, 8\n"
    "cmp %r13, 0\n"
    "jreq .Lgb_apu_four_native_noise_ready\n"
    "ld.w %r14, %r5\n"
    "srl %r14, 1\n"
    "xor %r14, %r5\n"
    "sll %r14, 8\n"
    "sll %r14, 7\n"
    "or %r14, %r5\n"
    /* A C33 register-controlled shift retires at most eight bits. */
    "cmp %r13, 8\n"
    "jrule .Lgb_apu_four_native_shift_low\n"
    "srl %r14, 8\n"
    "sub %r13, 8\n"
    ".Lgb_apu_four_native_shift_low:\n"
    "srl %r14, %r13\n"
    "ext 511\n"
    "and %r14, -1\n"
    "ld.w %r5, %r14\n"
    "ld.uh %r4, %r4\n"
    ".Lgb_apu_four_native_noise_ready:\n"
    "add %r1, %r9\n"
    "ld.w %r14, %r1\n"
    "rl %r14, 4\n"
    "and %r14, 14\n"
    "add %r14, %r0\n"
    "ext 80\n"
    "ld.h %r14, [%r14]\n"
    "add %r2, %r10\n"
    "ld.w %r13, %r2\n"
    "rl %r13, 4\n"
    "and %r13, 14\n"
    "add %r13, %r0\n"
    "ext 96\n"
    "ld.h %r13, [%r13]\n"
    "add %r14, %r13\n"
    "add %r3, %r11\n"
    "ld.w %r13, %r3\n"
    "rl %r13, 6\n"
    "ext 0\n"
    "and %r13, -2\n"
    "add %r13, %r0\n"
    "ext 144\n"
    "ld.h %r13, [%r13]\n"
    "add %r14, %r13\n"
    "ld.w %r13, %r5\n"
    "and %r13, 1\n"
    "xor %r13, 1\n"
    "sll %r13, 1\n"
    "add %r13, %r0\n"
    "ext 72\n"
    "ld.h %r13, [%r13]\n"
    "add %r14, %r13\n"
    "ld.w %r13, %r6\n"
    "sra %r13, 8\n"
    "sra %r13, 1\n"
    "sub %r14, %r13\n"
    "add %r6, %r14\n"
    "sll %r14, 4\n"
    "sub %r8, 1\n"
    "jrne.d .Lgb_apu_four_native_sample\n"
    "ld.h [%r7]+, %r14\n"
    ".Lgb_apu_four_native_end:\n"
    "ld.w [%r0], %r1\n"
    "ext 20\n"
    "ld.w [%r0], %r2\n"
    "ext 40\n"
    "ld.w [%r0], %r3\n"
    "ext 220\n"
    "ld.w [%r0], %r6\n"
    "ext 60\n"
    "ld.w [%r0], %r4\n"
    "ext 210\n"
    "ld.h [%r0], %r5\n"
    "popn %r3\n"
    "ret\n"
    ".size gb_apu_four_native,.-gb_apu_four_native\n"
);
#endif

static unsigned gb_apu_period(const uint8_t *io,unsigned voice){
    unsigned low=0x13+voice*5;
    return io[low]|(io[low+1]&7u)<<8;
}

/* The quotient depends only on the PSG period and the fixed sample rate. */
static uint32_t gb_apu_steps[2048];

static void gb_apu_frequency(GbApu *apu,const uint8_t *io,unsigned voice){
    GbApuVoice *v=&apu->voice[voice];
    unsigned frequency=voice==3?io[0x22]:gb_apu_period(io,voice);
    if(v->frequency_key==frequency+1)return;
    v->frequency_key=(uint16_t)(frequency+1);
    if(voice==3){
#define GB_NOISE_RATE(clocks) ((uint32_t)((1ull<<38)/GB_APU_RATE)/(clocks))
        static const uint32_t steps[]={GB_NOISE_RATE(8),GB_NOISE_RATE(16),GB_NOISE_RATE(32),GB_NOISE_RATE(48),
            GB_NOISE_RATE(64),GB_NOISE_RATE(80),GB_NOISE_RATE(96),GB_NOISE_RATE(112)};
#undef GB_NOISE_RATE
        v->step=steps[frequency&7u]>>(frequency>>4);
    }else{
        uint32_t step=gb_apu_steps[frequency];
        if(!step){
            step=(uint32_t)((1ull<<44)/GB_APU_RATE)/(2048-frequency);
            gb_apu_steps[frequency]=step;
        }
        if(voice==2)step>>=1;
        v->step=step<<5;
    }
}

static void gb_apu_pulse_levels(GbApu *apu,unsigned channel){
    const GbApuVoice *voice=&apu->voice[channel];
    unsigned duty=voice->duty;
    for(unsigned phase=0;phase<8;phase++,duty<<=1)
        apu->pulse_level[channel][phase]=(duty&0x80u)?voice->high:voice->low;
}

#ifdef GB_ENABLE_APU_LEVEL_CACHE
static inline void gb_apu_level_kind(GbApu *apu,unsigned channel,unsigned varying){
    unsigned bit=1u<<channel;
    if(varying)apu->varying|=bit;
    else apu->varying&=~bit;
}

static void gb_apu_restore_level_kinds(GbApu *apu,const uint8_t *io){
    apu->varying=0;
    for(unsigned channel=0;channel<4;channel++){
        const GbApuVoice *voice=&apu->voice[channel];
        gb_apu_level_kind(apu,channel,channel==2?
            ((io[0x1c]&96u)&&voice->gain):(voice->low!=voice->high));
    }
}
#endif

static void gb_apu_levels(GbApu *apu,unsigned channel){
    GbApuVoice *voice=&apu->voice[channel];
    voice->low=(int16_t)(-15*(int)voice->gain);
    voice->high=(int16_t)((2*(int)voice->volume-15)*(int)voice->gain);
#ifdef GB_ENABLE_APU_LEVEL_CACHE
    if(channel!=2)gb_apu_level_kind(apu,channel,voice->low!=voice->high);
#endif
    if(channel<2)gb_apu_pulse_levels(apu,channel);
}

static inline void gb_apu_wave_byte(GbApu *apu,unsigned index,unsigned value){
    apu->wave_level[2*index]=apu->wave_digit[value>>4];
    apu->wave_level[2*index+1]=apu->wave_digit[value&15u];
}

static void gb_apu_wave_levels(GbApu *apu,const uint8_t *io){
    unsigned level=(io[0x1c]>>5)&3u;
#ifdef GB_ENABLE_APU_LEVEL_CACHE
    gb_apu_level_kind(apu,2,level&&apu->voice[2].gain);
#endif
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

static inline unsigned gb_apu_noise_wide_step(unsigned state,unsigned count){
    unsigned feedback=state^(state>>1);
    /* The low feedback bits extend the existing 15-bit state. Up to 14
     * clocks can consume them before the new bits feed back into the LFSR. */
    return ((state|(feedback<<15))>>count)&32767u;
}

static inline unsigned gb_apu_noise_wide_advance(unsigned state,unsigned count){
    while(count>14){state=gb_apu_noise_wide_step(state,14);count-=14;}
    return gb_apu_noise_wide_step(state,count);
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

static __attribute__((noinline)) void gb_apu_pulse_samples(GbApu *apu,int16_t *out,unsigned count){
    uint32_t phase0=apu->voice[0].phase,phase1=apu->voice[1].phase;
    uint32_t step0=apu->voice[0].step,step1=apu->voice[1].step;
    int16_t *end=out+count;
    while(out!=end){
        phase0+=step0;phase1+=step1;
        *out++=(int16_t)(gb_apu_tone_level(apu->pulse_level[0],phase0,29)+
                        gb_apu_tone_level(apu->pulse_level[1],phase1,29));
    }
    apu->voice[0].phase=phase0;
    apu->voice[1].phase=phase1;
}

/* Mix both pulses and, when active, the wave in one pass. The high-pass
 * filter must still advance once for every sample in chronological order. */
static inline __attribute__((always_inline)) void gb_apu_filtered_pulses(GbApu *apu,
        int16_t *out,unsigned count,unsigned wave){
    uint32_t phase0=apu->voice[0].phase,phase1=apu->voice[1].phase;
    uint32_t step0=apu->voice[0].step,step1=apu->voice[1].step;
    uint32_t wave_phase=wave?apu->voice[2].phase:0,wave_step=wave?apu->voice[2].step:0;
    int32_t dc=apu->dc;
    int16_t *end=out+count;
    while(out!=end){
        phase0+=step0;
        phase1+=step1;
        int mix=gb_apu_tone_level(apu->pulse_level[0],phase0,29)+
            gb_apu_tone_level(apu->pulse_level[1],phase1,29);
        if(wave){
            wave_phase+=wave_step;
            mix+=gb_apu_tone_level(apu->wave_level,wave_phase,27);
        }
        *out++=gb_apu_filter(&dc,mix);
    }
    apu->voice[0].phase=phase0;
    apu->voice[1].phase=phase1;
    if(wave)apu->voice[2].phase=wave_phase;
    apu->dc=dc;
}

static inline __attribute__((always_inline)) void gb_apu_noise_samples(GbApu *apu,
        int16_t *out,unsigned count,unsigned narrow,unsigned fast,unsigned wave){
    GbApuVoice *voice=&apu->voice[3];
    unsigned phase=voice->phase,step=voice->step,noise=apu->noise;
    int low=voice->low,high=voice->high;
    uint32_t wave_phase=wave?apu->voice[2].phase:0,wave_step=wave?apu->voice[2].step:0;
    int32_t dc=apu->dc;
    for(unsigned i=0;i<count;i++){
        phase+=step;
        if(fast){
            if(phase>=65536u)noise=gb_apu_noise_wide_step(noise,phase>>16);
        }else if(narrow){
            if(phase>=65536u)noise=gb_apu_noise_advance(noise,phase>>16,1);
        }else noise=gb_apu_noise_wide_advance(noise,phase>>16);
        phase&=65535u;
        int mix=out[i]+((noise&1u)?low:high);
        if(wave){
            wave_phase+=wave_step;
            mix+=gb_apu_tone_level(apu->wave_level,wave_phase,27);
        }
        out[i]=gb_apu_filter(&dc,mix);
    }
    voice->phase=phase;
    apu->noise=(uint16_t)noise;
    if(wave)apu->voice[2].phase=wave_phase;
    apu->dc=dc;
}

static __attribute__((noinline)) void gb_apu_wave_noise_samples(GbApu *apu,int16_t *out,unsigned count){
    gb_apu_noise_samples(apu,out,count,0,1,1);
}

static void gb_apu_mix(GbApu *apu,const uint8_t *io,int16_t *out,unsigned count,unsigned active){
    if(!active){
        int32_t dc=apu->dc;
        if((uint32_t)dc<512u)memset(out,0,count*sizeof(*out));
        else for(unsigned i=0;i<count;i++)out[i]=gb_apu_filter(&dc,0);
        apu->dc=dc;
        return;
    }
    if(active==3){gb_apu_filtered_pulses(apu,out,count,0);return;}
    if(active==7){
#if defined(GB_ENABLE_NATIVE_APU_MIX) && !defined(GB_HOST)
        gb_apu_three_native(apu,out,count);
#else
        gb_apu_filtered_pulses(apu,out,count,1);
#endif
        return;
    }
    if(active==15&&!(io[0x22]&8u)&&apu->voice[3].step<=14u*65536u){
#if defined(GB_ENABLE_NATIVE_APU_MIX) && !defined(GB_HOST)
        gb_apu_four_native(apu,out,count);
#else
        gb_apu_pulse_samples(apu,out,count);
        gb_apu_wave_noise_samples(apu,out,count);
#endif
        return;
    }
    /* Filter in the final voice's pass when it is the wave or noise. */
    if(active==4){gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,0,&apu->dc);return;}
    if(active==12)gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,0,NULL);
    else{
        switch(active&3u){
        case 3:gb_apu_pulse_samples(apu,out,count);break;
        case 2:gb_apu_tone_samples(&apu->voice[1],apu->pulse_level[1],29,out,count,0,NULL);break;
        case 1:gb_apu_tone_samples(&apu->voice[0],apu->pulse_level[0],29,out,count,0,NULL);break;
        default:memset(out,0,count*sizeof(*out));break;
        }
        if(active&4u){
            if(!(active&8u)){
                gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,1,&apu->dc);
                return;
            }
            gb_apu_tone_samples(&apu->voice[2],apu->wave_level,27,out,count,1,NULL);
        }
    }
    if(active&8u){
        if(io[0x22]&8u)gb_apu_noise_samples(apu,out,count,1,0,0);
        else if(apu->voice[3].step<=14u*65536u)gb_apu_noise_samples(apu,out,count,0,1,0);
        else gb_apu_noise_samples(apu,out,count,0,0,0);
        return;
    }
    int32_t dc=apu->dc;
    for(unsigned i=0;i<count;i++)out[i]=gb_apu_filter(&dc,out[i]);
    apu->dc=dc;
}

/* Register and divider events delimit batches of at most GB_APU_BATCH_MAX
 * samples. Constant lanes still run, but their phase can advance at once. */
static void gb_apu_samples(GbApu *apu,const uint8_t *io,int16_t *out,unsigned count){
    unsigned active=apu->active;
#ifdef GB_ENABLE_APU_LEVEL_CACHE
    unsigned flat=active&~apu->varying;
    if(!flat){
        gb_apu_mix(apu,io,out,count,active);
        return;
    }
#endif
    int constant=0;
    GbApuVoice *noise=&apu->voice[3];
#ifdef GB_ENABLE_APU_LEVEL_CACHE
    if(flat&8u){
#else
    if((active&8u)&&noise->low==noise->high){
#endif
        uint32_t phase=noise->phase+count*noise->step;
        unsigned clocks=phase>>16;
        if(clocks){
            apu->noise=(uint16_t)((io[0x22]&8u)?gb_apu_noise_advance(apu->noise,clocks,1):
                gb_apu_noise_wide_advance(apu->noise,clocks));
        }
        noise->phase=phase&65535u;
        constant+=noise->low;
        active&=~8u;
    }
#ifdef GB_ENABLE_APU_LEVEL_CACHE
    if(flat&4u){
#else
    if((active&4u)&&(!(io[0x1c]&96u)||!apu->voice[2].gain)){
#endif
        apu->voice[2].phase+=count*apu->voice[2].step;
        constant+=apu->wave_level[0];
        active&=~4u;
    }
    for(unsigned channel=0;channel<2;channel++){
        GbApuVoice *pulse=&apu->voice[channel];
        unsigned bit=1u<<channel;
#ifdef GB_ENABLE_APU_LEVEL_CACHE
        if(flat&bit){
#else
        if((active&bit)&&pulse->low==pulse->high){
#endif
            pulse->phase+=count*pulse->step;
            constant+=pulse->low;
            active&=~bit;
        }
    }
    /* The filter subtracts dc / 512 rounded toward negative infinity.
     * Shifting its origin by the constant level incorporates that level
     * exactly, without a separate operation on each sample. */
    int32_t dc_offset=constant*512;
    apu->dc-=dc_offset;
    gb_apu_mix(apu,io,out,count,active);
    apu->dc+=dc_offset;
}

#endif
