#ifndef GB9288_NATIVE_JIT_H
#define GB9288_NATIVE_JIT_H
#include "generated/jit_templates.h"
enum {GB_JIT_CODE_BYTES=65536,GB_JIT_MAX_BLOCKS=511,GB_JIT_MAX_INSTRUCTIONS=16};
typedef struct {uint32_t offset;uint16_t next_pc,cycles;uint8_t instructions;} GbNativeBlock;
typedef void (*GbNativeFunction)(struct cpu_registers_s *);
static uint8_t gb_jit_code[GB_JIT_CODE_BYTES] __attribute__((aligned(16)));
static uint32_t gb_jit_map[32768];
static GbNativeBlock gb_jit_blocks[GB_JIT_MAX_BLOCKS+1];
static unsigned gb_jit_used,gb_jit_count;
static struct {uint32_t hits,instructions,compiled,flushes;} gb_jit_stats;
static void gb9288_jit_flush(void){
    memset(gb_jit_map,0,sizeof(gb_jit_map));gb_jit_used=gb_jit_count=0;gb_jit_stats.flushes++;
}
static void gb9288_jit_reset(void){gb9288_jit_flush();memset(&gb_jit_stats,0,sizeof(gb_jit_stats));}
static uint8_t *gb_jit_emit(uint8_t *out,unsigned offset,unsigned length){
    const uint8_t *src=gb_jit_bytes+offset;while(length--)*out++=*src++;return out;
}
static uint8_t *gb_jit_emit_instruction(uint8_t *out,unsigned opcode,unsigned immediate){
    const GbJitTemplate *t=gb_jit_templates+opcode;
    if(t->bytes==2){const uint16_t *p=gb_jit_immediate[immediate&255];out=gb_jit_emit(out,p[0],p[1]);}
    else if(t->bytes==3){
        const uint16_t *p=gb_jit_immediate[(immediate>>8)&255];out=gb_jit_emit(out,p[0],p[1]);
        out=gb_jit_emit(out,GB_JIT_SHIFT_OFFSET,GB_JIT_SHIFT_LENGTH);
        p=gb_jit_low[immediate&255];out=gb_jit_emit(out,p[0],p[1]);
    }
    if(t->length){out=gb_jit_emit(out,GB_JIT_CONTEXT_OFFSET,GB_JIT_CONTEXT_LENGTH);out=gb_jit_emit(out,t->offset,t->length);}
    return out;
}
static unsigned gb_jit_delay_tail(const uint8_t *page,unsigned end){
    unsigned r,n,i;int displacement;
    if(end<3||end+1>=4096||page[end]!=0x20)return 0;
    r=page[end-3];if(r!=0x0b&&r!=0x1b&&r!=0x2b)return 0;
    r>>=4;
    if(page[end-2]!=0x78+r*2||page[end-1]!=0xb1+r*2)return 0;
    displacement=(int8_t)page[end+1];if(displacement>-5||displacement<-13)return 0;
    n=(unsigned)(-displacement-5);if(end<3+n)return 0;
    for(i=0;i<n;i++)if(page[end-4-i]!=0)return 0;
    return 1;
}
static unsigned gb9288_jit_compile(struct gb_s *g,uint16_t pc,unsigned index,uint32_t tag){
    const uint8_t *page=read_map[pc>>12];unsigned pos=pc&4095,n=0,cycles=0,offset;
    uint8_t *out;GbNativeBlock *block;
    (void)g;if(!page)return 0;
    if(gb_jit_count==GB_JIT_MAX_BLOCKS||gb_jit_used+8192>GB_JIT_CODE_BYTES)gb9288_jit_flush();
    offset=(gb_jit_used+15)&~15u;out=gb_jit_code+offset;
    out=gb_jit_emit(out,GB_JIT_HEAD_OFFSET,GB_JIT_HEAD_LENGTH);
    while(pos<4096&&n<GB_JIT_MAX_INSTRUCTIONS){
        unsigned op=page[pos],immediate=0;const GbJitTemplate *t=gb_jit_templates+op;
        if(!t->bytes||pos+t->bytes>4096)break;
        if(t->bytes>=2)immediate=page[pos+1];if(t->bytes==3)immediate|=(unsigned)page[pos+2]<<8;
        out=gb_jit_emit_instruction(out,op,immediate);pos+=t->bytes;cycles+=t->cycles;n++;
    }
    /* Let the existing whole-loop accelerator handle these countdowns. */
    if(n<2||gb_jit_delay_tail(page,pos)){gb_jit_map[index]=tag;return 0;}
    out=gb_jit_emit(out,GB_JIT_TAIL_OFFSET,GB_JIT_TAIL_LENGTH);
    gb_jit_used=(unsigned)(out-gb_jit_code);block=gb_jit_blocks+(++gb_jit_count);
    block->offset=offset;block->next_pc=(uint16_t)((pc&0xf000)+pos);
    block->cycles=(uint16_t)cycles;block->instructions=(uint8_t)n;
    gb_jit_map[index]=tag|gb_jit_count;gb_jit_stats.compiled++;return gb_jit_count;
}
static unsigned gb9288_native_block(struct gb_s *g,struct cpu_registers_s *r,unsigned budget){
    unsigned pc=r->pc.reg,bank,index,slot;uint32_t tag,entry;GbNativeBlock *block;
    if(pc>=0x8000||budget<2)return 0;
    bank=pc<0x4000?0:g->selected_rom_bank;
    if(pc>=0x4000&&g->mbc==1&&g->cart_mode_select)bank&=31;
    index=(pc^(bank<<6))&32767;tag=(bank+1)<<9;entry=gb_jit_map[index];
    if((entry&~511u)!=tag){slot=gb9288_jit_compile(g,(uint16_t)pc,index,tag);if(!slot)return 0;}
    else{slot=entry&511;if(!slot)return 0;}
    block=gb_jit_blocks+slot;
    if(block->instructions>budget||block->cycles>=g->timer_next)return 0;
    /* CPU writes invalidate matching IQB/DQB entries on this chip. The
     * compiler barrier also orders the emitted bytes before executing them. */
    __asm__ volatile("":::"memory");
    ((GbNativeFunction)(uintptr_t)(gb_jit_code+block->offset))(r);
    r->pc.reg=block->next_pc;g->timer_pending+=block->cycles;g->timer_next-=block->cycles;
    gb_jit_stats.hits++;gb_jit_stats.instructions+=block->instructions;return block->instructions;
}
static unsigned gb9288_jit_single(struct cpu_registers_s *r,unsigned opcode,unsigned immediate){
    uint8_t *out=gb_jit_code;if(!gb_jit_templates[opcode].bytes)return 0;
    out=gb_jit_emit(out,GB_JIT_HEAD_OFFSET,GB_JIT_HEAD_LENGTH);
    out=gb_jit_emit_instruction(out,opcode,immediate);gb_jit_emit(out,GB_JIT_TAIL_OFFSET,GB_JIT_TAIL_LENGTH);
    __asm__ volatile("":::"memory");((GbNativeFunction)(uintptr_t)gb_jit_code)(r);return 1;
}
#endif
