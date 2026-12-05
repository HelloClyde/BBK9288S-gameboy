#define GB_HOST 1
#include "../src/emulator.h"
#include "../src/ui.h"
#include <assert.h>
#include <stdlib.h>

static void write_rom(const char *path,const unsigned char *data,unsigned n){FILE *f=fopen(path,"wb");assert(f);assert(fwrite(data,1,n,f)==n);assert(!fclose(f));}
static void header_checksum(uint8_t *r){unsigned i;uint8_t sum=0;for(i=0x134;i<0x14d;i++)sum=(uint8_t)(sum-r[i]-1);r[0x14d]=sum;}
static uint32_t image_hash(void){unsigned i;uint32_t h=2166136261u;for(i=GB_Y*80;i<(GB_Y+144)*80;i++){h^=frame[i];h*=16777619u;}return h;}
int main(void){
    unsigned i;uint8_t saved,scx;uint32_t hash;uint8_t *r=calloc(1,8*1024*1024);assert(r);
    assert(emulator_open(NULL));for(i=0;i<120;i++)assert(emulator_frame(0));
    /* Golden hash calculated independently from assets/demo-reference.png. */
    hash=image_hash();printf("demo pixel hash: %08x\n",hash);assert(hash==0x94d852b1u);
    render_controls();assert(image_hash()==hash); /* The pad must not touch GB pixels. */
    scx=gb.hram_io[IO_SCX];assert(emulator_frame(JOYPAD_RIGHT));assert(gb.hram_io[IO_SCX]!=scx);
    for(i=0;i<2;i++)assert(emulator_frame(JOYPAD_A));assert(image_hash()!=hash);assert(ram_dirty);
    assert(touch_key(134,185)==JOYPAD_A);assert(touch_key(80,230)==JOYPAD_SELECT);
    assert(touch_key(30,180)==JOYPAD_UP);assert(touch_key(-1,-1)==0);
    assert(touch_key(98,202)==JOYPAD_B);assert(touch_key(130,230)==JOYPAD_START);
    assert(touch_key(18,196)==JOYPAD_LEFT);assert(touch_key(52,196)==JOYPAD_RIGHT);
    assert(touch_key(35,213)==JOYPAD_DOWN);
    for(i=0;i<160*144;i++)assert(touch_key(i%160,i/160)==0);
    /* A HALT with no interrupts and LCD off must yield, not freeze the UI. */
    gb.hram_io[IO_LCDC]=0;gb.hram_io[IO_IE]=0;gb.gb_halt=true;assert(emulator_frame(0));
    emulator_close();
    write_rom("build/test-data/demo.gb",demo_rom,sizeof(demo_rom));
    assert(emulator_open("build/test-data/demo.gb"));for(i=0;i<30;i++)assert(emulator_frame(0));
    saved=ram[0];assert(emulator_save());assert(!ram_dirty);emulator_close();
    assert(emulator_open("build/test-data/demo.gb"));assert(ram[0]==saved);
    ram[0]=17;ram_dirty=1;assert(emulator_save());assert(file_matches("build/test-data/demo.BAK",&saved,1)==0);
    {uint8_t v[8192];assert(read_exact("build/test-data/demo.BAK",v,sizeof(v))==1);assert(v[0]==saved);}
    emulator_close();
    /* Truncation falls back to the previous complete save. */
    write_rom("build/test-data/demo.SAV",(const uint8_t *)"bad",3);
    assert(emulator_open("build/test-data/demo.gb"));assert(ram[0]==saved);
    ram[0]=21;ram_dirty=1;assert(emulator_save());
    {uint8_t v[3];assert(read_exact("build/test-data/demo.BAD",v,3)==1);assert(!memcmp(v,"bad",3));}
    emulator_close();
    /* Test all 512 addressable banks with an 8-bank cache, including eviction. */
    for(i=0;i<512;i++)memset(r+i*16384,i&255,16384);
    memcpy(r,demo_rom,0x150);r[0x147]=0x1b;r[0x148]=8;r[0x149]=4;header_checksum(r);
    write_rom("build/test-data/banks.gb",r,8*1024*1024);assert(emulator_open("build/test-data/banks.gb"));
    assert(ram_size==131072);for(i=1;i<512;i++)assert(rom_read(&gb,i*16384)==(uint8_t)i);
    assert(rom_read(&gb,511*16384+100)==255);assert(rom_read(&gb,8*1024*1024)==255);
    __gb_write(&gb,0x2000,0xff);__gb_write(&gb,0x3000,1);assert(gb.selected_rom_bank==511);assert(__gb_read(&gb,0x4000)==255);
    emulator_close();
    /* Untrusted header codes must be rejected before the upstream lookup tables. */
    memcpy(r,demo_rom,sizeof(demo_rom));r[0x148]=255;header_checksum(r);write_rom("build/test-data/bad.gb",r,32768);assert(!emulator_open("build/test-data/bad.gb"));
    r[0x148]=0;r[0x143]=0xc0;header_checksum(r);write_rom("build/test-data/bad.gb",r,32768);assert(!emulator_open("build/test-data/bad.gb"));
    r[0x143]=0;r[0x14d]^=1;write_rom("build/test-data/bad.gb",r,32768);assert(!emulator_open("build/test-data/bad.gb"));
    memcpy(r,demo_rom,32768);r[0x150]=0xd3;write_rom("build/test-data/invalid.gb",r,32768);assert(emulator_open("build/test-data/invalid.gb"));assert(!emulator_frame(0));assert(core_fault);emulator_close();
    free(r);puts("PASS: rendering, input, HALT yield, battery saves, backup recovery, 512-bank cache, MBC5, invalid headers and opcodes");return 0;
}
