/* Execute the actual C33 core without firmware, using RAM-backed file I/O. */
#define GB_NATIVE_CORE_TEST 1
#include "../src/platform.h"
static unsigned rom_cursor,state_cursor;
static int bare_seek(IoFile *f,long offset,int whence){
    (void)f;if(whence!=0||offset<0)return -1;rom_cursor=(unsigned)offset;return 0;
}
static unsigned bare_read(void *out,unsigned count,IoFile *f){
    const uint8_t *base=(const uint8_t *)((uintptr_t)f==1?0x02400000:0x02300000);
    unsigned *cursor=(uintptr_t)f==1?&rom_cursor:&state_cursor;
    memcpy(out,base+*cursor,count);*cursor+=count;return count;
}
#undef io_seek
#define io_seek bare_seek
#define io_read bare_read
#include "../src/emulator.h"
#include "state_digest.h"
#include "alu_reference.h"
#include "../tools/checkpoint.h"
volatile struct {unsigned magic,scene,frames,steps,state,image,misses,fault,before;} native_core_result;
unsigned native_alu_check(void){return alu_reference_check();}
#if defined(GB_ENABLE_NATIVE_APU_MIX) && defined(GB_ENABLE_AUDIO)
static __attribute__((noinline)) int16_t reference_apu_mix_sample(GbApu *apu,unsigned voices){
    for(unsigned channel=0;channel<3;channel++)apu->voice[channel].phase+=apu->voice[channel].step;
    int mix=apu->pulse_level[0][apu->voice[0].phase>>29]+
        apu->pulse_level[1][apu->voice[1].phase>>29]+apu->wave_level[apu->voice[2].phase>>27];
    if(voices==4){
        GbApuVoice *voice=apu->voice+3;
        unsigned phase=voice->phase+voice->step,noise=apu->noise;
        while(phase>=65536u){
            phase-=65536u;
            unsigned feedback=(noise^(noise>>1))&1u;
            noise=(noise>>1)|(feedback<<14);
        }
        voice->phase=phase;
        apu->noise=(uint16_t)noise;
        const int levels[]={voice->high,voice->low};
        mix+=levels[noise&1u];
    }
    mix-=apu->dc>>9;
    apu->dc+=mix;
    return (int16_t)(mix*16);
}
unsigned native_apu_mix_check(void){
    for(unsigned voices=3;voices<=4;voices++){
        for(unsigned clocks=0;clocks<=14;clocks++){
            for(unsigned count=1;count<=GB_APU_BATCH_MAX;count++){
                static GbApu expected,actual;
                static int16_t expected_pcm[GB_APU_BATCH_MAX],actual_pcm[GB_APU_BATCH_MAX];
                memset(&expected,0,sizeof(expected));
                for(unsigned channel=0;channel<3;channel++){
                    expected.voice[channel].phase=0xf102a14bu+(channel+count)*0x08f30121u;
                    expected.voice[channel].step=0x12631273u*(channel+1);
                }
                for(unsigned i=0;i<8;i++){
                    expected.pulse_level[0][i]=(int16_t)((int)i*25-131);
                    expected.pulse_level[1][i]=(int16_t)(67-(int)i*16);
                }
                for(unsigned i=0;i<32;i++)expected.wave_level[i]=(int16_t)(112-(int)i*7);
                expected.voice[3].phase=0xf488u-257u*count;
                expected.voice[3].step=(clocks<<16)|(clocks<14?0x3123u:0);
                expected.voice[3].low=-225;
                expected.voice[3].high=105;
                expected.noise=(uint16_t)(0x175u+clocks*913u+count*991u);
                expected.dc=(int32_t)count*14797-111629;
                memcpy(&actual,&expected,sizeof(actual));
                for(unsigned i=0;i<count;i++)expected_pcm[i]=reference_apu_mix_sample(&expected,voices);
                if(voices==3)gb_apu_three_native(&actual,actual_pcm,count);
                else gb_apu_four_native(&actual,actual_pcm,count);
                unsigned fixture=(voices<<12)|(clocks<<6)|count;
                if(memcmp(actual_pcm,expected_pcm,count*sizeof(*actual_pcm)))return fixture;
                if(actual.dc!=expected.dc||actual.noise!=expected.noise)return 0x10000u|fixture;
                for(unsigned channel=0;channel<4;channel++)
                    if(actual.voice[channel].phase!=expected.voice[channel].phase)return 0x20000u|fixture;
            }
        }
    }
    return 0x5a17;
}
#endif
#if defined(GB_ENABLE_NATIVE_DECODE_PAGE_FILL) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_LAZY_DECODE)
unsigned native_decode_page_fill_check(void){
    GbNativeDecoded slots[GB_NATIVE_DECODE_ENTRIES+2];
    for(unsigned i=0;i<GB_NATIVE_DECODE_ENTRIES+2;i++){
        slots[i].handler=0x99110000u+i;
        slots[i].immediate=0x11229900u+i;
    }
    gb9288_native_init_decode_page(slots+1);
    for(unsigned i=0;i<GB_NATIVE_DECODE_ENTRIES+2;i++){
        uintptr_t handler=i&&i<=GB_NATIVE_DECODE_ENTRIES?
            gb9288_native_lazy_dispatch:0x99110000u+i;
        if(slots[i].handler!=handler||slots[i].immediate!=0x11229900u+i)return i+1;
    }
    return 0x5a17;
}
#endif
#ifdef GB_BG_PAIR_PALETTE
unsigned native_bg_pair_palette_check(void){
    for(unsigned palette=0;palette<256;palette++){
        uint8_t colors[4];
        for(unsigned i=0;i<4;i++)colors[i]=(uint8_t)((palette>>(i*2))&3);
        packed_build_bg_palette(colors);
        for(unsigned planes=0;planes<256;planes++){
            unsigned expected=0;
            for(unsigned bit=0;bit<4;bit++){
                unsigned color=((planes>>bit)&1)|(((planes>>(bit+4))&1)<<1);
                expected|=(3u-colors[color])<<(bit*2);
            }
            if(packed_tile_table[planes]!=expected)return 0x10000+palette*256+planes;
        }
    }
    return 0x5a17;
}
#endif
#if defined(GB_ENABLE_NATIVE_TWO_PIXEL_COPY) && defined(GB_ENABLE_TWO_BIT_GAME) && defined(PEANUT_GB_PACKED_LCD)
unsigned native_two_pixel_copy_check(void){
    static void (*const copy[16])(gb_video_word_t *,const gb_video_word_t *,unsigned)={
        NULL,packed_copy2_1,packed_copy2_2,packed_copy2_3,
        NULL,packed_copy2_5,packed_copy2_6,packed_copy2_7,
        NULL,packed_copy2_9,packed_copy2_10,packed_copy2_11,
        NULL,packed_copy2_13,packed_copy2_14,packed_copy2_15
    };
    gb_video_word_t source[18],output[18];
    const uint8_t *input=(const uint8_t *)(source+1);
    uint8_t *pixels=(uint8_t *)(output+1);
    uint32_t random=0x9288;
    for(unsigned sample=0;sample<16;sample++){
        for(unsigned i=0;i<18;i++){
            random=random*1664525u+1013904223u;
            source[i]=random;
        }
        for(unsigned phase=1;phase<16;phase++)if(copy[phase])for(unsigned words=0;words<=16;words++){
            unsigned shift=(phase&3)*2,byte=phase/4;
            memset(output,0xa6,sizeof(output));
            copy[phase](output+1,source+1,words);
            if(output[0]!=0xa6a6a6a6u)return 1;
            for(unsigned i=0;i<words*4;i++)
                if(pixels[i]!=(uint8_t)((input[i+byte]<<shift)|(input[i+byte+1]>>(8-shift))))
                    return 0x100+phase*32+words;
            for(unsigned i=words*4;i<17*4;i++)if(pixels[i]!=0xa6)return 0x400+phase*32+words;
        }
    }
    return 0x5a17;
}
#endif
#if defined(GB_ENABLE_NATIVE_BYTE_PHASE_COPY) && defined(GB_ENABLE_TWO_BIT_GAME) && defined(PEANUT_GB_PACKED_LCD)
unsigned native_byte_phase_copy_check(void){
    static void (*const copy[3])(gb_video_word_t *,const gb_video_word_t *,unsigned)={
        packed_copy2_4,packed_copy2_8,packed_copy2_12
    };
    gb_video_word_t source[18],output[18];
    const uint8_t *input=(const uint8_t *)(source+1);
    uint8_t *pixels=(uint8_t *)(output+1);
    uint32_t random=0x9288;
    for(unsigned sample=0;sample<16;sample++){
        for(unsigned i=0;i<18;i++){
            random=random*1664525u+1013904223u;
            source[i]=random;
        }
        for(unsigned phase=1;phase<=3;phase++)for(unsigned words=0;words<=16;words++){
            memset(output,0xa6,sizeof(output));
            copy[phase-1](output+1,source+1,words);
            if(output[0]!=0xa6a6a6a6u||
                    memcmp(pixels,input+phase,words*4))return 0x100+phase*32+words;
            for(unsigned i=words*4;i<17*4;i++)if(pixels[i]!=0xa6)return 0x200+phase*32+words;
        }
    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_VIEWPORT_COPY
unsigned native_viewport_copy_check(void){
    gb_video_word_t source[PACKED_WORLD_WORDS+1],output[GB_VIDEO_GAME_WORDS+2];
    const uint8_t *input=(const uint8_t *)source;
    const uint8_t *view=(const uint8_t *)(output+1);
    uint32_t random=0x9288;
    for(unsigned sample=0;sample<16;sample++){
        for(unsigned i=0;i<PACKED_WORLD_WORDS;i++){
            random=random*1664525u+1013904223u;
            source[i]=random;
        }
        source[PACKED_WORLD_WORDS]=source[0];
        for(unsigned x=0;x<256;x++){
            memset(output,0xa6,sizeof(output));
            packed_copy_world2((uint8_t *)(output+1),input,x);
            if(output[0]!=0xa6a6a6a6u||output[GB_VIDEO_GAME_WORDS+1]!=0xa6a6a6a6u)
                return 0x100+x;
            for(unsigned i=0;i<LCD_WIDTH;i++){
                unsigned pos=(x+i)&255;
                unsigned expected=(input[pos>>2]>>(6-2*(pos&3)))&3;
                if(((view[i>>2]>>(6-2*(i&3)))&3)!=expected)return 0x200+x;
            }
        }
#if defined(GB_ENABLE_NATIVE_TWO_PIXEL_COPY) && defined(GB_PADDED_WORLD_SEAM)
        gb_video_word_t shifted[PACKED_WORLD_WORDS+2];
        const uint8_t *pixels=(const uint8_t *)(shifted+1);
        memset(shifted,0xa6,sizeof(shifted));
        packed_shift_world_half(shifted+1,source);
        if(shifted[0]!=0xa6a6a6a6u||shifted[PACKED_WORLD_WORDS+1]!=0xa6a6a6a6u)
            return 0x300+sample;
        for(unsigned i=0;i<PACKED_WORLD_WORDS*4;i++)
            if(pixels[i]!=(uint8_t)((input[i]<<4)|(input[i+1]>>4)))return 0x400+sample;
#endif
    }
    return 0x5a17;
}
#endif
#if defined(GB_NATIVE_VIEWPORT_COPY) && defined(GB_SCROLL_WORLD_BANDS)
unsigned native_scroll_band_check(void){
    gb_video_word_t world[8][PACKED_WORLD_STRIDE],out[8*GB_VIDEO_GAME_WORDS+2];
    uint32_t random=0x9288;
    for(unsigned pattern=0;pattern<4;pattern++){
        for(unsigned scan=0;scan<8;scan++){
            for(unsigned word=0;word<PACKED_WORLD_WORDS;word++){
                random=random*1664525u+1013904223u;
                world[scan][word]=random;
            }
            world[scan][PACKED_WORLD_WORDS]=world[scan][0];
        }
        for(unsigned start=0;start<PACKED_WORLD_WORDS;start++){
            unsigned cut=PACKED_WORLD_WORDS-start;
            if(cut>GB_VIDEO_GAME_WORDS)cut=GB_VIDEO_GAME_WORDS;
            const gb_video_word_t *input=world[0]+(cut==GB_VIDEO_GAME_WORDS?start:0);
            for(unsigned phase=0;phase<4;phase++){
                for(unsigned rows=1;rows<=8;rows++){
                    memset(out,0x6a,sizeof(out));
                    packed_band_copy[phase][cut](out+1,input,rows);
                    if(out[0]!=0x6a6a6a6au)return 0x100+start*8+rows;
                    const uint8_t *pixels=(const uint8_t *)(out+1);
                    for(unsigned y=0;y<rows;y++){
                        const uint8_t *row=(const uint8_t *)world[y];
                        for(unsigned x=0;x<GB_VIDEO_GAME_PITCH;x++)
                            if(pixels[y*GB_VIDEO_GAME_PITCH+x]!=row[(start*4+phase+x)%(PACKED_WORLD_WORDS*4)])
                                return 0x200+start*8+rows;
                    }
                    for(unsigned i=rows*GB_VIDEO_GAME_WORDS+1;i<8*GB_VIDEO_GAME_WORDS+2;i++)
                        if(out[i]!=0x6a6a6a6au)return 0x300+start*8+rows;
                }
            }
        }
    }
    return 0x5a17;
}
#endif
#ifdef GB_FRAME_BUFFER_SWAP
unsigned native_publish_buffer_check(void){
    render_buffer=frame_storage;
    presented_buffer=frame_storage+1;
    rendered_frame_count=0;
    memset(render_written,0,sizeof(render_written));
    for(unsigned y=0;y<LCD_HEIGHT;y++){
        memset(complete_frame+y*GB_VIDEO_GAME_PITCH,(uint8_t)(17+y),GB_VIDEO_GAME_PITCH);
        memset(render_frame+y*GB_VIDEO_GAME_PITCH,(uint8_t)(33+y),GB_VIDEO_GAME_PITCH);
        if(y>=23&&y<104)render_written[y]=1;
    }
    render_written[0]=render_written[LCD_HEIGHT-1]=1;
    packed_frame_dirty=1;
    publish_line(LCD_HEIGHT-1);
    if(presented_buffer!=frame_storage||render_buffer!=frame_storage+1||rendered_frame_count!=1)return 0x100;
    for(unsigned y=0;y<LCD_HEIGHT;y++){
        unsigned written=y==0||y==LCD_HEIGHT-1||(y>=23&&y<104);
        for(unsigned i=0;i<GB_VIDEO_GAME_PITCH;i++)
            if(complete_frame[y*GB_VIDEO_GAME_PITCH+i]!=(uint8_t)((written?33:17)+y))return 0x200+y;
        if(render_written[y])return 0x300+y;
    }
    unsigned line=28,offset=line*GB_VIDEO_GAME_PITCH;
    gb_copy_previous_game_row(line);
    for(unsigned i=0;i<GB_VIDEO_GAME_PITCH;i++)
        if(render_frame[offset+i]!=complete_frame[offset+i])return 0x400+i;
    render_frame[offset+3]=0xff;
    render_written[line]=1;
    packed_frame_dirty=1;
    publish_line(LCD_HEIGHT-1);
    if(rendered_frame_count!=2||complete_frame[offset+3]!=0xff)return 0x500;
#ifdef GB_DIRTY_LCD_ROWS
    if(presented_buffer!=frame_storage||!complete_pixels_dirty)return 0x503;
    for(unsigned y=0;y<LCD_HEIGHT;y++)if((*completed_rows)[y]!=(y==line))return 0x504;
#else
    if(presented_buffer!=frame_storage+1)return 0x503;
#endif
    if(complete_frame[offset+2]!=61||complete_frame[26*GB_VIDEO_GAME_PITCH]!=59)return 0x501;
    publish_line(LCD_HEIGHT-1);
    if(rendered_frame_count!=3||complete_frame[offset+3]!=0xff)return 0x502;
#ifdef GB_DIRTY_LCD_ROWS
    if(complete_pixels_dirty)return 0x505;
#endif
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_ALU_TABLE
unsigned native_alu_table_check(void){
    struct gb_s *context=&gb;
    for(unsigned a=0;a<256;a++)for(unsigned b=0;b<256;b++){
        /* The arithmetic macros use the ordinary portable flag path. */
        struct gb_s *gb=context;
        gb->cpu_reg.a=(uint8_t)a;gb->cpu_reg.f.reg=0;
        PGB_INSTR_ADC_R8(b,0);
        unsigned add=gb->cpu_reg.f.reg>>4;
        gb->cpu_reg.a=(uint8_t)a;gb->cpu_reg.f.reg=0;
        PGB_INSTR_SBC_R8(b,0);
        unsigned sub=gb->cpu_reg.f.reg;
        if(gb9288_native_alu_flags[(a<<8)|b]!=(add|sub))return 0x10000+(a<<8)+b;
    }
    return 0x5a17;
}
#endif
static void native_seed_render_buffer(uint8_t value){
    memset(render_frame,value,sizeof(render_frame));
#ifdef GB_FRAME_BUFFER_SWAP
    memset(render_written,1,sizeof(render_written));
#endif
}
static uint32_t native_render_buffer_digest(uint32_t seed){
#ifdef GB_FRAME_BUFFER_SWAP
    gb_materialize_render_buffer();
#endif
    return digest_bytes(seed,render_frame,sizeof(render_frame));
}

static unsigned native_core_prepare(unsigned scene){
    memset(&gb,0,sizeof(gb));memset(frame,255,sizeof(frame));
    native_seed_render_buffer(255);memset(complete_frame,255,sizeof(complete_frame));
#ifdef GB_FRAME_BUFFER_SWAP
    memset(render_written,0,sizeof(render_written));
#endif
    memset((void *)&native_core_result,0,sizeof(native_core_result));
    native_core_result.magic=0x4e435231;native_core_result.scene=scene;
    is_demo=0;rom_size=1048576;rom_file=(IoFile *)1;core_fault=0;
    rom_cursor=0;clear_cache();
    if(gb_init(&gb,rom_read,ram_read,ram_write,core_error,NULL)!=GB_INIT_NO_ERROR)return 1;
    ram_size=32768;memcpy(ram,(const void *)0x02330000,ram_size);
    gb_init_lcd(&gb,draw_line);gb.direct.frame_skip=true;gb.direct.joypad=255;
    loaded=1;frame_active=frame_steps=frame_count=0;rendered_frame_count=0;refresh_read_map(&gb);
    if(scene){
        state_cursor=scene==1?0:72778;
        if(!checkpoint_read((IoFile *)2))return 2;
    }
    native_core_result.before=state_digest();return 0;
}
unsigned native_core_run(unsigned scene){
    unsigned i,frames=scene?120:50,prepared=native_core_prepare(scene);
    if(prepared)return prepared;
    for(i=0;i<frames;i++){
        unsigned keys=scene==2?(i<30?JOYPAD_RIGHT:i<60?JOYPAD_DOWN:i<90?JOYPAD_LEFT:JOYPAD_UP):0;
        if(!emulator_frame((uint8_t)keys)){native_core_result.fault=1;break;}
        native_core_result.frames++;native_core_result.steps+=frame_steps;
    }
    native_core_result.state=state_digest();native_core_result.image=game_image_digest();
    native_core_result.misses=cache_misses;native_core_result.fault|=core_fault;
    return 0x5a17;
}
#ifdef GB_NATIVE_IDLE_DECODE
unsigned native_idle_decode_check(void){
    static const unsigned samples[]={12,120,300,636,648,670,671,672,1008,1044,1056,1200};
    uint32_t reference[sizeof(samples)/sizeof(samples[0])][3];
    for(unsigned pass=0;pass<2;pass++){
        preloaded_rom=NULL;preloaded_bytes=0;
        if(native_core_prepare(1)||gb_native_prime_address)return 1;
        preloaded_rom=(void *)0x02400000;
        preloaded_bytes=rom_size;
        for(unsigned bank=0;bank<rom_size/16384;bank++)
            bank_map[bank]=preloaded_rom+bank*16384;
        refresh_read_map(&gb);
        if(!gb9288_native_prime_available()||gb9288_native_prime(0))return 2;
        const uint8_t *first=read_map[0];
        read_map[0]=NULL;
        if(gb9288_native_prime_available())return 3;
        read_map[0]=first;
        uint32_t state=state_digest(),image=game_image_digest();
        unsigned deadline=gb.timer_next,pending=gb.timer_pending;
        if(pass&&gb9288_native_prime(1)!=1)return 4;
        if(state_digest()!=state||game_image_digest()!=image||
                gb.timer_next!=deadline||gb.timer_pending!=pending||frame_count||frame_active)return 5;
        unsigned sample=0;
#ifdef GB_IDLE_VIDEO_PRIME
        PackedIdleVideo video={0};
        unsigned video_prepared=0;
#endif
        for(unsigned frame=1;frame<=1200;frame++){
            if(pass&&gb9288_native_prime_available()){
                for(unsigned scan=0;scan<64&&gb_native_prime_address<gb9288_native_prime_limit();){
                    unsigned budget=64-scan,hits=gb_native_decode_hits,misses=gb_native_decode_misses;
                    unsigned count=gb9288_native_prime(budget<16?budget:16);
                    if(!count||count>16||count>budget||
                            gb_native_decode_hits-hits+gb_native_decode_misses-misses>1)return 6;
                    scan+=count;
                }
            }
            int result;
            do{result=emulator_slice(0,4096);}while(!result);
            if(result<0)return 7;
#ifdef GB_IDLE_VIDEO_PRIME
            if(pass){
                packed_idle_video_prepare(&video,&gb);
                if(frame==670&&packed_palette_key!=0xe4)return 0x13;
                for(unsigned row=0;row<48;row++){
                    unsigned status=packed_idle_video_row(&video,&gb);
                    if(status==PACKED_IDLE_DONE)break;
                    video_prepared+=status==PACKED_IDLE_PREPARED;
                }
            }
#endif
            if(sample<sizeof(samples)/sizeof(samples[0])&&frame==samples[sample]){
                uint32_t row[]={state_digest(),game_image_digest(),rendered_frame_count};
                if(!pass)memcpy(reference[sample],row,sizeof(row));
                else if(memcmp(reference[sample],row,sizeof(row)))return 0x100+sample;
                sample++;
            }
        }
        if(pass){
#ifdef GB_IDLE_VIDEO_PRIME
            if(!video_prepared)return 0x12;
#endif
            if(gb_native_prime_address!=gb9288_native_prime_limit()||
                    gb9288_native_prime_available()||gb9288_native_prime(1))return 8;
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
            if(gb_native_prime_bank>=rom_size/GB_NATIVE_FIXED_ROM_BYTES||
                    gb_native_prime_address!=GB_NATIVE_SWITCH_PRIME_END)return 0x10;
            for(unsigned page=64;page<128;page++){
                unsigned index=gb9288_native_decode_index(page<<8,gb_native_prime_bank);
                if(index!=GB_NATIVE_DECODE_PAGES+page-64||
                        gb_native_decoded_tags[index]!=1+(gb_native_prime_bank<<7)+page)return 0x11;
            }
#endif
        }
    }
    preloaded_rom=NULL;preloaded_bytes=0;
    gb9288_native_cpu_reset();
    return gb_native_prime_address?9:0x5a17;
}
#endif
#ifdef GB_NATIVE_LONG
#include "input_sequence.h"
unsigned native_core_long(void){
    unsigned i;if(native_core_prepare(0))return 1;
    for(i=0;i<20000;i++){
        if(!emulator_frame(input(i))){native_core_result.fault=1;break;}
        native_core_result.frames++;native_core_result.steps+=frame_steps;
    }
    native_core_result.state=state_digest();native_core_result.image=game_image_digest();
    native_core_result.misses=cache_misses;native_core_result.fault|=core_fault;return 0x5a17;
}
#endif
unsigned native_cb_timing_check(void){
    unsigned opcode,cycles,expected;
    static const volatile unsigned char memory_cycles[4]={16,12,16,16};
    if(native_core_prepare(0))return 1;
    for(opcode=0;opcode<256;opcode++){
        gb.cpu_reg.a=0x5a;gb.cpu_reg.f.reg=0x10;gb.cpu_reg.bc.reg=0x1234;
        gb.cpu_reg.de.reg=0x5678;gb.cpu_reg.hl.reg=0xc100;gb.wram[0x100]=0x96;
        gb.cpu_reg.pc.reg=0x8000;gb.vram[0]=(uint8_t)opcode;
        cycles=__gb_execute_cb(&gb);
        expected=(opcode&7)==6?memory_cycles[opcode>>6]:8;
        if(cycles!=expected)return opcode+0x100;
    }
    return 0x5a17;
}
#ifdef PEANUT_GB_NATIVE_CPU
volatile uint32_t native_fast_failure[12];
static uint8_t native_fast_wram[WRAM_SIZE],native_fast_io[HRAM_IO_SIZE],native_fast_vram[VRAM_SIZE];
static GbNativeDecoded native_fast_program[GB_NATIVE_DECODE_ENTRIES];
unsigned native_fast_cpu_check(void){
    unsigned op,n,j,seed=9288;struct cpu_registers_s initial,actual;
    if(native_core_prepare(0))return 1;
    for(op=0;op<516;op++)if(op>=256||gb9288_native_supported[op])for(n=0;n<256;n++){
        static const unsigned pointer_ops[4]={0xf0,0xe0,0xfa,0xea};
        unsigned instruction=op<256?op:op<512?0xcb:pointer_ops[op-512],kind=0;
        uint8_t *p=(uint8_t *)&initial;unsigned immediate,steps,ram_hash=0,io_hash=0,vram_hash=0,cycles;
        unsigned writes=(instruction>=0x70&&instruction<=0x77&&instruction!=0x76)||instruction==2||instruction==0x12||instruction==0x22||instruction==0x32||instruction==0xea||instruction==0xe0||instruction==0xe2||
            instruction==0x34||instruction==0x35||instruction==0x36||(instruction>=0xc0&&((instruction&7)==4||(instruction&7)==5||(instruction&7)==7))||
            (instruction==0xcb&&(op<256||((op&7)==6&&(op&0xc0)!=0x40)));
        for(j=0;j<sizeof(initial);j++){seed=seed*1664525u+1013904223u;p[j]=(uint8_t)(seed>>24);}
        initial.pc.reg=0x0200;read_map[0]=gb.vram;
        if(n<128){unsigned bases[8]={0xc000,0xd000,0xe000,0xff80,0x4000,0x8f00,0xa000,0x0000};
            initial.bc.reg=(uint16_t)(bases[n&7]+(n&31));
            initial.de.reg=(uint16_t)(bases[(n>>3)&7]+(n&31));initial.hl.reg=initial.bc.reg;}
        immediate=n<128?0xc020+n:seed&65535;
        if(instruction==0xe8||instruction==0xf8){
            immediate=n;
            if((n&63)==0||(n&63)==63)initial.sp.reg=(n&1)?0xfff8:0x0004;
        }
        if(op>=256&&op<512)immediate=op-256;
        if(op>=512&&n<128){static const unsigned addresses[8]={0x8000,0xc000,0xe000,0xf000,0xff80,0xff04,0xff10,0xffff};immediate=addresses[n&7]+((n>>3)&15);}
        gb.vram[0x200]=(uint8_t)instruction;gb.vram[0x201]=(uint8_t)immediate;gb.vram[0x202]=(uint8_t)(immediate>>8);
        gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=false;
        gb.hram_io[IO_IE]=0;gb.hram_io[IO_LCDC]=0;gb.timer_pending=0;gb.timer_next=1000;
        if(writes){memcpy(native_fast_wram,gb.wram,sizeof(gb.wram));memcpy(native_fast_io,gb.hram_io,sizeof(gb.hram_io));memcpy(native_fast_vram,gb.vram,sizeof(gb.vram));}
        native_fast_program[0].handler=op<256?gb9288_native_dispatch[op]:op<512?gb9288_native_cb_dispatch[op-256]:0;
        native_fast_program[0].immediate=immediate;
        if(op>=512){
            native_fast_program[0].immediate=gb9288_native_operand(&gb,gb.vram+0x200,&kind);
            if(!kind)continue;
            native_fast_program[0].handler=gb9288_native_pointer_dispatch[kind-1];
        }
        {GbNativeCpuRequest request={&gb.cpu_reg,read_map,1000,1,0,gb.hram_io,0,&gb,1,0,0,2,native_fast_program,0};
        request.vram=gb.vram;steps=gb9288_native_execute(&request);cycles=request.cycles;}
        actual=gb.cpu_reg;
        if(writes){ram_hash=digest_bytes(2166136261u,gb.wram,sizeof(gb.wram));io_hash=digest_bytes(2166136261u,gb.hram_io,sizeof(gb.hram_io));vram_hash=digest_bytes(2166136261u,gb.vram,sizeof(gb.vram));}
        if(!steps){if(memcmp(&actual,&initial,sizeof(initial))||cycles)return 0x10000+op;continue;}
        gb.cpu_reg=initial;
        if(writes){memcpy(gb.wram,native_fast_wram,sizeof(gb.wram));memcpy(gb.hram_io,native_fast_io,sizeof(gb.hram_io));memcpy(gb.vram,native_fast_vram,sizeof(gb.vram));}
        __gb_run_cpu_cold(&gb,1);
        if(steps!=1||memcmp(&actual,&gb.cpu_reg,sizeof(actual))||cycles!=gb.timer_pending||
            (writes&&(ram_hash!=digest_bytes(2166136261u,gb.wram,sizeof(gb.wram))||io_hash!=digest_bytes(2166136261u,gb.hram_io,sizeof(gb.hram_io))||vram_hash!=digest_bytes(2166136261u,gb.vram,sizeof(gb.vram))))){
            native_fast_failure[0]=op;native_fast_failure[1]=n;native_fast_failure[2]=cycles;native_fast_failure[3]=gb.timer_pending;
            memcpy((void *)(native_fast_failure+4),&actual,sizeof(actual));memcpy((void *)(native_fast_failure+7),&gb.cpu_reg,sizeof(actual));
            return 0x100+op;
        }
    }
    return 0x5a17;
}
volatile uint32_t native_super_failure[16];
volatile uint32_t native_io_failure[16];
#ifdef GB_ENABLE_NEAR_JUMPS
unsigned native_near_jump_check(void){
    static const uint8_t opcodes[]={0x18,0x20,0x28,0x30,0x38,0xc3,0xc2,0xca,0xd2,0xda};
    if(native_core_prepare(0))return 1;
    for(unsigned op=0;op<sizeof(opcodes);op++)for(unsigned scenario=0;scenario<16;scenario++){
        unsigned opcode=opcodes[op],length=gb_native_lengths[opcode];
        unsigned pc=0x2220,target=scenario&8?pc-4:(scenario&4?0x2201:0x2280);
        struct cpu_registers_s initial={0};
        read_map[2]=gb.vram;
        memset(gb.vram+0x200,0,256);
        gb.vram[pc&4095]=(uint8_t)opcode;
        gb.vram[(pc&4095)+1]=length==2?(uint8_t)(target-pc-length):(uint8_t)target;
        gb.vram[(pc&4095)+2]=(uint8_t)(target>>8);
        gb.vram[(pc+length)&4095]=0x0c; /* INC C */
        gb.vram[target&4095]=0x04;      /* INC B */
        initial.pc.reg=(uint16_t)pc;initial.f.reg=(uint8_t)(((scenario&1)?128:0)|((scenario&2)?16:0));
        gb.cpu_reg=initial;
        gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
        gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
        gb.timer_pending=0;gb.timer_next=1000;
        gb9288_native_cpu_reset();
        unsigned steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,2),cycles=gb.timer_pending;
        struct cpu_registers_s actual=gb.cpu_reg;
        gb.cpu_reg=initial;gb.timer_pending=0;gb.timer_next=1000;
        __gb_run_cpu_cold(&gb,1);__gb_run_cpu_cold(&gb,1);
        if(steps!=2||cycles!=gb.timer_pending||memcmp(&actual,&gb.cpu_reg,sizeof(actual)))return 0x100+op*16+scenario;
    }
#ifdef PEANUT_GB_FAST_LOOPS
    {
        static const uint8_t ly_poll[]={0xf0,IO_LY,0xfe,0x90,0x20,0xfa};
        gb9288_native_cpu_reset();
        memcpy(gb.vram+0x200,ly_poll,sizeof(ly_poll));
        gb.cpu_reg.pc.reg=0x2204;
        GbNativeCpuRequest request={&gb.cpu_reg,read_map,1000,1,0,gb.hram_io,0,&gb,1,0,0,~0u,NULL,0};
        gb9288_native_decode(&request);
        if(request.decoded[4].handler!=gb9288_native_dispatch[0xd3])return 0x1f0;
    }
#endif
#ifdef GB_ENABLE_FAST_FETCH
    /* A three-byte instruction can put the stream one or two entries beyond
     * its page. The sentinel must resume with the correct PC and operands. */
    for(unsigned offset=253;offset<=255;offset++){
        uint8_t *program=gb.vram+0x200+offset;
        program[0]=0x01;program[1]=0x43;program[2]=0x78;program[3]=0x0c;
        gb.cpu_reg.pc.reg=(uint16_t)(0x2200+offset);
        gb.timer_pending=0;gb.timer_next=1000;
        gb9288_native_cpu_reset();
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.bc.reg!=0x7844||
            gb.cpu_reg.pc.reg!=0x2204+offset||gb.timer_pending!=16)return 0x200+offset;
    }
#endif
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_MAPPED_DECODE
#ifdef GB_NATIVE_PINNED_BANKS
unsigned native_pinned_bank_check(void){
    if(native_core_prepare(0))return 1;
    const unsigned from=0x2220,target=0x4320,collision=0x5420,third=0x6520;
    const unsigned banks[]={3,2,511,3};
    const unsigned expected_bc[]={0x1235,0x1334,0x1233,0x1235};
    preloaded_rom=(uint8_t *)0x02500000;
    preloaded_bytes=4*16384;
    for(unsigned bank=0;bank<4;bank++)bank_map[bank]=preloaded_rom+bank*16384;
    bank_map[511]=preloaded_rom+preloaded_bytes;
    uint8_t *jump=preloaded_rom+from;
    jump[0]=0xc3;jump[1]=(uint8_t)target;jump[2]=(uint8_t)(target>>8);
    preloaded_rom[3*16384+(target&16383)]=0x0c;
    preloaded_rom[2*16384+(target&16383)]=0x04;
    preloaded_rom[2*16384+(collision&16383)]=0x00;
    preloaded_rom[preloaded_bytes+(target&16383)]=0x0d;
    gb.mbc=5;
    gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
    for(unsigned i=0;i<sizeof(banks)/sizeof(banks[0]);i++){
        unsigned bank=banks[i];
        gb.selected_rom_bank=(uint16_t)bank;
        refresh_read_map(&gb);
        gb.cpu_reg.pc.reg=target;gb.timer_pending=0;gb.timer_next=1000;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1)return 0x10+i;
        if(bank<GB_NATIVE_PINNED_BANK_COUNT&&
                gb_native_banked_pages[bank*GB_NATIVE_BANK_PAGE_COUNT+(target>>8)]!=
                gb_native_decoded[gb9288_native_decode_index(target,bank)])return 0x20+i;
        gb.cpu_reg.pc.reg=from;gb.cpu_reg.bc.reg=0x1234;gb.timer_pending=0;gb.timer_next=1000;
        unsigned decodes=gb_native_decode_hits+gb_native_decode_misses;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.pc.reg!=target+1||
                gb.cpu_reg.bc.reg!=expected_bc[i]||gb.timer_pending!=20||
                gb_native_decode_hits+gb_native_decode_misses-decodes!=1)return 0x30+i;
    }
    /* Bank 2's 54xx page hashes to the same slot as bank 3's 43xx page. */
    unsigned primary=gb9288_native_decode_index(target,3);
    unsigned alternate=primary^((gb_native_decode_mask+1)>>1);
    const GbNativeDecoded **target_hint=gb_native_banked_pages+3*GB_NATIVE_BANK_PAGE_COUNT+(target>>8);
    const GbNativeDecoded **collision_hint=gb_native_banked_pages+2*GB_NATIVE_BANK_PAGE_COUNT+(collision>>8);
    gb.selected_rom_bank=2;
    refresh_read_map(&gb);
    gb.cpu_reg.pc.reg=collision;gb.timer_pending=0;gb.timer_next=1000;
    if(gb9288_native_decode_index(collision,2)!=primary||
            gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1)return 0x40;
    if(alternate>=GB_NATIVE_BANK_PAGE_COUNT){
        if(*target_hint!=gb_native_decoded[primary]||*collision_hint!=gb_native_decoded[alternate])return 0x43;
        /* Bank 1's 65xx page needs that same slot with both slots occupied. */
        preloaded_rom[16384+(third&16383)]=0x00;
        gb.selected_rom_bank=1;
        refresh_read_map(&gb);
        gb.cpu_reg.pc.reg=third;gb.timer_pending=0;gb.timer_next=1000;
        if(gb9288_native_decode_index(third,1)!=primary||
                gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1||
                *collision_hint!=gb_native_decoded[alternate])return 0x44;
    }
    if(*target_hint)return 0x45;
    gb.selected_rom_bank=3;
    refresh_read_map(&gb);
    gb.cpu_reg.pc.reg=from;gb.cpu_reg.bc.reg=0x1234;gb.timer_pending=0;gb.timer_next=1000;
    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.pc.reg!=target+1||
            gb.cpu_reg.bc.reg!=0x1235||gb.timer_pending!=20)return 0x41;
    preloaded_rom=NULL;preloaded_bytes=0;clear_cache();
    if(*target_hint||*collision_hint)return 0x42;
    return 0x5a17;
}
#endif
unsigned native_cached_jump_check(void){
    if(native_core_prepare(0))return 1;
    const unsigned from=0x2220,target=0x4320;
    uint8_t *source=gb.vram+(from&4095),*destination=gb.vram+(target&4095);
    memset(gb.vram,0,sizeof(gb.vram));
    source[0]=0xc3;source[1]=(uint8_t)target;source[2]=(uint8_t)(target>>8);
    destination[0]=0x0c;
    read_map[from>>12]=gb.vram;
    read_map[target>>12]=gb.vram;
    gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
    for(unsigned scenario=0;scenario<4;scenario++){
        gb9288_native_cpu_reset();
        gb.selected_rom_bank=3;
        gb.cpu_reg.pc.reg=(uint16_t)(target+(scenario==2?1:0));
        gb.timer_pending=0;gb.timer_next=1000;
        gb9288_native_cpu_block(&gb,&gb.cpu_reg,1);
        gb.cpu_reg.pc.reg=from;gb.cpu_reg.bc.reg=0x1234;gb.timer_pending=0;gb.timer_next=1000;
        if(scenario==1){
            gb.selected_rom_bank++;
            destination[0]=0x04;
        }else if(scenario==3){
            unsigned index=gb9288_native_decode_index(target,gb.selected_rom_bank);
            gb_native_decoded_tags[index]=0;
        }
        unsigned calls=gb_native_decode_hits+gb_native_decode_misses;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.pc.reg!=target+1||
           gb.cpu_reg.bc.reg!=(scenario==1?0x1334:0x1235)||gb.timer_pending!=20||
           gb_native_decode_hits+gb_native_decode_misses-calls!=(scenario?2u:1u))return 0x100+scenario;
        destination[0]=0x0c;
    }
