/* Compile with/without FAST_HALT and compare complete state/image digests. */
#define GB_HOST 1
#include "../src/emulator.h"
#include "state_digest.h"
#include <assert.h>
static unsigned seed=9288;
static unsigned random_value(void){seed=seed*1664525u+1013904223u;return seed>>8;}
int main(void){
    static const unsigned seconds[]={0,59,60,63},minutes[]={0,59,63},hours[]={0,23,31};
    unsigned n,i;assert(emulator_open(NULL));
    for(i=0;i<8192;i++)gb.vram[i]=(uint8_t)random_value();
    for(i=0;i<160;i++)gb.oam[i]=(uint8_t)random_value();
    for(n=0;n<512;n++){
        unsigned line=random_value()%154,count=(random_value()%114)*4,mode=line>=144?1:count<80?2:count<252?3:0;
        gb.mbc=3;gb.gb_halt=true;gb.gb_frame=gb.cpu_error=false;gb.gb_ime=false;gb.lcd_blank=(random_value()&7)==0;
        gb.hram_io[IO_LCDC]=(uint8_t)(n%8==7?0:0x80|(random_value()&127));
        gb.hram_io[IO_LY]=(uint8_t)line;gb.hram_io[IO_LYC]=(uint8_t)(random_value()%154);
        gb.hram_io[IO_STAT]=(uint8_t)(0x80|mode|(line==gb.hram_io[IO_LYC]?4:0)|(n%4==1?8u<<(n%4):0));
        gb.hram_io[IO_IE]=(uint8_t)(n%4==2?TIMER_INTR:n%4==3?SERIAL_INTR:VBLANK_INTR);
        if((n&4)&&line<LCD_HEIGHT){
            unsigned compare=line+1+(n%11);
            gb.hram_io[IO_LYC]=(uint8_t)(compare>LCD_HEIGHT?LCD_HEIGHT:compare);
            gb.hram_io[IO_STAT]=(uint8_t)(0x80|mode|STAT_LYC_INTR);
            if(n&8)gb.hram_io[IO_IE]|=LCDC_INTR;
        }
        gb.hram_io[IO_IF]=0;gb.hram_io[IO_TAC]=(uint8_t)(n%4==2?5:0);gb.hram_io[IO_SC]=(uint8_t)(n%4==3?0x81:0);
        gb.hram_io[IO_TIMA]=(uint8_t)(240+random_value()%16);gb.hram_io[IO_TMA]=(uint8_t)random_value();
        gb.hram_io[IO_DIV]=(uint8_t)random_value();gb.hram_io[IO_SCX]=(uint8_t)random_value();gb.hram_io[IO_SCY]=(uint8_t)random_value();
        gb.hram_io[IO_WX]=(uint8_t)random_value();gb.hram_io[IO_WY]=(uint8_t)random_value();
        gb.display.WY=(uint8_t)(random_value()%150);gb.display.window_clear=(uint8_t)random_value();
        gb.direct.frame_skip=random_value()&1;gb.direct.interlace=random_value()&1;
        gb.display.frame_skip_count=random_value()&1;gb.display.interlace_count=random_value()&1;
        gb.counter.lcd_count=count;gb.counter.div_count=random_value()%256;
        gb.counter.tima_count=random_value()%16;gb.counter.serial_count=n%4==3?random_value()%4096:0;
        gb.counter.rtc_count=(uint_fast32_t)RTC_CYCLES-128+random_value()%128;
        gb.counter.lcd_off_count=(random_value()%17556)*4;
        gb.rtc_real.reg.sec=(uint8_t)seconds[random_value()%4];gb.rtc_real.reg.min=(uint8_t)minutes[random_value()%3];
        gb.rtc_real.reg.hour=(uint8_t)hours[random_value()%3];gb.rtc_real.reg.yday=255;gb.rtc_real.reg.high=(uint8_t)(random_value()&0xc1);
        gb.timer_pending=0;__gb_update_deadline(&gb);gb9288_invalidate_video_cache();
        memset(render_frame,255,sizeof(render_frame));memset(complete_frame,255,sizeof(complete_frame));rendered_frame_count=0;
        __gb_advance_timers(&gb,4);
        printf("%u %08x %08x %u\n",n,state_digest(),game_image_digest(),rendered_frame_count);
    }
    /* Repeat identical full sweeps, then change one render dependency at a
     * time. Keep the window visible and test an intervening partial sweep. */
    gb9288_invalidate_video_cache();
    gb.direct.frame_skip=gb.direct.interlace=false;
    gb.hram_io[IO_TAC]=gb.hram_io[IO_SC]=0;
    gb.hram_io[IO_IE]=VBLANK_INTR;
    gb.hram_io[IO_LCDC]=0xf3;gb.hram_io[IO_LYC]=0;
    gb.hram_io[IO_SCX]=6;gb.hram_io[IO_SCY]=8;
    gb.display.WY=19;gb.hram_io[IO_WX]=7;
    for(n=0;n<28;n++){
        unsigned first=n==1||n==9||n==21?27:n==17?12:n==18?30:0;
        if(n==2)__gb_write(&gb,0x9800+32,gb.vram[0x1820]^255);
        if(n==4)__gb_write(&gb,0x8030,gb.vram[48]^255);
        if(n==6)__gb_write(&gb,0xfe00,39);
        if(n==7)__gb_write(&gb,0xff48,0x1b);
        if(n==8)gb.hram_io[IO_SCX]=15;
        if(n==9)gb.hram_io[IO_SCX]=63;
        if(n==10)gb.hram_io[IO_SCX]=15;
        if(n==12)gb.display.WY=0;
        if(n==14)gb.hram_io[IO_WX]=167;
        if(n==16)gb.hram_io[IO_LCDC]^=LCDC_OBJ_ENABLE;
        if(n==20){gb.hram_io[IO_SCX]=231;gb.hram_io[IO_SCY]=252;}
        if(n==22){gb.hram_io[IO_LCDC]^=LCDC_OBJ_ENABLE;__gb_write(&gb,0xfe00,44);}
        if(n==23)__gb_write(&gb,0x9800+31*32,gb.vram[0x1be0]^255);
        if(n==24){gb.display.WY=144;gb.hram_io[IO_WX]=7;}
        if(n==26)gb.display.WY=101;
        gb.hram_io[IO_LY]=(uint8_t)first;
        gb.hram_io[IO_STAT]=(uint8_t)(0x82|(first==0?4:0));
        gb.hram_io[IO_IF]=0;
        gb.counter.lcd_count=0;
        gb.display.window_clear=(uint8_t)(n==1?8:0);
        gb.gb_frame=gb.lcd_blank=false;
        gb.gb_halt=true;
        gb.timer_pending=0;
        __gb_update_deadline(&gb);
        __gb_advance_timers(&gb,4);
        printf("%u %08x %08x %u\n",512+n,state_digest(),game_image_digest(),rendered_frame_count);
    }
    emulator_close();return 0;
}
