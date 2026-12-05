/* Optional host-only instruction sequence profile. No ROM bytes are saved. */
#include "profile_masks.h"
typedef struct {uint32_t key,count;} GbTripleProfile;
static uint32_t gb_pair_profile[65536];
static GbTripleProfile gb_triple_profile[65536];
static unsigned profile_depth,profile_previous,profile_before,profile_next_pc,profile_bank;
static unsigned gb_profile_readable(unsigned address){
    return read_map[address>>12]!=NULL||(address>=0xff00&&address!=0xff04&&(address<0xff10||address>=0xff40));
}
static unsigned gb_profile_writable(unsigned address){return (address>=0xc000&&address<0xf000)||(address>=0xff80&&address<0xffff);}
static unsigned gb_profile_storable(unsigned address){return (address>=0x8000&&address<0xa000)||gb_profile_writable(address);}
static unsigned gb_profile_native_instruction(struct cpu_registers_s *r,unsigned op){
    const uint8_t *code=read_map[r->pc.reg>>12]+(r->pc.reg&4095);unsigned address;
    if(!gb_profile_supported[op])return 0;
    if((op>=0x70&&op<=0x77&&op!=0x76)||op==0x22||op==0x32)return gb_profile_storable(r->hl.reg);
    if(op==0x34||op==0x35||op==0x36)return gb_profile_writable(r->hl.reg);
    if(op==2||op==0x12)return gb_profile_storable(op==2?r->bc.reg:r->de.reg);
    if(op==0xea)return gb_profile_writable(code[1]|code[2]<<8);
    if(op==0xe0||op==0xe2)return gb_profile_writable(0xff00|(op==0xe0?code[1]:r->bc.bytes.c));
    if(op>=0x40&&op<0xc0&&(op&7)==6)return gb_profile_readable(r->hl.reg);
    if(op==0x0a||op==0x1a||op==0x2a||op==0x3a)return gb_profile_readable(op==0x0a?r->bc.reg:op==0x1a?r->de.reg:r->hl.reg);
    if(op==0xfa)return gb_profile_readable(code[1]|code[2]<<8);
    if(op==0xf0||op==0xf2)return gb_profile_readable(0xff00|(op==0xf0?code[1]:r->bc.bytes.c));
    if((op&0xcf)==0xc5)return gb_profile_writable((r->sp.reg-1)&65535)&&gb_profile_writable((r->sp.reg-2)&65535);
    if((op&0xcf)==0xc1)return gb_profile_readable(r->sp.reg)&&gb_profile_readable((r->sp.reg+1)&65535);
    address=0;(void)address;return 1;
}
static void gb_profile_super_opcode(struct gb_s *g,struct cpu_registers_s *r,unsigned op){
    unsigned pc=r->pc.reg,bank=pc<0x4000?0:g->selected_rom_bank;
    if(pc>=0x8000||(pc&0x3fff)>=0x3ffd||!read_map[pc>>12]||!gb_profile_native_instruction(r,op)){profile_depth=0;return;}
    if(g->mbc==1&&g->cart_mode_select&&pc>=0x4000)bank&=31;
    if(pc!=profile_next_pc||bank!=profile_bank)profile_depth=0;
    if(profile_depth)gb_pair_profile[(profile_previous<<8)|op]++;
    if(profile_depth>=2){
        unsigned key=1+(profile_before<<16)+(profile_previous<<8)+op,index=(key*2654435761u)>>16;
        while(gb_triple_profile[index].key&&gb_triple_profile[index].key!=key)index=(index+1)&65535;
        gb_triple_profile[index].key=key;gb_triple_profile[index].count++;
    }
    profile_before=profile_previous;profile_previous=op;profile_depth=profile_depth<2?profile_depth+1:2;
    profile_next_pc=pc+gb_profile_lengths[op];profile_bank=bank;
}