#ifdef GB_NATIVE_FIXED_DECODE_PAGES
    /* With a direct-mapped table these two ROM pages hash to slot 14. */
    gb9288_native_cpu_reset();
    gb.selected_rom_bank=27;
    const unsigned fixed=0x0e25;
    read_map[0]=gb.vram;
    read_map[4]=gb.vram+4096;
    gb.vram[fixed]=0x04;
    destination=gb.vram+4096+(target&4095);
    destination[0]=0xc3;destination[1]=(uint8_t)fixed;destination[2]=(uint8_t)(fixed>>8);
    gb.cpu_reg.pc.reg=fixed;gb.cpu_reg.bc.reg=0x1234;gb.timer_pending=0;gb.timer_next=1000;
    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1||!gb_native_fixed_pages[14])return 0x110;
    gb.cpu_reg.pc.reg=target;gb.timer_pending=0;gb.timer_next=1000;
    unsigned calls=gb_native_decode_hits+gb_native_decode_misses;
    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.pc.reg!=fixed+1||
       gb.cpu_reg.bc.reg!=0x1434||gb.timer_pending!=20||gb_native_decode_hits+gb_native_decode_misses-calls!=1)
        return 0x111;
#ifdef GB_NATIVE_PINNED_DECODE_PAGES
    gb9288_native_cpu_reset();
    preloaded_rom=bank_map[0]=cache[0];preloaded_bytes=16384;
    read_map[0]=preloaded_rom;
    preloaded_rom[fixed]=0x04;
    gb.cpu_reg.pc.reg=fixed;gb.cpu_reg.bc.reg=0x1234;gb.timer_pending=0;gb.timer_next=1000;
    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1||!(gb_native_fixed_pages[14]&1u))return 0x112;
    gb.cpu_reg.pc.reg=target;gb.timer_pending=0;gb.timer_next=1000;
    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.pc.reg!=fixed+1||
       gb.cpu_reg.bc.reg!=0x1434||gb.timer_pending!=20)return 0x113;
    preloaded_rom=NULL;preloaded_bytes=0;gb9288_native_cpu_reset();
#endif
#endif
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    /* Both banks enter through the native cross-page branch. A write to a
     * regular bank's hashed slot must leave the primed bank's tag intact. */
    gb9288_native_cpu_reset();
    gb_native_prime_bank=3;
    source[0]=0xc3;source[1]=(uint8_t)target;source[2]=(uint8_t)(target>>8);
    gb.vram[target&4095]=0x0c;
    gb.vram[4096+(target&4095)]=0x04;
    for(unsigned i=0;i<3;i++){
        unsigned other=i==1;
        gb.selected_rom_bank=other?0:3;
        read_map[4]=gb.vram+(other?4096:0);
        if(i<2){
            gb.cpu_reg.pc.reg=target;gb.timer_pending=0;gb.timer_next=1000;
            if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1)return 0x120+i;
        }
        gb.cpu_reg.pc.reg=from;gb.cpu_reg.bc.reg=0x1234;gb.timer_pending=0;gb.timer_next=1000;
        unsigned calls=gb_native_decode_hits+gb_native_decode_misses;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2||gb.cpu_reg.pc.reg!=target+1||
                gb.cpu_reg.bc.reg!=(other?0x1334:0x1235)||gb.timer_pending!=20||
                gb_native_decode_hits+gb_native_decode_misses-calls!=1)return 0x123+i;
    }
    gb9288_native_cpu_reset();
