#define GB_HOST 1
#include "../src/emulator.h"
#include <assert.h>
static unsigned traced_lines,trace_enabled;
#ifndef PEANUT_GB_PACKED_LCD
static void clock_line(struct gb_s *g,const uint8_t *pixels,uint_fast8_t line){
    (void)pixels;if(!trace_enabled)return;
    assert(g->counter.lcd_count==80);assert(g->counter.rtc_count==line*456u+80);traced_lines++;
}
#endif
static void reset_clock(void){
    gb.mbc=3;gb.gb_halt=true;gb.gb_frame=false;gb.gb_ime=false;gb.lcd_blank=false;
    memset(&gb.counter,0,sizeof(gb.counter));memset(&gb.rtc_real,0,sizeof(gb.rtc_real));
    gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=gb.hram_io[IO_SC]=gb.hram_io[IO_TAC]=0;
    gb.hram_io[IO_DIV]=gb.hram_io[IO_LY]=gb.hram_io[IO_LYC]=0;
    gb.hram_io[IO_LCDC]=0x91;gb.hram_io[IO_STAT]=0x82;
    gb.direct.frame_skip=false;gb.direct.interlace=false;gb.display.frame_skip_count=1;
    gb.timer_pending=0;__gb_update_deadline(&gb);trace_enabled=0;
}
int main(void){
    assert(emulator_open(NULL));
#ifndef PEANUT_GB_PACKED_LCD
    gb_init_lcd(&gb,clock_line);
#endif
    reset_clock();trace_enabled=1;__gb_advance_timers(&gb,4);
    assert(gb.gb_frame&&gb.hram_io[IO_LY]==144&&gb.counter.lcd_count==0);
    assert(gb.counter.rtc_count==144u*456&&gb.counter.div_count==128&&gb.hram_io[IO_DIV]==0);
#ifndef PEANUT_GB_PACKED_LCD
    assert(traced_lines==144);
#endif
    trace_enabled=0;gb.gb_frame=false;__gb_advance_timers(&gb,4);
    assert(gb.gb_frame&&gb.hram_io[IO_LY]==144&&gb.counter.lcd_count==0);
    assert(gb.counter.rtc_count==144u*456+70224u);
    reset_clock();gb.gb_halt=false;gb.counter.lcd_count=452;gb.hram_io[IO_STAT]=0x80;
    __gb_advance_timers(&gb,12);assert(gb.hram_io[IO_LY]==1&&gb.counter.lcd_count==8);
    reset_clock();gb.hram_io[IO_TAC]=5;gb.hram_io[IO_TIMA]=254;gb.hram_io[IO_TMA]=0;gb.hram_io[IO_IE]=TIMER_INTR;
    __gb_advance_timers(&gb,4);assert(!gb.gb_frame&&gb.counter.rtc_count==32&&(gb.hram_io[IO_IF]&TIMER_INTR));
    reset_clock();gb.hram_io[IO_STAT]=0x8a;gb.hram_io[IO_IE]=LCDC_INTR;
    __gb_advance_timers(&gb,4);assert(!gb.gb_frame&&gb.counter.rtc_count==252&&gb.counter.lcd_count==252&&(gb.hram_io[IO_IF]&LCDC_INTR));
    reset_clock();gb.hram_io[IO_LYC]=1;gb.hram_io[IO_STAT]=0xc2;gb.hram_io[IO_IE]=LCDC_INTR;
    __gb_advance_timers(&gb,4);assert(!gb.gb_frame&&gb.counter.rtc_count==456&&gb.hram_io[IO_LY]==1&&(gb.hram_io[IO_IF]&LCDC_INTR));
    reset_clock();gb.hram_io[IO_LCDC]=0;gb.gb_halt=false;gb.cpu_reg.pc.reg=0xc000;gb.wram[0]=0x76;__gb_update_deadline(&gb);
    __gb_step_cpu(&gb);assert(gb.gb_halt&&gb.gb_frame&&gb.counter.rtc_count==70224&&gb.counter.lcd_off_count==0&&gb.cpu_reg.pc.reg==0xc001);
    emulator_close();puts("PASS: HALT clock conservation, exact line boundaries, overshoot carry, LCD-off yield, timer/STAT/LYC wake events");return 0;
}
