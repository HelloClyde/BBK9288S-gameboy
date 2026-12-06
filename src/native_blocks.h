#ifndef GB9288_NATIVE_BLOCKS_H
#define GB9288_NATIVE_BLOCKS_H

#if !defined(GB_ENABLE_LAZY_DECODE) || !defined(GB_ENABLE_SHORT_EXTENSIONS) || !defined(GB_ENABLE_NATIVE_VRAM) || !defined(PEANUT_GB_PACKED_LCD)
#error Native blocks require lazy decoding, C33 register extensions and native VRAM stores
#endif

/* The assembler generates these bodies and the addresses of their operand,
 * side-exit and helper-call instructions. No game-specific code is built in. */
typedef struct {
    const uint16_t *code, *end;
    const uint32_t *fixups;
    uint8_t fixup_count, cycles, flags, operand_words;
} GbBlockTemplate;
typedef char GbBlockTemplateLayout[(sizeof(GbBlockTemplate)==16&&offsetof(GbBlockTemplate,fixup_count)==12)?1:-1];
extern const GbBlockTemplate gb9288_native_block_templates[516];
extern const uintptr_t gb9288_native_block_targets[3];
extern const GbBlockTemplate gb9288_native_block_dead_templates[256];
extern const uint8_t gb9288_native_block_flags[256],gb9288_native_super_begin[],gb9288_native_super_end[];
extern const uint16_t gb9288_native_block_cursor[4];

enum {
    GB_BLOCK_MAX_OPS=16, GB_BLOCK_MIN_OPS=3, GB_BLOCK_MAP_SIZE=2048,
    GB_BLOCK_ARENA_BYTES=512*1024, GB_BLOCK_LARGE_ARENA_BYTES=768*1024,
    GB_BLOCK_USES_R14=1, GB_BLOCK_HAS_EXIT=2, GB_BLOCK_CALLS_VRAM=4,
    C33_EXT=0xc000, C33_LD_IMMEDIATE=0x6c00, C33_JP_RELATIVE=0x1e00,
    C33_CALL_RELATIVE=0x1c00, C33_JRULT=0x1400, C33_JRUGT=0x1000,
    C33_CMP_IMMEDIATE=0x6800, C33_ADD_IMMEDIATE=0x6000, C33_SUB_IMMEDIATE=0x6400
};
#define GB_BLOCK_RELOC_EXIT 0x40000000u
#define GB_BLOCK_RELOC_CALL 0x80000000u
#define GB_BLOCK_RELOC_ADDRESS 0x3fffffffu
typedef struct {uint32_t tag; uint16_t *code;} GbBlockEntry;
typedef struct {
    const GbBlockTemplate *body;
    uint16_t *emitted;
    uintptr_t exit_handler;
    uint32_t operand;
    uint8_t bytes, elide, opcode;
} GbBlockMember;

static GbBlockEntry gb_block_map[GB_BLOCK_MAP_SIZE];
static uint16_t *gb_block_arena;
static unsigned gb_block_arena_words, gb_block_used, gb_block_attempted;
static struct {uint32_t compiled, guest_ops, restored, arena_full;} gb_native_block_stats;
#if defined(GB_ENABLE_PACED_NATIVE_BLOCKS) && defined(GB_NATIVE_IDLE_DECODE)
#define GB_PACED_NATIVE_BLOCKS 1
#ifndef GB_NATIVE_BLOCKS_PER_FRAME
#define GB_NATIVE_BLOCKS_PER_FRAME 8
#endif
enum { GB_DEFERRED_BLOCKS=32 };
typedef struct {uint32_t page_tag;uint16_t page_slot;uint8_t start;} GbDeferredBlock;
static GbDeferredBlock gb_deferred_blocks[GB_DEFERRED_BLOCKS];
static unsigned gb_deferred_read,gb_deferred_count,gb_block_frame_budget=~0u;
static unsigned gb_block_late_frame;
#ifdef GB_PROFILE_FINE_CLOCK
static uint32_t gb_block_finish_tick;
static unsigned gb_block_clock_budget;
#endif