#endif
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_BIT_READER
unsigned native_bit_reader_check(void){
    if(native_core_prepare(0))return 1;
    uint8_t program[]={0xfa,0x44,0xc0,0x3d,0x20,0x01,0x00,0xea,0x44,0xc0,
                       0xfa,0x45,0xc0,0x07,0xea,0x45,0xc0,0xe6,0,0xc9};
    static const unsigned counters[]={0,1,2,0xff},budgets[]={1,4,8,9};
    static const unsigned deadlines[]={16,80,108,109,1000};
    static const uint16_t stacks[]={0xc080,0xc044,0xfff8};
    read_map[2]=gb.vram;
    for(unsigned bit=0;bit<8;bit++)for(unsigned n=0;n<4;n++)
        for(unsigned b=0;b<4;b++)for(unsigned d=0;d<5;d++)for(unsigned s=0;s<3;s++){
            program[18]=(uint8_t)(1u<<bit);
            uint32_t native_state=0,native_cycles=0;
            for(unsigned pass=0;pass<2;pass++){
                memcpy(gb.vram+0x200,program,sizeof(program));
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.sp.reg=stacks[s];
                gb.cpu_reg.a=0x8a;gb.cpu_reg.f.reg=0x5b;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadlines[d];memset(&gb.counter,0,sizeof(gb.counter));
                gb.wram[0x44]=(uint8_t)counters[n];gb.wram[0x45]=(uint8_t)(37*bit+13*n);
                gb.wram[0x80]=0x50;gb.wram[0x81]=0x22;
                gb.hram_io[0xf8]=0x50;gb.hram_io[0xf9]=0x22;
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadlines[d],budgets[b],0,gb.hram_io,0,&gb,budgets[b],0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_bit_reader_dispatch)return 0x100;
                    if(gb9288_native_execute(&request)!=budgets[b])return 0x101;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                    native_state=state_digest();native_cycles=gb.timer_pending;
                }else{
                    for(unsigned i=0;i<budgets[b];i++)__gb_run_cpu_cold(&gb,1);
                    if(native_state!=state_digest()||native_cycles!=gb.timer_pending)
                        return 0x200+bit*240+n*60+b*15+d*3+s;
                }
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_BIT_READER_CALL
unsigned native_bit_reader_call_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t call[]={0xcd,0x80,0x22,0};
    uint8_t reader[]={0xfa,0x44,0xc0,0x3d,0x20,0x01,0x00,0xea,0x44,0xc0,
                      0xfa,0x45,0xc0,0x07,0xea,0x45,0xc0,0xe6,0,0xc9};
    static const uint16_t stacks[]={0xc080,0xc044,0xc045,0xc046,0xc047,0xe046,0xfff8};
    static const unsigned counters[]={0,1,2,255},budgets[]={1,4,9,10},deadlines[]={24,132,133,1000};
    read_map[2]=gb.vram;
    for(unsigned layout=0;layout<2;layout++)for(unsigned bit=0;bit<8;bit++)
      for(unsigned c=0;c<4;c++)for(unsigned s=0;s<sizeof(stacks)/sizeof(stacks[0]);s++)
        for(unsigned b=0;b<4;b++)for(unsigned d=0;d<4;d++){
            unsigned counter=0x44+layout,buffer=0x45-layout;
            reader[1]=reader[8]=(uint8_t)counter;
            reader[11]=reader[15]=(uint8_t)buffer;
            reader[18]=(uint8_t)(1u<<bit);
            memcpy(gb.vram+0x200,call,sizeof(call));memcpy(gb.vram+0x280,reader,sizeof(reader));
#ifdef GB_NATIVE_BIT_READER_PAIR
            if(layout&&!c&&!s&&!b&&!d){
                uint32_t operand;
                if(gb9288_native_call_handler(0x2280,&operand)!=gb9288_native_bit_reader_pair_dispatch[bit]||
                        operand!=buffer)return 0x110+bit;
            }
#endif
            uint32_t actual=0;
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.sp.reg=stacks[s];
                gb.cpu_reg.a=0x85;gb.cpu_reg.f.reg=0x5b;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadlines[d];memset(&gb.counter,0,sizeof(gb.counter));
                memset(gb.wram+0x40,0x59,0x45);gb.hram_io[0xf6]=gb.hram_io[0xf7]=0x59;
                gb.wram[counter]=(uint8_t)counters[c];gb.wram[buffer]=(uint8_t)(bit*37+c*13);
                if(!pass){
                    gb9288_native_cpu_reset();
                    unsigned cold=gb_native_cpu_stats.cold_calls;
                    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budgets[b])!=budgets[b])return 0x100;
                    if(s<2&&c!=1&&budgets[b]==10&&deadlines[d]>132&&gb_native_cpu_stats.cold_calls!=cold)return 0x101;
                    __gb_sync_timers(&gb);actual=state_digest();
                }else{
                    for(unsigned step=0;step<budgets[b];step++)__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);
                     if(actual!=state_digest())return 0x200+layout*4096+bit*448+c*112+s*16+b*4+d;
                }
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_BIT_READER_TWICE
unsigned native_bit_reader_twice_check(void){
    if(native_core_prepare(0))return 1;
    static const struct {
        uint16_t sp,deadline;
        uint8_t count,value,budget;
    } cases[]={
        {0xc080,1000,0,0x80,22}, {0xc081,269,3,0xff,21},
        {0xc080,1000,1,0x93,21}, {0xc080,1000,2,0x27,21},
        {0xc080,268,3,0x17,21},  {0xc080,132,7,0xba,21},
        {0xc080,1000,7,0x19,20}, {0xc080,1000,8,0xc1,10},
        {0xc045,1000,7,0x19,21}, {0xc047,1000,8,0xc1,21},
        {0xe045,1000,7,0xdc,21}, {0xfff8,1000,8,0xcc,22}
    };
    uint8_t reader[]={0xfa,0x45,0xc0,0x3d,0x20,0x01,0x00,0xea,0x45,0xc0,
                      0xfa,0x44,0xc0,0x07,0xea,0x44,0xc0,0xe6,0,0xc9};
    const uint8_t *saved_fixed=read_map[2],*saved_switch=read_map[4];
    read_map[2]=gb.vram;
    read_map[4]=gb.vram+0x1000;
    /* An aliased stack can send the reference RET into the switched bank. */
    memset(gb.vram+0x1400,0,32);
    for(unsigned reg=0;reg<6;reg++)for(unsigned bit=0;bit<8;bit++){
        uint8_t code[]={0xcd,0x80,0x22,(uint8_t)(0x47|(reg<<3)),0xcd,0x80,0x22,0x04,0};
        reader[18]=(uint8_t)(1u<<bit);
        memcpy(gb.vram+0x200,code,sizeof(code));
        memcpy(gb.vram+0x280,reader,sizeof(reader));
        for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++){
            uint32_t digest=0;
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};
                gb.cpu_reg.pc.reg=0x2200;
                gb.cpu_reg.sp.reg=cases[c].sp;
                gb.cpu_reg.bc.reg=0x7643;gb.cpu_reg.de.reg=0x9288;gb.cpu_reg.hl.reg=0xc1fc;
                gb.cpu_reg.a=0x37;gb.cpu_reg.f.reg=0xb5;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0x73;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=cases[c].deadline;
                memset(&gb.counter,0,sizeof(gb.counter));
                memset(gb.wram,0x59,sizeof(gb.wram));
                gb.hram_io[0xf6]=gb.hram_io[0xf7]=0x59;
                gb.wram[0x45]=cases[c].count;
                gb.wram[0x44]=cases[c].value;
                unsigned budget=cases[c].budget;
                if(!pass){
                    gb9288_native_cpu_reset();
                    if(!c){
                        GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                        gb9288_native_decode(&request);
                        if(request.decoded[0].handler!=gb9288_native_bit_reader_twice_dispatch[8*reg+bit]||
                                request.decoded[0].immediate!=0x44)return 0x100+8*reg+bit;
                    }
                    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 0x140;
                    __gb_sync_timers(&gb);
                    digest=state_digest();
                }else{
                    for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);
                    if(digest!=state_digest())return 0x200+(8*reg+bit)*16+c;
                }
            }
        }
    }
    read_map[2]=saved_fixed;
    read_map[4]=saved_switch;
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_NIBBLE_READ
unsigned native_nibble_read_check(void){
    if(native_core_prepare(0))return 1;
    static const uint16_t addresses[]={0xc044,0xd155,0x8a0f,0xff04};
    static const unsigned budgets[]={1,4,5,6},deadlines[]={36,40,41,1000};
    uint8_t code[]={0x7e,0xcb,0x40,0x20,2,0xcb,0x37,0xe6,0x0f,0,0};
    read_map[2]=gb.vram;
    if(gb9288_native_nibble_read(code,8,&(uint32_t){0}))return 2;
    for(unsigned reg=0;reg<6;reg++)for(unsigned bit=0;bit<8;bit++)
        for(unsigned branch=0;branch<2;branch++)for(unsigned sample=0;sample<4;sample++)
        for(unsigned b=0;b<4;b++){
            unsigned deadline=deadlines[(b+sample+bit)&3],budget=budgets[b];
            unsigned value=sample*0x55,address=addresses[sample];
            uint32_t expected=0;
            code[2]=(uint8_t)(0x40+8*bit+reg);
            code[3]=(uint8_t)(0x20+8*branch);
            code[8]=(uint8_t)(b%2?0x0f:0x83);
            memcpy(gb.vram+0x200,code,sizeof(code));
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};
                gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.sp.reg=0xc080;
                gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=(uint16_t)(0x0101u*value);
                gb.cpu_reg.hl.reg=(uint16_t)address;gb.cpu_reg.a=0x96;gb.cpu_reg.f.reg=0xff;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0xc3;gb.hram_io[IO_LY]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                gb.rtc_real.reg.high=0x40;
                gb.wram[0x44]=0x89;gb.wram[0x1155]=0xae;gb.vram[0xa0f]=0x10;
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_nibble_dispatch[reg])return 3;
                    if(gb9288_native_execute(&request)!=budget)return 4;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                actual=digest_bytes(actual,gb.hram_io,sizeof(gb.hram_io));
                if(!pass)expected=actual;
                else if(actual!=expected)return 0x100+256*reg+32*bit+16*branch+4*sample+b;
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_LOAD_WORD
unsigned native_load_word_check(void){
    if(native_core_prepare(0))return 1;
    static const unsigned deadlines[]={16,39,40,41,52,1000};
    read_map[2]=gb.vram;
    for(unsigned jump=0;jump<2;jump++)for(unsigned pair=0;pair<3;pair++)
        for(unsigned odd=0;odd<2;odd++)for(unsigned budget=1;budget<=6;budget++){
            unsigned high=jump?14:7,base=0x40+odd,deadline=deadlines[(jump+pair+odd+budget)%6];
            uint8_t code[20]={0xfa,(uint8_t)base,0xc0,(uint8_t)(0x4f+16*pair),
                              0xfa,(uint8_t)(base+1),0xc0};
            if(jump){code[7]=0x18;code[8]=5;memset(code+9,0xd3,5);}
            code[high]=(uint8_t)(0x47+16*pair);
            uint32_t ignored,snapshot=0;
            if(gb9288_native_load_word(&gb,code,high,&ignored))return 2;
            memcpy(gb.vram+0x200,code,sizeof(code));
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                gb.cpu_reg.a=0x91;gb.cpu_reg.f.reg=0x5b;
                gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=gb.cpu_reg.hl.reg=0x6457;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0xc3;gb.hram_io[IO_LY]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                gb.wram[base]=0x35;gb.wram[base+1]=0xa8;
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_load_word_dispatch[6*jump+2*pair+odd])return 3;
                    if(gb9288_native_execute(&request)!=budget)return 4;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                if(!pass)snapshot=actual;
                else if(snapshot!=actual)return 0x100+36*jump+12*pair+6*odd+budget;
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_COUNTER_PAIR
unsigned native_counter_pair_check(void){
    if(native_core_prepare(0))return 1;
    uint8_t code[]={0xfa,0x43,0xc1,0x47,0xfa,0x80,0xc0,0x3c,0xb8,0x28,11,
                    0xea,0x80,0xc0,0xfa,0x80,0xc0,0x3c,0xea,0x80,0xc0,0xc0};
    static const int distances[]={-32,-1,0,31};
    static const unsigned values[]={0x00,0x0f,0xfe,0xff};
    static const unsigned budgets[]={1,6,9,10,11},deadlines[]={16,88,104,105,1000};
    uint32_t operand;
    if(gb9288_native_counter_pair(code,20,&operand))return 2;
    code[19]++;
    if(gb9288_native_counter_pair(code,sizeof(code),&operand))return 3;
    read_map[2]=gb.vram;
    memset(gb.vram+0x200,0,128);
    for(unsigned reg=0;reg<6;reg++)for(unsigned sample=0;sample<4;sample++)
        for(unsigned d=0;d<4;d++)for(unsigned b=0;b<5;b++){
            unsigned second=(unsigned)(0x80+distances[d]),value=values[sample];
            unsigned budget=budgets[b],deadline=deadlines[(sample+d+b)%5];
            unsigned limit=sample==0?(value+1)&255:sample==2?255:sample==3?1:0;
            uint32_t expected=0;
            code[3]=(uint8_t)(0x47+reg*8);code[8]=(uint8_t)(0xb8+reg);
            code[15]=code[19]=(uint8_t)second;
            memcpy(gb.vram+0x200,code,sizeof(code));
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.sp.reg=0xc180;
                gb.cpu_reg.a=0x95;gb.cpu_reg.f.reg=0x5b;
                gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=gb.cpu_reg.hl.reg=0x6438;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0xc3;gb.hram_io[IO_LY]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                gb.wram[second]=(uint8_t)(255-16*sample);gb.wram[0x80]=(uint8_t)value;
                gb.wram[0x143]=(uint8_t)limit;gb.wram[0x180]=0x60;gb.wram[0x181]=0x22;
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_counter_pair_dispatch[reg])return 4;
                    if(gb9288_native_execute(&request)!=budget)return 5;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                actual=digest_bytes(actual,gb.wram+0x60,64);
                if(!pass)expected=actual;
                else if(actual!=expected)return 0x100+80*reg+20*sample+5*d+b;
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_TABLE_SCAN
unsigned native_table_scan_check(void){
    if(native_core_prepare(0))return 1;
    static const unsigned budgets[]={1,5,6,7,12,13,19};
    static const unsigned deadlines[]={16,47,48,49,96,97,1000};
    static const unsigned tables[]={0xc100,0xcfff,0xdfff,0xff81};
    static const uint8_t pairs[]={0x12,0x5f,0x91,0xa3,0x5b,0x3d,0x33,0x67,0xe1,0x43};
    static const uint8_t keys[]={0x80,0x25,0x47,0xa2};
    uint8_t code[]={0x2a,0xfe,0xe1,0x28,0x04,0xb8,0x2a,0x20,0xf7};
    read_map[2]=gb.vram;
    memset(gb.vram+0x200,0,48);
    for(unsigned reg=0;reg<4;reg++)for(unsigned table=0;table<4;table++)for(unsigned stop=0;stop<3;stop++)
        for(unsigned b=0;b<7;b++)for(unsigned d=0;d<7;d++){
            unsigned budget=budgets[b],deadline=deadlines[d],start=tables[table];
            uint32_t expected=0;
            code[5]=(uint8_t)(0xb8+reg);
            memcpy(gb.vram+0x200,code,sizeof(code));
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                gb.cpu_reg.a=0xd5;gb.cpu_reg.f.reg=0xb0;
                gb.cpu_reg.bc.reg=0x8025;gb.cpu_reg.de.reg=0x47a2;gb.cpu_reg.hl.reg=(uint16_t)start;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0x73;gb.hram_io[IO_LY]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                for(unsigned i=0;i<sizeof(pairs);i++){
                    unsigned byte=i==2&&stop==0?keys[reg]:i==2&&stop==1?0xe1:pairs[i];
                    __gb_write(&gb,(uint16_t)(start+i),(uint8_t)byte);
                }
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_table_scan_dispatch[reg])return 2;
                    if(gb9288_native_execute(&request)!=budget)return 3;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                if(!pass)expected=actual;
                else if(actual!=expected)return 0x100+(((reg*4+table)*3+stop)*7+b)*7+d;
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_STRIDED_TILE_COPY
unsigned native_strided_tile_check(void){
    if(native_core_prepare(0))return 1;
    static const struct {uint16_t dst,src,sp,stride;} cases[]={
        {0xc180,0xd000,0xdff0,9},     /* Separate buffers and a 12-byte row stride. */
        {0xc181,0xc180,0xdff0,1},     /* Forward overlap. */
        {0xc180,0xc181,0xdff0,5},     /* Backward overlap. */
        {0xc180,0xdfee,0xdff0,9},     /* Source includes the pushed BC. */
        {0xdfee,0xc100,0xdff0,9},     /* Destination overwrites the pushed BC. */
        {0xc180,0xcffe,0xdff0,9},     /* Source crosses a mapped page. */
        {0xcffe,0xc100,0xdff0,9},     /* Destination crosses an ordinary WRAM page. */
        {0xdffd,0xc100,0xdff0,9},     /* Destination ends in the WRAM mirror. */
        {0xc180,0xc100,0xc001,9},     /* Stack crosses the WRAM boundary. */
        {0xc180,0xc100,0xdff0,0xffff} /* ADD HL,BC wraps and sets carry. */
    };
    static const unsigned budgets[]={1,17,18,19,35,36,54};
    static const unsigned deadlines[]={155,156,159,160,161,320,321,2048};
    static const uint8_t counts[]={1,2,0};
    uint8_t code[]={0xc5,0x1a,0x22,0x13,0x1a,0x22,0x13,0x1a,0x22,0x13,0x1a,0x77,0x13,
                    0x01,0,0,0x09,0xc1,0x0d,0x20,0xeb};
    read_map[2]=gb.vram;
    memset(gb.vram+0x200,0,128);
    code[20]^=1;
    if(gb9288_native_strided_tile_shape(code))return 2;
    code[20]^=1;
    for(unsigned c=0;c<sizeof(cases)/sizeof(*cases);c++){
        code[14]=(uint8_t)cases[c].stride;
        code[15]=(uint8_t)(cases[c].stride>>8);
        memcpy(gb.vram+0x200,code,sizeof(code));
        for(unsigned n=0;n<sizeof(counts);n++)for(unsigned b=0;b<sizeof(budgets)/sizeof(*budgets);b++)
            for(unsigned d=0;d<sizeof(deadlines)/sizeof(*deadlines);d++){
                unsigned budget=budgets[b],deadline=deadlines[d];
                uint32_t expected=0;
                for(unsigned pass=0;pass<2;pass++){
                    gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                    gb.cpu_reg.a=0x14;gb.cpu_reg.f.reg=0xb7;
                    gb.cpu_reg.bc.reg=(uint16_t)(0x8100|counts[n]);
                    gb.cpu_reg.de.reg=cases[c].src;gb.cpu_reg.hl.reg=cases[c].dst;gb.cpu_reg.sp.reg=cases[c].sp;
                    gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                    gb.hram_io[IO_DIV]=0x73;gb.hram_io[IO_LY]=0;
                    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                    gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                    memset(gb.wram,0,sizeof(gb.wram));
                    for(unsigned i=0;i<16;i++)__gb_write(&gb,(uint16_t)(cases[c].src+i),(uint8_t)(31*i+73));
                    if(!pass){
                        gb9288_native_cpu_reset();
                        GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                        request.vram=gb.vram;
                        gb9288_native_decode(&request);
                        if(request.decoded[0].handler!=gb9288_native_strided_tile_dispatch)return 3;
                        if(gb9288_native_execute(&request)!=budget)return 4;
                        gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                    }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);
                    uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                    actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                    actual=digest_bytes(actual,gb.wram,sizeof(gb.wram));
                    if(!pass)expected=actual;
                    else if(actual!=expected)return 0x100+(((c*3+n)*7+b)*8+d);
                }
            }
    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_IO_ADDS_COPY
unsigned native_io_adds_copy_check(void){
    if(native_core_prepare(0))return 1;
    static const struct {uint16_t source,target;} addresses[]={
        {0x2350,0xc160},{0xc180,0xc181},{0xcfff,0xc0fe},{0xc130,0xc0ff},
        {0xdfff,0xc180},{0xff80,0xdfe0},{0xc130,0xe080},{0xc130,0x8120},{0xc136,0xff8f}
    };
    static const uint8_t inputs[][6]={
        {17,33,19,88,2,5},{255,255,0,0,1,1},{0x15,0x0f,0x5f,0x33,0xfa,0xbd},{0,0,0,0,0,0}
    };
    static const unsigned budgets[]={1,4,6,10,11,12};
    static const unsigned deadlines[]={12,35,87,88,89,2000};
    uint8_t code[]={0xf0,0x90,0xc6,0,0x86,0x12,0x23,0xf0,0x91,0xc6,0,0x86,0x1c,0x12,0x1c,0};
    uint8_t *program=gb.vram+0x200;
    read_map[2]=gb.vram;
    code[14]=0x1d;
    if(gb9288_native_io_adds_copy(code))return 2;
    code[14]=0x1c;
    for(unsigned c=0;c<sizeof(addresses)/sizeof(*addresses);c++)for(unsigned n=0;n<sizeof(inputs)/sizeof(*inputs);n++)
        for(unsigned b=0;b<sizeof(budgets)/sizeof(*budgets);b++)for(unsigned d=0;d<sizeof(deadlines)/sizeof(*deadlines);d++){
            unsigned budget=budgets[b],deadline=deadlines[d],source=addresses[c].source;
            uint32_t expected=0;
            code[3]=inputs[n][4];code[10]=inputs[n][5];
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                gb.cpu_reg.a=0x65;gb.cpu_reg.f.reg=0xb7;gb.cpu_reg.sp.reg=0xdff0;
                gb.cpu_reg.hl.reg=(uint16_t)source;gb.cpu_reg.de.reg=addresses[c].target;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0x73;gb.hram_io[IO_LY]=0;
                gb.hram_io[0x90]=inputs[n][2];gb.hram_io[0x91]=inputs[n][3];
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                memset(gb.wram,0,sizeof(gb.wram));
                gb.vram[0x120]=gb.vram[0x121]=gb.hram_io[0x8f]=0;
                memcpy(program,code,sizeof(code));
                if(source==0x2350){gb.vram[0x350]=inputs[n][0];gb.vram[0x351]=inputs[n][1];}
                else{
                    __gb_write(&gb,(uint16_t)source,inputs[n][0]);
                    __gb_write(&gb,(uint16_t)(source+1),inputs[n][1]);
                }
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_io_adds_copy_dispatch)return 3;
                    if(gb9288_native_execute(&request)!=budget)return 4;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                actual=digest_bytes(actual,gb.wram,sizeof(gb.wram));
                actual=digest_bytes(actual,gb.vram+0x120,2);
                actual=digest_bytes(actual,gb.hram_io+0x8f,3);
                if(!pass)expected=actual;
                else if(actual!=expected)return 0x100+(((c*4+n)*6+b)*6+d);
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_CB_ARITHMETIC
volatile uint32_t native_cb_arithmetic_failure[8];
unsigned native_cb_arithmetic_check(void){
    static const uint8_t programs[][9]={
        {0xcb,0x37,0xe6,0,0xfe,0},{0xcb,0x27,0xcb,0x27,0x4f,0xcb,0x27,0x81,0x80}
    };
    static const uint8_t lengths[]={6,9};
    static const uint8_t masks[]={0x00,0xff,0x0f,0xf0,0x55,0xaa,0x10,0x81};
    static const struct {uint16_t pc,budget,deadline;} limits[]={
        {0x2200,8,1000},{0x2200,2,60},{0x2200,3,24},{0x2200,6,36},
        {0x22f7,6,37},{0x22fa,6,25},{0x22fc,8,100},{0x2200,9,72}
    };
    if(native_core_prepare(0))return 1;
    read_map[2]=gb.vram;
    unsigned sample=0;
    for(unsigned kind=0;kind<2;kind++)for(unsigned value=0;value<256;value++)
        for(unsigned boundary=0;boundary<sizeof(limits)/sizeof(*limits);boundary++,sample++){
            unsigned pc=limits[boundary].pc,budget=limits[boundary].budget,deadline=limits[boundary].deadline;
            uint8_t mask=masks[boundary];
            unsigned swapped=((value<<4)|(value>>4))&mask;
            unsigned length=lengths[kind];
            uintptr_t group=kind?gb9288_native_shift_add_dispatch:gb9288_native_nibble_compare_dispatch;
            uint32_t expected=0;
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=(uint16_t)pc;
                gb.cpu_reg.sp.reg=0xdff0;gb.cpu_reg.a=(uint8_t)value;
                gb.cpu_reg.bc.reg=(uint16_t)((uint8_t)(value*7+boundary*29)<<8|0x52);
                gb.cpu_reg.f.reg=(uint8_t)(0xb0|(value&15));
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                uint8_t *program=gb.vram+(pc&0xfff);
                memset(gb.vram+0x200,0,512);memcpy(program,programs[kind],sizeof(programs[0]));
                if(!kind){
                    program[3]=mask;
                    program[5]=(uint8_t)(value%3==0?swapped:value*13+boundary);
                }
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    uintptr_t handler=request.decoded[pc&255].handler;
                    if((handler==group)!=((pc&255)+length<=256)){
                        native_cb_arithmetic_failure[0]=sample;native_cb_arithmetic_failure[1]=pc;
                        native_cb_arithmetic_failure[2]=length;native_cb_arithmetic_failure[3]=handler;
                        native_cb_arithmetic_failure[4]=group;native_cb_arithmetic_failure[5]=gb.vram[pc&0xfff];
                        native_cb_arithmetic_failure[6]=gb.vram[(pc&0xfff)+1];
                        return 0x10000+sample;
                    }
                    if(gb9288_native_execute(&request)!=budget)return 0x20000+sample;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                if(!pass)expected=actual;
                else if(actual!=expected)return 0x30000+sample;
            }
        }
    return 0x5a17;
}
#endif
#if defined(GB_NATIVE_STRIDE_FILL) && defined(PEANUT_GB_BULK_TRANSFERS)
unsigned native_stride_fill_check(void){
    static const uint8_t code[]={0xbd,0xc8,0x70,0x19,0x18,0xfa};
    static const uint16_t starts[]={0x2200,0x22fa,0x22fc};
    static const struct {uint16_t address,stride;uint8_t end;} cases[]={
        {0xc104,4,0x14},{0xc0fc,5,0x0b},{0xcfff,1,0x02},{0xdfff,1,0x02},
        {0xe13a,3,0x43},{0xc23f,0,0x40},{0xc23f,0,0x3f},{0xcefc,0xfffe,0xf4},
        {0xc100,0x1000,0x35},{0xdffa,2,0x00}
    };
    static const unsigned budgets[]={1,4,5,9,10,21},deadlines[]={5,39,40,41,79,80,81,256};
    if(native_core_prepare(0))return 1;
    read_map[2]=gb.vram;
    unsigned sample=0;
    for(unsigned p=0;p<sizeof(starts)/sizeof(*starts);p++)
        for(unsigned c=0;c<sizeof(cases)/sizeof(*cases);c++)
            for(unsigned b=0;b<sizeof(budgets)/sizeof(*budgets);b++)
                for(unsigned d=0;d<sizeof(deadlines)/sizeof(*deadlines);d++,sample++){
                    unsigned pc=starts[p],budget=budgets[b],deadline=deadlines[d];
                    uint32_t expected=0;
                    for(unsigned pass=0;pass<2;pass++){
                        gb.cpu_reg=(struct cpu_registers_s){0};
                        gb.cpu_reg.pc.reg=(uint16_t)pc;gb.cpu_reg.sp.reg=0xdff0;
                        gb.cpu_reg.hl.reg=cases[c].address;gb.cpu_reg.de.reg=cases[c].stride;
                        gb.cpu_reg.a=cases[c].end;gb.cpu_reg.bc.reg=0x3ac5;gb.cpu_reg.f.reg=(uint8_t)(0xb0|(sample&15));
                        gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                        gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                        gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                        memset(gb.wram,0xa5,sizeof(gb.wram));gb.wram[0x1ff0]=8;gb.wram[0x1ff1]=0x23;
                        memset(gb.vram+0x200,0,512);memcpy(gb.vram+(pc&0xfff),code,sizeof(code));
                        if(!pass){
                            gb9288_native_cpu_reset();
                            GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                            request.vram=gb.vram;
                            gb9288_native_decode(&request);
                            uintptr_t handler=request.decoded[pc&255].handler;
                            if((handler==gb9288_native_stride_fill_dispatch)!=((pc&255)+sizeof(code)<=256))return 2;
                            if(gb9288_native_execute(&request)!=budget)return 3;
                            gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                        }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                        __gb_sync_timers(&gb);
                        uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                        actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                        actual=digest_bytes(actual,gb.wram,sizeof(gb.wram));
                        if(!pass)expected=actual;
                        else if(actual!=expected)return 0x100+sample;
                    }
                }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_SHIFT_SUBTRACT
unsigned native_shift_subtract_check(void){
    static const uint8_t code[]={
        0xea,0x14,0xc0,0xcb,0x15,0xcb,0x14,0xcb,0x11,0xcb,0x10,0xc5,
        0x79,0x9b,0x4f,0x78,0x9a,0x47,0x3f,0x38,3,0xc1,0x18,2,0x33,0x33,
        0xfa,0x14,0xc0,0x3d,0x20,0xe0
    };
    static const uint16_t starts[]={0x2200,0x22e0,0x22e2},stacks[]={0xd800,0xc015,0xc016,0xe001,0xffaa};
    static const unsigned budgets[]={18,19,20,38},deadlines[]={148,152,156,157,313,1024};
    static const struct {uint16_t bc,de,hl;uint8_t a,f;} inputs[]={
        {0x8000,0xffff,0xc4a8,2,0x10},{0x07fe,0x0ffe,0x78aa,1,0},
        {0x3031,0x6062,0x8001,0,0x10},{0x8000,0,0xff00,16,0x10},{0xffff,0xffff,0x00fd,2,0}
    };
    if(native_core_prepare(0))return 1;
    read_map[2]=gb.vram;
    unsigned sample=0;
    for(unsigned p=0;p<sizeof(starts)/sizeof(*starts);p++)
        for(unsigned s=0;s<sizeof(stacks)/sizeof(*stacks);s++)
            for(unsigned n=0;n<sizeof(inputs)/sizeof(*inputs);n++)
                for(unsigned b=0;b<sizeof(budgets)/sizeof(*budgets);b++)
                    for(unsigned d=0;d<sizeof(deadlines)/sizeof(*deadlines);d++,sample++){
                        unsigned pc=starts[p],budget=budgets[b],deadline=deadlines[d];
                        uint32_t expected=0;
                        for(unsigned pass=0;pass<2;pass++){
                            gb.cpu_reg=(struct cpu_registers_s){0};
                            memset(gb.vram+0x200,0,512);memcpy(gb.vram+(pc&0xfff),code,sizeof(code));
                            gb.cpu_reg.pc.reg=(uint16_t)pc;gb.cpu_reg.sp.reg=stacks[s];
                            gb.cpu_reg.bc.reg=inputs[n].bc;gb.cpu_reg.de.reg=inputs[n].de;
                            gb.cpu_reg.hl.reg=inputs[n].hl;gb.cpu_reg.a=inputs[n].a;gb.cpu_reg.f.reg=inputs[n].f;
                            gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                            gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                            gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                            memset(gb.wram,0xa5,sizeof(gb.wram));
                            gb.hram_io[0xa8]=gb.hram_io[0xa9]=0xa5;
                            if(!pass){
                                gb9288_native_cpu_reset();
                                GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                                request.vram=gb.vram;
                                gb9288_native_decode(&request);
                                uintptr_t handler=request.decoded[pc&255].handler;
                                if((handler==gb9288_native_shift_subtract_dispatch)!=((pc&255)+sizeof(code)<=256))return 2;
                                if(gb9288_native_execute(&request)!=budget)return 3;
                                gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                            }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                            __gb_sync_timers(&gb);
                            uint32_t actual=digest_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
                            actual=digest_bytes(actual,&gb.counter,sizeof(gb.counter));
                            actual=digest_bytes(actual,gb.wram,sizeof(gb.wram));
                            actual=digest_bytes(actual,gb.hram_io+0xa8,2);
                            if(pass&&actual!=expected)return 0x100+sample;
                            expected=actual;
                        }
                    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_MBC1_BANK
unsigned native_mbc1_bank_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t code[]={0xea,0x10,0x30,0xc3,0x00,0x42};
    memcpy(gb.vram+0x200,code,sizeof(code));
    read_map[2]=gb.vram;
    gb.mbc=1;gb.num_rom_banks_mask=3;
    gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
    for(unsigned bank=0;bank<4;bank++){
        bank_map[bank]=cache[bank];
        cache[bank][0x200]=0x06;
        cache[bank][0x201]=(uint8_t)(0xa0+bank);
    }
    for(unsigned mode=0;mode<=1;mode++)for(unsigned value=0;value<256;value++){
        unsigned bank=value&31;
        bank=(bank?bank:1)&3;
        gb.cart_mode_select=(bool)mode;
        gb.selected_rom_bank=3;refresh_switch_read_map(&gb);
        gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.a=(uint8_t)value;
        gb.timer_pending=0;gb.timer_next=1000;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,3)!=3||gb.cpu_reg.pc.reg!=0x4202||
                gb.cpu_reg.bc.bytes.b!=0xa0+bank||gb.selected_rom_bank!=bank||gb.timer_pending!=40||
                read_map[2]!=gb.vram)return 0x100+value+mode*256;
        for(unsigned page=0;page<4;page++)
            if(read_map[4+page]!=cache[bank]+page*4096)return 0x300+value+mode*256;
    }
    gb.selected_rom_bank=3;refresh_switch_read_map(&gb);bank_map[2]=NULL;
    gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.a=2;
    GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,1);
    request.deadline=1000;
    request.allow_fallback=0;
    gb9288_native_decode(&request);
    if(gb9288_native_execute(&request)||request.cycles||gb.cpu_reg.pc.reg!=0x2200||
            gb.selected_rom_bank!=3||read_map[4]!=cache[3])return 0x500;
    bank_map[2]=cache[2];request.deadline=12;
    if(gb9288_native_execute(&request)||request.cycles||gb.cpu_reg.pc.reg!=0x2200||
            gb.selected_rom_bank!=3||read_map[4]!=cache[3])return 0x501;
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_MBC3_BANK
#ifdef GB_NATIVE_MBC1_BANK
static unsigned native_mapper_leaf_cases(void){
    static const uint8_t caller[]={0xcd,0x80,0x22};
    static const uint8_t constant[]={0x3e,0x42,0xea,0x00,0x21,0xc9};
    static const uint8_t mirror[]={0xea,0x00,0x21,0xea,0x20,0xc1,0xc9};
    memcpy(gb.vram+0x260,caller,sizeof(caller));
    for(unsigned kind=0;kind<4;kind++){
        unsigned writes_mirror=kind>=2,clocks=writes_mirror?72:64;
        gb.mbc=(kind&1)?3:1;
        if(writes_mirror)memcpy(gb.vram+0x280,mirror,sizeof(mirror));
        else memcpy(gb.vram+0x280,constant,sizeof(constant));
        for(unsigned scenario=0;scenario<(writes_mirror?6u:5u);scenario++){
            unsigned sp=scenario==0?0xfff0:scenario==5?0xc121:0xc141;
            unsigned budget=scenario==2?3:4;
            uint8_t *stack=sp>=0xff80?gb.hram_io+(sp&255u)-2:gb.wram+(sp&8191u)-2;
            gb9288_native_cpu_reset();
            gb.selected_rom_bank=3;refresh_switch_read_map(&gb);
            bank_map[2]=scenario==4?NULL:cache[2];
            gb.cpu_reg.pc.reg=0x2260;gb.cpu_reg.sp.reg=(uint16_t)sp;
            gb.cpu_reg.a=writes_mirror?0x42:0x83;gb.cpu_reg.f.reg=0xb0;
            gb.timer_pending=0;gb.timer_next=1000;
            stack[0]=0x5a;stack[1]=0xa5;
            if(scenario!=5)gb.wram[0x120]=0x15;
            GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
            request.allow_fallback=0;
            request.deadline=scenario==3?clocks:1000;
            gb9288_native_decode(&request);
            unsigned handler=writes_mirror?1+(kind&1):0;
            if(!request.decoded||request.decoded[0x60].handler!=gb9288_native_mapper_leaf_dispatch[handler])
                return 0x600+kind*16+scenario;
            unsigned steps=gb9288_native_execute(&request);
            bank_map[2]=cache[2];
            if(scenario>=2){
                if(steps||request.cycles||gb.selected_rom_bank!=3||read_map[4]!=cache[3]||
                        gb.cpu_reg.pc.reg!=0x2260||stack[0]!=0x5a||stack[1]!=0xa5)
                    return 0x640+kind*16+scenario;
            }else{
                if(steps!=4||request.cycles!=clocks||gb.selected_rom_bank!=2||
                        gb.cpu_reg.pc.reg!=0x2263||gb.cpu_reg.sp.reg!=sp||gb.cpu_reg.a!=0x42||
                        gb.cpu_reg.f.reg!=0xb0||stack[0]!=0x63||stack[1]!=0x22||
                        gb.wram[0x120]!=(writes_mirror?0x42:0x15))return 0x680+kind*16+scenario;
                for(unsigned page=0;page<4;page++)
                    if(read_map[4+page]!=cache[2]+page*4096)return 0x6c0+kind*16+scenario;
            }
        }
    }
    return 0x5a17;
}
#endif
unsigned native_mbc3_bank_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t fixed_code[]={0xea,0x00,0x20,0xc3,0x00,0x42};
    memcpy(gb.vram+0x200,fixed_code,sizeof(fixed_code));
    read_map[2]=gb.vram;
    gb.mbc=3;gb.cart_is_mbc3O=false;gb.num_rom_banks_mask=3;
    gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
    for(unsigned bank=0;bank<4;bank++){
        bank_map[bank]=cache[bank];
        cache[bank][0x200]=0x06; /* LD B,identifying byte */
        cache[bank][0x201]=(uint8_t)(0xab+bank);
    }
    for(unsigned value=0;value<256;value++){
        unsigned bank=value&0x7f;
        if(!bank)bank=1;
        bank&=3;
        gb.selected_rom_bank=3;refresh_switch_read_map(&gb);
        gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.a=(uint8_t)value;
        gb.timer_pending=0;gb.timer_next=1000;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,3)!=3||gb.cpu_reg.pc.reg!=0x4202||
           gb.cpu_reg.bc.bytes.b!=0xab+bank||gb.selected_rom_bank!=bank||gb.timer_pending!=40||
           read_map[2]!=gb.vram)return 0x100+value;
        for(unsigned page=0;page<4;page++)
            if(read_map[4+page]!=cache[bank]+page*4096)return 0x200+value;
    }
    gb.selected_rom_bank=3;refresh_switch_read_map(&gb);bank_map[2]=NULL;
    gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.a=2;
    GbNativeCpuRequest request={&gb.cpu_reg,read_map,1000,1,0,gb.hram_io,0,&gb,1,0,0,~0u,NULL,0};
    gb9288_native_decode(&request);
    if(gb9288_native_execute(&request)||request.cycles||gb.cpu_reg.pc.reg!=0x2200||
       gb.selected_rom_bank!=3||read_map[4]!=cache[3])return 0x300;
    bank_map[2]=cache[2];
    request.deadline=12;
    if(gb9288_native_execute(&request)||request.cycles||gb.cpu_reg.pc.reg!=0x2200||
       gb.selected_rom_bank!=3||read_map[4]!=cache[3])return 0x301;

    static const uint8_t wrapper[]={0xf0,0xb2,0xf5,0x3e,2,0xe0,0xb2,0xea,0x02,0x21,
                                    0xcd,0x10,0x42,0xf1,0xe0,0xb2,0xea,0x02,0x21,0xc9};
    memcpy(gb.vram+0x220,wrapper,sizeof(wrapper));
    cache[2][0x210]=0xc9;
    for(unsigned parity=0;parity<2;parity++)for(unsigned budget=5;budget<=6;budget++){
        unsigned sp=0xdff0+parity,offset=sp-0xc000;
        gb9288_native_cpu_reset();
        gb.selected_rom_bank=3;refresh_switch_read_map(&gb);
        gb.cpu_reg.pc.reg=0x2220;gb.cpu_reg.sp.reg=(uint16_t)sp;
        gb.cpu_reg.f.reg=0xb0;gb.cpu_reg.a=0x42;gb.hram_io[0xb2]=0x83;
        gb.wram[offset]=0x4d;gb.wram[offset+1]=0x22;
        gb.timer_pending=0;gb.timer_next=1000;
        gb9288_native_decode(&request);
        if(!request.decoded||request.decoded[0x20].handler!=gb9288_native_mbc3_wrapper_dispatch[0])return 0x302;
        gb.cpu_reg.pc.reg=0x222d;
        gb9288_native_decode(&request);
        if(!request.decoded||request.decoded[0x2d].handler!=gb9288_native_mbc3_wrapper_dispatch[1])return 0x309;
        gb.cpu_reg.pc.reg=0x2220;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 0x303;
        if(budget==5&&gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1)return 0x304;
        if(gb.cpu_reg.pc.reg!=0x4210||gb.cpu_reg.sp.reg!=sp-4||gb.selected_rom_bank!=2||
                gb.hram_io[0xb2]!=2||gb.timer_pending!=88||gb.wram[offset-1]!=0x83||
                gb.wram[offset-2]!=0xb0||gb.wram[offset-3]!=0x22||gb.wram[offset-4]!=0x2d)return 0x305;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1||gb.cpu_reg.pc.reg!=0x222d||
                gb9288_native_cpu_block(&gb,&gb.cpu_reg,4)!=4)return 0x306;
        if(gb.cpu_reg.pc.reg!=0x224d||gb.cpu_reg.sp.reg!=sp+2||gb.selected_rom_bank!=3||
                gb.hram_io[0xb2]!=0x83||gb.cpu_reg.a!=0x83||gb.cpu_reg.f.reg!=0xb0||gb.timer_pending!=160)
            return 0x307;
        for(unsigned page=0;page<4;page++)if(read_map[4+page]!=cache[3]+page*4096)return 0x308;
    }
#ifdef GB_NATIVE_MBC1_BANK
    return native_mapper_leaf_cases();
#else
    return 0x5a17;
#endif
}
#endif
#ifdef GB_ENABLE_MAPPED_CART_RAM
unsigned native_cart_ram_check(void){
    if(native_core_prepare(0))return 1;
    static const struct {uint8_t mbc,enabled,mode,bank,mapped;} cases[]={
        {3,1,0,3,1},{3,0,0,3,0},{3,1,0,8,0},{2,1,0,0,0},
        {1,1,0,2,1},{1,1,1,2,1},{5,1,0,7,1}
    };
    static const uint16_t addresses[]={0xa000,0xafff,0xb000,0xbfff};
    static const uint8_t opcodes[]={0x02,0x12,0x22,0x32,0x77,0xea};
    const uint32_t saved_size=ram_size;
    for(unsigned test=0;test<sizeof(cases)/sizeof(cases[0])+1;test++){
        unsigned partial=test==sizeof(cases)/sizeof(cases[0]),scenario=partial?0:test;
        ram_size=partial?2048:saved_size;
        for(unsigned op=0;op<sizeof(opcodes);op++)
        for(unsigned address=0;address<sizeof(addresses)/sizeof(addresses[0]);address++){
            for(unsigned value=0;value<2;value++){
                uint32_t native_state=0,native_cycles=0;
                int native_dirty=0;
                for(unsigned pass=0;pass<2;pass++){
                    gb.mbc=cases[scenario].mbc;gb.cart_ram=1;gb.num_ram_banks=4;
                    gb.enable_cart_ram=cases[scenario].enabled;gb.cart_mode_select=cases[scenario].mode;
                    gb.cart_ram_bank=cases[scenario].bank;
                    gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                    gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=gb.cpu_reg.hl.reg=addresses[address];
                    gb.cpu_reg.a=value?0x36:0x12;
                    gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                    gb.rtc_real.reg.sec=0;gb.rtc_latched.reg.sec=0;
                    gb.timer_pending=0;gb.timer_next=1000;
                    memset(ram,0x12,ram_size);ram_dirty=0;
                    gb.vram[0x200]=opcodes[op];
                    if(opcodes[op]==0xea){
                        gb.vram[0x201]=(uint8_t)addresses[address];
                        gb.vram[0x202]=(uint8_t)(addresses[address]>>8);
                    }
                    gb.vram[0x200+gb_native_lengths[opcodes[op]]]=0x0a;
                    read_map[2]=gb.vram;refresh_cart_read_map(&gb);
                    if((read_map[10]!=NULL)!=(!partial&&cases[scenario].mapped))return 0x100+test;
                    if(!pass){
                        gb9288_native_cpu_reset();
                        unsigned cold=gb_native_cpu_stats.cold_calls;
                        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,2)!=2)return 0x200+test;
                        if(read_map[10]&&gb_native_cpu_stats.cold_calls!=cold)return 0x300+op;
                        native_state=state_digest();native_cycles=gb.timer_pending;native_dirty=ram_dirty;
                    }else{
                        __gb_run_cpu_cold(&gb,1);__gb_run_cpu_cold(&gb,1);
                        if(native_state!=state_digest()||native_cycles!=gb.timer_pending||native_dirty!=ram_dirty)
                            return 0x400+test*48+op*8+address*2+value;
                    }
                }
            }
        }
    }
    ram_size=saved_size;
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_RAM_OR
unsigned native_ram_or_check(void){
    if(native_core_prepare(0))return 1;
    static const struct {uint16_t address;uint8_t enabled,bank;} cases[]={
        {0xa000,1,2},{0xbfff,1,3},{0xa124,0,2},{0xb000,1,8},
        {0xc050,1,0},{0xdfff,1,0},{0xe148,1,0},{0x9804,1,0}
    };
    static const unsigned deadlines[]={20,21,1000};
    for(unsigned test=0;test<sizeof(cases)/sizeof(cases[0]);test++)
        for(unsigned reg=0;reg<6;reg++)for(unsigned val=0;val<2;val++)
        for(unsigned budget=1;budget<=3;budget++){
            unsigned address=cases[test].address,deadline=deadlines[(test+val+budget)%3];
            uint32_t state=0;
            int dirty=0;
            for(unsigned pass=0;pass<2;pass++){
                gb.mbc=3;gb.cart_ram=1;gb.num_ram_banks=4;gb.cart_mode_select=0;
                gb.enable_cart_ram=cases[test].enabled;gb.cart_ram_bank=cases[test].bank;
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.hl.reg=(uint16_t)address;
                gb.cpu_reg.a=0x32;gb.cpu_reg.f.reg=0xff;gb.cpu_reg.bc.reg=0x0900;gb.cpu_reg.de.reg=0x4050;
                gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_DIV]=0x78;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                gb.rtc_real.reg.sec=gb.rtc_latched.reg.sec=0;
                memset(ram,val?0xff:0,ram_size);ram_dirty=0;
                gb.wram[address&0x1fff]=gb.vram[address&0x1fff]=(uint8_t)(val?0xff:0);
                gb.vram[0x200]=0x7e;gb.vram[0x201]=(uint8_t)(0xb0+reg);gb.vram[0x202]=0x77;
                read_map[2]=gb.vram;refresh_cart_read_map(&gb);
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;
                    gb9288_native_decode(&request);
                    if(request.decoded[0].handler!=gb9288_native_ram_or_dispatch[reg])return 2;
                    if(gb9288_native_execute(&request)!=budget)return 3;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                    __gb_sync_timers(&gb);state=state_digest();dirty=ram_dirty;
                }else{
                    for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);
                    if(state!=state_digest()||dirty!=ram_dirty)return 0x100+test*36+reg*6+val*3+budget;
                }
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_WRAM_CALLS
unsigned native_wram_call_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t call[]={0xcd,0x80,0x22,0};
    uint8_t counter[]={0xfa,0x00,0xc1,0x47,0xfa,0x14,0xc1,0x3c,0xb8,0x28,11,
                       0xea,0x14,0xc1,0xfa,0x22,0xc1,0x3c,0xea,0x22,0xc1,0xc0,0,0};
    uint8_t merge[]={0xfa,0x00,0xc1,0x6f,0xfa,0x01,0xc1,0x67,0x7e,0xb0,0x77,0xc9};
    static const uint16_t stacks[]={0xdffe,0xc101,0xc180,0xfff8};
    static const uint16_t addresses[]={0xa0b4,0xbfff,0xa000,0xa034,0xc080,0x9804};
    for(unsigned kind=0;kind<2;kind++)for(unsigned reg=0;reg<6;reg++)
        for(unsigned sample=0;sample<6;sample++)for(unsigned stack=0;stack<4;stack++)
        for(unsigned b=0;b<5;b++){
            const unsigned full=kind?9:12,clocks=kind?100:148;
            const unsigned budgets[]={1,full-1,full,full,full+1};
            const unsigned deadlines[]={24,clocks-1,clocks,clocks+1,1000};
            unsigned budget=budgets[b],deadline=deadlines[(b+reg+sample+stack)%5];
            uint32_t state=0;
            int dirty=0;
            counter[3]=(uint8_t)(0x47+8*reg);counter[8]=(uint8_t)(0xb8+reg);
            merge[9]=(uint8_t)(0xb0+reg);
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                gb.cpu_reg.sp.reg=stacks[stack];gb.cpu_reg.f.reg=0x5b;
                gb.cpu_reg.bc.reg=0xb712;gb.cpu_reg.de.reg=0x2140;gb.cpu_reg.hl.reg=0x9876;
                memset(gb.hram_io,0,sizeof(gb.hram_io));
                memset(gb.wram,0x59,sizeof(gb.wram));
                memset(gb.vram+0x200,0,256);
                memcpy(gb.vram+0x200,call,sizeof(call));
                if(kind){
                    memcpy(gb.vram+0x280,merge,sizeof(merge));
                    gb.wram[0x100]=(uint8_t)addresses[sample];gb.wram[0x101]=(uint8_t)(addresses[sample]>>8);
                }else{
                    memcpy(gb.vram+0x280,counter,sizeof(counter));
                    gb.wram[0x100]=sample==2?0x80:0x25;
                    gb.wram[0x114]=sample==0?0xff:sample==2?0x7f:0x40;
                    gb.wram[0x122]=sample==3?0xff:(uint8_t)(0x0f+sample);
                }
                gb.mbc=3;gb.cart_ram=1;gb.num_ram_banks=4;
                gb.enable_cart_ram=sample!=2;gb.cart_ram_bank=sample==3?8:2;
                memset(gb.rtc_real.bytes,0,5);memset(gb.rtc_latched.bytes,0,5);
                memset(ram,sample==1?255:0,ram_size);ram_dirty=0;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=deadline;memset(&gb.counter,0,sizeof(gb.counter));
                read_map[2]=gb.vram;refresh_cart_read_map(&gb);
                if(!pass){
                    gb9288_native_cpu_reset();
                    GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadline,budget,0,gb.hram_io,0,&gb,budget,0,0,~0u,NULL,1};
                    request.vram=gb.vram;gb9288_native_decode(&request);
                    uintptr_t handler=kind?gb9288_native_wram_or_call_dispatch[reg]:gb9288_native_counter_call_dispatch[reg];
                    if(request.decoded[0].handler!=handler)return 2+kind;
                    if(gb9288_native_execute(&request)!=budget)return 4+kind;
                    gb.timer_pending+=request.cycles;gb.timer_next-=request.cycles;
                }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                if(!pass){state=state_digest();dirty=ram_dirty;}
                else if(state!=state_digest()||dirty!=ram_dirty)
                    return 0x100+kind*720+reg*120+sample*20+stack*5+b;
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_SHIFT_OR_CALL
unsigned native_shift_or_call_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t call[]={0xcd,0x80,0x22,0};
    static const uint8_t routine[]={
        0x5f,0xfa,0x0e,0xc1,0xa7,0x28,0x14,0xfe,0x02,0x38,0x08,0x28,0x0c,
        0xcb,0x0b,0xcb,0x0b,0x18,0x08,0xcb,0x23,0xcb,0x23,0x18,0x02,0xcb,0x33,
        0xfa,0x00,0xc1,0x6f,0xfa,0x01,0xc1,0x67,0x7e,0xb3,0x77,0xc9
    };
    static const unsigned modes[]={0,1,2,3,255},full[]={13,18,17,19,19};
    static const unsigned cycles[]={136,180,168,184,184};
    static const struct {uint16_t address,stack;uint8_t enabled,bank,fill;} cases[]={
        {0xa021,0xc180,1,2,0}, {0xbfff,0xc187,1,2,255}, {0xa000,0xdfff,1,2,1},
        {0xa000,0xc102,1,2,0}, {0xa000,0xc10f,1,2,0}, {0xa000,0xfff8,1,2,0},
        {0xa034,0xc180,0,2,0}, {0xa034,0xc180,1,8,0}, {0xc283,0xc180,1,2,0},
        {0x9844,0xc180,1,2,0}
    };
    const uint8_t *saved=read_map[2];
    for(unsigned mode=0;mode<sizeof(modes)/sizeof(modes[0]);mode++)
        for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++){
            const unsigned budgets[]={1,full[mode]-1,full[mode],full[mode],full[mode]+1,20,20};
            const unsigned deadlines[]={1000,1000,cycles[mode],cycles[mode]+1,1000,184,185};
            for(unsigned test=0;test<sizeof(budgets)/sizeof(budgets[0]);test++){
                uint32_t state=0;int dirty=0;
                for(unsigned pass=0;pass<2;pass++){
                    gb.cpu_reg=(struct cpu_registers_s){0};
                    gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.sp.reg=cases[c].stack;
                    gb.cpu_reg.bc.reg=0xb712;gb.cpu_reg.de.reg=0x2140;gb.cpu_reg.hl.reg=0x9876;
                    gb.cpu_reg.a=(uint8_t)(0xb6+c*29+test*17);gb.cpu_reg.f.reg=0x5b;
                    memset(gb.hram_io,0,sizeof(gb.hram_io));memset(gb.wram,0x59,sizeof(gb.wram));
                    memset(gb.vram+0x200,0,256);
                    memcpy(gb.vram+0x200,call,sizeof(call));memcpy(gb.vram+0x280,routine,sizeof(routine));
                    gb.wram[0x10e]=(uint8_t)modes[mode];
                    gb.wram[0x100]=(uint8_t)cases[c].address;
                    gb.wram[0x101]=(uint8_t)(cases[c].address>>8);
                    gb.mbc=3;gb.cart_ram=1;gb.num_ram_banks=4;
                    gb.enable_cart_ram=cases[c].enabled;gb.cart_ram_bank=cases[c].bank;
                    memset(gb.rtc_real.bytes,0,5);memset(gb.rtc_latched.bytes,0,5);
                    memset(ram,cases[c].fill,ram_size);ram_dirty=0;
                    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                    gb.timer_pending=0;gb.timer_next=deadlines[test];memset(&gb.counter,0,sizeof(gb.counter));
                    read_map[2]=gb.vram;refresh_cart_read_map(&gb);
                    unsigned budget=budgets[test];
                    if(!pass){
                        gb9288_native_cpu_reset();
                        GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                        gb9288_native_decode(&request);
                        if(request.decoded[0].handler!=gb9288_native_shift_or_call_dispatch)return 2;
                        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 3;
                    }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);
                    if(!pass){state=state_digest();dirty=ram_dirty;}
                    else if(state!=state_digest()||dirty!=ram_dirty)return 0x100+mode*80+c*8+test;
                }
            }
        }
    read_map[2]=saved;
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_NIBBLE_TABLE_CALL
unsigned native_nibble_table_call_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t call[]={0xcd,0x80,0x22,0};
    static const uint8_t routine[]={
        0xcb,0x3f,0x0e,0,0x30,2,0x0e,1,0x6f,0xfa,0x0e,0xc1,0xa7,0x28,4,0xcb,
        0x5b,0x18,2,0xcb,0x43,0x5d,0x20,9,0xfa,0x00,0xc1,0x6f,0xfa,0x01,0xc1,
        0x18,7,0xfa,0x02,0xc1,0x6f,0xfa,0x03,0xc1,0x67,0x7b,0x85,0x6f,0x30,1,
        0x24,0x7e,0xcb,0x41,0x20,2,0xcb,0x37,0xe6,15,0x5f,0xc9
    };
    static const unsigned modes[]={0,1,255},selectors[]={0,1,8,9},inputs[]={0,1,0x7e,0x81,255};
    static const struct {uint16_t first,second,stack,deadline;uint8_t budget;} cases[]={
        {0x1501,0x1643,0xc180,1000,30}, {0x15fe,0x17ec,0xc181,253,29},
        {0x1ff0,0x1fe0,0xc180,1000,29}, {0xa820,0xa912,0xc180,1000,30},
        {0xfff0,0x1514,0xfff8,1000,29}, {0x1501,0x1643,0xc10f,1000,30},
        {0x15fe,0x17ec,0xc102,1000,29}, {0x1501,0x1643,0xc180,1000,26},
        {0x15fe,0x17ec,0xc180,252,29},  {0x1501,0x1643,0xc180,244,29}
    };
    const uint8_t *saved_first=read_map[1],*saved_second=read_map[2];
    for(unsigned i=0;i<4096;i++)gb.vram[0x1000+i]=(uint8_t)(i*73u+(i>>4));
    for(unsigned mode=0;mode<sizeof(modes)/sizeof(modes[0]);mode++)
        for(unsigned e=0;e<sizeof(selectors)/sizeof(selectors[0]);e++)
            for(unsigned a=0;a<sizeof(inputs)/sizeof(inputs[0]);a++)
                for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++){
                    uint32_t state=0;
                    unsigned budget=cases[c].budget;
                    for(unsigned pass=0;pass<2;pass++){
                        gb.cpu_reg=(struct cpu_registers_s){0};
                        gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.sp.reg=cases[c].stack;
                        gb.cpu_reg.bc.reg=0xb712;gb.cpu_reg.de.reg=(uint16_t)(0x2100|selectors[e]);
                        gb.cpu_reg.hl.reg=0x9876;gb.cpu_reg.a=(uint8_t)inputs[a];gb.cpu_reg.f.reg=0x5b;
                        memset(gb.hram_io,0,sizeof(gb.hram_io));memset(gb.wram,0x59,sizeof(gb.wram));
                        memset(gb.vram,0,0x1000);
                        memcpy(gb.vram+0x200,call,sizeof(call));memcpy(gb.vram+0x280,routine,sizeof(routine));
                        gb.wram[0x10e]=(uint8_t)modes[mode];
                        gb.wram[0x100]=(uint8_t)cases[c].first;gb.wram[0x101]=(uint8_t)(cases[c].first>>8);
                        gb.wram[0x102]=(uint8_t)cases[c].second;gb.wram[0x103]=(uint8_t)(cases[c].second>>8);
                        gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                        gb.timer_pending=0;gb.timer_next=cases[c].deadline;memset(&gb.counter,0,sizeof(gb.counter));
                        read_map[1]=gb.vram+0x1000;read_map[2]=gb.vram;
                        if(!pass){
                            gb9288_native_cpu_reset();
                            GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                            gb9288_native_decode(&request);
                            if(request.decoded[0].handler!=gb9288_native_nibble_table_call_dispatch)return 2;
                            if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 3;
                        }else for(unsigned step=0;step<budget;step++)__gb_run_cpu_cold(&gb,1);
                        __gb_sync_timers(&gb);
                        if(!pass)state=state_digest();
                        else if(state!=state_digest())return 0x100+mode*200+e*50+a*10+c;
                    }
                }
    read_map[1]=saved_first;
    read_map[2]=saved_second;
    return 0x5a17;
}
#endif
#ifdef GB_ENABLE_WRAM_STACK
unsigned native_stack_pair_check(void){
    static const uint16_t pointers[]={0xbfff,0xc000,0xc001,0xc002,0xc101,0xdffe,0xdfff,
        0xe000,0xe001,0xefff,0xf000,0xff80,0xff82,0xfffe};
    static const uint8_t instructions[]={0xc1,0xc5,0xc9,0xcd};
    if(native_core_prepare(0))return 1;
    for(unsigned opcode=0;opcode<sizeof(instructions);opcode++)
        for(unsigned index=0;index<sizeof(pointers)/sizeof(pointers[0]);index++){
            struct cpu_registers_s initial={0};
            uint32_t native_state=0,native_cycles=0;
            initial.pc.reg=0x2200;initial.sp.reg=pointers[index];initial.bc.reg=0xabcd;
            gb.vram[0x200]=instructions[opcode];gb.vram[0x201]=0x20;gb.vram[0x202]=0x22;
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=initial;
                memset(gb.wram,0x97,sizeof(gb.wram));memset(gb.hram_io,0,sizeof(gb.hram_io));
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                gb.timer_pending=0;gb.timer_next=1000;
                refresh_read_map(&gb);read_map[2]=gb.vram;
                unsigned steps;
                if(!pass){
                    gb9288_native_cpu_reset();
                    steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,1);
                    native_cycles=gb.timer_pending;native_state=state_digest();
                }else{
                    steps=__gb_run_cpu_cold(&gb,1);
                    if(native_cycles!=gb.timer_pending||native_state!=state_digest())
                        return 0x100+opcode*16+index;
                }
                if(steps!=1)return 0x200+opcode*16+index;
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_WRAM_ADD_STORE
unsigned native_wram_add_store_check(void){
    static const struct {uint16_t pc,source,dest;} cases[]={
        {0x2200,0xc100,0xc000}, {0x2200,0xc100,0xc100}, {0x2200,0xc000,0xdfff},
        {0x2200,0xdfff,0xe000}, {0x2200,0xc100,0x9820}, {0x22fc,0xc100,0xc000},
        {0x2200,0x9810,0xc000}
    };
    static const unsigned deadlines[]={16,24,31,32,33,1000};
    static const uint8_t values[][2]={{0,0},{0x0f,1},{0xf0,0x10},{0x2a,0xd6},{0x0e,1},{255,255}};
    if(native_core_prepare(0))return 1;
    for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++)
        for(unsigned d=0;d<sizeof(deadlines)/sizeof(deadlines[0]);d++)
            for(unsigned v=0;v<sizeof(values)/sizeof(values[0]);v++)
                for(unsigned budget=1;budget<=3;budget++){
                    struct cpu_registers_s initial={0};
                    initial.pc.reg=cases[c].pc;initial.sp.reg=0xc800;initial.hl.reg=cases[c].dest;
                    initial.a=0x49;initial.f.reg=(uint8_t)(0xa0|((v+budget)&15));
                    uint32_t state=0;
                    for(unsigned pass=0;pass<2;pass++){
                        gb.cpu_reg=initial;gb.timer_pending=0;gb.timer_next=deadlines[d];
                        gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                        memset(gb.wram,0x90,sizeof(gb.wram));memset(gb.vram,0,sizeof(gb.vram));
                        memset(gb.hram_io,0,sizeof(gb.hram_io));memset(&gb.counter,0,sizeof(gb.counter));
                        refresh_read_map(&gb);read_map[2]=gb.vram;
                        __gb_write(&gb,cases[c].source,values[v][0]);
                        __gb_write(&gb,cases[c].dest,values[v][1]);
                        uint8_t *code=gb.vram+(initial.pc.reg&4095);
                        code[0]=0xfa;code[1]=(uint8_t)cases[c].source;code[2]=(uint8_t)(cases[c].source>>8);
                        code[3]=0x86;code[4]=0x22;
                        if(!pass){
                            gb9288_native_cpu_reset();
                            GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                            gb9288_native_decode(&request);
                            unsigned matched=request.decoded[initial.pc.reg&255].handler==gb9288_native_wram_add_store_dispatch;
                            if(matched!=(c<5))return 0x100+c;
                            if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 0x200+c;
                        }else for(unsigned i=0;i<budget;i++)__gb_run_cpu_cold(&gb,1);
                        __gb_sync_timers(&gb);
                        if(!pass)state=state_digest();
                        else if(state!=state_digest())return 0x400+c*128+d*18+v*3+budget;
                    }
                }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_STACK_ROWS
unsigned native_stack_rows_check(void){
    static const uint8_t transfer[]={0xd1,0x73,0x2c,0x72,0x2c};
    static const uint16_t destinations[]={0x9c00,0x9c01,0x9cfe,0x981e,0x981f,0x9ffe,0x9c20,0x9800};
    static const uint16_t sources[]={0xc002,0xc004,0xc006,0xc009,0xc00a,0xdffe,0xc00c,0xff84};
    if(native_core_prepare(0))return 1;
    for(unsigned n=0;n<sizeof(destinations)/sizeof(destinations[0]);n++)
        for(unsigned budget=1;budget<=5;budget++){
            struct cpu_registers_s initial={0};
            uint32_t expected_state=0,expected_cycles=0;
            initial.pc.reg=n==7?0x22ff:0x2200;initial.sp.reg=sources[n];initial.hl.reg=destinations[n];
            initial.f.reg=(uint8_t)(n*23+0x16);
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=initial;gb.timer_pending=0;gb.timer_next=1000;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                memset(gb.vram,0x55,sizeof(gb.vram));memset(gb.wram,0x5a,sizeof(gb.wram));
                memset(gb.hram_io,0,sizeof(gb.hram_io));
                gb.wram[(sources[n]&0x1fff)]=(uint8_t)(0x80+n);
                memcpy(gb.vram+(initial.pc.reg&4095),transfer,sizeof(transfer));
                map_epoch[(destinations[n]>>10)&1][(destinations[n]>>5)&31]=n==6?0xffffffffu:1u;
                refresh_read_map(&gb);read_map[2]=gb.vram;
                if(!pass){
                    gb9288_native_cpu_reset();
                    if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 0x100+n*8+budget;
                    expected_state=state_digest();expected_cycles=gb.timer_pending;
                }else{
                    for(unsigned i=0;i<budget;i++)if(__gb_run_cpu_cold(&gb,1)!=1)return 0x200+n*8+budget;
                    if(state_digest()!=expected_state||gb.timer_pending!=expected_cycles)return 0x300+n*8+budget;
                }
            }
        }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_STACK_ROW_PAIRS
unsigned native_stack_row_pairs_check(void){
    static const uint8_t transfer[]={0xd1,0x73,0x2c,0x72,0x2c};
    static const struct {uint16_t pc,stack,dest;uint32_t epoch;} cases[]={
        {0x2200,0xc000,0x9800,1}, {0x2200,0xc002,0x9802,1}, {0x2200,0xc001,0x9820,1},
        {0x2200,0xdffc,0x99fc,1}, {0x2200,0xdffe,0x9c1e,1}, {0x2200,0xc008,0x9ffc,0xfffffffeu},
        {0x2200,0xc000,0x9c20,0xffffffffu}, {0x2200,0xff84,0x9c00,1},
        {0x22f6,0xc008,0x981c,1}, {0x22fb,0xc000,0x9800,1}
    };
    static const unsigned budgets[]={1,5,7,9,10,15},deadlines[]={36,37,71,72,73,1000};
    if(native_core_prepare(0))return 1;
    for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++)
        for(unsigned b=0;b<sizeof(budgets)/sizeof(budgets[0]);b++)
            for(unsigned d=0;d<sizeof(deadlines)/sizeof(deadlines[0]);d++)
                for(unsigned change=0;change<=1;change++){
                    struct cpu_registers_s initial={0};
                    initial.pc.reg=cases[c].pc;initial.sp.reg=cases[c].stack;initial.hl.reg=cases[c].dest;
                    initial.f.reg=(uint8_t)(0x17+b*17);
                    unsigned budget=budgets[b];
                    uint32_t state=0;
                    for(unsigned pass=0;pass<2;pass++){
                        gb.cpu_reg=initial;gb.timer_pending=0;gb.timer_next=deadlines[d];
                        gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
                        memset(gb.vram,0x55,sizeof(gb.vram));memset(gb.wram,0x55,sizeof(gb.wram));
                        memset(gb.hram_io,0,sizeof(gb.hram_io));memset(&gb.counter,0,sizeof(gb.counter));
                        memset(map_epoch,0,sizeof(map_epoch));
                        uint32_t *epoch=&map_epoch[(initial.hl.reg>>10)&1][(initial.hl.reg>>5)&31];
                        *epoch=cases[c].epoch;
                        if(change)for(unsigned i=0;i<6;i++)__gb_write(&gb,initial.sp.reg+i,(uint8_t)(0xde - i*9));
                        for(unsigned i=0;i<3;i++)memcpy(gb.vram+(initial.pc.reg&4095)+i*5,transfer,5);
                        refresh_read_map(&gb);read_map[2]=gb.vram;
                        if(!pass){
                            gb9288_native_cpu_reset();
                            GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                            gb9288_native_decode(&request);
                            unsigned matched=request.decoded[initial.pc.reg&255].handler==gb9288_native_stack_row_pairs_dispatch;
                            if(matched!=(c!=9))return 0x100+c;
                            if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget)!=budget)return 0x200+c;
                            if(c==0&&budget==10&&deadlines[d]>72&&*epoch!=1+change)return 0x300+c;
                        }else for(unsigned i=0;i<budget;i++)__gb_run_cpu_cold(&gb,1);
                        __gb_sync_timers(&gb);
                        if(!pass)state=state_digest();
                        else if(state!=state_digest())return 0x400+c*72+b*12+d*2+change;
                    }
                }
    return 0x5a17;
}
#endif
unsigned native_io_cpu_check(void){
#ifdef GB_ENABLE_IO_CHAINS
    static const unsigned budgets[]={1,2,3,5,8,16,31,32,64};
    static const unsigned deadlines[]={4,8,12,24,35,36,37,60,80,172,252,456,1000};
    unsigned count,b,d,i;
    if(native_core_prepare(0))return 1;
    read_map[0]=gb.vram;
    for(count=3;count<=32;count++){
        memset(gb.vram+0x200,0,128);gb.vram[0x220+count*2]=0xd3;
        for(i=0;i<256;i++){native_fast_program[i].handler=gb9288_native_dispatch[0xd3];native_fast_program[i].immediate=0;}
        for(i=0;i<count;i++){gb.vram[0x220+i*2]=0xf0;gb.vram[0x221+i*2]=(uint8_t)(0x90+i);gb.hram_io[0x90+i]=(uint8_t)(i*37+count);}
        gb9288_native_io_chain(&gb,gb.vram+0x200,native_fast_program,0x20,256);
        for(b=0;b<9;b++)for(d=0;d<13;d++){
            struct cpu_registers_s initial,actual;unsigned steps,cycles;
            memset(&initial,0,sizeof(initial));initial.a=0x55;initial.f.reg=(uint8_t)(b*29+d);initial.pc.reg=0x220;initial.sp.reg=0xfffe;
            gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=gb.cpu_error=false;
            gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=0;
            gb.timer_pending=0;gb.timer_next=deadlines[d];
            {GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadlines[d],budgets[b],0,gb.hram_io,0,&gb,budgets[b],0,0,2,native_fast_program,0};
            request.vram=gb.vram;steps=gb9288_native_execute(&request);cycles=request.cycles;}
            actual=gb.cpu_reg;gb.cpu_reg=initial;
            for(i=0;i<steps;i++)__gb_run_cpu_cold(&gb,1);
            if(steps>count||steps>budgets[b]||memcmp(&actual,&gb.cpu_reg,sizeof(actual))||cycles!=gb.timer_pending){
                native_io_failure[0]=count;native_io_failure[1]=b;native_io_failure[2]=d;native_io_failure[3]=steps;native_io_failure[4]=cycles;native_io_failure[5]=gb.timer_pending;
                memcpy((void *)(native_io_failure+6),&actual,sizeof(actual));memcpy((void *)(native_io_failure+9),&gb.cpu_reg,sizeof(actual));return count+0x100;
            }
        }
    }
