#define GB_HOST 1
#include "../src/emulator.h"
#include <assert.h>
static struct gb_s initial,reference;
static uint8_t reference_image[GB_VIDEO_GAME_BYTES],initial_render[GB_VIDEO_GAME_BYTES];
int main(void){
    static const unsigned counts[]={0,1,2,17,256,65535};
    static const unsigned budgets[]={1,4,7,63,511,2048};
    uint8_t rom[32768];unsigned reg,nops,c,b,mode,i,steps,total=0;
    for(reg=0;reg<3;reg++)for(nops=0;nops<=8;nops++){
        FILE *f;unsigned pos=0x160;
        memcpy(rom,demo_rom,sizeof(rom));memset(rom+pos,0,nops);pos+=nops;
        rom[pos++]=(uint8_t)(0x0b+reg*0x10);rom[pos++]=(uint8_t)(0x78+reg*2);
        rom[pos++]=(uint8_t)(0xb1+reg*2);rom[pos++]=0x20;rom[pos++]=(uint8_t)(-5-(int)nops);
        rom[pos++]=0x18;rom[pos++]=0xfe;
        f=fopen("build/test-data/fast-loop.gb","wb");assert(f);assert(fwrite(rom,1,sizeof(rom),f)==sizeof(rom));assert(!fclose(f));
        assert(emulator_open("build/test-data/fast-loop.gb"));
        for(c=0;c<sizeof(counts)/sizeof(counts[0]);c++)for(mode=0;mode<3;mode++)for(b=0;b<sizeof(budgets)/sizeof(budgets[0]);b++){
            gb.cpu_reg.pc.reg=0x160;gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=gb.cpu_reg.hl.reg=(uint16_t)counts[c];
            gb.cpu_reg.a=0x95;gb.cpu_reg.f.reg=(uint8_t)(0xf0|((reg+nops+c+b+mode)&15));gb.gb_halt=gb.gb_frame=gb.cpu_error=false;gb.gb_ime=true;
            gb.counter.lcd_count=gb.counter.lcd_off_count=gb.counter.div_count=0;
            gb.counter.tima_count=gb.counter.serial_count=gb.counter.rtc_count=0;
            gb.timer_pending=gb.timer_next=0;
            __gb_write(&gb,0xff40,mode==0?0:0x91);__gb_write(&gb,0xff07,mode==2?5:0);
            __gb_write(&gb,0xff05,mode==2?254:0);__gb_write(&gb,0xffff,mode==2?TIMER_INTR:0);
            gb.hram_io[IO_IF]=0;gb.hram_io[IO_LY]=0;gb.hram_io[IO_STAT]=0x82;
            __gb_update_deadline(&gb);initial=gb;
            memset(render_frame,255,sizeof(render_frame));memset(complete_frame,255,sizeof(complete_frame));
            memcpy(initial_render,render_frame,sizeof(initial_render));
            for(steps=0;steps<budgets[b]&&!gb.gb_frame&&!gb.cpu_error;steps++)__gb_step_cpu(&gb);
            reference=gb;memcpy(reference_image,complete_frame,sizeof(reference_image));
            gb=initial;refresh_read_map(&gb);gb9288_invalidate_video_cache();memcpy(render_frame,initial_render,sizeof(render_frame));memset(complete_frame,255,sizeof(complete_frame));
            i=__gb_run_cpu(&gb,budgets[b]);assert(i==steps);
            if(memcmp(&reference,&gb,sizeof(gb))){fprintf(stderr,"mismatch reg%u nops%u count%u mode%u budget%u pc%04x/%04x\n",reg,nops,counts[c],mode,budgets[b],reference.cpu_reg.pc.reg,gb.cpu_reg.pc.reg);return 2;}
            assert(!memcmp(reference_image,complete_frame,sizeof(reference_image)));total++;
        }
        emulator_close();
    }
    printf("PASS: %u countdown-loop cases; register wrap/exit, slice boundaries, LCD events and timer interrupts equal single-step execution\n",total);return 0;
}