static inline void gb9288_block_frame_begin(void){
    unsigned large=rom_size>=256*1024;
    gb_block_frame_budget=large&&gb_block_late_frame?GB_NATIVE_BLOCKS_PER_FRAME:~0u;
#ifdef GB_PROFILE_FINE_CLOCK
    gb_block_clock_budget=large&&gb_phase_clock_period>1;
    /* The fine clock runs at 293 ticks per 25 ms on this firmware. Give
     * the rest of the frame to execution once translation has used its slot. */
    if(gb_block_clock_budget)gb_block_finish_tick=gb_phase_tick()+(gb_block_late_frame?96:130);
#endif
}

static const uint8_t *gb9288_block_rom_page(uint32_t page_tag){
    unsigned tag=page_tag-1,bank=tag>>7,page=tag&127;
    if(!preloaded_rom||bank>=preloaded_bytes/16384||(page<64&&bank))return NULL;
    return preloaded_rom+bank*16384+(page&63)*256;
}

static void gb9288_defer_block(const uint8_t *source,unsigned start,uint32_t tag,unsigned page_slot){
    if(gb_deferred_count==GB_DEFERRED_BLOCKS||source!=gb9288_block_rom_page(tag))return;
    unsigned slot=(gb_deferred_read+gb_deferred_count)&(GB_DEFERRED_BLOCKS-1);
    gb_deferred_blocks[slot]=(GbDeferredBlock){tag,(uint16_t)page_slot,(uint8_t)start};
    gb_deferred_count++;
}
#endif

static inline unsigned gb9288_block_words(const GbBlockTemplate *body){
    return ((uintptr_t)body->end-(uintptr_t)body->code)/2;
}

static inline unsigned gb9288_block_fixup(const GbBlockTemplate *body,uint32_t relocation){
    return ((relocation&GB_BLOCK_RELOC_ADDRESS)-(uintptr_t)body->code)/2;
}

static void gb9288_blocks_reset(void){
    memset(gb_block_map,0,sizeof(gb_block_map));
    memset(&gb_native_block_stats,0,sizeof(gb_native_block_stats));
    gb_block_used=0;
#ifdef GB_PACED_NATIVE_BLOCKS
    gb_deferred_read=gb_deferred_count=0;
    gb_block_frame_budget=~0u;
    gb_block_late_frame=0;
#ifdef GB_PROFILE_FINE_CLOCK
    gb_block_clock_budget=0;
#endif
#endif
}

static void gb9288_blocks_close(void){
#ifndef GB_NATIVE_CORE_TEST
    if(gb_block_arena)tpDL_CRTLTable->CRTL_free(gb_block_arena);
#endif
    gb_block_arena=NULL;
    gb_block_arena_words=gb_block_attempted=0;
}

static void gb9288_blocks_allocate(void){
    if(gb_block_attempted)return;
    gb_block_attempted=1;
#ifdef GB_NATIVE_CORE_TEST
    /* Bare emulator scratch ends at 0x022c0000, before cartridge RAM. */
    gb_block_arena=(void *)0x02240000;
    gb_block_arena_words=GB_BLOCK_ARENA_BYTES/2;
#else
    if(!tpDL_CRTLTable||!tpDL_CRTLTable->CRTL_malloc||!tpDL_CRTLTable->CRTL_free)return;
    /* Larger cartridges can visit enough code to fill the ordinary arena. */
    unsigned preferred=rom_size>=256*1024?GB_BLOCK_LARGE_ARENA_BYTES:GB_BLOCK_ARENA_BYTES;
    for(unsigned size=preferred;size>=64*1024;size=size>GB_BLOCK_ARENA_BYTES?GB_BLOCK_ARENA_BYTES:size/2){
        void *memory=tpDL_CRTLTable->CRTL_malloc(size);
        if(memory&&memory!=(void *)(intptr_t)-1){
            gb_block_arena=memory;
            gb_block_arena_words=size/2;
            return;
        }
    }
#endif
}

/* The displacement is relative to the final branch halfword. Two extension
 * words encode the full displacement, including jumps between RAM areas. */