#endif
    return 0x5a17;
}
#ifdef GB_NATIVE_LY_WAIT_EXIT
volatile uint32_t native_ly_wait_failure[24];
#ifdef PEANUT_GB_VBLANK_EVENT_BATCH
static unsigned native_vblank_ly_poll_check(void){
    static const struct {uint8_t line,target,branch;uint16_t count;} cases[]={
        {145,145,0x28,440}, {144,146,0x20,144}, {152,0,0x20,428}
    };
    static const unsigned budgets[]={5,32,128,256};
    for(unsigned test=0;test<sizeof(cases)/sizeof(cases[0]);test++){
        const uint8_t code[]={0xf0,IO_LY,0xfe,cases[test].target,cases[test].branch,0xfa,0x04,0x18,0xfd};
        memcpy(gb.vram+0x200,code,sizeof(code));
        read_map[2]=gb.vram;
        for(unsigned plan=0;plan<sizeof(budgets)/sizeof(budgets[0]);plan++){
            unsigned budget=budgets[plan];uint32_t expected=0;
            for(unsigned batched=0;batched<2;batched++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=gb.lcd_blank=false;
                gb.direct.frame_skip=true;gb.display.frame_skip_count=false;
                gb.display.WY=gb.display.window_clear=0;
                gb.hram_io[IO_LCDC]=0xb1;gb.hram_io[IO_LY]=cases[test].line;
                gb.hram_io[IO_LYC]=gb.hram_io[IO_WY]=0;
                gb.hram_io[IO_STAT]=0x81;
                gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
                gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_DIV]=0;
                memset(&gb.counter,0,sizeof(gb.counter));gb.counter.lcd_count=cases[test].count;
                gb.timer_pending=0;__gb_update_deadline(&gb);
                for(unsigned steps=0;steps<budget;){
                    unsigned actual=__gb_run_cpu_cold(&gb,batched?budget-steps:1);
                    if(!actual||gb.cpu_error)return 0x300+test*4+plan;
                    steps+=actual;
                }
                __gb_sync_timers(&gb);
                if(!batched)expected=state_digest();
                else if(expected!=state_digest())return 0x310+test*4+plan;
            }
        }
    }
    return 0x5a17;
}
#endif
unsigned native_ly_wait_exit_check(void){
    enum { FALLBACK, EXIT_LOOP, CONTINUE_LOOP };
    static const struct {unsigned line,cycle,pending,target,budget,result,block,branch;} cases[]={
        {3,76,0,3,3,EXIT_LOOP,0},{3,452,0,4,6,EXIT_LOOP,0},{3,452,8,4,3,EXIT_LOOP,0},
        {13,270,0,100,5000,EXIT_LOOP,0},{4,80,8,42,4096,EXIT_LOOP,0},
        {3,452,0,4,3,CONTINUE_LOOP,0},{0,27,13,72,2033,CONTINUE_LOOP,0},
        {41,70,9,42,14,CONTINUE_LOOP,0},{80,0,0,70,512,CONTINUE_LOOP,0},
        {143,0,0,144,512,CONTINUE_LOOP,0},{142,20,0,255,512,CONTINUE_LOOP,0},
        {19,447,14,19,15,CONTINUE_LOOP,0},
        {143,448,0,143,512,FALLBACK,0},{143,448,8,143,512,FALLBACK,0},
        {3,452,0,4,2,FALLBACK,0},
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
        {3,452,0,4,512,EXIT_LOOP,1},{3,452,0,4,512,EXIT_LOOP,2},
        {3,452,0,4,512,FALLBACK,5,0x38},{3,452,0,4,512,FALLBACK,6,0x38},
#else
        {3,452,0,4,512,FALLBACK,1},{3,452,0,4,512,FALLBACK,2},
#endif
        {3,452,0,4,512,FALLBACK,3},{3,452,0,4,512,FALLBACK,4},
        {3,452,0,4,6,EXIT_LOOP,0,0x38},{3,80,4,4,300,EXIT_LOOP,0,0x38},
        {3,452,0,3,512,CONTINUE_LOOP,0,0x30},{3,76,0,4,3,EXIT_LOOP,0,0x30},
        {3,452,0,3,6,EXIT_LOOP,0,0x28}
    };
    if(native_core_prepare(0))return 1;
    for(unsigned test=0;test<sizeof(cases)/sizeof(cases[0]);test++)
        for(unsigned format=0;format<2;format++)for(unsigned video=0;video<3;video++){
            unsigned branch=cases[test].branch?cases[test].branch:0x20;
            uint8_t code[]={0xf0,IO_LY,format?0xfe:0xbd,(uint8_t)branch,0xfb,0};
            if(format){code[3]=(uint8_t)cases[test].target;code[4]=(uint8_t)branch;code[5]=0xfa;}
            memcpy(gb.vram+0x200,code,sizeof(code));
            unsigned steps=0;
            uint32_t actual[12];
            for(unsigned pass=0;pass<2;pass++){
                gb.cpu_reg=(struct cpu_registers_s){0};gb.cpu_reg.pc.reg=0x2200;
                gb.cpu_reg.hl.bytes.l=(uint8_t)cases[test].target;gb.cpu_reg.f.reg=0x5b;
                gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.lcd_blank=false;gb.gb_ime=true;
                gb.direct.frame_skip=video==1;gb.direct.interlace=video==2;
                gb.display.frame_skip_count=gb.display.interlace_count=false;
                gb.hram_io[IO_LCDC]=0xb1;gb.display.WY=0;gb.hram_io[IO_WX]=7;gb.display.window_clear=0;
                gb.hram_io[IO_LY]=(uint8_t)cases[test].line;gb.hram_io[IO_LYC]=42;
                gb.hram_io[IO_STAT]=(uint8_t)(0x80|__gb_visible_mode(cases[test].cycle)|
                    (cases[test].line==42?STAT_LYC_COINC:0)|(cases[test].block==3?8:0));
                gb.hram_io[IO_IE]=ANY_INTR;gb.hram_io[IO_IF]=cases[test].block==4?TIMER_INTR:0;
                gb.hram_io[IO_TAC]=cases[test].block==1||cases[test].block==5?5:0;
                gb.hram_io[IO_TIMA]=cases[test].block==5?255:0;
                gb.hram_io[IO_SC]=cases[test].block==2||cases[test].block==6?0x81:0;
                gb.hram_io[IO_DIV]=0;
                memset(&gb.counter,0,sizeof(gb.counter));gb.counter.lcd_count=cases[test].cycle;
                if(cases[test].block==6)gb.counter.serial_count=SERIAL_CYCLES-12;
                gb.timer_pending=cases[test].pending;__gb_update_deadline(&gb);gb.timer_next-=gb.timer_pending;
                read_map[2]=gb.vram;gb9288_invalidate_video_cache();native_seed_render_buffer(0x59);
                if(!pass){
                    uint32_t before=state_digest(),deadline=gb.timer_next,pending=gb.timer_pending;
                    steps=gb9288_poll_exit(&gb,&gb.cpu_reg,cases[test].budget);
                    unsigned result=steps?(gb.cpu_reg.pc.reg==0x2200?CONTINUE_LOOP:EXIT_LOOP):FALLBACK;
                    if(result!=cases[test].result||steps>cases[test].budget||steps%3||
                            (steps==0&&(state_digest()!=before||gb.timer_next!=deadline||gb.timer_pending!=pending)))
                        return 0x100+test;
                    if(result==EXIT_LOOP&&gb.cpu_reg.pc.reg!=0x2205+format)return 0x100+test;
                }else for(unsigned i=0;i<steps;i++)__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                __gb_update_deadline(&gb);
                unsigned facts[]={state_digest(),native_render_buffer_digest(0),gb.cpu_reg.pc.reg,
                    gb.cpu_reg.a,gb.cpu_reg.f.reg,gb.hram_io[IO_LY],gb.hram_io[IO_STAT],gb.counter.lcd_count,
                    gb.display.window_clear,gb.counter.div_count,gb.timer_pending,gb.timer_next};
                memcpy((void *)(native_ly_wait_failure+pass*12),facts,sizeof(facts));
                if(!pass)memcpy(actual,facts,sizeof(facts));
                else if(memcmp(actual,facts,sizeof(facts)))return 0x200+test*6+format*3+video;
            }
        }
#ifdef PEANUT_GB_VBLANK_EVENT_BATCH
    return native_vblank_ly_poll_check();
#else
    return 0x5a17;
#endif
}
#endif
volatile uint32_t native_event_failure[16];
volatile uint32_t native_event_progress[8];
static struct gb_s native_event_initial,native_event_actual;
#ifdef GB_NATIVE_REPEAT_LOOP
unsigned native_repeat_loop_check(void){
    enum { LOOP_START=0x2220, BRANCH=LOOP_START+33 };
    static const uint8_t code[35]={0xcd,0x00,0x23,0xcd,0x20,0x23,0xcd,0x40,0x23,
                                  [33]=0x18,[34]=(uint8_t)-35};
    static const uint8_t input[]={0xf5,0x3e,0x20,0xe0,0x00,0xf0,0x00,0xea,0x23,0xc1,0xf1,0xc9};
    static const uint8_t mirror[]={0xf5,0xfa,0x45,0xe1,0xea,0x24,0xc1,0xf1,0xc9};
    static const uint8_t mapper[]={0xf5,0x3e,0x02,0xea,0x00,0x20,0xcd,0x00,0x40,
                                   0x3e,0x01,0xea,0x00,0x20,0xf1,0xc9};
    static const uint8_t leaf[]={0x3e,0x69,0xea,0x25,0xc1,0xc9};
    if(native_core_prepare(0))return 1;
    clear_cache();
    is_demo=0;
    preloaded_rom=(uint8_t *)cache;
    preloaded_bytes=rom_size=4*16384;
    memset(preloaded_rom,0,preloaded_bytes);
    for(unsigned bank=0;bank<4;bank++)bank_map[bank]=preloaded_rom+bank*16384;
    memcpy(preloaded_rom+LOOP_START,code,sizeof(code));
    memcpy(preloaded_rom+0x2300,input,sizeof(input));
    memcpy(preloaded_rom+0x2320,mirror,sizeof(mirror));
    memcpy(preloaded_rom+0x2340,mapper,sizeof(mapper));
    memcpy(preloaded_rom+2*16384,leaf,sizeof(leaf));
    gb.mbc=3;gb.cart_is_mbc3O=0;gb.num_rom_banks_mask=3;gb.selected_rom_bank=1;
    memset(&gb.cpu_reg,0,sizeof(gb.cpu_reg));
    gb.cpu_reg.pc.reg=BRANCH;gb.cpu_reg.sp.reg=0xdff9;
    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
    memset(&gb.counter,0,sizeof(gb.counter));
    memset(gb.wram,0x59,sizeof(gb.wram));
    memset(gb.hram_io,0,sizeof(gb.hram_io));
    gb.hram_io[IO_BOOT]=1;gb.direct.joypad=0xcc;
    gb.timer_pending=0;
    native_event_initial=gb;
    unsigned period=0,period_steps=0;
    for(unsigned scenario=0;scenario<9;scenario++){
        if(scenario==6){
            /* This cartridge variant reads DIV where the first one reads WRAM. */
            preloaded_rom[0x2322]=0x04;preloaded_rom[0x2323]=0xff;
            gb9288_native_cpu_reset();
        }
        if(scenario==7){
            memcpy(preloaded_rom+0x2320,mirror,sizeof(mirror));
            preloaded_rom[BRANCH]=0x20;
            gb9288_native_cpu_reset();
        }
        unsigned budget=scenario==0||(scenario>=4&&scenario<=7)?4096:128;
        if(scenario==5)budget=period_steps-1;
        unsigned reference_steps=0;
        for(unsigned pass=0;pass<2;pass++){
            gb=native_event_initial;
            if(scenario==1){gb.wram[0x123]=0x11;gb.wram[0x1ff5]=0xc9;}
            if(scenario==2)gb.wram[0x145]=0x40;
            if(scenario==3)gb.direct.joypad=0xfb;
            if(scenario==4)gb.counter.lcd_off_count=LCD_FRAME_CYCLES-period;
            if(scenario==8)gb.cpu_reg.f.reg=0x80;
            __gb_update_deadline(&gb);
            refresh_read_map(&gb);
            if(!pass){
                while(reference_steps<budget&&!gb.gb_frame&&!gb.cpu_error)
                    reference_steps+=__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                native_event_actual=gb;
            }else{
                unsigned before=gb_repeat_iterations;
                unsigned steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget);
                __gb_sync_timers(&gb);
                if(steps!=reference_steps||memcmp(&gb,&native_event_actual,sizeof(gb)))return 0x10+scenario;
                if((gb_repeat_iterations!=before)!=(scenario<=1||scenario==7))return 0x20+scenario;
                if(scenario==0){
                    for(unsigned slot=0;slot<GB_REPEAT_LOOPS;slot++){
                        const GbRepeatLoop *loop=&gb_repeat_cache[slot].loop;
                        if(loop->steps){period=loop->cycles;period_steps=loop->steps;}
                    }
                    if(!period||period_steps<GB_NATIVE_REPEAT_MIN_STEPS||period_steps>=128)return 0x30;
                }
            }
        }
    }
    preloaded_rom=NULL;preloaded_bytes=0;clear_cache();
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_MEMORY_POLL
unsigned native_memory_poll_check(void){
    static const uint8_t programs[][10]={
        {0xf0,0x90,0xb7,0x28,0xfb},
        {0xf0,0x90,0xa7,0x20,0xfb},
        {0xcb,0x76,0x20,0xfc},
        {0xf0,0x90,0xcb,0x47,0x28,0xfa},
        {0xf0,0x90,0xcb,0x6f,0x20,0xfa,0xcb,0x77,0x20,0xf6}
    };
    static const unsigned budgets[]={2,3,5,8,256};
    static const uint16_t addresses[]={0xff90,0xc216,0xe216,0xff41};
    if(native_core_prepare(0))return 1;
    is_demo=0;
    preloaded_rom=(uint8_t *)cache;
    preloaded_bytes=rom_size=32768;
    bank_map[0]=preloaded_rom;
    bank_map[1]=preloaded_rom+16384;
    gb.mbc=0;gb.num_rom_banks_mask=1;gb.selected_rom_bank=1;
    memset(&gb.cpu_reg,0,sizeof(gb.cpu_reg));
    memset(&gb.counter,0,sizeof(gb.counter));
    memset(gb.hram_io,0,sizeof(gb.hram_io));
    gb.hram_io[IO_BOOT]=1;
    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
    gb.timer_pending=0;
    native_event_initial=gb;
    for(unsigned shape=0;shape<sizeof(programs)/sizeof(programs[0]);shape++){
        unsigned pc=shape==4?0x22f7:0x2200;
        memset(preloaded_rom,0,preloaded_bytes);
        memcpy(preloaded_rom+pc,programs[shape],sizeof(programs[shape]));
        gb9288_native_cpu_reset();
        for(unsigned scenario=0;scenario<32;scenario++){
            unsigned budget=budgets[scenario%5],reference_steps=0;
            for(unsigned pass=0;pass<2;pass++){
                gb=native_event_initial;
                gb.cpu_reg.pc.reg=(uint16_t)pc;
                gb.cpu_reg.hl.reg=addresses[scenario&3];
                gb.cpu_reg.a=0x91;
                gb.cpu_reg.f.reg=(scenario&4)?0x10:0;
                gb.hram_io[0x90]=gb.wram[0x216]=(scenario&8)?0x40:((scenario&2)?0x20:0);
                if(scenario&16)gb.counter.lcd_off_count=LCD_FRAME_CYCLES-36;
                __gb_update_deadline(&gb);
                refresh_read_map(&gb);
                if(!pass){
                    while(reference_steps<budget&&!gb.gb_frame&&!gb.cpu_error)
                        reference_steps+=__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);
                    native_event_actual=gb;
                }else{
                    GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                    gb9288_native_decode(&request);
                    if(!request.decoded||request.decoded[pc&255].handler!=gb9288_native_memory_poll_dispatch)
                        return 0x100+shape;
                    unsigned steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget);
                    __gb_sync_timers(&gb);
                    if(steps!=reference_steps||memcmp(&gb,&native_event_actual,sizeof(gb)))
                        return 0x200+shape*32+scenario;
                }
            }
        }
    }
    preloaded_rom=NULL;preloaded_bytes=0;clear_cache();
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_COUNTED_LOOPS
unsigned native_counted_loop_check(void){
    enum { START=0x2280,TABLE=0x0160 };
    static const uint8_t programs[][20]={
        {0x19,0x05,0x20,0xfc},
        {0x7d,0xfe,0xa0,0xd2,0x8f,0x22,0x3e,0xb4,0x77,0x23,0x23,0x23,0x23,0x18,0xf1},
        {0x70,0x19,0x7d,0xb9,0x20,0xfa},
        {0x1a,0xbe,0x28,2,0x77,0xe2,0x2c,0x1c,0x0c,0x79,0xfe,0x97,0x20,0xf2},
        {0xc5,6,0,0x21,0x60,0xc1,9,0x7e,0xa7,0x28,2,0x14,0,0xc1,0x0c,5,0x20,0xee},
        {0xc5,6,0,0x21,0x60,0xc1,9,0x7e,0xfe,1,0x20,2,0x14,0,0xc1,0x0c,5,0xc2,0x80,0x22},
        {0xc5,6,0,0x21,0x60,0xc1,9,0x7e,0xfe,1,0xcc,0x60,0x22,0xc1,0x0c,5,0x20,0xee},
        {0x1a,0xbe,0x28,2,0x77,0xe2,0x2c,0x1c,0x0c,0x79,0xfe,0x21,0x20,0xf2},
        {0x1a,0xbe,0x28,8,0x77,0xe2,0x79,0xfe,0x14,0x20,1,4,0x2c,0x1c,0x0c,0x79,0xfe,0x21,0x20,0xec},
        {0x36,0x5b,0x3e,0x2f,0x85,0xfe,0x97,0x38,2,0xd6,0x97,0x6f,0x0d,0x20,0xf1},
        {0x79,0xea,0x3f,0xc0,0x21,0x60,0xc1,9,0x7e,0xa7,0x28,1,0x14,0x0d,0x79,0xfe,0xff,0x20,0xed},
        {0x2e,0x75,0xcb,0x4e,0x28,1,0x14,0x21,0x60,0xc0,0x34,0x7e,0x67,0xfe,0xc8,0x20,0xef},
        {0xd5,0xcd,0x60,0x22,0x1e,0x13,0x1a,0xa7,0x28,1,0x14,0xd1,0x14,0x1d,0xc8,0x18,0xef},
        {0xcd,0x60,0x22,0x2c,0x2c,0x3d,0x20,0xf8},
        {0xcd,0x60,0x22,0x2c,0x2c,0x3d,0x20,0xf8}
    };
    static const unsigned budgets[]={2,3,10,15,46,64,256,512};
    static const uint16_t hl[]={0xfff0,0xc040,0xdff0,0xfd40,0xff98,0xc093,0xdf80,0xe080};
    static const uint16_t de[]={0xf4cb,4,4,0xc300,0xc405,0xe293,0xdfd1,8};
    static const uint16_t stacks[]={0xc162,0xfffd,0xe003,0xc161,0xdffa,0xfe00,0xfec0,0xc200};
    if(native_core_prepare(0))return 1;
    is_demo=0;preloaded_rom=(uint8_t *)cache;preloaded_bytes=rom_size=32768;
    bank_map[0]=preloaded_rom;bank_map[1]=preloaded_rom+16384;
    gb.mbc=0;gb.num_rom_banks_mask=1;gb.selected_rom_bank=1;
    memset(&gb.cpu_reg,0,sizeof(gb.cpu_reg));
    memset(&gb.counter,0,sizeof(gb.counter));
    memset(gb.hram_io,0,sizeof(gb.hram_io));
    memset(gb.wram,0,sizeof(gb.wram));
    gb.hram_io[IO_BOOT]=1;
    gb.gb_frame=gb.cpu_error=gb.gb_halt=gb.gb_ime=false;
    gb.timer_pending=0;
    native_event_initial=gb;
    for(unsigned shape=0;shape<sizeof(programs)/sizeof(programs[0]);shape++){
        memset(preloaded_rom,0,preloaded_bytes);
        memcpy(preloaded_rom+START,programs[shape],sizeof(programs[shape]));
        preloaded_rom[0x2260]=0x14;preloaded_rom[0x2261]=0xc9;
        if(shape==12){
            static const uint8_t mapper[]={0x3e,1,0xea,0x80,0x21,0xc9};
            memcpy(preloaded_rom+0x2260,mapper,sizeof(mapper));
        }
        if(shape>=13){
            uint8_t op=(uint8_t)(shape==13?0x0e:0x06);
            const uint8_t rotate[]={0xcb,op,0x2c,0xcb,op,0x2d,0xc9};
            memcpy(preloaded_rom+0x2260,rotate,sizeof(rotate));
        }
        gb9288_native_cpu_reset();
        for(unsigned scenario=0;scenario<64;scenario++){
            unsigned selection=scenario&7,budget=budgets[(scenario>>3)&7],reference_steps=0;
            for(unsigned pass=0;pass<2;pass++){
                gb=native_event_initial;
                gb.cpu_reg.pc.reg=START;
                gb.cpu_reg.sp.reg=stacks[selection];
                gb.cpu_reg.hl.reg=hl[selection];
                gb.cpu_reg.de.reg=de[selection];
                gb.cpu_reg.bc.bytes.b=(uint8_t)(scenario&4?0:scenario+1);
                gb.cpu_reg.bc.bytes.c=(uint8_t)(shape==3?0x90:scenario&4?248:0x2c);
                if(shape==7||shape==8){
                    gb.cpu_reg.hl.reg=(uint16_t)(selection&1?0xe980:0xc0f8);
                    gb.cpu_reg.de.reg=(uint16_t)(selection&2?0xc0f7:0xe981);
                    gb.cpu_reg.bc.bytes.c=(uint8_t)(0x12+(selection&4?3:0));
                    for(unsigned n=0;n<6;n++)gb.wram[(gb.cpu_reg.de.reg+n)&8191]=(uint8_t)(n*25);
                }
                if(shape==10){
                    gb.cpu_reg.bc.bytes.b=(uint8_t)(selection&2?0x1e:0);
                    gb.cpu_reg.bc.bytes.c=(uint8_t)(selection&1?3:0);
                    if(selection&4)gb.wram[(TABLE+(gb.cpu_reg.bc.reg&0xff00u)+1)&8191]=1;
                }
                if(shape==11){
                    gb.wram[0x60]=(uint8_t)(selection&1?0xc0:0xc7);
                    if(selection&4)gb.wram[0x175]=2;
                }
                if(shape==12){
                    gb.mbc=1;
                    gb.selected_rom_bank=selection&2?1:0;
                    gb.cpu_reg.sp.reg=(uint16_t)(selection&4?0xc016:0xfff0);
                    gb.cpu_reg.de.reg=(uint16_t)(selection&1?0xc001:0xc005);
                    if(selection&1)gb.wram[0x113]=1;
                }
                gb.cpu_reg.f.reg=0xd0;gb.cpu_reg.a=0x91;
                if(shape>=13){
                    gb.cpu_reg.a=(uint8_t)(selection&1?0:selection&2?1:5);
                    for(unsigned n=0;n<8;n++)gb.wram[(gb.cpu_reg.hl.reg+n)&8191]=(uint8_t)(n*37);
                }
                gb.wram[TABLE+(uint8_t)(gb.cpu_reg.bc.bytes.c+3)]=1;
                if(scenario&2)gb.counter.lcd_off_count=LCD_FRAME_CYCLES-96;
                __gb_update_deadline(&gb);refresh_read_map(&gb);
                if(!pass){
                    while(reference_steps<budget&&!gb.gb_frame&&!gb.cpu_error)
                        reference_steps+=__gb_run_cpu_cold(&gb,1);
                    __gb_sync_timers(&gb);native_event_actual=gb;
                }else{
                    GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
                    gb9288_native_decode(&request);
                    uintptr_t handler=gb9288_native_counted_dispatch;
                    if(shape==11||shape==12)handler=gb9288_native_counted_precheck_dispatch[shape-11];
                    if(!request.decoded||request.decoded[START&255].handler!=handler)
                        return 0x100+shape;
                    unsigned steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget);
                    __gb_sync_timers(&gb);
                    if(steps!=reference_steps||memcmp(&gb,&native_event_actual,sizeof(gb)))
                        return 0x200+shape*64+scenario;
                }
            }
        }
    }
    preloaded_rom=NULL;preloaded_bytes=0;clear_cache();
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_INDEXED_RECORD
unsigned native_indexed_record_check(void){
    static const uint8_t wrappers[2][13]={
        {0xc5,0xf8,4,0x4e,0x23,0x56,0xcd,0,0x26,0xc1,0xc9},
        {0xc5,0xf8,4,0x4e,0x23,0x56,0x23,0x5e,0xcd,0,0x26,0xc1,0xc9}
    };
    static const uint8_t leaves[2][15]={
        {0x21,0,0,0xcb,0x21,0xcb,0x21,6,0,9,0x7a,0x77,0xc9},
        {0x21,0,0,0xcb,0x21,0xcb,0x21,6,0,9,0x7b,0x22,0x7a,0x22,0xc9}
    };
    static const uint16_t target_bases[]={0xc000,0xcffe,0xd0f9,0xd0fc,0xdffe,0xff90,0xfffc};
    static const uint16_t stacks[]={0xc003,0xd102,0xd103,0xdffb,0xffb0};
    if(native_core_prepare(0))return 1;
    native_event_initial=gb;
#ifdef GB_NATIVE_WRAM_CALLS
    const unsigned entry_modes=2;
#else
    const unsigned entry_modes=1;
#endif
    for(unsigned through_call=0;through_call<entry_modes;through_call++)
    for(unsigned type=0;type<2;type++)for(unsigned mode=0;mode<4;mode++){
        unsigned total_steps=16+type*4+through_call;
        unsigned budget=mode==1?total_steps-1:total_steps;
        unsigned start=mode==3?0x2fc:0x200;
        uint8_t *rom=cache[0];
        memset(rom,0,4096);
        memcpy(rom+start,wrappers[type],sizeof(wrappers[type]));
        memcpy(rom+0x600,leaves[type],sizeof(leaves[type]));
        rom[0x180]=0xcd;rom[0x181]=(uint8_t)start;rom[0x182]=(uint8_t)((0x2000+start)>>8);
        for(unsigned t=0;t<sizeof(target_bases)/sizeof(target_bases[0]);t++)for(unsigned s=0;s<sizeof(stacks)/sizeof(stacks[0]);s++){
            unsigned base=target_bases[t],sp=stacks[s];
            uint32_t reference=0;
            rom[0x601]=(uint8_t)base;rom[0x602]=(uint8_t)(base>>8);
            for(unsigned pass=0;pass<2;pass++){
                gb=native_event_initial;refresh_read_map(&gb);read_map[2]=rom;
                gb.cpu_reg.pc.reg=(uint16_t)(0x2000+(through_call?0x180:start));
                gb.cpu_reg.sp.reg=(uint16_t)(sp+2*through_call);
                gb.cpu_reg.bc.reg=0xb145;gb.cpu_reg.de.reg=0xa237;gb.cpu_reg.f.reg=0x90;
                gb.gb_frame=gb.gb_halt=gb.cpu_error=gb.gb_ime=0;
                gb.hram_io[IO_IF]=gb.hram_io[IO_IE]=0;
                __gb_write(&gb,0xff40,0);gb.timer_pending=0;__gb_update_deadline(&gb);
                __gb_write(&gb,(uint16_t)sp,0x80);__gb_write(&gb,(uint16_t)(sp+1),0x22);
                __gb_write(&gb,(uint16_t)(sp+2),(uint8_t)(t==0?0:3+t));
                __gb_write(&gb,(uint16_t)(sp+3),0x62);__gb_write(&gb,(uint16_t)(sp+4),0x91);
                if(mode==2){
                    gb.hram_io[IO_TAC]=5;gb.hram_io[IO_TIMA]=255;gb.counter.tima_count=12;
                    __gb_update_deadline(&gb);
                }
                gb9288_native_cpu_reset();
                unsigned steps=0;
                if(pass)steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,budget);
                else while(steps<budget&&!gb.gb_frame&&!gb.cpu_error)steps+=__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t hash=steps^state_digest();
                if(pass&&hash!=reference)return 0x100+through_call*256+type*128+mode*32+t*4+s;
                reference=hash;
            }
        }
    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_STAT_WAIT
unsigned native_stat_wait_check(void){
    static const uint8_t code[]={0xf0,IO_STAT,0xe6,2,0x20,0xfa,0xea,0,0xc0};
    static const unsigned cycles[]={0,4,72,76,80,84,124,248,252,256,444,448,452};
    static const unsigned budgets[]={1,3,7,30};
    if(native_core_prepare(0))return 1;
    native_event_initial=gb;
    memset(cache[0],0,4096);
    memcpy(cache[0]+0x300,code,sizeof(code));
    for(unsigned form=0;form<
#ifdef GB_NATIVE_LCD_READ
        3
#else
        2
#endif
        ;form++){
    cache[0][0x302]=(uint8_t)(form==2?0xcb:0xe6);
    cache[0][0x303]=(uint8_t)(form==2?0x4f:form+2);
    gb9288_native_cpu_reset();
    for(unsigned c=0;c<sizeof(cycles)/sizeof(cycles[0]);c++)for(unsigned mode=0;mode<5;mode++){
        for(unsigned b=0;b<sizeof(budgets)/sizeof(budgets[0]);b++){
            uint32_t reference[3];
            for(unsigned pass=0;pass<2;pass++){
                gb=native_event_initial;refresh_read_map(&gb);read_map[2]=cache[0];
                gb.cpu_reg.pc.reg=0x2300;gb.cpu_reg.sp.reg=0xd100;gb.cpu_reg.f.reg=0xf0;
                gb.gb_frame=gb.gb_halt=gb.cpu_error=gb.gb_ime=gb.lcd_blank=0;
                gb.hram_io[IO_IF]=gb.hram_io[IO_IE]=0;
                gb.hram_io[IO_LY]=mode==1?143:mode==2?144:0;
                gb.hram_io[IO_LCDC]=mode==3?0:LCDC_ENABLE;
                gb.hram_io[IO_STAT]=mode==2?IO_STAT_MODE_VBLANK:mode==3?0:__gb_visible_mode(cycles[c]);
                gb.counter.lcd_count=cycles[c];gb.timer_pending=0;
                if(mode==4){
                    gb.hram_io[IO_TAC]=5;gb.hram_io[IO_TIMA]=0xf8;
                    gb.counter.tima_count=12;gb.hram_io[IO_STAT]|=STAT_MODE_0_INTR;
                }
                __gb_update_deadline(&gb);gb9288_native_cpu_reset();gb9288_invalidate_video_cache();
                native_seed_render_buffer(0x05);memset(complete_frame,0x50,sizeof(complete_frame));
                unsigned steps=0;
                if(pass){
                    gb_native_stat_wait_seen=1;
                    steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,budgets[b]);
                }else while(steps<budgets[b]&&!gb.gb_frame&&!gb.cpu_error)steps+=__gb_run_cpu_cold(&gb,1);
                __gb_sync_timers(&gb);
                uint32_t actual[]={steps,state_digest(),native_render_buffer_digest(2166136261u)};
                if(pass&&memcmp(actual,reference,sizeof(actual)))return 0x100+form*512+c*32+mode*4+b;
                memcpy(reference,actual,sizeof(actual));
            }
        }
    }
    }
    return 0x5a17;
}
#endif
#ifdef GB_ENABLE_IDLE_EXTERNAL_SERIAL
unsigned native_idle_external_serial_check(void){
    if(native_core_prepare(0))return 1;
    __gb_write(&gb,0xff40,0);
    gb.hram_io[IO_IF]=0;gb.hram_io[IO_SB]=0x79;
    __gb_write(&gb,0xff02,SERIAL_SC_TX_START);
    __gb_advance_timers(&gb,SERIAL_CYCLES+4);
    if(gb.counter.serial_count||gb.hram_io[IO_SB]!=0x79||
            gb.hram_io[IO_SC]!=SERIAL_SC_TX_START||(gb.hram_io[IO_IF]&SERIAL_INTR))return 2;
    __gb_write(&gb,0xff02,SERIAL_SC_TX_START|SERIAL_SC_CLOCK_SRC);
    __gb_advance_timers(&gb,SERIAL_CYCLES-4);
    if(gb.hram_io[IO_SB]!=0x79||(gb.hram_io[IO_IF]&SERIAL_INTR))return 3;
    __gb_advance_timers(&gb,4);
    if(gb.hram_io[IO_SB]!=0xff||gb.hram_io[IO_SC]!=SERIAL_SC_CLOCK_SRC||
            !(gb.hram_io[IO_IF]&SERIAL_INTR))return 4;
    return 0x5a17;
}
#endif

