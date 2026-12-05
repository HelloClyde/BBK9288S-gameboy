#define GB_HOST 1
#include "../src/emulator.h"
#include <assert.h>
static struct gb_s initial,reference;
static uint8_t reference_image[GB_VIDEO_GAME_BYTES];
int main(void){
    static const unsigned counts[]={0,1,2,15,16,255},budgets[]={1,2,3,63,512},flags[]={0,16,240,255};
    static const unsigned registers[]={0,1,2,3,4,5,7},bases[]={0x160,0xc160,0xff90};
    uint8_t rom[32768];unsigned r,d,c,b,f,mode,steps,actual,total=0,j;
    for(r=0;r<7;r++){
        FILE *file;unsigned op=5+registers[r]*8;
        memcpy(rom,demo_rom,sizeof(rom));rom[0x160]=(uint8_t)op;rom[0x161]=0x20;rom[0x162]=0xfd;rom[0x163]=0x18;rom[0x164]=0xfe;
        file=fopen("build/test-data/fast-8bit.gb","wb");assert(file);assert(fwrite(rom,1,sizeof(rom),file)==sizeof(rom));assert(!fclose(file));
        assert(emulator_open("build/test-data/fast-8bit.gb"));
        for(j=0;j<5;j++){__gb_write(&gb,0xc160+j,rom[0x160+j]);__gb_write(&gb,0xff90+j,rom[0x160+j]);}
        for(d=0;d<3;d++)for(c=0;c<6;c++)for(b=0;b<5;b++)for(f=0;f<4;f++)for(mode=0;mode<3;mode++){
            unsigned value=counts[c];
            gb.cpu_reg.pc.reg=(uint16_t)bases[d];gb.cpu_reg.sp.reg=0xc100;
            gb.cpu_reg.bc.reg=gb.cpu_reg.de.reg=gb.cpu_reg.hl.reg=(uint16_t)(value|(value<<8));
            gb.cpu_reg.a=(uint8_t)value;gb.cpu_reg.f.reg=(uint8_t)flags[f];gb.gb_halt=gb.gb_frame=gb.cpu_error=false;gb.gb_ime=true;
            memset(&gb.counter,0,sizeof(gb.counter));gb.timer_pending=gb.timer_next=0;
            __gb_write(&gb,0xff40,mode?0x91:0);__gb_write(&gb,0xff07,mode==2?5:0);
            __gb_write(&gb,0xff05,mode==2?254:0);__gb_write(&gb,0xffff,mode==2?TIMER_INTR:0);
            gb.hram_io[IO_IF]=0;gb.hram_io[IO_LY]=0;gb.hram_io[IO_STAT]=0x82;__gb_update_deadline(&gb);initial=gb;
            memset(render_frame,255,sizeof(render_frame));memset(complete_frame,255,sizeof(complete_frame));
            for(steps=0;steps<budgets[b]&&!gb.gb_frame&&!gb.cpu_error;steps++)__gb_step_cpu(&gb);
            reference=gb;memcpy(reference_image,complete_frame,sizeof(reference_image));
            gb=initial;refresh_read_map(&gb);gb9288_invalidate_video_cache();memset(render_frame,255,sizeof(render_frame));memset(complete_frame,255,sizeof(complete_frame));
            actual=__gb_run_cpu(&gb,budgets[b]);
            if(actual!=steps||memcmp(&gb,&reference,sizeof(gb))||memcmp(complete_frame,reference_image,sizeof(reference_image))){
                fprintf(stderr,"8-bit loop mismatch reg=%u domain=%u count=%u budget=%u flags=%u mode=%u steps=%u/%u\n",registers[r],d,value,budgets[b],flags[f],mode,actual,steps);return 1;
            }
            total++;
        }
        emulator_close();
    }
    printf("PASS: %u 8-bit countdown cases; all registers, ROM/WRAM/HRAM, wrap/exit, flags and event/slice boundaries\n",total);return 0;
}
