#define GB_HOST 1
#define GB_ENABLE_MAPPED_CART_RAM 1
#include "../src/emulator.h"
#include <assert.h>
static struct gb_s begin,reference;
static uint8_t initial_ram[128*1024],reference_ram[128*1024];
static uint8_t initial_render[GB_VIDEO_GAME_BYTES],initial_complete[GB_VIDEO_GAME_BYTES];
static uint8_t reference_render[GB_VIDEO_GAME_BYTES],reference_complete[GB_VIDEO_GAME_BYTES];
static unsigned cases;
static void compare(unsigned budget){
    unsigned steps;begin=gb;
    int initial_dirty=ram_dirty;
    memcpy(initial_ram,ram,ram_size);memcpy(initial_render,render_frame,sizeof(render_frame));memcpy(initial_complete,complete_frame,sizeof(complete_frame));
    for(steps=0;steps<budget&&!gb.gb_frame&&!gb.cpu_error;steps++)__gb_step_cpu(&gb);
    reference=gb;memcpy(reference_ram,ram,ram_size);
    int reference_dirty=ram_dirty;
    memcpy(reference_render,render_frame,sizeof(render_frame));memcpy(reference_complete,complete_frame,sizeof(complete_frame));
    gb=begin;refresh_read_map(&gb);gb9288_invalidate_video_cache();memcpy(ram,initial_ram,ram_size);ram_dirty=initial_dirty;
    memcpy(render_frame,initial_render,sizeof(render_frame));memcpy(complete_frame,initial_complete,sizeof(complete_frame));
    assert(__gb_run_cpu(&gb,budget)==steps);
    if(memcmp(&gb,&reference,sizeof(gb))){fprintf(stderr,"case %u budget %u pc %04x/%04x\n",cases,budget,gb.cpu_reg.pc.reg,reference.cpu_reg.pc.reg);abort();}
    assert(ram_dirty==reference_dirty);assert(!memcmp(ram,reference_ram,ram_size));assert(!memcmp(render_frame,reference_render,sizeof(render_frame)));assert(!memcmp(complete_frame,reference_complete,sizeof(complete_frame)));cases++;
}
static void fixture(const uint8_t *code,unsigned length){
    uint8_t rom[32768];FILE *f;
    memcpy(rom,demo_rom,sizeof(rom));memcpy(rom+0x160,code,length);
    f=fopen("build/test-data/fast-block.gb","wb");assert(f);assert(fwrite(rom,1,sizeof(rom),f)==sizeof(rom));assert(!fclose(f));
    assert(emulator_open("build/test-data/fast-block.gb"));
}
static void prepare(unsigned mode,unsigned line,unsigned cycle){
    gb.cpu_reg.pc.reg=0x160;gb.cpu_reg.a=0x95;gb.cpu_reg.f.reg=0xf0;
    gb.gb_frame=gb.gb_halt=gb.cpu_error=false;gb.gb_ime=true;
    gb.counter.lcd_count=cycle;gb.counter.lcd_off_count=gb.counter.div_count=0;
    gb.counter.tima_count=gb.counter.serial_count=gb.counter.rtc_count=0;
    gb.timer_pending=gb.timer_next=0;ram_dirty=0;
    __gb_write(&gb,0xff40,mode==0?0:0x91);__gb_write(&gb,0xff07,mode==2?5:0);
    __gb_write(&gb,0xff05,254);__gb_write(&gb,0xffff,mode==2?TIMER_INTR:0);
    gb.hram_io[IO_IF]=0;gb.hram_io[IO_LY]=(uint8_t)line;gb.hram_io[IO_STAT]=0x82;
    __gb_update_deadline(&gb);
}
int main(void){
    static const unsigned budgets[]={1,3,7,64,511,2048};
    static const unsigned counts[]={0,1,2,17,511};
    static const unsigned addresses[]={0x8000,0x9ffc,0xa000,0xbffc,0xc000,0xc003,0xdffc,0xe000,0xfdfd,0xfffe};
    static const unsigned lines[]={0,1,143,144,153};
    static const unsigned cycles[]={0,76,79,80,248,252,452,455};
    unsigned kind,a,b,c,m,l,t;
    static const uint8_t fill[][10]={
        {0x36,0x5a,0x23,0x0b,0x78,0xb1,0x20,0xf8,0x18,0xfe},
        {0x7a,0x22,0x0b,0x78,0xb1,0x20,0xf9,0x18,0xfe},
        {0xaf,0x22,0x0b,0x79,0xb0,0x20,0xf9,0x18,0xfe},
    };
    for(kind=0;kind<sizeof(fill)/sizeof(fill[0]);kind++){
        fixture(fill[kind],sizeof(fill[kind]));
        for(a=0;a<sizeof(addresses)/sizeof(addresses[0]);a++)for(c=0;c<5;c++)for(m=0;m<3;m++)for(b=0;b<6;b++){
            prepare(m,0,0);__gb_write(&gb,0x0000,b&1?0x0a:0);
            gb.cpu_reg.f.reg|=(uint8_t)((a+c+b)&15);gb.cpu_reg.hl.reg=(uint16_t)addresses[a];
            gb.cpu_reg.bc.reg=(uint16_t)counts[c];gb.cpu_reg.de.reg=0x3700;compare(budgets[b]);
        }
        emulator_close();
    }
    for(kind=0;kind<4;kind++)for(c=0;c<6;c++){
        uint8_t code[]={0xf0,0x44,0xfe,0,0x20,0xfa,0x18,0xfe};
        static const unsigned targets[]={0,1,143,144,153,255};code[3]=(uint8_t)targets[c];code[4]=(uint8_t)(0x20+kind*8);fixture(code,sizeof(code));
        for(l=0;l<5;l++)for(t=0;t<8;t++)for(m=0;m<3;m++)for(b=0;b<6;b++){
            prepare(m,lines[l],cycles[t]);compare(budgets[b]);
        }
        emulator_close();
    }
    for(kind=0;kind<4;kind++)for(c=0;c<6;c++){
        uint8_t code[]={0xf0,IO_LY,(uint8_t)(0xb8+c),(uint8_t)(0x20+kind*8),0xfb,0x18,0xfe};
        fixture(code,sizeof(code));
        for(l=0;l<5;l++)for(t=0;t<8;t+=2)for(m=0;m<3;m++)for(b=1;b<6;b+=2){
            prepare(m,lines[l],cycles[t]);
            gb.cpu_reg.bc.reg=0x0001;gb.cpu_reg.de.reg=0x8f90;gb.cpu_reg.hl.reg=0x99ff;
            compare(budgets[b]);
        }
        if(!kind){
            prepare(1,0,0);
            gb.cpu_reg.pc.reg=0x163;gb.cpu_reg.a=0;gb.cpu_reg.f.reg=64;
            gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=gb.cpu_reg.hl.reg=0;
            compare(64);
        }
        emulator_close();
    }
    printf("PASS: %u fill/poll block cases; memory boundaries, count wrap/exit, partial slices and LCD/timer events equal single-step execution\n",cases);return 0;
}