#ifdef GB_NATIVE_LY_WAIT_EXIT
unsigned native_hram_loop_check(void){
    static const uint8_t counts[]={0,1,2,7,40,255};
    static const uint16_t budgets[]={1,2,3,5,16,73,256};
    static const uint16_t entry[]={0xff80,0xfff8,0xfffe};
    if(native_core_prepare(0))return 1;
    native_event_initial=gb;
    for(unsigned kind=0;kind<3;kind++)for(unsigned n=0;n<6;n++)for(unsigned b=0;b<7;b++)
    for(unsigned event=0;event<4;event++){
        unsigned completed=0;
        uint32_t picture=0;
        for(unsigned pass=0;pass<2;pass++){
            gb=native_event_initial;
            gb.cpu_reg.pc.reg=entry[kind];
            gb.cpu_reg.sp.reg=0xc100;
            gb.cpu_reg.a=0x91;
            gb.cpu_reg.f.reg=0x10;
            gb.wram[0x100]=0;
            gb.wram[0x101]=2;
            unsigned base=entry[kind]&255;
            if(kind==2)gb.hram_io[base]=0;
            else{
                gb.hram_io[base]=0x3e;gb.hram_io[base+1]=counts[n];
                gb.hram_io[base+2]=0x3d;gb.hram_io[base+3]=0x20;
                gb.hram_io[base+4]=0xfd;gb.hram_io[base+5]=0xc9;
            }
            gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_TILE_SELECT|LCDC_BG_ENABLE;
            gb.hram_io[IO_LY]=event==1?143:0;
            gb.hram_io[IO_STAT]=event==1?IO_STAT_MODE_HBLANK:IO_STAT_MODE_OAM_SCAN;
            gb.hram_io[IO_IF]=0;
            gb.hram_io[IO_IE]=event==2?TIMER_INTR:0;
            gb.hram_io[IO_TAC]=event>=2?5:0;
            gb.hram_io[IO_TIMA]=event==2?255:0xf7;
            gb.counter.tima_count=event>=2?12:0;
            gb.counter.lcd_count=event==1?452:event==3?76:0;
            gb.gb_ime=event==2;
            gb.timer_pending=0;
            __gb_update_deadline(&gb);
            gb9288_invalidate_video_cache();
            native_seed_render_buffer(0x95);
            memset(complete_frame,0x95,sizeof(complete_frame));
            rendered_frame_count=0;
            if(!pass){
                completed=gb9288_native_run_hram(&gb,budgets[b]);
                if(!completed||completed>budgets[b])return 0x100+kind;
                if(kind==2&&(completed!=1||gb.cpu_reg.pc.reg!=0xffff))return 0x110+event;
                __gb_sync_timers(&gb);
                __gb_update_deadline(&gb);
                native_event_actual=gb;
                picture=game_image_digest();
            }else{
                for(unsigned step=0;step<completed;step++)
                    if(__gb_run_cpu_cold(&gb,1)!=1)return 0x120+kind;
                __gb_sync_timers(&gb);
                __gb_update_deadline(&gb);
                if(memcmp(&gb,&native_event_actual,sizeof(gb))||game_image_digest()!=picture)
                    return 0x200+kind*168+n*28+b*4+event;
            }
        }
    }
    return 0x5a17;
}
#ifdef GB_NATIVE_HRAM_DMA
unsigned native_hram_dma_check(void){
    static const uint8_t program[]={0x3e,0xc0,0xe0,0x46,0x3e,40,0x3d,0x20,0xfd,0xc9};
    static const unsigned budgets[]={5,82,84,100};
    if(native_core_prepare(0))return 1;
    native_event_initial=gb;
    for(unsigned leading=0;leading<2;leading++)for(unsigned mode=0;mode<5;mode++)for(unsigned b=0;b<4;b++){
        unsigned completed=0;
        for(unsigned pass=0;pass<2;pass++){
            gb=native_event_initial;
            memcpy(gb.hram_io+0x80,program,sizeof(program));
            for(unsigned i=0;i<OAM_SIZE;i++)gb.wram[i]=(uint8_t)(i*7);
            gb.wram[0x101]=0;gb.wram[0x102]=2;
            gb.cpu_reg.pc.reg=(uint16_t)(leading?0xff80:0xff82);
            gb.cpu_reg.sp.reg=mode&1?0xe101:0xc101;
            gb.cpu_reg.a=0xc0;gb.cpu_reg.f.reg=0x10;
            gb.gb_frame=gb.gb_halt=gb.gb_ime=false;
            gb.hram_io[IO_LCDC]=mode==2?0:LCDC_ENABLE;
            gb.hram_io[IO_LY]=mode==2?0:mode==3?153:144;
            gb.hram_io[IO_LYC]=mode==3?0:145;
            gb.hram_io[IO_STAT]=mode==2?0:IO_STAT_MODE_VBLANK|(mode==3?STAT_LYC_INTR:0);
            gb.hram_io[IO_TAC]=mode==4?5:0;
            gb.hram_io[IO_TIMA]=254;gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;
            gb.counter.lcd_count=mode==1||mode==3?452:0;
            gb.counter.lcd_off_count=gb.counter.tima_count=gb.timer_pending=0;
            refresh_read_map(&gb);__gb_update_deadline(&gb);
            if(!pass)completed=gb9288_native_run_hram(&gb,budgets[b]);
            else for(unsigned i=0;i<completed;i++)if(__gb_run_cpu_cold(&gb,1)!=1)return 0x100+b;
            __gb_sync_timers(&gb);__gb_update_deadline(&gb);
            if(!pass)native_event_actual=gb;
            else if(memcmp(&gb,&native_event_actual,sizeof(gb)))return 0x200+leading*32+mode*4+b;
        }
    }
    return 0x5a17;
}
#endif
#endif
unsigned native_event_cpu_check(void){
#ifdef GB_ENABLE_NATIVE_EVENTS
    static const uint8_t code[][12]={
        {0,0,0,0,0,0,0,0,0,0,0,0},{6,0x55,0x80,4,0x90,0xa7,0,0,0,0,0,0},
        {0x20,2,0,0,4,0,0,0,0,0,0,0},{0x28,2,0,0,5,0,0,0,0,0,0,0},
        {0xcb,0x76,0,0,0,0,0,0,0,0,0,0},{0xf0,0x44,0,0,0,0,0,0,0,0,0,0},
        {0x72,0x23,0x73,0,0,0,0,0,0,0,0,0},{0xcd,0x10,2,0,0,0,0,0,0,0,0,0},
        {0xc9,0,0,0,0,0,0,0,0,0,0,0},{0xfa,0,0xc0,0,0,0,0,0,0,0,0,0},
        {0xcb,0x11,0xcb,0x67,0x23,0x77,0,0,0,0,0,0},
        {0xf9,0x05,0x0e,0x81,0x91,0,0,0,0,0,0,0}};
    static const unsigned budgets[3]={1,2,4};
    unsigned c,m,ime,b,pass,i;
    if(native_core_prepare(0))return 1;
    native_event_initial=gb;
    for(c=0;c<sizeof(code)/sizeof(code[0]);c++)for(m=0;m<8;m++)for(ime=0;ime<2;ime++)for(b=0;b<3;b++){
        unsigned actual_steps=0,actual_image=0;
        for(pass=0;pass<2;pass++){
            unsigned steps,hash;
            native_event_progress[0]=c;native_event_progress[1]=m;native_event_progress[2]=ime;native_event_progress[3]=b;native_event_progress[4]=pass;native_event_progress[5]=0;
            gb=native_event_initial;memset(gb.vram,0,sizeof(gb.vram));memcpy(gb.vram+0x200,code[c],12);
            gb.vram[0x210]=0;gb.vram[0x211]=0xc9;gb.vram[0x800]=0x96;gb.wram[0x100]=4;gb.wram[0x101]=2;
            read_map[0]=gb.vram;gb9288_native_cpu_reset();gb9288_invalidate_video_cache();
            native_seed_render_buffer(0xaa);memset(complete_frame,0x55,sizeof(complete_frame));
            gb.cpu_reg.pc.reg=0x200;gb.cpu_reg.hl.reg=0x8800;gb.cpu_reg.de.reg=0x1234;gb.cpu_reg.bc.reg=0x5678;gb.cpu_reg.sp.reg=0xc100;gb.cpu_reg.f.reg=ime?0xf0:0;
            gb.gb_halt=gb.gb_frame=gb.cpu_error=gb.lcd_blank=false;gb.gb_ime=ime;gb.direct.frame_skip=gb.direct.interlace=false;
            gb.hram_io[IO_IF]=0;gb.hram_io[IO_IE]=ANY_INTR;gb.hram_io[IO_LY]=m==3?143:m==4?153:0;
            gb.hram_io[IO_LCDC]=m==5?0:0x91;gb.hram_io[IO_STAT]=(uint8_t)(0xf8|(m==0?2:m==1?3:m==4?1:0));
            gb.counter.lcd_count=m==0?76:m==1?248:m==5?0:452;gb.counter.lcd_off_count=m==5?LCD_FRAME_CYCLES-4:0;
            gb.hram_io[IO_TAC]=m==6?5:0;gb.hram_io[IO_TIMA]=255;gb.hram_io[IO_TMA]=0x57;gb.counter.tima_count=12;
            gb.hram_io[IO_SC]=m==7?0x81:0;gb.counter.serial_count=SERIAL_CYCLES-4;gb.counter.div_count=252;
            gb.timer_pending=0;__gb_update_deadline(&gb);
            native_event_progress[5]=1;
            if(!pass)steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,budgets[b]);
            else for(steps=0;steps<actual_steps&&!gb.gb_frame&&!gb.cpu_error;steps++)__gb_run_cpu_cold(&gb,1);
            native_event_progress[5]=2;
            __gb_sync_timers(&gb);hash=native_render_buffer_digest(2166136261u);hash=digest_bytes(hash,complete_frame,sizeof(complete_frame));
            /* Deadline is derived; canonicalize it after the final sync. */
            __gb_update_deadline(&gb);
            native_event_progress[5]=3;
            if(!pass){actual_steps=steps;actual_image=hash;native_event_actual=gb;}
            else if(steps!=actual_steps||memcmp(&gb,&native_event_actual,sizeof(gb))||actual_image!=hash){
                native_event_failure[0]=c;native_event_failure[1]=m;native_event_failure[2]=ime;native_event_failure[3]=budgets[b];native_event_failure[4]=actual_steps;native_event_failure[5]=steps;
                native_event_failure[6]=actual_image;native_event_failure[7]=hash;
                for(i=0;i<sizeof(gb);i++)if(((const uint8_t *)&gb)[i]!=((const uint8_t *)&native_event_actual)[i]){native_event_failure[8]=i;native_event_failure[9]=((const uint8_t *)&native_event_actual)[i];native_event_failure[10]=((const uint8_t *)&gb)[i];break;}
                return c+0x100;
            }
        }
    }
