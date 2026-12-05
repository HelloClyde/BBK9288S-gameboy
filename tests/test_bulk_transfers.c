#define GB_HOST 1
#define GB_ENABLE_BULK_TRANSFERS 1
#define GB_ENABLE_MAPPED_CART_RAM 1
#include "../src/emulator.h"
#include <assert.h>

static const uint8_t programs[][10]={
    {0x2a,0x12,0x13,0x0b,0x79,0xb0,0x20,0xf8},
    {0x2a,0x12,0x13,0x0d,0x20,0xfa},
    {0xd1,0x73,0x2c,0x72,0x2c},
    {0xbd,0xc8,0x70,0x19,0x18,0xfa},
    {0x22,0x1d,0x20,0xfc},
    {0x2a,0x12,0x13,0x12,0x13,0x0b,0x79,0xb0,0x20,0xf6},
    {0x1a,0x13,0x22,0x0d,0x20,0xfa},
};
static const unsigned lengths[]={8,6,5,6,4,10,6};
static const unsigned deadlines[]={24,25,35,36,37,40,41,51,52,53,68,69,128,456,70224};
static const unsigned budgets[]={0,4,5,7,9,13,34,128};
static const uint16_t source[]={
    0xc001,0xc004,0xcffe,0xdfff,0xe000,0xeffe,0x8ffe,0x91ff,0xfff8,0xfffe,0x0100,0x2200,
    0xa001,0xa004,0xbffc,0xc014,0xa010
};
static const uint16_t destination[]={
    0xc002,0xe003,0xdffb,0xe000,0xfdfe,0xc200,0x9001,0x98fe,0xff81,0xffff,0x83ff,0xd010,
    0xa002,0xa001,0xbffd,0xbffe,0xa020
};
static const uint16_t counters[]={0,1,2,0x0100,0x0101,12,128,56,255,16,99,13,23,24,0,0,17};
static const uint16_t strides[]={0,4,0xfffc,0x0001,0x0100,0x8000,3,0x1010,16,7,31,2,1,2,3,1,2};
static uint8_t mapped_code[4096];
static uint8_t before_cart[CRAM_BANK_SIZE],after_cart[CRAM_BANK_SIZE];
static struct gb_s initial,fast;

int main(void){
    assert(emulator_open(NULL));
    assert(ram_size==CRAM_BANK_SIZE);
    for(unsigned i=0;i<sizeof(gb.wram);i++)gb.wram[i]=(uint8_t)(i^(i>>8));
    for(unsigned i=0;i<sizeof(gb.vram);i++)gb.vram[i]=(uint8_t)(~i^(i>>4));
    gb.gb_frame=gb.gb_halt=gb.gb_ime=gb.cpu_error=false;
    gb.timer_pending=0;
    gb.hram_io[IO_IE]=gb.hram_io[IO_IF]=0;

    unsigned cases=0,accelerated[sizeof(lengths)/sizeof(lengths[0])]={0};
    for(unsigned kind=0;kind<sizeof(lengths)/sizeof(lengths[0]);kind++){
        memset(mapped_code,0,sizeof(mapped_code));
        unsigned repeats=kind==2?9:1;
        for(unsigned j=0;j<repeats;j++)
            memcpy(mapped_code+0x200+j*lengths[kind],programs[kind],lengths[kind]);
        for(unsigned form=0;form<sizeof(source)/sizeof(source[0]);form++){
            gb.hram_io[IO_LCDC]=(form&1)?0x91:0x11;
            __gb_write(&gb,0x0000,form==sizeof(source)/sizeof(source[0])-1?0:0x0a);
            gb.cpu_reg.pc.reg=0x2200;
            gb.cpu_reg.bc.reg=counters[form];gb.cpu_reg.de.reg=destination[form];
            gb.cpu_reg.hl.reg=source[form];gb.cpu_reg.sp.reg=source[form];
            gb.cpu_reg.f.reg=(uint8_t)(form*29);gb.cpu_reg.a=(uint8_t)(form*7);
            if(kind==2)gb.cpu_reg.hl.reg=destination[form];
            if(kind==3){
                gb.cpu_reg.de.reg=strides[form];
                gb.cpu_reg.a=(uint8_t)(source[form]+strides[form]*(form%4));
            }
            if(kind==4)mapped_code[0x201]=(uint8_t)(0x05+(form&3)*8);
            if(kind==6){gb.cpu_reg.de.reg=source[form];gb.cpu_reg.hl.reg=destination[form];}
            for(unsigned i=0;i<sizeof(before_cart);i++)before_cart[i]=(uint8_t)(i^(i>>8)^form);
            initial=gb;
            for(unsigned t=0;t<sizeof(deadlines)/sizeof(deadlines[0]);t++)
                for(unsigned b=0;b<sizeof(budgets)/sizeof(budgets[0]);b++){
                    initial.timer_next=deadlines[t];
                    gb=initial;refresh_read_map(&gb);read_map[2]=mapped_code;
                    memcpy(ram,before_cart,sizeof(before_cart));ram_dirty=0;
                    unsigned count=gb9288_bulk_execute(&gb,&gb.cpu_reg,gb.cpu_reg.pc.reg,budgets[b]);
                    assert(count<=budgets[b]);
                    fast=gb;
                    int fast_dirty=ram_dirty;
                    memcpy(after_cart,ram,sizeof(after_cart));
                    gb=initial;refresh_read_map(&gb);read_map[2]=mapped_code;
                    memcpy(ram,before_cart,sizeof(before_cart));ram_dirty=0;
                    for(unsigned i=0;i<count;i++)assert(__gb_run_cpu(&gb,1)==1);
                    if(memcmp(&gb,&fast,sizeof(gb))||memcmp(ram,after_cart,sizeof(after_cart))||ram_dirty!=fast_dirty){
                        fprintf(stderr,"bulk mismatch kind %u form %u deadline %u budget %u steps %u\n",
                                kind,form,deadlines[t],budgets[b],count);
                        return 1;
                    }
                    accelerated[kind]+=count!=0;
                    cases++;
                }
            gb=initial;
        }
        assert(accelerated[kind]>0);
    }
    emulator_close();
    printf("PASS: %u bulk transfer cases equal single-step execution across memory, budget and timer boundaries\n",cases);
    return 0;
}
