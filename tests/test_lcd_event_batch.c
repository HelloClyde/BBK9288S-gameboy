/* Compare the observable LCD registers and complete frames with and without
 * the batched deadline. The program alternates between CPU-only work and
 * live STAT/LY reads plus LYC writes while the display is drawing. */
#define GB_HOST 1
#include "../src/emulator.h"
#include "state_digest.h"
#include <assert.h>

static const uint8_t polling_program[]={
    0xf0,0x44,             /* LDH A,(LY) */
    0xea,0x00,0xd0,        /* LD (D000),A */
    0xf0,0x41,             /* LDH A,(STAT) */
    0xea,0x01,0xd0,        /* LD (D001),A */
    0x04,0x78,            /* INC B; LD A,B */
    0xe0,0x45,             /* LDH (LYC),A */
    0x18,0xf0              /* JR start */
};
static const uint8_t compute_program[]={0x00,0x18,0xfd};

int main(void){
    static const unsigned positions[]={0,76,80,248,252,452};
    assert(emulator_open(NULL));
#ifdef PEANUT_GB_LCD_EVENT_BATCH
    for(unsigned cycles=0;cycles<=LCD_FRAME_CYCLES;cycles++)
        assert(__gb_visible_lines(cycles)==cycles/LCD_LINE_CYCLES);
#endif
    for(unsigned index=0;index<sizeof(gb.vram);index++)gb.vram[index]=(uint8_t)(index*37u+(index>>8));
    for(unsigned trial=0;trial<144;trial++){
        unsigned count=positions[trial%6],ly=(trial*17)%144;
        unsigned mode=count<80?2:count<252?3:0;
        unsigned in_vblank=trial>=96,simultaneous=!in_vblank&&(trial&15)==7;
        unsigned coincidence=(trial&8)||simultaneous;
        if(simultaneous)ly=143;
        if(in_vblank){ly=144+(trial%10);mode=1;}
        gb9288_invalidate_video_cache();
        memset(complete_frame,255,sizeof(complete_frame));
        memset(render_frame,255,sizeof(render_frame));
        memset(gb.wram,0,sizeof(gb.wram));
        if(trial&1)memcpy(gb.wram,polling_program,sizeof(polling_program));
        else memcpy(gb.wram,compute_program,sizeof(compute_program));
        gb.cpu_reg.pc.reg=0xc000;
        gb.cpu_reg.bc.reg=(uint16_t)(trial<<8);
        gb.cpu_reg.a=gb.cpu_reg.f.reg=0;
        gb.counter.lcd_count=count;
        gb.counter.div_count=253;
        gb.counter.tima_count=0;
        gb.hram_io[IO_DIV]=0;
        gb.hram_io[IO_LCDC]=0xf1;
        gb.hram_io[IO_LY]=(uint8_t)ly;
        unsigned lyc=in_vblank&&trial%3==0?0:ly+(trial&1);
        gb.hram_io[IO_LYC]=(uint8_t)lyc;
        gb.hram_io[IO_STAT]=(uint8_t)(0x80|mode|(ly==lyc?STAT_LYC_COINC:0)|
            (coincidence?STAT_LYC_INTR:0));
        gb.hram_io[IO_IF]=gb.hram_io[IO_IE]=gb.hram_io[IO_SC]=0;
        gb.hram_io[IO_TAC]=trial&4?5:0;
        gb.hram_io[IO_TIMA]=249;
        gb.hram_io[IO_TMA]=0x18;
        if(simultaneous){
            /* Set the timer to overflow as LY enters VBlank and equals LYC. */
            unsigned remaining=LCD_LINE_CYCLES-count,ticks=(remaining+15)/16;
            gb.hram_io[IO_TAC]=5;
            gb.hram_io[IO_TIMA]=(uint8_t)(256-ticks);
            gb.counter.tima_count=ticks*16-remaining;
        }
        gb.hram_io[IO_WX]=7;
        gb.display.WY=30;
        gb.display.window_clear=0;
        gb.direct.frame_skip=true;
        gb.display.frame_skip_count=(trial>>1)&1;
        gb.direct.interlace=false;
        gb.gb_frame=gb.gb_halt=gb.gb_ime=gb.lcd_blank=gb.cpu_error=false;
        gb.timer_pending=0;
        rendered_frame_count=0;
        __gb_update_deadline(&gb);
        for(unsigned sample=0;sample<10&&!gb.gb_frame;sample++){
            if(sample==4)__gb_write(&gb,0xff41,0x38);
            if(sample==6)__gb_write(&gb,0xff41,coincidence?STAT_LYC_INTR:0);
            __gb_run_cpu(&gb,sample<8?2u+sample*67u:30000u);
            unsigned actual_ly=__gb_read(&gb,0xff44),actual_stat=__gb_read(&gb,0xff41);
            __gb_sync_timers(&gb);
#ifdef GB_ENABLE_LCD_REUSE_DEADLINE
            assert(gb.timer_next==__gb_next_event(&gb));
#endif
            printf("%u %u %u %u %08x %08x %u\n",trial,sample,actual_ly,actual_stat,
                state_digest(),digest_bytes(2166136261u,complete_frame,sizeof(complete_frame)),rendered_frame_count);
        }
    }
    emulator_close();
    return 0;
}