#endif
    return 0x5a17;
}
#ifdef GB_NATIVE_DRAW_EVENT
unsigned native_draw_event_check(void){
    if(native_core_prepare(0))return 1;
    static const struct {uint16_t line,cycle,pending;uint8_t restriction,draw;} cases[]={
        {0,79,1,0,1},{68,76,24,0,1},{68,79,180,0,1},{68,80,456,0,1},
        {142,455,81,0,1},{143,0,84,0,1},{143,455,81,0,0},{144,0,84,0,0},
        {68,76,0,0,0},{68,76,456,0,0},{68,455,537,0,0},{68,79,1,1,0},
        {68,79,1,2,0},{68,79,1,3,0},{68,79,1,4,0},{68,79,1,5,0}
    };
    memcpy(&native_event_initial,&gb,sizeof(gb));
    for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++)for(unsigned context=0;context<6;context++){
        uint32_t reference[5];
        for(unsigned pass=0;pass<2;pass++){
            memcpy(&gb,&native_event_initial,sizeof(gb));
            gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_TILE_SELECT|LCDC_BG_ENABLE;
            gb.hram_io[IO_LY]=(uint8_t)cases[c].line;gb.hram_io[IO_LYC]=(uint8_t)(cases[c].line+1);
            gb.hram_io[IO_STAT]=cases[c].line>=LCD_HEIGHT?IO_STAT_MODE_VBLANK:__gb_visible_mode(cases[c].cycle);
            gb.hram_io[IO_DIV]=0x31;gb.counter.div_count=context%3?255:0;
            gb.counter.lcd_count=cases[c].cycle;gb.timer_pending=cases[c].pending;
            gb.rtc_real.reg.high=context%3==0?0x40:1;
            gb.rtc_real.reg.sec=59;gb.rtc_real.reg.min=59;gb.rtc_real.reg.hour=23;
            gb.rtc_real.reg.yday=255;gb.counter.rtc_count=RTC_CYCLES-1;
            gb.lcd_blank=false;gb.direct.interlace=context>=3;gb.direct.frame_skip=false;
            gb.display.lcd_draw_line=draw_line;
            switch(cases[c].restriction){
            case 1:gb.hram_io[IO_TAC]=IO_TAC_ENABLE_MASK;break;
            case 2:gb.hram_io[IO_SC]=SERIAL_SC_TX_START|SERIAL_SC_CLOCK_SRC;break;
            case 3:gb.hram_io[IO_STAT]|=STAT_MODE_2_INTR;break;
            case 4:gb.direct.frame_skip=true;gb.display.frame_skip_count=0;break;
            case 5:gb.display.lcd_draw_line=NULL;break;
            }
            __gb_update_deadline(&gb);gb9288_invalidate_video_cache();
            native_seed_render_buffer(0x05);
            memset(complete_frame,0x50,sizeof(complete_frame));rendered_frame_count=0;
            if(!pass)__gb_sync_timers(&gb);
            else{
                unsigned drew=gb9288_native_draw_event(&gb);
                if(drew!=cases[c].draw)return 0x100+c*6+context;
                if(!drew)__gb_sync_timers(&gb);
            }
            uint32_t facts[]={state_digest(),native_render_buffer_digest(2166136261u),
                gb.timer_pending,gb.timer_next,rendered_frame_count};
            if(!pass)memcpy(reference,facts,sizeof(reference));
            else if(memcmp(reference,facts,sizeof(reference)))return 0x200+c*6+context;
        }
    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_DEFERRED_DRAW
unsigned native_deferred_draw_check(void){
    if(native_core_prepare(0))return 1;
    enum { BULK_WRAM=1, BULK_CART, BULK_FILL, BULK_VIDEO, BULK_DISABLED, BULK_RTC,
           BULK_FROM_HL, BULK_ONE };
    static const struct {
        uint8_t code[10];
        uint16_t offset,clock,budget;
        uint8_t line,a,restriction,bulk;
    } cases[]={
        {{0x00},                         0x2fe,76,1800,0,1,0},
        {{0x00},                         0x2fe,76,300,142,1,0},
        {{0x00,0x77},                    0x200,76,48,0,1,0},
        {{0x77},                         0x200,76,48,0,1,0},
        {{0x2c,0x72,0x2c},               0x200,76,48,0,1,0},
        {{0xd1,0x73,0x2c,0x72,0x2c},     0x200,60,48,0,1,0},
        {{0x00,0xe0,IO_SCX},              0x200,76,48,0,8,0},
        {{0x00,0xea,IO_WX,0xff},          0x200,76,48,0,15,0},
        {{0x00,0xe0,IO_BGP},              0x200,76,48,0,0x1b,0},
        {{0x00,0x00,0x00,0xf0,IO_LY},    0x200,452,48,0,1,0},
        {{0x00,0xf0,IO_STAT},             0x200,76,48,0,1,0},
        {{0x00,0xfa,IO_DIV,0xff},         0x200,76,48,0,1,0},
        {{0x00,0xe0,IO_LCDC},             0x200,76,48,0,0,0},
        {{0x00,0xe0,IO_TAC},              0x200,76,48,0,5,0},
        {{0x00,0xe0,IO_DMA},              0x200,76,48,0,0xc0,0},
        {{0x00},                         0x200,76,160,22,1,1},
        {{0x00},                         0x200,76,160,22,1,2},
        {{0x00},                         0x200,76,160,22,1,3},
        {{0x00},                         0x200,76,160,22,1,4},
        {{0x00},                         0x200,76,160,22,1,5},
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
        {{0x00,0xf0,IO_TIMA},            0x200,76,48,22,1,6},
        {{0x00,0xe0,IO_TIMA},            0x200,76,48,22,0xf8,6},
        {{0x00,0xe0,IO_TMA},             0x200,76,48,22,0xf8,6},
        {{0x00,0xe2,0xf2},               0x200,76,48,22,0xfd,6},
#endif
#ifdef GB_NATIVE_DEFERRED_RAM_BULK
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,22,0,0,BULK_WRAM},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,22,0,0,BULK_CART},
        {{0x7a,0x22,0x0b,0x78,0xb1,0x20,0xf9},0x200,76,200,22,0x35,0,BULK_FILL},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,22,0,0,BULK_VIDEO},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,22,0,0,BULK_DISABLED},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,22,0,0,BULK_RTC},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,143,0,0,BULK_CART},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,47,22,0,0,BULK_CART},
        {{0x7a,0x22,0x0b,0x78,0xb1,0x20,0xf9},0x200,76,63,22,0x35,0,BULK_FILL},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,180,22,0,1,BULK_CART},
        {{0x2a,0x12,0x13,0x0d,0x20,0xfa},    0x200,76,180,22,0,0,BULK_FROM_HL},
        {{0x2a,0x12,0x13,0x0b,0x79,0xb0,0x20,0xf8},0x200,76,200,22,0,0,BULK_FROM_HL},
        {{0x2a,0x12,0x13,0x12,0x13,0x0b,0x79,0xb0,0x20,0xf6},0x200,76,230,22,0,0,BULK_FROM_HL},
        {{0x22,0x0d,0x20,0xfc},             0x200,76,180,22,0x35,0,BULK_CART},
        {{0x36,0x35,0x23,0x0b,0x78,0xb1,0x20,0xf8},0x200,76,200,22,0,0,BULK_CART},
        {{0x1a,0x13,0x22,0x0d,0x20,0xfa},    0x200,76,6,22,0,0,BULK_ONE},