static inline void gb9288_block_jump(uint16_t *site,uintptr_t target,unsigned opcode){
    uint32_t displacement=target-(uintptr_t)(site+2);
    site[0]=(uint16_t)(C33_EXT|((displacement>>22)<<3));
    site[1]=(uint16_t)(C33_EXT|((displacement>>9)&8191));
    site[2]=(uint16_t)(opcode|((displacement>>1)&255));
}

static inline void gb9288_block_local_jump(uint16_t *site,const uint16_t *target){
    unsigned displacement=(unsigned)(target-(site+1))*2u;
    site[0]=(uint16_t)(C33_EXT|(displacement>>9));
    site[1]=(uint16_t)(C33_JP_RELATIVE|((displacement>>1)&255));
}

static inline uint16_t *gb9288_block_integer(uint16_t *out,unsigned opcode,unsigned reg,unsigned value){
    if(value>(opcode==C33_CMP_IMMEDIATE?31u:63u))*out++=(uint16_t)(C33_EXT|(value>>6));
    *out++=(uint16_t)(opcode|((value&63)<<4)|reg);
    return out;
}

static uint16_t *gb9288_block_commit(uint16_t *out,unsigned bytes,unsigned cycles,unsigned ops,unsigned success,uintptr_t terminal){
    if(bytes){
#ifdef GB_NATIVE_CURSOR_PC
        out=gb9288_block_integer(out,C33_ADD_IMMEDIATE,8,bytes*8);
#else
        out=gb9288_block_integer(out,C33_ADD_IMMEDIATE,6,bytes);
        if(success)out=gb9288_block_integer(out,C33_ADD_IMMEDIATE,8,bytes*8);
#endif
        out=gb9288_block_integer(out,C33_SUB_IMMEDIATE,7,cycles);
        out=gb9288_block_integer(out,C33_SUB_IMMEDIATE,9,ops);
    }
    gb9288_block_jump(out,terminal?terminal:gb9288_native_block_targets[success?0:1],C33_JP_RELATIVE);
    return out+3;
}

static void gb9288_block_copy(GbBlockMember *member,uint16_t *out){
    const GbBlockTemplate *body=member->body;
    member->emitted=out;
    for(unsigned word=0;word<gb9288_block_words(body);word++)out[word]=body->code[word];
    for(unsigned fix=0;fix<body->fixup_count;fix++){
        unsigned relocation=body->fixups[fix];
        uint16_t *site=out+gb9288_block_fixup(body,relocation);
        if(relocation&GB_BLOCK_RELOC_CALL){
            gb9288_block_jump(site,gb9288_native_block_targets[2],C33_CALL_RELATIVE);
        }else if(!(relocation&GB_BLOCK_RELOC_EXIT)){
            uint32_t operand=member->operand;
            if(body->operand_words==3)*site++=(uint16_t)(C33_EXT|(operand>>19));
            *site++=(uint16_t)(C33_EXT|((operand>>6)&8191));
            *site=(uint16_t)(C33_LD_IMMEDIATE|((operand&63)<<4)|11);
        }
    }
}