#endif
    };
    memcpy(&native_event_initial,&gb,sizeof(gb));
    for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++)for(unsigned mode=0;mode<3;mode++){
        uint32_t reference[7];
        memset(cache[0],0,4096);
        memcpy(cache[0]+cases[c].offset,cases[c].code,sizeof(cases[c].code));
        for(unsigned pass=0;pass<2;pass++){
            memcpy(&gb,&native_event_initial,sizeof(gb));
            gb.cpu_reg.pc.reg=(uint16_t)(0x2000+cases[c].offset);gb.cpu_reg.hl.reg=0x9800;
            gb.cpu_reg.sp.reg=0xc010;gb.cpu_reg.de.reg=0x0101;gb.cpu_reg.a=cases[c].a;
            gb.gb_frame=gb.cpu_error=gb.gb_halt=false;gb.gb_ime=true;gb.lcd_blank=false;
            gb.hram_io[IO_TMA]=0x55;gb.hram_io[IO_TIMA]=0xfe;
            gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IF]=0;
            gb.hram_io[IO_IE]=VBLANK_INTR|TIMER_INTR|LCDC_INTR;
            gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_TILE_SELECT|LCDC_BG_ENABLE;
            gb.hram_io[IO_LY]=cases[c].line;gb.hram_io[IO_LYC]=(uint8_t)(cases[c].line+1);
            gb.hram_io[IO_STAT]=__gb_visible_mode(cases[c].clock);
            gb.hram_io[IO_SCX]=gb.hram_io[IO_SCY]=gb.hram_io[IO_WY]=0;gb.hram_io[IO_WX]=7;
            gb.hram_io[IO_BGP]=0xe4;gb.hram_io[IO_DIV]=0x32;
            for(unsigned i=0;i<4;i++)gb.display.bg_palette[i]=(uint8_t)i;
            gb.display.WY=gb.display.window_clear=0;
            gb.display.lcd_draw_line=draw_line;
            gb.direct.frame_skip=false;gb.direct.interlace=mode==1;gb.display.interlace_count=0;
            if(mode==2)gb.hram_io[IO_LCDC]|=LCDC_WINDOW_ENABLE|LCDC_WINDOW_MAP|LCDC_OBJ_ENABLE;
            switch(cases[c].restriction){
            case 1:gb.hram_io[IO_TAC]=5;break;
            case 2:gb.hram_io[IO_STAT]|=STAT_MODE_2_INTR;break;
            case 3:gb.hram_io[IO_SC]=SERIAL_SC_TX_START;break;
            case 4:gb.display.lcd_draw_line=NULL;break;
            case 5:gb.direct.frame_skip=true;gb.display.frame_skip_count=0;break;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
            case 6:
                gb.hram_io[IO_TAC]=5;
                gb.hram_io[IO_SC]=SERIAL_SC_TX_START|SERIAL_SC_CLOCK_SRC;
                gb.hram_io[IO_TIMA]=0xfa;
                gb.counter.serial_count=SERIAL_CYCLES-400;
                gb.cpu_reg.bc.bytes.c=IO_TIMA;
                break;
#endif
            }
            gb.counter.lcd_count=cases[c].clock;gb.counter.div_count=254;
            gb.rtc_real.reg.high=0;gb.counter.rtc_count=RTC_CYCLES-2;
            gb.timer_pending=0;__gb_update_deadline(&gb);
            memset(gb.vram,0,sizeof(gb.vram));memset(gb.oam,0,sizeof(gb.oam));
            memset(gb.vram+16,0xff,16);memset(gb.vram+32,0x55,16);
            for(unsigned i=0;i<32*32;i++){
                gb.vram[0x1800+i]=(uint8_t)(i&1u);
                gb.vram[0x1c00+i]=2;
            }
            memset(gb.wram,0,sizeof(gb.wram));
            gb.wram[0]=16;gb.wram[1]=8;gb.wram[2]=1;gb.wram[0x10]=gb.wram[0x11]=1;
            read_map[2]=cache[0];
            ram_dirty=0;
#ifdef GB_NATIVE_DEFERRED_RAM_BULK
            if(cases[c].bulk){
                unsigned kind=cases[c].bulk;
                gb.cpu_reg.bc.reg=kind==BULK_ONE?1:24;
                gb.cpu_reg.hl.reg=kind==BULK_WRAM?0xe0a3:kind==BULK_VIDEO?0x97fe:0xa0a0;
                gb.cpu_reg.de.reg=kind==BULK_WRAM?0xc0a0:kind==BULK_FILL?0x3500:0xa110;
                if(kind==BULK_FROM_HL){
                    gb.cpu_reg.hl.reg=0xa110;
                    gb.cpu_reg.de.reg=0xa0a0;
                }
                gb.mbc=3;gb.cart_ram=1;gb.num_ram_banks=4;
                gb.enable_cart_ram=kind!=BULK_DISABLED;gb.cart_ram_bank=kind==BULK_RTC?8:0;
                memset(ram,0x19,ram_size);
                for(unsigned i=0;i<96;i++){
                    gb.wram[0xa0+i]=(uint8_t)(i*17);
                    ram[0x110+i]=(uint8_t)(i*23);
                }
                refresh_cart_read_map(&gb);
            }
#endif
            gb9288_invalidate_video_cache();
            native_seed_render_buffer(5);memset(complete_frame,0x50,sizeof(complete_frame));
            rendered_frame_count=0;
            unsigned steps=0;
            if(!pass){
                while(steps<cases[c].budget&&!gb.gb_frame&&!gb.cpu_error)steps+=__gb_run_cpu_cold(&gb,1);
            }else{
                GbNativeCpuRequest request={.g=&gb,.remaining=cases[c].budget};
                gb9288_native_set_deadline(&request);
                unsigned deferred=!cases[c].restriction;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
                deferred|=cases[c].restriction==1||cases[c].restriction==3||cases[c].restriction==6;
#endif
                if(!!request.draw_cutoff!=deferred)return 0x200+c*3+mode;
                unsigned events=gb_native_event_calls;
                unsigned cold=gb_native_cpu_stats.cold_instructions;
                gb9288_native_cpu_reset();
                steps=gb9288_native_cpu_block(&gb,&gb.cpu_reg,cases[c].budget);
                if(c==0&&gb_native_event_calls!=events)return 0x280+mode;
#ifdef GB_NATIVE_DEFERRED_RAM_BULK
                if(cases[c].line==22&&cases[c].budget>=180&&!cases[c].restriction&&
                        (cases[c].bulk==BULK_WRAM||cases[c].bulk==BULK_CART||cases[c].bulk==BULK_FILL)&&
                        gb_native_cpu_stats.cold_instructions-cold>20)return 0x500+c*3+mode;
#else
                (void)cold;
#endif
            }
            __gb_sync_timers(&gb);
            uint32_t facts[]={steps,state_digest(),native_render_buffer_digest(2166136261u),
                game_image_digest(),gb.timer_next,rendered_frame_count,(uint32_t)ram_dirty};
            if(!pass)memcpy(reference,facts,sizeof(reference));
            else if(memcmp(reference,facts,sizeof(reference))){
                memcpy((void *)native_event_failure,reference,sizeof(reference));
                memcpy((void *)(native_event_failure+7),facts,sizeof(facts));
                return 0x300+c*3+mode;
            }
        }
    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_DRAW_ACROSS_SLICES
unsigned native_slice_draw_check(void){
    if(native_core_prepare(0))return 1;
    static const uint8_t loop[]={0x00,0x18,0xfd};
    static const uint8_t input_loop[]={0x3e,0x20,0xe0,IO_JOYP,
        0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,
        0xea,0x01,0xc0,0x77,0x3e,0x11,0xea,IO_JOYP,0xff,
        0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,
        0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xf0,IO_JOYP,0xea,0x03,0xc0,
        0xf0,IO_LY,0xea,0x02,0xc0,0xc3,0xfe,0x20};
    static const unsigned budgets[]={1,3,37,17,4096,63,211,512};
    static const uint8_t keys[]={JOYPAD_RIGHT,JOYPAD_LEFT,JOYPAD_A,0,JOYPAD_DOWN,JOYPAD_UP};
    memcpy(&native_event_initial,&gb,sizeof(gb));
    for(unsigned scene=0;scene<3;scene++){
        uint32_t expected=0;
        for(unsigned pass=0;pass<2;pass++){
            memcpy(&gb,&native_event_initial,sizeof(gb));
            memset(cache[0],0,4096);
            if(scene==1)memcpy(cache[0]+0xfe,input_loop,sizeof(input_loop));
            else memcpy(cache[0]+0xfe,loop,sizeof(loop));
            read_map[2]=cache[0];
            gb.cpu_reg.pc.reg=0x20fe;gb.cpu_reg.hl.reg=0x9800;
            gb.gb_frame=gb.cpu_error=gb.gb_halt=false;gb.gb_ime=true;gb.lcd_blank=false;
            gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_TILE_SELECT|LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE|LCDC_WINDOW_MAP;
            gb.hram_io[IO_LY]=scene==2?142:0;gb.hram_io[IO_LYC]=143;
            gb.hram_io[IO_STAT]=IO_STAT_MODE_OAM_SCAN;
            gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=gb.hram_io[IO_IF]=0;gb.hram_io[IO_IE]=VBLANK_INTR;
            gb.hram_io[IO_BGP]=0xe4;gb.hram_io[IO_WX]=15;gb.hram_io[IO_WY]=0;
            gb.display.WY=gb.display.window_clear=0;
            gb.display.lcd_draw_line=draw_line;
            gb.direct.frame_skip=gb.direct.interlace=false;
            gb.counter.lcd_count=76;gb.counter.div_count=254;gb.timer_pending=0;
            gb.mbc=3;gb.rtc_real.reg.high=0;gb.rtc_real.reg.sec=59;gb.rtc_real.reg.min=58;
            gb.counter.rtc_count=RTC_CYCLES-2;__gb_update_deadline(&gb);
            memset(gb.vram,0,sizeof(gb.vram));memset(gb.vram+16,0xff,16);
            memset(gb.vram+0x1c00,1,32*32);memset(gb.wram,0,sizeof(gb.wram));
            gb9288_native_cpu_reset();gb9288_invalidate_video_cache();
            native_seed_render_buffer(5);memset(complete_frame,0x50,sizeof(complete_frame));
            core_fault=frame_active=frame_steps=frame_count=rendered_frame_count=0;
            unsigned stepped=0;
            uint32_t hash=2166136261u;
            for(unsigned i=0;i<19&&!gb.gb_frame;i++){
                unsigned budget=budgets[i%(sizeof(budgets)/sizeof(budgets[0]))];
                uint8_t pressed=keys[i%sizeof(keys)];
                if(pass){
                    if(emulator_slice(pressed,budget)<0)return 0x100+scene;
                    stepped=frame_steps;
                    if(scene==0&&i==0&&(!gb_native_slice_draw.cutoff||gb_native_slice_draw.elapsed!=4||
                                         gb.counter.lcd_count!=76))return 2;
                    if(gb.gb_frame&&gb_native_slice_draw.cutoff)return 3;
                }else{
                    gb.direct.joypad=(uint8_t)~pressed;
                    for(unsigned j=0;j<budget&&!gb.gb_frame&&!gb.cpu_error;j++)stepped+=__gb_run_cpu_cold(&gb,1);
                }
                if(i==3||i==10||i==18||gb.gb_frame){
                    emulator_sync_draw();
                    __gb_sync_timers(&gb);
                    if(gb_native_slice_draw.cutoff||gb.rtc_real.reg.sec!=0||gb.rtc_real.reg.min!=59)return 4;
                    uint32_t state[]={stepped,state_digest(),game_image_digest(),rendered_frame_count,
                        native_render_buffer_digest(2166136261u),gb.timer_next};
                    hash=digest_bytes(hash,state,sizeof(state));
                }
            }
            if(!pass)expected=hash;
            else if(expected!=hash)return 0x200+scene;
        }
    }
    return 0x5a17;
}
#endif
volatile uint32_t native_vram_failure[16];
unsigned native_vram_cpu_check(void){
#ifdef GB_ENABLE_NATIVE_VRAM
    static const unsigned offsets[]={0x22,0x7fe,0x800,0xffe,0x1000,0x17fe,0x1800,0x1bfe,0x1c00,0x1ffe};
    static const unsigned ops[]={0x70,0x71,0x72,0x73,0x74,0x75,0x77,2,0x12,0x22,0x32};
    unsigned a,o,n,pass,i;
    if(native_core_prepare(0))return 1;
    read_map[0]=gb.vram;
    for(a=0;a<sizeof(offsets)/sizeof(*offsets);a++)
    for(o=0;o<sizeof(ops)/sizeof(*ops);o++)for(n=0;n<6;n++){
        struct cpu_registers_s initial,actual;unsigned actual_vram=0,actual_cache=0,actual_cycles=0;
        memset(&initial,0,sizeof(initial));initial.pc.reg=0x0200;initial.sp.reg=0xfffe;initial.f.reg=0xd3;initial.a=0xa7;
        initial.bc.reg=ops[o]==2?(uint16_t)(0x8000+offsets[a]):0x1234;
        initial.de.reg=ops[o]==0x12?(uint16_t)(0x8000+offsets[a]):0x5678;
        initial.hl.reg=(uint16_t)(0x8000+offsets[a]);
        for(pass=0;pass<2;pass++){
            unsigned hash,cycles,steps;
            gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=gb.cpu_error=false;
            gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=0;
            gb.timer_pending=0;gb.timer_next=1000;
            memset(gb.vram,0x55,sizeof(gb.vram));gb.vram[0x200]=(uint8_t)ops[o];
            if(n==0){unsigned reg=ops[o]&7,value=reg==0?initial.bc.bytes.b:reg==1?initial.bc.bytes.c:reg==2?initial.de.bytes.d:reg==3?initial.de.bytes.e:reg==4?initial.hl.bytes.h:reg==5?initial.hl.bytes.l:initial.a;
                if(ops[o]<0x40)value=initial.a;gb.vram[offsets[a]]=(uint8_t)value;}
            video_epoch[0]=n==2?0xffffffffu:9;video_epoch[1]=n==3?0xffffffffu:11;
            for(i=0;i<64;i++)((uint32_t *)map_epoch)[i]=n==4?0xffffffffu:13;
            for(i=0;i<3072;i++)packed_tile_valid[i]=7;
            for(i=0;i<144;i++)background_tags[i].tiles=5;
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
            memset(packed_world_tile_epochs,0,sizeof(packed_world_tile_epochs));
            packed_world_tile_epochs[0][7]=3;packed_world_tile_epochs[1][0]=4;
            packed_world_tile_reset[0]=1;packed_world_tile_reset[1]=2;
#endif
#ifdef GB_PACKED_WORLD_TILE_REPAIR
            unsigned tile=n==5?(offsets[a]>>4)&255:2;
            packed_world_tile_runs[0]=(PackedWorldTileRun){tile,3};
            packed_world_tile_runs[1]=(PackedWorldTileRun){tile,4};
#ifdef GB_PACKED_WORLD_TILE_HISTORY
            memset(packed_world_tile_history,0,sizeof(packed_world_tile_history));
            packed_world_tile_history[0][tile]=2;packed_world_tile_history[1][tile]=3;
#endif
#endif
#ifdef GB_ENABLE_WORLD_BACKGROUND
#ifdef GB_ENABLE_COMPACT_WORLD_ROWS
            for(i=0;i<512;i++)packed_world_tags[i].data_epoch=3;
#else
            for(i=0;i<512;i++)packed_world_epochs[i]=3;
#endif
#endif
            if(!pass){
                native_fast_program[0].handler=gb9288_native_dispatch[ops[o]];native_fast_program[0].immediate=0;
                {GbNativeCpuRequest request={&gb.cpu_reg,read_map,1000,1,0,gb.hram_io,0,&gb,1,0,0,2,native_fast_program,1};
                request.vram=gb.vram;steps=gb9288_native_execute(&request);cycles=request.cycles+gb.timer_pending;}
            }else{steps=__gb_run_cpu_cold(&gb,1);cycles=gb.timer_pending;}
            hash=digest_bytes(2166136261u,video_epoch,sizeof(video_epoch));hash=digest_bytes(hash,map_epoch,sizeof(map_epoch));hash=digest_bytes(hash,packed_tile_valid,sizeof(packed_tile_valid));
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
            hash=digest_bytes(hash,packed_world_tile_epochs,sizeof(packed_world_tile_epochs));
            hash=digest_bytes(hash,packed_world_tile_reset,sizeof(packed_world_tile_reset));
#endif
#ifdef GB_PACKED_WORLD_TILE_REPAIR
            hash=digest_bytes(hash,packed_world_tile_runs,sizeof(packed_world_tile_runs));
#ifdef GB_PACKED_WORLD_TILE_HISTORY
            hash=digest_bytes(hash,packed_world_tile_history,sizeof(packed_world_tile_history));
#endif
#endif
            for(i=0;i<144;i++)hash=digest_bytes(hash,&background_tags[i].tiles,sizeof(uint32_t));
#ifdef GB_ENABLE_WORLD_BACKGROUND
#ifdef GB_ENABLE_COMPACT_WORLD_ROWS
            for(i=0;i<512;i++)hash=digest_bytes(hash,&packed_world_tags[i].data_epoch,sizeof(uint32_t));
#else
            hash=digest_bytes(hash,packed_world_epochs,sizeof(packed_world_epochs));
#endif
#endif
            if(!pass){actual=gb.cpu_reg;actual_cycles=cycles;actual_vram=digest_bytes(2166136261u,gb.vram,sizeof(gb.vram));actual_cache=hash;}
            else if(steps!=1||memcmp(&actual,&gb.cpu_reg,sizeof(actual))||cycles!=actual_cycles||actual_vram!=digest_bytes(2166136261u,gb.vram,sizeof(gb.vram))||hash!=actual_cache){
                native_vram_failure[0]=offsets[a];native_vram_failure[1]=ops[o];native_vram_failure[2]=n;native_vram_failure[3]=cycles;native_vram_failure[4]=actual_cycles;
                native_vram_failure[5]=actual_cache;native_vram_failure[6]=hash;return o+0x100;
            }
        }
    }
#ifdef GB_NATIVE_VRAM_COPY_LOOP
    static const uint8_t copy_loop[]={0x0a,0x22,0x03,0x1b,0x7a,0xb3,0x20,0xf2};
    read_map[2]=gb.vram;
    memcpy(gb.vram+0x200,copy_loop,sizeof(copy_loop));
    for(unsigned remaining=0;remaining<4;remaining++)for(unsigned steps=6;steps<=7;steps++){
        unsigned offset=(remaining&1)?0x1fff:0x800;
        gb9288_native_cpu_reset();
        gb.cpu_reg.pc.reg=0x2200;gb.cpu_reg.bc.reg=0xc011;
        gb.cpu_reg.hl.reg=(uint16_t)(0x8000+offset);gb.cpu_reg.de.reg=(uint16_t)remaining;
        gb.cpu_reg.a=0x32;gb.cpu_reg.f.reg=0xf0;
        gb.timer_pending=0;gb.timer_next=1000;
        gb.wram[0x11]=0xb5;gb.vram[offset]=0x25;
        GbNativeCpuRequest request={.g=&gb};
        gb9288_native_decode(&request);
        if(!request.decoded||request.decoded[0].handler!=gb9288_native_vram_copy_dispatch)return 0x320;
        if(gb9288_native_cpu_block(&gb,&gb.cpu_reg,steps)!=steps)return 0x321;
        if(steps==6&&gb9288_native_cpu_block(&gb,&gb.cpu_reg,1)!=1)return 0x322;
        unsigned count=(uint16_t)(remaining-1),take=count!=0;
        if(gb.cpu_reg.pc.reg!=(take?0x21fa:0x2208)||gb.cpu_reg.de.reg!=count||gb.cpu_reg.bc.reg!=0xc012||
                gb.cpu_reg.hl.reg!=0x8001+offset||gb.cpu_reg.a!=(uint8_t)(count|(count>>8))||
                gb.cpu_reg.f.reg!=(take?0:128)||gb.timer_pending!=(take?52:48)||gb.vram[offset]!=0xb5)return 0x323;
    }
#endif
#endif
    return 0x5a17;
}
volatile uint32_t native_loop_failure[16];
unsigned native_loop_cpu_check(void){
    static const unsigned budgets[12]={1,2,4,5,7,16,31,128,1024,4096,40000,1};
    static const unsigned deadlines[12]={4,8,16,28,32,80,172,456,1024,70224,1000,1};
    static const unsigned values[12]={0,1,2,15,16,255,256,257,4096,65535,32768,0};
    unsigned pattern,n;
    if(native_core_prepare(0))return 1;
    for(pattern=0;pattern<35;pattern++)if(pattern!=33)for(n=0;n<12;n++){
        struct cpu_registers_s initial,actual;unsigned op,pos,i,steps,cycles,nops=pattern<27?pattern/3:0,index=pattern<27?pattern%3:pattern-27;
        unsigned value=values[n],flags=n*19&255;
        memset(&initial,0,sizeof(initial));initial.pc.reg=0x0220;initial.sp.reg=0xfffe;initial.f.reg=(uint8_t)flags;
        if(pattern<27){
            op=0x0b+index*16;
            if(index==0)initial.bc.reg=(uint16_t)value;else if(index==1)initial.de.reg=(uint16_t)value;else initial.hl.reg=(uint16_t)value;
        }else{
            op=5+index*8;
            switch(index){case 0:initial.bc.bytes.b=(uint8_t)value;break;case 1:initial.bc.bytes.c=(uint8_t)value;break;
            case 2:initial.de.bytes.d=(uint8_t)value;break;case 3:initial.de.bytes.e=(uint8_t)value;break;
            case 4:initial.hl.bytes.h=(uint8_t)value;break;case 5:initial.hl.bytes.l=(uint8_t)value;break;case 7:initial.a=(uint8_t)value;break;}
        }
        read_map[0]=gb.vram;memset(gb.vram+0x200,0,80);gb.vram[0x220]=(uint8_t)op;
        if(pattern<27){gb.vram[0x221]=(uint8_t)(0x78+index*2);gb.vram[0x222]=(uint8_t)(0xb1+index*2);gb.vram[0x223]=0x20;gb.vram[0x224]=(uint8_t)(-5-(int)nops);pos=0x225;}
        else{gb.vram[0x221]=0x20;gb.vram[0x222]=0xfd;pos=0x223;}
        gb.vram[pos]=0xd3;
        for(i=0;i<256;i++){native_fast_program[i].handler=gb9288_native_dispatch[0xd3];native_fast_program[i].immediate=0;}
        for(i=0x20-nops;i<=pos-0x200;i+=gb_native_lengths[gb.vram[0x200+i]]){
            unsigned instruction=gb.vram[0x200+i];native_fast_program[i].handler=gb9288_native_dispatch[instruction];
            native_fast_program[i].immediate=gb.vram[0x201+i]|(unsigned)gb.vram[0x202+i]<<8;
        }
        native_fast_program[0x20].handler=pattern<27?gb9288_native_delay16_dispatch[pattern]:gb9288_native_delay8_dispatch[index];
        gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=gb.cpu_error=false;
        gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=0;
        gb.timer_pending=0;gb.timer_next=deadlines[n];
        {GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadlines[n],budgets[n],0,gb.hram_io,0,&gb,budgets[n],0,0,2,native_fast_program,0};
        request.vram=gb.vram;steps=gb9288_native_execute(&request);cycles=request.cycles;}
        actual=gb.cpu_reg;gb.cpu_reg=initial;
        for(i=0;i<steps;i++)__gb_run_cpu_cold(&gb,1);
        if(steps>budgets[n]||memcmp(&actual,&gb.cpu_reg,sizeof(actual))||cycles!=gb.timer_pending){
            native_loop_failure[0]=pattern;native_loop_failure[1]=n;native_loop_failure[2]=steps;native_loop_failure[3]=cycles;native_loop_failure[4]=gb.timer_pending;
            memcpy((void *)(native_loop_failure+5),&actual,sizeof(actual));memcpy((void *)(native_loop_failure+8),&gb.cpu_reg,sizeof(actual));return pattern+0x100;
        }
    }
    return 0x5a17;
}
unsigned native_super_cpu_check(void){
    static const unsigned deadlines[8]={4,8,16,24,32,48,128,1000};
    unsigned first,index,n,seed=9288;
    if(native_core_prepare(0))return 1;
#if defined(GB_ENABLE_SUPERINSTRUCTIONS) && !defined(GB_DISABLE_SUPERINSTRUCTIONS)
    for(first=0;first<256;first++){
        index=gb_native_super_offsets[first];
        unsigned end=gb_native_super_offsets[first+1];
        for(unsigned second=0;second<256;second++){
            unsigned begin=index;
            while(index<end&&gb_native_super_second[index]==second)index++;
            unsigned expected=begin==index?0:begin|((index-begin)<<9);
            if(gb9288_native_super_range(first,second)!=expected){
                native_super_failure[0]=first;native_super_failure[1]=second;native_super_failure[2]=expected;
                return 0x300+first;
            }
        }
    }
#endif
    for(first=0;first<256;first++)for(index=gb_native_super_offsets[first];index<gb_native_super_offsets[first+1];index++)for(n=0;n<8;n++){
        struct cpu_registers_s initial,actual;unsigned ops[GB_NATIVE_SUPER_MAX_MEMBERS],positions[GB_NATIVE_SUPER_MAX_MEMBERS],count=gb_native_super_count[index],pos=0,j,steps,cycles,ram_hash,io_hash,vram_hash,budget=n>=6?count:1+n%count;
        uint8_t *bytes=(uint8_t *)&initial;
        ops[0]=first;ops[1]=gb_native_super_second[index];
        for(j=2;j<count;j++)ops[j]=gb_native_super_suffix[index][j-2];
        for(j=0;j<sizeof(initial);j++){seed=seed*1664525u+1013904223u;bytes[j]=(uint8_t)(seed>>24);}
        initial.pc.reg=0x0200;initial.bc.reg=0xc040;initial.de.reg=0xc080;initial.hl.reg=n&1?0xc020:0x8f00;initial.sp.reg=n&2?0xfffe:0xc100;
        read_map[0]=gb.vram;memset(gb.vram+0x200,0,32);memset(native_fast_program,0,sizeof(native_fast_program));
        for(j=0;j<count;j++){
            unsigned op=ops[j],immediate=0xc020+n;
            positions[j]=pos;gb.vram[0x200+pos]=(uint8_t)op;
            if(op==0xf0||op==0xe0)immediate=0x90+n;
            if(gb_native_lengths[op]>=2)gb.vram[0x201+pos]=(uint8_t)immediate;
            if(gb_native_lengths[op]==3)gb.vram[0x202+pos]=(uint8_t)(immediate>>8);
            pos+=gb_native_lengths[op];
        }
        gb.vram[0x200+pos]=0xd3;
        for(j=0;j<count;j++){
            unsigned offset=positions[j],kind;
            native_fast_program[offset].immediate=gb9288_native_operand(&gb,gb.vram+0x200+offset,&kind);
            native_fast_program[offset].handler=kind?gb9288_native_pointer_dispatch[kind-1]:gb9288_native_dispatch[ops[j]];
        }
#if defined(GB_ENABLE_SUPERINSTRUCTIONS) && !defined(GB_DISABLE_SUPERINSTRUCTIONS)
        {unsigned kind;
        const uint8_t *source=gb.vram+0x200;
        gb9288_native_operand(&gb,source,&kind);
        if(kind||!gb9288_native_pointer_op(first))
            gb9288_native_super_try(&gb,source,native_fast_program,0,256,first,gb_native_lengths[first]);
        if(native_fast_program[0].handler!=gb9288_native_super_dispatch[index]){
            native_super_failure[0]=first;native_super_failure[1]=index;native_super_failure[2]=n;return 0x200+first;
        }}
#else
        native_fast_program[0].handler=gb9288_native_super_dispatch[index];
#endif
        gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=gb.cpu_error=false;
        gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=0;
        gb.timer_pending=0;gb.timer_next=deadlines[n];
        memcpy(native_fast_wram,gb.wram,sizeof(gb.wram));memcpy(native_fast_io,gb.hram_io,sizeof(gb.hram_io));memcpy(native_fast_vram,gb.vram,sizeof(gb.vram));
        {GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadlines[n],budget,0,gb.hram_io,0,&gb,budget,0,0,2,native_fast_program,0};
        request.vram=gb.vram;steps=gb9288_native_execute(&request);cycles=request.cycles;}
        actual=gb.cpu_reg;ram_hash=digest_bytes(2166136261u,gb.wram,sizeof(gb.wram));io_hash=digest_bytes(2166136261u,gb.hram_io,sizeof(gb.hram_io));vram_hash=digest_bytes(2166136261u,gb.vram,sizeof(gb.vram));
        gb.cpu_reg=initial;memcpy(gb.wram,native_fast_wram,sizeof(gb.wram));memcpy(gb.hram_io,native_fast_io,sizeof(gb.hram_io));memcpy(gb.vram,native_fast_vram,sizeof(gb.vram));
        for(j=0;j<steps&&j<=count;j++)__gb_run_cpu_cold(&gb,1);
        if(steps>budget||steps>count||memcmp(&actual,&gb.cpu_reg,sizeof(actual))||cycles!=gb.timer_pending||
            ram_hash!=digest_bytes(2166136261u,gb.wram,sizeof(gb.wram))||io_hash!=digest_bytes(2166136261u,gb.hram_io,sizeof(gb.hram_io))||vram_hash!=digest_bytes(2166136261u,gb.vram,sizeof(gb.vram))){
            native_super_failure[0]=first;native_super_failure[1]=index;native_super_failure[2]=n;native_super_failure[3]=steps;
            native_super_failure[4]=cycles;native_super_failure[5]=gb.timer_pending;
            memcpy((void *)(native_super_failure+6),&actual,sizeof(actual));memcpy((void *)(native_super_failure+9),&gb.cpu_reg,sizeof(actual));
            return 0x100+first;
        }
    }
    return 0x5a17;
}
#ifdef GB_ENABLE_NATIVE_BLOCKS
#ifdef GB_PACED_NATIVE_BLOCKS
static unsigned native_deferred_block_check(void){
    if(native_core_prepare(0))return 0x5010;
    unsigned pc=0x200,tag=(pc>>8)+1,slot=gb9288_native_decode_index(pc,0);
    preloaded_rom=cache[0];preloaded_bytes=16384;
    uint8_t *code=preloaded_rom+pc;
    memset(code,0xd3,16);
    memset(code,0x04,4);
    GbNativeDecoded *page=gb_native_decoded[slot];
    for(unsigned pos=0;pos<4;pos++)page[pos]=(GbNativeDecoded){gb9288_native_dispatch[0x04],0};
    gb_native_decoded_tags[slot]=tag;
    gb_block_frame_budget=0;
    gb9288_block_install(code,page,0,256,tag,slot,1);
    if(gb_deferred_count!=1||page[0].handler!=gb9288_native_dispatch[0x04])return 0x5011;
    gb_native_decoded_tags[slot]=tag+1;
    gb9288_build_idle_block();
    if(gb_deferred_count||page[0].handler!=gb9288_native_dispatch[0x04])return 0x5012;
    gb_native_decoded_tags[slot]=tag;
    gb9288_block_install(code,page,0,256,tag,slot,1);
    gb9288_build_idle_block();
    if(gb_deferred_count||page[0].handler<(uintptr_t)gb_block_arena||
            page[0].handler>=(uintptr_t)(gb_block_arena+gb_block_used))return 0x5013;
    preloaded_rom=NULL;preloaded_bytes=0;
    gb9288_native_cpu_reset();
    return 0x5a17;
}
#endif
volatile uint32_t native_block_failure[20];
unsigned native_block_cpu_check(void){
    static const unsigned pointer_ops[]={0xf0,0xe0,0xfa,0xea};
    static const unsigned addresses[]={0xc120,0x8120,0xfe00,0xff04,0xff90,0x8120};
    static const unsigned deadlines[]={1000,1000,1000,1000,1000,12};
    if(native_core_prepare(0))return 1;
    for(unsigned slot=0;slot<516;slot++){
        if(!gb9288_native_block_templates[slot].cycles)continue;
        for(unsigned scenario=0;scenario<6;scenario++){
            unsigned op=slot<256?slot:slot<512?0xcb:pointer_ops[slot-512];
            if(slot<256&&gb9288_native_pointer_op(op))continue;
            unsigned immediate=slot>=256&&slot<512?slot-256:op==0xf0||op==0xe0?0x90:0xc012;
            unsigned budget=scenario==4?2:4;
            struct cpu_registers_s initial={0},actual;
            uint8_t *program=gb.vram+0x200;
            read_map[2]=gb.vram;
            initial.pc.reg=0x2200;initial.sp.reg=0xc020;
            initial.hl.reg=initial.bc.reg=initial.de.reg=(uint16_t)addresses[scenario];
            initial.a=0x96;initial.f.reg=0xb5;
            memset(program,0,16);program[1]=(uint8_t)op;
            unsigned length=gb_native_lengths[op];
            if(length>=2)program[2]=(uint8_t)immediate;
            if(length==3)program[3]=(uint8_t)(immediate>>8);
            program[length+3]=0xd3;
            memset(native_fast_program,0,sizeof(native_fast_program));
            for(unsigned pos=0;pos<length+3;pos++)native_fast_program[pos].handler=gb9288_native_dispatch[0];
            unsigned kind;
            native_fast_program[1].immediate=gb9288_native_operand(&gb,program+1,&kind);
            native_fast_program[1].handler=op==0xcb?gb9288_native_cb_dispatch[immediate]:
                kind?gb9288_native_pointer_dispatch[kind-1]:gb9288_native_dispatch[op];
            native_fast_program[length+3].handler=gb9288_native_dispatch[0xd3];
            uint16_t *code=gb9288_block_build(program,native_fast_program,0,length+3);
            if(gb9288_native_block_templates[slot].flags&GB_BLOCK_CALLS_VRAM){
                if(code)return 0x1800+slot;
                continue;
            }
            if(!code)return 0x1000+slot;
            native_fast_program[0].handler=(uintptr_t)code;
            gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=gb.cpu_error=false;
            gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=gb.hram_io[IO_LCDC]=gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=0;
            gb.timer_pending=0;gb.timer_next=deadlines[scenario];
            memcpy(native_fast_wram,gb.wram,sizeof(gb.wram));
            memcpy(native_fast_io,gb.hram_io,sizeof(gb.hram_io));
            memcpy(native_fast_vram,gb.vram,sizeof(gb.vram));
            GbNativeCpuRequest request={&gb.cpu_reg,read_map,deadlines[scenario],budget,0,gb.hram_io,0,&gb,budget,0,0,0x22,native_fast_program,0};
            request.vram=gb.vram;
            unsigned steps=gb9288_native_execute(&request);
            uint32_t wram_hash=digest_bytes(0,gb.wram,sizeof(gb.wram));
            uint32_t io_hash=digest_bytes(0,gb.hram_io,sizeof(gb.hram_io));
            uint32_t vram_hash=digest_bytes(0,gb.vram,sizeof(gb.vram));
            actual=gb.cpu_reg;gb.cpu_reg=initial;
            memcpy(gb.wram,native_fast_wram,sizeof(gb.wram));
            memcpy(gb.hram_io,native_fast_io,sizeof(gb.hram_io));
            memcpy(gb.vram,native_fast_vram,sizeof(gb.vram));
            for(unsigned step=0;step<steps&&step<4;step++)__gb_run_cpu_cold(&gb,1);
            if(!steps||steps>budget||memcmp(&actual,&gb.cpu_reg,sizeof(actual))||request.cycles!=gb.timer_pending||
                wram_hash!=digest_bytes(0,gb.wram,sizeof(gb.wram))||io_hash!=digest_bytes(0,gb.hram_io,sizeof(gb.hram_io))||
                vram_hash!=digest_bytes(0,gb.vram,sizeof(gb.vram))){
                native_block_failure[0]=slot;native_block_failure[1]=scenario;native_block_failure[2]=steps;
                native_block_failure[3]=request.cycles;native_block_failure[4]=gb.timer_pending;
                native_block_failure[5]=(uintptr_t)code;native_block_failure[6]=gb_block_used;
                memcpy((void *)(native_block_failure+8),&actual,sizeof(actual));
                memcpy((void *)(native_block_failure+12),&gb.cpu_reg,sizeof(actual));
                return 0x2000+slot;
            }
            gb_block_used=0;
        }
    }
#ifdef GB_PACED_NATIVE_BLOCKS
    return native_deferred_block_check();
#else
    return 0x5a17;
#endif
}
#endif
#endif
#ifdef PEANUT_GB_NATIVE_JIT
volatile uint32_t native_jit_failure[8];
unsigned native_jit_templates_check(void){
    unsigned op,n,j,seed=9288;struct cpu_registers_s initial,result;
    if(native_core_prepare(0))return 1;
    for(op=0;op<256;op++)if(gb_jit_templates[op].bytes){
        for(n=0;n<256;n++){
            uint8_t *p=(uint8_t *)&initial;unsigned immediate;
            for(j=0;j<sizeof(initial);j++){seed=seed*1664525u+1013904223u;p[j]=(uint8_t)(seed>>24);}
            initial.f.reg&=0xf0;initial.pc.reg=0x8000;
            immediate=n<16?(n*4369u):(seed>>8)&65535;
            gb.cpu_reg=initial;gb.gb_halt=gb.gb_ime=gb.gb_frame=false;
            gb.hram_io[IO_IE]=0;gb.hram_io[IO_LCDC]=0;
            gb.timer_pending=0;gb.timer_next=1000;
            gb.vram[0]=(uint8_t)op;gb.vram[1]=(uint8_t)immediate;gb.vram[2]=(uint8_t)(immediate>>8);
            __gb_step_cpu(&gb);result=initial;
            gb9288_jit_single(&result,op,immediate);result.pc.reg=gb.cpu_reg.pc.reg;
            if(memcmp(&result,&gb.cpu_reg,sizeof(result))){
                native_jit_failure[0]=op;native_jit_failure[1]=n;native_jit_failure[2]=immediate;
                memcpy((void *)(native_jit_failure+3),&result,sizeof(result));
                return 0x100+op;
            }
        }
    }
    return 0x5a17;
}
#endif
#ifdef GB_NATIVE_TRACE
volatile uint32_t native_step_trace[2048][42];
unsigned native_core_trace(unsigned scene){
    unsigned n,i;if(native_core_prepare(scene))return 1;
    for(n=0;n<2048;n++){
        i=0;
        if(emulator_slice(0,1)<0)return 2;
#define GB_TRACE_VALUE(field) native_step_trace[n][i++]=(uint32_t)gb.field;
        GB_CP_FIELDS(GB_TRACE_VALUE)
#undef GB_TRACE_VALUE
        native_step_trace[n][i++]=gb.hram_io[IO_DIV];native_step_trace[n][i++]=gb.hram_io[IO_LY];
        native_step_trace[n][i++]=gb.hram_io[IO_STAT];native_step_trace[n][i++]=gb.hram_io[IO_IF];
        native_step_trace[n][i++]=gb.hram_io[IO_IE];native_step_trace[n][i++]=gb.hram_io[IO_LCDC];
        native_step_trace[n][i++]=gb.hram_io[IO_TIMA];native_step_trace[n][i++]=gb.timer_pending;native_step_trace[n][i++]=gb.timer_next;
    }
    return 0x5a17;
}
#endif
T_WORD App_Main(void){return 0;}
#include "../src/runtime.c"