#if defined(GB_ENABLE_MAPPED_SCROLL_WRITES) && defined(GB_NATIVE_DEFERRED_DRAW)
static inline unsigned gb9288_native_scroll_store(const uint8_t *);
#endif
static uint16_t *gb9288_block_build(const uint8_t *source,GbNativeDecoded *entries,unsigned start,unsigned limit){
    GbBlockMember members[GB_BLOCK_MAX_OPS];
    unsigned position=start, cycles=0, count=0, flags=0, words=24;
    unsigned previous_pointer_read=0;
    while(count<GB_BLOCK_MAX_OPS&&position<limit){
        unsigned op=source[position], bytes=gb_native_lengths[op], slot=op, operand=0, pointer_read=0;
        uintptr_t handler=entries[position].handler;
        unsigned fused=handler>=(uintptr_t)gb9288_native_super_begin&&handler<(uintptr_t)gb9288_native_super_end;
        if(op==0xcb){
            slot=256u+source[position+1];
            if(handler!=GB_NATIVE_CB_DISPATCH[slot-256]&&handler!=gb9288_native_cb_dispatch[slot-256])break;
        }else if(op==0xf0||op==0xe0||op==0xfa||op==0xea){
            unsigned kind=op==0xf0?0:op==0xe0?1:op==0xfa?2:3;
            if(!fused&&handler!=GB_NATIVE_POINTER_DISPATCH[kind]&&handler!=gb9288_native_pointer_dispatch[kind])break;
            slot=512+kind;
            operand=entries[position].immediate;
            pointer_read=op==0xf0;
        }else{
            if(!fused&&handler!=GB_NATIVE_OPCODE_DISPATCH[op]&&handler!=gb9288_native_dispatch[op])break;
            if(bytes>=2)operand=source[position+1];
            if(bytes==3)operand|=(unsigned)source[position+2]<<8;
        }
        const GbBlockTemplate *body=gb9288_native_block_templates+slot;
        if(!body->cycles||(body->flags&GB_BLOCK_CALLS_VRAM))break;
#if defined(GB_ENABLE_MAPPED_SCROLL_WRITES) && defined(GB_NATIVE_DEFERRED_DRAW)
        /* The ordinary store handler can flush pending scanlines first. */
        if(gb9288_native_scroll_store(source+position))break;
#endif
        if(pointer_read&&previous_pointer_read)members[count-1].elide=1;
        previous_pointer_read=pointer_read;
        members[count++]=(GbBlockMember){body,NULL,handler,operand,(uint8_t)bytes,0,(uint8_t)op};
        position+=bytes;
        cycles+=body->cycles;
        words+=gb9288_block_words(body);
        flags|=body->flags;
        if(body->flags&GB_BLOCK_HAS_EXIT)words+=9;
    }
    uintptr_t terminal=0;
    if(count>=2&&position<limit){
        unsigned op=source[position],near=gb_native_near_indices[op];
        uintptr_t handler=entries[position].handler;
        unsigned ordinary_call=(op==0xcd||op==0xc9)&&handler==GB_NATIVE_OPCODE_DISPATCH[op];
        unsigned mapper_call=0;
#if defined(GB_NATIVE_MBC1_BANK) && defined(GB_NATIVE_MBC3_BANK)
        if(op==0xcd)mapper_call=handler==gb9288_native_mapper_leaf_dispatch[0]||
                handler==gb9288_native_mapper_leaf_dispatch[1]||handler==gb9288_native_mapper_leaf_dispatch[2];
#endif
        if((near&&handler==gb9288_native_near_dispatch[near-1])||ordinary_call||mapper_call)terminal=handler;
    }
    if(count<GB_BLOCK_MIN_OPS&&!terminal)return NULL;
    /* Flags must be correct at the terminal instruction and at every side exit. */
    unsigned live=0xf0;
    for(unsigned index=count;index>0;index--){
        GbBlockMember *member=members+index-1;
        unsigned effects=gb9288_native_block_flags[member->opcode],writes=effects&0xf0;
        const GbBlockTemplate *dead=gb9288_native_block_dead_templates+member->opcode;
        if(dead->cycles&&!(writes&live))member->body=dead;
        live=(live&~writes)|((effects&15)<<4);
        if(member->body->flags&GB_BLOCK_HAS_EXIT)live=0xf0;
    }
    gb9288_blocks_allocate();
    if(!gb_block_arena||words>gb_block_arena_words-gb_block_used){
        gb_native_block_stats.arena_full++;
        return NULL;
    }
    uint16_t *code=gb_block_arena+gb_block_used;
    uint16_t *budget_test=gb9288_block_integer(code,C33_CMP_IMMEDIATE,9,count+!!terminal);
    uint16_t *event_test=gb9288_block_integer(budget_test+1,C33_CMP_IMMEDIATE,7,cycles);
    uint16_t *fallback=event_test+1, *out=fallback+3;
    *budget_test=(uint16_t)(C33_JRULT|(fallback-budget_test));
    *event_test=(uint16_t)(C33_JRUGT|(out-event_test));
    gb9288_block_jump(fallback,entries[start].handler,C33_JP_RELATIVE);
#ifndef GB_ENABLE_FAST_FETCH
    if(flags&GB_BLOCK_USES_R14){
        *out++=gb9288_native_block_cursor[0];
        *out++=gb9288_native_block_cursor[1];
    }
#endif
    for(unsigned op=0;op<count;op++){
        GbBlockMember *member=members+op;
        if(member->elide)continue;
        gb9288_block_copy(member,out);
        out+=gb9288_block_words(member->body);
    }
#ifndef GB_ENABLE_FAST_FETCH
    if(flags&GB_BLOCK_USES_R14){
        *out++=gb9288_native_block_cursor[2];
        *out++=gb9288_native_block_cursor[3];
    }
#endif
    out=gb9288_block_commit(out,position-start,cycles,count,1,terminal);
    unsigned bytes_done=0, cycles_done=0;
    for(unsigned op=0;op<count;op++){
        const GbBlockMember *member=members+op;
        const GbBlockTemplate *body=member->body;
        if(body->flags&GB_BLOCK_HAS_EXIT){
            for(unsigned fix=0;fix<body->fixup_count;fix++){
                unsigned relocation=body->fixups[fix];
                if(relocation&GB_BLOCK_RELOC_EXIT)
                    gb9288_block_local_jump(member->emitted+gb9288_block_fixup(body,relocation),out);
            }
            /* Resume the translated instruction with its original clock.
             * The normal opcode can handle VRAM or fall back to the bus. */
            out=gb9288_block_commit(out,bytes_done,cycles_done,op,1,member->exit_handler);
        }
        bytes_done+=member->bytes;
        cycles_done+=body->cycles;
    }
    gb_block_used=(unsigned)(out-gb_block_arena);
    gb_native_block_stats.compiled++;
    gb_native_block_stats.guest_ops+=count;
    /* Stores to the instruction queue's backing addresses invalidate the
     * corresponding entries on C33. Publish the pointer after the code. */
    __asm__ volatile("":::"memory");
    return code;
}

static void gb9288_block_install(const uint8_t *source,GbNativeDecoded *entries,unsigned start,unsigned limit,
        unsigned page_tag,unsigned page_slot,unsigned active){
    uint32_t tag=((page_tag-1)<<8)+start+1;
    unsigned slot=(tag^(tag>>11))&(GB_BLOCK_MAP_SIZE-1);
    GbBlockEntry *entry=gb_block_map+slot;
    /* Keep recent translations of colliding sites instead of emitting
     * another copy when an evicted decoded page returns. */
    for(unsigned probe=1;probe<4&&entry->tag&&entry->tag!=tag;probe++)
        entry=gb_block_map+((slot+probe)&(GB_BLOCK_MAP_SIZE-1));
    if(entry->tag!=tag){
#ifdef GB_PACED_NATIVE_BLOCKS
        if(active){
            unsigned postpone=gb_block_frame_budget==0;
#ifdef GB_PROFILE_FINE_CLOCK
            if(gb_block_clock_budget&&(int32_t)(gb_phase_tick()-gb_block_finish_tick)>=0)postpone=1;
#endif
            if(postpone){gb9288_defer_block(source,start,page_tag,page_slot);return;}
            if(gb_block_frame_budget!=~0u)gb_block_frame_budget--;
        }
#else
        (void)page_slot;(void)active;
#endif
        entry->code=gb9288_block_build(source,entries,start,limit);
        entry->tag=tag;
    }else if(entry->code)gb_native_block_stats.restored++;
    if(entry->code)entries[start].handler=(uintptr_t)entry->code;
}
#ifdef GB_PACED_NATIVE_BLOCKS
static void gb9288_build_idle_block(void){
    if(!gb_deferred_count)return;
    GbDeferredBlock entry=gb_deferred_blocks[gb_deferred_read];
    gb_deferred_read=(gb_deferred_read+1)&(GB_DEFERRED_BLOCKS-1);
    gb_deferred_count--;
    /* The ordinary decoder stays usable while a block waits. A recycled
     * decode page cannot accept code for its former cartridge address. */
    if(gb_native_decoded_tags[entry.page_slot]!=entry.page_tag)return;
    const uint8_t *source=gb9288_block_rom_page(entry.page_tag);
    if(!source)return;
    unsigned limit=((entry.page_tag-1)&63)==63?253:256;
    gb9288_block_install(source,gb_native_decoded[entry.page_slot],entry.start,limit,
        entry.page_tag,entry.page_slot,0);
}
#endif
#endif
