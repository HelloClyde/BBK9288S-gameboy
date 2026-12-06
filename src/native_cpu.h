#ifndef GB9288_NATIVE_CPU_H
#define GB9288_NATIVE_CPU_H
#ifdef GB_NATIVE_STACK_ROWS
typedef char GbNativeStackRowsAlignment[(offsetof(struct gb_s,vram)%2==0&&
    offsetof(struct gb_s,wram)%2==0&&__alignof__(struct gb_s)>=2)?1:-1];
#endif
#if defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_LAZY_DECODE)
#define GB_NATIVE_MAPPED_DECODE 1
#endif
typedef struct {uintptr_t handler;uint32_t immediate;} GbNativeDecoded;
extern const uintptr_t gb9288_native_dispatch[256];
#if defined(GB_ENABLE_NATIVE_SHORT_SPECIAL_DECODE) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_SLIM_DECODE)
#define GB_NATIVE_SHORT_SPECIAL_DECODE 1
#endif
#ifdef GB_ENABLE_FAST_FETCH
/* Up to three operand bytes can advance the stream across the page. These
 * entries redirect the next dispatch to the decoder without a range check. */
#define GB_NATIVE_DECODE_ENTRIES 260
#else
#define GB_NATIVE_DECODE_ENTRIES 256
#endif
#ifdef GB_ENABLE_LARGE_DECODE_CACHE
#define GB_NATIVE_DECODE_PAGES 512
#else
#define GB_NATIVE_DECODE_PAGES 128
#endif
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
#define GB_NATIVE_SWITCH_DECODE_PAGES 64
#else
#define GB_NATIVE_SWITCH_DECODE_PAGES 0
#endif
#if defined(GB_NATIVE_CORE_TEST) && defined(GB_ENABLE_LARGE_DECODE_CACHE)
/* The extra switched pages can use the block arena in bare tests. Those
 * features are mutually exclusive. */
static GbNativeDecoded (*gb_native_decoded)[GB_NATIVE_DECODE_ENTRIES]=(void *)0x02100000;
static unsigned gb_native_decode_mask=GB_NATIVE_DECODE_PAGES-1;
#elif defined(GB_NATIVE_CORE_TEST)
static GbNativeDecoded gb_native_decoded_storage[128][GB_NATIVE_DECODE_ENTRIES];
static GbNativeDecoded (*gb_native_decoded)[GB_NATIVE_DECODE_ENTRIES]=gb_native_decoded_storage;
static unsigned gb_native_decode_mask=127;
#else
static GbNativeDecoded gb_native_decoded_fallback[1][GB_NATIVE_DECODE_ENTRIES];
static GbNativeDecoded (*gb_native_decoded)[GB_NATIVE_DECODE_ENTRIES]=gb_native_decoded_fallback;
static unsigned gb_native_decode_mask,gb_native_decode_tried;
#endif
static uint32_t __attribute__((used)) gb_native_decoded_tags[GB_NATIVE_DECODE_PAGES+GB_NATIVE_SWITCH_DECODE_PAGES];
#ifdef GB_NATIVE_FIXED_DECODE_PAGES
static uintptr_t gb_native_fixed_pages[64] __attribute__((used));
#endif
#ifdef GB_NATIVE_PINNED_BANKS
/* Use the full guest page number in the native lookup. The first 64
 * entries are padding because the switched ROM window starts at 4000. */
static const GbNativeDecoded *gb_native_banked_pages[
    (GB_NATIVE_PINNED_BANK_COUNT+1)*GB_NATIVE_BANK_PAGE_COUNT] __attribute__((used));
#endif
#if defined(GB_ENABLE_NATIVE_IDLE_DECODE) && defined(GB_NATIVE_PINNED_DECODE_PAGES) && !defined(GB_ENABLE_NATIVE_BLOCKS)
#define GB_NATIVE_IDLE_DECODE 1
enum { GB_NATIVE_FIXED_ROM_BYTES=0x4000 };
static unsigned gb_native_prime_address;
#endif
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
enum { GB_NATIVE_SWITCH_PRIME_END=0x8000, GB_NATIVE_SWITCH_PRIME_MIN_WORK=24,
       GB_NATIVE_SWITCH_PRIME_BANKS=GB_ROM_PRELOAD_MAX_BYTES/GB_NATIVE_FIXED_ROM_BYTES };
static unsigned gb_native_prime_bank=(unsigned)-1;
static unsigned gb_native_prime_candidate;
static uint16_t gb_native_switch_decode_work[GB_NATIVE_SWITCH_PRIME_BANKS];
#ifdef GB_NATIVE_CORE_TEST
static const unsigned gb_native_prime_storage=1;
#else
static unsigned gb_native_prime_storage;
#endif
#endif
static uint32_t gb_native_decode_hits,gb_native_decode_misses;
#ifdef GB_NATIVE_STAT_WAIT
static unsigned gb_native_stat_wait_seen;
#endif
typedef struct {
    struct cpu_registers_s *cpu;const uint8_t **pages;
    uint32_t deadline,budget,cycles;uint8_t *hram;uint32_t scratch;
    struct gb_s *g;uint32_t remaining,stop,cold;
    uint32_t page;const GbNativeDecoded *decoded;uint32_t allow_fallback;
    uint32_t cache_end_scratch,mapped_bank;uint8_t *vram;uint32_t vram_value_scratch;
#ifdef GB_NATIVE_MAPPED_DECODE
    uint32_t switch_bank,decode_mask;
    const GbNativeDecoded *decode_pool;
#endif
#if defined(GB_NATIVE_DEFERRED_DRAW) || defined(GB_NATIVE_IDLE_SWITCH_DECODE)
    uint32_t draw_cutoff,draw_elapsed;
#endif
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    uint32_t prime_bank;
#endif
#ifdef GB_NATIVE_STAT_WAIT
    uint32_t stat_origin;
#endif
} GbNativeCpuRequest;
typedef char GbNativeRequestOffsets[(offsetof(GbNativeCpuRequest,page)==44&&offsetof(GbNativeCpuRequest,decoded)==48&&offsetof(GbNativeCpuRequest,allow_fallback)==52&&offsetof(GbNativeCpuRequest,vram)==64)?1:-1];
#ifdef GB_NATIVE_MAPPED_DECODE
typedef char GbNativeMappedDecodeOffsets[(offsetof(GbNativeCpuRequest,switch_bank)==72&&
    offsetof(GbNativeCpuRequest,decode_mask)==76&&offsetof(GbNativeCpuRequest,decode_pool)==80&&
    GB_NATIVE_DECODE_ENTRIES*sizeof(GbNativeDecoded)==2080)?1:-1];
#endif
#ifdef GB_NATIVE_MBC3_BANK
typedef char GbNativeMbc3Offsets[(offsetof(GbNativeCpuRequest,g)==28&&offsetof(struct gb_s,selected_rom_bank)==36)?1:-1];
#endif
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
typedef char GbNativeSwitchPrimeOffsets[offsetof(GbNativeCpuRequest,prime_bank)==92?1:-1];
#endif
#ifdef GB_NATIVE_STAT_WAIT
typedef char GbNativeStatOffsets[offsetof(GbNativeCpuRequest,stat_origin)==96?1:-1];
#endif
#ifdef GB_NATIVE_DEFERRED_DRAW
typedef char GbNativeDrawOffsets[offsetof(GbNativeCpuRequest,draw_cutoff)==84?1:-1];
#ifdef GB_ENABLE_NATIVE_DRAW_ACROSS_SLICES
#define GB_NATIVE_DRAW_ACROSS_SLICES 1
/* The GUI may update joypad input between slices. Only already executed
 * clocks and the next draw threshold carry over, never guest work. */
static struct {uint32_t cutoff,elapsed;} gb_native_slice_draw;
static void gb9288_native_finish_slice(void);
#endif
#endif
#ifdef GB_ENABLE_NATIVE_BLOCKS
#include "native_blocks.h"
#endif
static void gb9288_native_cpu_reset(void){
#ifdef GB_NATIVE_REPEAT_LOOP
    memset(gb_repeat_cache,0,sizeof(gb_repeat_cache));
    gb_repeat_iterations=0;
#endif
#ifdef GB_NATIVE_STAT_WAIT
    gb_native_stat_wait_seen=0;
#endif
#ifdef GB_NATIVE_DRAW_ACROSS_SLICES
    gb_native_slice_draw.cutoff=0;
#endif
    memset(gb_native_decoded_tags,0,sizeof(gb_native_decoded_tags));
#ifdef GB_NATIVE_FIXED_DECODE_PAGES
    memset(gb_native_fixed_pages,0,sizeof(gb_native_fixed_pages));
#endif
#ifdef GB_NATIVE_PINNED_BANKS
    memset(gb_native_banked_pages,0,sizeof(gb_native_banked_pages));
#endif
#ifdef GB_NATIVE_IDLE_DECODE
    gb_native_prime_address=0;
#endif
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    gb_native_prime_bank=(unsigned)-1;
    gb_native_prime_candidate=0;
    memset(gb_native_switch_decode_work,0,sizeof(gb_native_switch_decode_work));
#endif
#ifdef GB_ENABLE_NATIVE_BLOCKS
    gb9288_blocks_reset();
#endif
}
static void gb9288_native_cpu_close(void){
#ifdef GB_ENABLE_NATIVE_BLOCKS
    gb9288_blocks_close();
#endif
#ifndef GB_NATIVE_CORE_TEST
    if(gb_native_decoded!=gb_native_decoded_fallback)tpDL_CRTLTable->CRTL_free(gb_native_decoded);
    gb_native_decoded=gb_native_decoded_fallback;gb_native_decode_mask=gb_native_decode_tried=0;
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    gb_native_prime_storage=0;
    gb_native_prime_bank=(unsigned)-1;
#endif
#endif
}
static unsigned gb_native_fast_io(unsigned offset){
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    if(offset==IO_TIMA)return 0;
#endif
#ifdef PEANUT_GB_LCD_EVENT_BATCH
    if(offset==0x41||offset==0x44)return 0;
#endif
    return offset!=4&&(offset<0x10||offset>=0x40);
}
#ifdef GB_NATIVE_IO_ADDS_COPY
/* Two adjacent source bytes are added to fixed I/O values and written to
 * consecutive offsets in the same destination register's low byte. */
static inline unsigned gb9288_native_io_adds_copy(const uint8_t *code){
    return code[2]==0xc6&&code[4]==0x86&&code[5]==0x12&&code[6]==0x23&&
           code[7]==0xf0&&code[9]==0xc6&&code[11]==0x86&&code[12]==0x1c&&
           code[13]==0x12&&code[14]==0x1c&&gb_native_fast_io(code[8]);
}
#endif
#ifdef GB_ENABLE_MAPPED_SCROLL_WRITES
static inline unsigned gb_native_scroll_io(unsigned offset){
    return offset==IO_SCY||offset==IO_SCX||offset==IO_WY||offset==IO_WX;
}
#ifdef GB_NATIVE_DEFERRED_DRAW
static inline unsigned gb9288_native_scroll_store(const uint8_t *code){
    return (code[0]==0xe0||(code[0]==0xea&&code[2]==0xff))&&gb_native_scroll_io(code[1]);
}
#endif
#endif
static unsigned gb_native_fast_io_store(unsigned offset){
#if defined(GB_ENABLE_MAPPED_AUDIO_WRITES) && !ENABLE_SOUND
    /* With no audio backend, the core writes an unmodified register byte.
     * Reads still use the ordinary path for the hardware's read masks. */
    if(offset>=0x10&&offset<=0x3f){
#ifdef PEANUT_GB_RUNTIME_AUDIO
        return gb_audio==NULL;
#else
        return 1;
#endif
    }
#endif
#ifdef GB_ENABLE_MAPPED_SCROLL_WRITES
    /* These position registers store a byte without changing the LCD deadline.
     * The renderer reads their current values when composing each scanline. */
    if(gb_native_scroll_io(offset))return 1;
#endif
    return offset>=0x80&&offset!=0xff;
}
static uint32_t gb9288_native_operand(struct gb_s *g,const uint8_t *code,unsigned *kind){
    unsigned op=code[0],value=code[1]|(unsigned)code[2]<<8,address=value;
    const uint8_t *pointer=NULL;*kind=0;
    if(op==0xf0){if(gb_native_fast_io(code[1])){pointer=g->hram_io+code[1];*kind=1;}}
    else if(op==0xe0){if(gb_native_fast_io_store(code[1])){pointer=g->hram_io+code[1];*kind=2;}}
    else if(op==0xfa||op==0xea){
        if(address>=0xc000&&address<0xe000)pointer=g->wram+address-0xc000;
        else if(address>=0xe000&&address<(op==0xea?0xf000:0xfe00))pointer=g->wram+address-0xe000;
        else if(op==0xfa&&address>=0x8000&&address<0xa000)pointer=g->vram+address-0x8000;
        else if(address>=0xff00&&(op==0xfa?gb_native_fast_io(address&255):gb_native_fast_io_store(address&255)))pointer=g->hram_io+(address&255);
        if(pointer)*kind=op==0xfa?3:4;
    }
    return pointer?(uint32_t)(uintptr_t)pointer:value;
}
static unsigned gb9288_native_pointer_op(unsigned op){return op==0xf0||op==0xe0||op==0xfa||op==0xea;}
#ifdef GB_NATIVE_SHIFT_SUBTRACT
static inline unsigned gb9288_native_shift_subtract(const uint8_t *code){
    static const uint8_t shift_and_subtract[]={
        0xcb,0x15,0xcb,0x14,0xcb,0x11,0xcb,0x10,0xc5,
        0x79,0x9b,0x4f,0x78,0x9a,0x47,0x3f,0x38,0x03,0xc1,0x18,0x02,0x33,0x33,0xfa
    };
    return code[2]>=0xc0&&code[2]<0xe0&&
        !memcmp(code+3,shift_and_subtract,sizeof(shift_and_subtract))&&
        code[27]==code[1]&&code[28]==code[2]&&code[29]==0x3d&&code[30]==0x20&&code[31]==0xe0;
}
#endif
#ifdef GB_NATIVE_STACK_ACCESS
static uintptr_t gb9288_native_stack_access(const uint8_t *code,unsigned bytes){
    if(bytes<3)return 0;
    unsigned next=code[2];
    if(next>=0x70&&next<=0x77&&next!=0x76)
        return gb9288_native_stack_write_dispatch[next==0x77?6:next&7];
    if(next>=0x40&&next<0x80&&(next&7)==6&&next!=0x76){
        if(bytes>=5&&code[3]==0x23){
            if(next==0x4e&&code[4]==0x56){
                if(bytes>=7&&code[5]==0x23&&code[6]==0x5e)
                    return gb9288_native_stack_read_dispatch[10];
                return gb9288_native_stack_read_dispatch[7];
            }
            if(next==0x5e&&code[4]==0x56)return gb9288_native_stack_read_dispatch[8];
            if(next==0x56&&code[4]==0x5e)return gb9288_native_stack_read_dispatch[9];
        }
        return gb9288_native_stack_read_dispatch[next==0x7e?6:(next>>3)&7];
    }
    return 0;
}
#endif
#ifdef GB_NATIVE_INDEXED_RECORD
/* Match a stack-argument wrapper for a one- or two-byte write to a
 * four-byte record. The leaf must live in mapped fixed-bank ROM. */
static uintptr_t gb9288_native_indexed_record(const uint8_t *code,unsigned available,uint32_t *operand){
    if(available<11||code[1]!=0xf8||code[2]!=4||code[3]!=0x4e||code[4]!=0x23||code[5]!=0x56)return 0;
    unsigned pair=code[6]==0x23;
    if(pair&&(available<13||code[7]!=0x5e))return 0;
    unsigned call=6+2*pair;
    if(code[call]!=0xcd||code[call+3]!=0xc1||code[call+4]!=0xc9)return 0;
    unsigned target=code[call+1]|(unsigned)code[call+2]<<8,offset=target&4095;
    if(target>=0x4000||offset+(pair?15:13)>4096||!read_map[target>>12])return 0;
    const uint8_t *leaf=read_map[target>>12]+offset;
    if(leaf[0]!=0x21||leaf[3]!=0xcb||leaf[4]!=0x21||leaf[5]!=0xcb||leaf[6]!=0x21||
            leaf[7]!=6||leaf[8]!=0||leaf[9]!=9)return 0;
    if(pair){
        if(leaf[10]!=0x7b||leaf[11]!=0x22||leaf[12]!=0x7a||leaf[13]!=0x22||leaf[14]!=0xc9)return 0;
    }else if(leaf[10]!=0x7a||leaf[11]!=0x77||leaf[12]!=0xc9)return 0;
    *operand=leaf[1]|(unsigned)leaf[2]<<8;
    return gb9288_native_indexed_record_dispatch[pair];
}
#endif
#ifdef GB_NATIVE_LOAD_WORD
/* The little-endian WRAM loads fill the two halves of one register pair.
 * Also admit a forward JR joining the shared high-byte assignment. */
static uintptr_t gb9288_native_load_word(struct gb_s *g,const uint8_t *code,unsigned available,uint32_t *operand){
    if(available<8||(code[3]&0xcf)!=0x4f||code[3]>0x6f||code[4]!=0xfa)return 0;
    unsigned reg=(code[3]>>4)-4,high=7,jump=code[7]==0x18;
    if(jump){
        if(available<10)return 0;
        high=9+(unsigned)code[8];
        if(code[8]>=0x80||high>=available)return 0;
    }
    if(code[high]!=0x47+16*reg)return 0;
    unsigned offset=(code[1]|(unsigned)code[2]<<8)-0xc000u;
    unsigned upper=(code[5]|(unsigned)code[6]<<8)-0xc000u;
    if(offset>=WRAM_SIZE-1||upper!=offset+1)return 0;
    uintptr_t pointer=(uintptr_t)(g->wram+offset);
    *operand=jump?(offset|((high+1)<<13)):(uint32_t)pointer;
    return gb9288_native_load_word_dispatch[6*jump+2*reg+(pointer&1)];
}
#endif
#ifdef GB_NATIVE_COUNTER_PAIR
/* Load a limit into a register, increment a counter, and compare. The
 * fall-through stores that counter and increments another WRAM byte. */
static uintptr_t gb9288_native_counter_pair(const uint8_t *code,unsigned available,uint32_t *operand){
    if(available<21||(code[3]&0xc7)!=0x47||code[4]!=0xfa||code[7]!=0x3c||code[9]!=0x28||
       code[11]!=0xea||code[12]!=code[5]||code[13]!=code[6]||code[14]!=0xfa||
       code[17]!=0x3c||code[18]!=0xea||code[19]!=code[15]||code[20]!=code[16])return 0;
    unsigned reg=(code[3]>>3)&7;
    if(reg>=6||code[8]!=0xb8+reg)return 0;
    unsigned limit=(code[1]|(unsigned)code[2]<<8)-0xc000u;
    unsigned counter=(code[5]|(unsigned)code[6]<<8)-0xc000u;
    unsigned next=(code[15]|(unsigned)code[16]<<8)-0xc000u;
    if(limit>=WRAM_SIZE||counter>=WRAM_SIZE||next>=WRAM_SIZE)return 0;
    int distance=(int)next-(int)counter;
    if(distance<-32||distance>31)return 0;
    *operand=limit|(counter<<13)|((uint32_t)(distance+32)<<26);
    return gb9288_native_counter_pair_dispatch[reg];
}
#endif
#ifdef GB_NATIVE_NIBBLE_READ
/* LD A,(HL); BIT b,r; JR Z/NZ over SWAP A; AND imm. Either arm reads the
 * same byte and leaves the flags from AND. Only the clocks and count differ. */
static uintptr_t gb9288_native_nibble_read(const uint8_t *code,unsigned available,uint32_t *operand){
    if(available<9||code[1]!=0xcb||(code[2]&0xc0)!=0x40||(code[2]&7)>=6||
       (code[3]&0xf7)!=0x20||code[4]!=2||code[5]!=0xcb||code[6]!=0x37||code[7]!=0xe6)return 0;
    unsigned bit=1u<<((code[2]>>3)&7),swap_on=code[3]==0x28?bit:0;
    *operand=bit|(swap_on<<8)|((unsigned)code[8]<<16);
    return gb9288_native_nibble_dispatch[code[2]&7];
}
#endif
#ifdef GB_NATIVE_BIT_READER
/* Recognize a counted, rotating bit reader. The refill arm is executable
 * as usual. Bind only the ordinary WRAM state that the other arm touches. */
static unsigned gb9288_native_bit_reader(const uint8_t *code,unsigned available,uint32_t *operand){
    if(available<19||code[3]!=0x3d||code[4]!=0x20)return 0;
    int target=6+(int8_t)code[5];
    if(target<6||(unsigned)target+13>available)return 0;
    const uint8_t *tail=code+target;
    if(tail[0]!=0xea||tail[1]!=code[1]||tail[2]!=code[2]||tail[3]!=0xfa||tail[6]!=0x07||
       tail[7]!=0xea||tail[8]!=tail[4]||tail[9]!=tail[5]||tail[10]!=0xe6||tail[12]!=0xc9)return 0;
    unsigned counter=(code[1]|(unsigned)code[2]<<8)-0xc000u;
    unsigned buffer=(tail[4]|(unsigned)tail[5]<<8)-0xc000u;
    unsigned mask=tail[11],bit=0;
    if(counter>=WRAM_SIZE||buffer>=WRAM_SIZE||counter==buffer||!mask||(mask&(mask-1)))return 0;
    while(mask>1){mask>>=1;bit++;}
    *operand=counter|(buffer<<13)|(bit<<26);
    return 1;
}
#ifdef GB_NATIVE_BIT_READER_CALL
static unsigned gb9288_native_bit_reader_call(unsigned target,uint32_t *operand){
    if(target>=0x4000)return 0;
    const uint8_t *page=read_map[target>>12];
    if(!page)return 0;
    const uint8_t *code=page+(target&4095);
    return code[0]==0xfa&&gb9288_native_bit_reader(code,256-(target&255),operand);
}
#endif
#endif
#ifdef GB_NATIVE_WRAM_CALLS
/* Both callees return after a sequence of ordinary RAM operations. Pack
 * their operands at the CALL site so a guarded native path can do both. */
#ifdef GB_NATIVE_SHIFT_OR_CALL
static unsigned gb9288_native_shift_or_call(const uint8_t *code,unsigned available,uint32_t *operand){
    /* The branches select no shift, two left shifts, a nibble swap, or
     * two right rotations before the same indirect read-modify-write. */
    static const uint8_t branches[]={
        0xa7,0x28,0x14,0xfe,0x02,0x38,0x08,0x28,0x0c,0xcb,0x0b,0xcb,
        0x0b,0x18,0x08,0xcb,0x23,0xcb,0x23,0x18,0x02,0xcb,0x33,0xfa
    };
    static const uint8_t tail[]={0x67,0x7e,0xb3,0x77,0xc9};
    if(available<39||code[0]!=0x5f||code[1]!=0xfa||code[30]!=0x6f||code[31]!=0xfa||
            memcmp(code+4,branches,sizeof(branches))||memcmp(code+34,tail,sizeof(tail)))return 0;
    unsigned mode=(code[2]|(unsigned)code[3]<<8)-0xc000u;
    unsigned low=(code[28]|(unsigned)code[29]<<8)-0xc000u;
    unsigned high=(code[32]|(unsigned)code[33]<<8)-0xc000u;
    if(mode>=WRAM_SIZE||low>=WRAM_SIZE-1||high!=low+1||!read_map[12]||
            (((uintptr_t)read_map[12]+low)&1))return 0;
    *operand=mode|(low<<13);
    return 1;
}
#endif

#ifdef GB_NATIVE_NIBBLE_TABLE_CALL
static unsigned gb9288_native_nibble_table_call(const uint8_t *code,unsigned available,uint32_t *operand){
    /* Halve A for the table index and save its parity in C. The mode and
     * one bit of E select a pointer, then parity selects the result nibble. */
    static const uint8_t index_code[]={0xcb,0x3f,0x0e,0,0x30,2,0x0e,1,0x6f,0xfa};
    static const uint8_t select_code[]={0xa7,0x28,4,0xcb,0x5b,0x18,2,0xcb,0x43,0x5d,0x20,9,0xfa};
    static const uint8_t lookup_code[]={0x67,0x7b,0x85,0x6f,0x30,1,0x24,0x7e,0xcb,0x41,
                                       0x20,2,0xcb,0x37,0xe6,15,0x5f,0xc9};
    if(available<58||memcmp(code,index_code,sizeof(index_code))||
            memcmp(code+12,select_code,sizeof(select_code))||code[27]!=0x6f||code[28]!=0xfa||
            code[31]!=0x18||code[32]!=7||code[33]!=0xfa||code[36]!=0x6f||code[37]!=0xfa||
            memcmp(code+40,lookup_code,sizeof(lookup_code)))return 0;
    unsigned mode=(code[10]|(unsigned)code[11]<<8)-0xc000u;
    unsigned first=(code[25]|(unsigned)code[26]<<8)-0xc000u;
    unsigned first_high=(code[29]|(unsigned)code[30]<<8)-0xc000u;
    unsigned second=(code[34]|(unsigned)code[35]<<8)-0xc000u;
    unsigned second_high=(code[38]|(unsigned)code[39]<<8)-0xc000u;
    if(mode>=WRAM_SIZE||first_high!=first+1||second_high!=second+1||
            (mode>>8)!=(first>>8)||(mode>>8)!=(second>>8)||
            !read_map[12]||(((uintptr_t)read_map[12]|first|second)&1))return 0;
    *operand=(mode&255)|((first&255)<<8)|((second&255)<<16)|((mode>>8)<<24);
    return 1;
}
#endif

static uintptr_t gb9288_native_wram_call(unsigned target,uint32_t *operand){
    if(target>=0x4000||!read_map[target>>12])return 0;
    const uint8_t *code=read_map[target>>12]+(target&4095);
    unsigned available=256-(target&255);
#ifdef GB_NATIVE_INDEXED_RECORD
    if(code[0]==0xc5){
        uintptr_t wrapper=gb9288_native_indexed_record(code,available,operand);
        if(wrapper){
            unsigned pair=wrapper==gb9288_native_indexed_record_dispatch[1];
            *operand|=(uint32_t)(target+9+2*pair)<<16;
            return gb9288_native_indexed_record_call_dispatch[pair];
        }
    }
#endif
#ifdef GB_NATIVE_SHIFT_OR_CALL
    if(code[0]==0x5f&&gb9288_native_shift_or_call(code,available,operand))
        return gb9288_native_shift_or_call_dispatch;
#endif
#ifdef GB_NATIVE_NIBBLE_TABLE_CALL
    if(code[0]==0xcb&&gb9288_native_nibble_table_call(code,available,operand))
        return gb9288_native_nibble_table_call_dispatch;
#endif
    if(available<12||code[0]!=0xfa)return 0;
    if(code[3]==0x6f&&code[4]==0xfa&&code[7]==0x67&&code[8]==0x7e&&
            code[9]>=0xb0&&code[9]<=0xb5&&code[10]==0x77&&code[11]==0xc9){
        unsigned low=(code[1]|(unsigned)code[2]<<8)-0xc000u;
        unsigned high=(code[5]|(unsigned)code[6]<<8)-0xc000u;
        if(low>=WRAM_SIZE-1||high!=low+1||!read_map[12]||
                (((uintptr_t)read_map[12]+low)&1))return 0;
        *operand=low;
        return gb9288_native_wram_or_call_dispatch[code[9]-0xb0];
    }
    /* Keep the three bytes on one page so the handler can use one stack
     * overlap check. The two counter stores must address different bytes. */
    if(available<22||code[21]!=0xc0||code[2]!=code[6]||code[6]!=code[16]||code[5]==code[15])return 0;
    if(!gb9288_native_counter_pair(code,available,operand))return 0;
    *operand=code[1]|(uint32_t)code[5]<<8|(uint32_t)code[15]<<16|(uint32_t)(code[2]-0xc0)<<24;
    return gb9288_native_counter_call_dispatch[(code[3]>>3)&7];
}
#endif
#ifdef GB_NATIVE_BIT_READER_CALL
static uintptr_t gb9288_native_call_handler(unsigned target,uint32_t *operand){
    if(gb9288_native_bit_reader_call(target,operand)){
#ifdef GB_NATIVE_BIT_READER_PAIR
        unsigned value=*operand,counter=value&8191,buffer=(value>>13)&8191;
        if(counter==buffer+1&&!(buffer&1)&&read_map[12]&&!((uintptr_t)read_map[12]&1)){
            *operand=buffer;
            return gb9288_native_bit_reader_pair_dispatch[value>>26];
        }
#endif
        return gb9288_native_bit_reader_call_dispatch;
    }
#ifdef GB_NATIVE_WRAM_CALLS
    return gb9288_native_wram_call(target,operand);
#else
    return 0;
#endif
}
#endif
#if defined(GB_ENABLE_SUPERINSTRUCTIONS) && !defined(GB_DISABLE_SUPERINSTRUCTIONS)
static inline unsigned gb9288_native_super_raw_operand(unsigned op,uint32_t value){
#ifdef GB_NATIVE_BIT_READER_CALL
    uint32_t packed;
    /* An independently decoded call can share the entry with this group. */
    return op!=0xcd||!gb9288_native_call_handler(value,&packed);
#else
    (void)op;(void)value;
    return 1;
#endif
}

static inline uint32_t gb9288_native_super_operand(struct gb_s *g,const uint8_t *code,unsigned available,unsigned *kind){
#if defined(GB_NATIVE_DEFERRED_DRAW) && defined(GB_ENABLE_MAPPED_SCROLL_WRITES)
    /* These mapped stores have their own draw barrier. */
    if(gb9288_native_scroll_store(code)){*kind=0;return 0;}
#endif
#if defined(GB_NATIVE_BIT_READER) || defined(GB_NATIVE_COUNTER_PAIR) || defined(GB_NATIVE_LOAD_WORD)
    uint32_t packed;
    /* The specialized entry uses a packed operand, including when this
     * combination is decoded before the entry itself. */
#ifdef GB_NATIVE_BIT_READER
    if(code[0]==0xfa&&gb9288_native_bit_reader(code,available,&packed)){*kind=0;return 0;}
#endif
#ifdef GB_NATIVE_COUNTER_PAIR
    if(code[0]==0xfa&&gb9288_native_counter_pair(code,available,&packed)){*kind=0;return 0;}
#endif
#ifdef GB_NATIVE_LOAD_WORD
    if(code[0]==0xfa&&gb9288_native_load_word(g,code,available,&packed)){*kind=0;return 0;}
#endif
#else
    (void)available;
#endif
    return gb9288_native_operand(g,code,kind);
}

static __attribute__((noinline)) unsigned gb9288_native_super_match_long(struct gb_s *g,
        const uint8_t *source,GbNativeDecoded *entries,unsigned second,unsigned limit,unsigned index){
    unsigned count=gb_native_super_count[index],position=second;
    unsigned positions[GB_NATIVE_SUPER_MAX_MEMBERS-1];
    uint32_t operands[GB_NATIVE_SUPER_MAX_MEMBERS-1];
    for(unsigned member=1;member<count;member++){
        unsigned op=member==1?gb_native_super_second[index]:gb_native_super_suffix[index][member-2];
        if(position>=limit||source[position]!=op)return 0;
        unsigned length=gb_native_lengths[op];
        if(position+length>limit)return 0;
        uint32_t value=length>1?source[position+1]:0;
        if(length==3)value|=(uint32_t)source[position+2]<<8;
        if(!gb9288_native_super_raw_operand(op,value))return 0;
        if(gb9288_native_pointer_op(op)){
            unsigned kind;
            value=gb9288_native_super_operand(g,source+position,limit-position,&kind);
            if(!kind)return 0;
        }
        positions[member-1]=position;operands[member-1]=value;
        position+=length;
    }
    for(unsigned member=0;member<count-1;member++){
        unsigned position=positions[member];
        if(gb_native_lengths[source[position]]>1)entries[position].immediate=operands[member];
    }
    return 1;
}

static __attribute__((noinline)) void gb9288_native_super_match(
        struct gb_s *g,const uint8_t *source,GbNativeDecoded *entries,
        unsigned start,unsigned limit,unsigned second,unsigned range){
    unsigned next=source[second],first=range&511,end=first+(range>>9);
    unsigned third=second+gb_native_lengths[next];
    for(unsigned i=first;i<end;i++){
        unsigned count=gb_native_super_count[i];
        if(count>=3&&(third>=limit||source[third]!=gb_native_super_suffix[i][0]))continue;
        if(count>3){
            if(!gb9288_native_super_match_long(g,source,entries,second,limit,i))continue;
            entries[start].handler=gb9288_native_super_dispatch[i];
            return;
        }
        uint32_t operand[2];unsigned member;
        for(member=0;member<count-1;member++){
            const uint8_t *code=source+(member?third:second);
            unsigned instruction=code[0];
            if(gb9288_native_pointer_op(instruction)){
                unsigned resolved;
                operand[member]=gb9288_native_super_operand(g,code,limit-(unsigned)(code-source),&resolved);
                if(!resolved)break;
            }else{
                unsigned length=gb_native_lengths[instruction];
                if((unsigned)(code-source)+length>limit)break;
                operand[member]=length>1?code[1]:0;
                if(length==3)operand[member]|=(uint32_t)code[2]<<8;
                if(!gb9288_native_super_raw_operand(instruction,operand[member]))break;
            }
        }
        if(member!=count-1)continue;
        if(gb_native_lengths[next]>1)entries[second].immediate=operand[0];
        if(count==3&&gb_native_lengths[source[third]]>1)entries[third].immediate=operand[1];
        entries[start].handler=gb9288_native_super_dispatch[i];
        return;
    }
}

static inline __attribute__((always_inline)) unsigned gb9288_native_super_range(unsigned op,unsigned next){
    unsigned group=gb_native_super_groups[op][next>>4];
    return gb_native_super_pairs[group][next&15];
}

static inline __attribute__((always_inline)) void gb9288_native_super_try(
        struct gb_s *g,const uint8_t *source,GbNativeDecoded *entries,
        unsigned start,unsigned limit,unsigned op,unsigned length){
    unsigned second=start+length;
    if(second>=limit)return;
    unsigned range=gb9288_native_super_range(op,source[second]);
    if(range)gb9288_native_super_match(g,source,entries,start,limit,second,range);
}
#endif
#ifdef GB_ENABLE_IO_CHAINS
static void gb9288_native_io_chain(struct gb_s *g,const uint8_t *source,GbNativeDecoded *entries,unsigned start,unsigned limit){
    unsigned count=0,j;
    while(count<32&&start+count*2+1<limit&&source[start+count*2]==0xf0&&gb_native_fast_io(source[start+count*2+1]))count++;
    if(count<3)return;
    for(j=0;j<count;j++){
        unsigned position=start+j*2;entries[position].immediate=(uint32_t)(uintptr_t)(g->hram_io+source[position+1]);
        entries[position].handler=gb9288_native_io_dispatch[count-j];
    }
}
#endif
static uintptr_t gb9288_native_loop_handler(const uint8_t *code,unsigned pc){
    unsigned op=code[0],offset=pc&4095,nops,i;int displacement;
    if((op==0x0b||op==0x1b||op==0x2b)&&offset>=8&&offset<=4090){
        unsigned pair=op>>4;
        if(code[1]!=0x78+pair*2||code[2]!=0xb1+pair*2||code[3]!=0x20)return 0;
        displacement=(int8_t)code[4];if(displacement>-5||displacement<-13)return 0;
        nops=(unsigned)(-displacement-5);for(i=1;i<=nops;i++)if(code[-(int)i])return 0;
        return gb9288_native_delay16_dispatch[nops*3+pair];
    }
    if((op&0xc7)==5&&op!=0x35&&offset<=4093&&code[1]==0x20&&code[2]==0xfd)return gb9288_native_delay8_dispatch[(op>>3)&7];
    return 0;
}
static inline unsigned gb9288_native_switch_bank(const struct gb_s *g){
    unsigned bank=g->selected_rom_bank;
    if(g->mbc==1&&g->cart_mode_select)bank&=31;
    return bank;
}

static inline unsigned gb9288_native_decode_index(unsigned pc,unsigned bank){
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    if(pc>=0x4000&&bank==gb_native_prime_bank)
        return GB_NATIVE_DECODE_PAGES+(pc>>8)-64;
#endif
    unsigned index=((pc>>8)+bank*17)&gb_native_decode_mask;
#ifdef GB_NATIVE_FIXED_DECODE_PAGES
    /* Leave one slot per fixed ROM page. The allocation fallback still
     * uses the shared single entry and never publishes a fixed pointer. */
    if(pc>=0x4000&&gb_native_decode_mask&&index<64)index+=64;
#endif
    return index;
}

#if defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_LAZY_DECODE)
#ifdef GB_ENABLE_NATIVE_DECODE_PAGE_FILL
typedef char GbNativeDecodeEntryBytes[sizeof(GbNativeDecoded)==8?1:-1];
#endif
static inline __attribute__((always_inline)) void gb9288_native_init_decode_page(GbNativeDecoded *page){
#ifdef GB_ENABLE_NATIVE_DECODE_PAGE_FILL
    GbNativeDecoded *cursor=page;
    unsigned groups=256/16;
    /* Walk the handler words at their eight-byte stride. Each lazy entry
     * acquires its operand when decoding installs the actual handler. */
    __asm__ volatile(
        "1:\n\t"
        ".rept 16\n\t"
        "ld.w [%[cursor]], %[handler]\n\t"
        "add %[cursor], 8\n\t"
        ".endr\n\t"
        "sub %[groups], 1\n\t"
        "jrne 1b"
        : [cursor] "+&r"(cursor), [groups] "+&r"(groups)
        : [handler] "r"(gb9288_native_lazy_dispatch)
        : "cc", "memory");
    for(unsigned i=256;i<GB_NATIVE_DECODE_ENTRIES;i++)
        page[i].handler=gb9288_native_lazy_dispatch;
#else
    for(unsigned i=0;i<GB_NATIVE_DECODE_ENTRIES;i++)page[i].handler=gb9288_native_lazy_dispatch;
#endif
}
#endif

#if defined(PEANUT_GB_FAST_LOOPS) || defined(GB_ENABLE_NEAR_JUMPS)
static inline __attribute__((always_inline)) void gb9288_native_decode_branch(
        GbNativeDecoded *entry,const uint8_t *code,unsigned op,unsigned page,unsigned offset,unsigned near){
#ifdef PEANUT_GB_FAST_LOOPS
    unsigned within_mapping=(page&4095)+offset;
    if((op&0xe7)==0x20&&within_mapping<4095&&gb9288_ly_poll_branch(code,within_mapping)){
        entry->handler=gb9288_native_dispatch[0xd3];
        return;
    }
#endif
#ifdef GB_ENABLE_NEAR_JUMPS
    if(near){
        int delta=op<0x40?(int)(int8_t)code[1]+2:(int)entry->immediate-(int)(page+offset);
        if((unsigned)((int)offset+delta)<256){
            entry->handler=gb9288_native_near_dispatch[near-1];
#ifdef GB_NATIVE_CURSOR_PC
            delta*=(int)sizeof(GbNativeDecoded);
#endif
            entry->immediate=(uint32_t)delta;
        }
    }
#else
    (void)near;
#endif
}
#endif

#ifdef GB_NATIVE_STRIDED_TILE_COPY
enum { GB_NATIVE_STRIDED_TILE_BYTES=21 };
static inline unsigned gb9288_native_strided_tile_shape(const uint8_t *code){
    /* PUSH BC; copy four bytes from DE to HL; load a row stride in BC;
     * ADD HL,BC; POP BC; DEC C; JR NZ back to the PUSH. */
    static const uint8_t prefix[]={0xc5,0x1a,0x22,0x13,0x1a,0x22,0x13,0x1a,0x22,0x13,0x1a,0x77,0x13,0x01};
    static const uint8_t suffix[]={0x09,0xc1,0x0d,0x20,(uint8_t)-GB_NATIVE_STRIDED_TILE_BYTES};
    return code[1]==0x1a&&code[2]==0x22&&
           !memcmp(code,prefix,sizeof(prefix))&&!memcmp(code+16,suffix,sizeof(suffix));
}
#endif

static void gb9288_native_decode_at(GbNativeCpuRequest *request,unsigned pc,
        const uint8_t *mapped_page,unsigned selected_bank){
    struct gb_s *g=request->g;unsigned bank,index,tag,i,length;const uint8_t *source;
    request->page=~0u;request->decoded=NULL;
    if(pc>=0x8000||!mapped_page)return;
#ifndef GB_NATIVE_CORE_TEST
    if(!gb_native_decode_tried){
        void *memory=NULL;unsigned pages=GB_NATIVE_DECODE_PAGES;gb_native_decode_tried=1;
        if(tpDL_CRTLTable&&tpDL_CRTLTable->CRTL_malloc&&tpDL_CRTLTable->CRTL_free){
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
            /* If the extra bank does not fit, retry the ordinary cache
             * at its full size before reducing the allocation. */
            if(preloaded_bytes>=2*GB_NATIVE_FIXED_ROM_BYTES){
                memory=tpDL_CRTLTable->CRTL_malloc((pages+GB_NATIVE_SWITCH_DECODE_PAGES)*sizeof(*gb_native_decoded));
                if(memory&&memory!=(void *)(intptr_t)-1)gb_native_prime_storage=1;
                else memory=NULL;
            }
#endif
            while(!memory&&pages>=128){
                memory=tpDL_CRTLTable->CRTL_malloc(pages*sizeof(*gb_native_decoded));
                if(memory&&memory!=(void *)(intptr_t)-1)break;
                memory=NULL;pages/=2;
            }
        }
        if(memory){gb_native_decoded=memory;gb_native_decode_mask=pages-1;}
    }
#endif
#ifdef GB_NATIVE_MAPPED_DECODE
    request->switch_bank=selected_bank;
    request->decode_mask=gb_native_decode_mask;
    request->decode_pool=gb_native_decoded[0];
#endif
    bank=pc<0x4000?0:selected_bank;
    tag=1+(bank<<7)+(pc>>8);index=gb9288_native_decode_index(pc,bank);
#ifdef GB_NATIVE_PINNED_BANKS
    /* Only the resident ROM prefix can publish a banked page shortcut. */
    unsigned pinned=pc>=0x4000&&gb_native_decode_mask&&bank<GB_NATIVE_PINNED_BANK_COUNT&&
        preloaded_rom&&bank<preloaded_bytes/16384&&
        mapped_page==preloaded_rom+bank*16384+(pc&0x3000);
    if(pinned&&index<=gb_native_decode_mask&&gb_native_decoded_tags[index]!=tag&&gb_native_decoded_tags[index]){
        /* Keep a colliding page in the other half when its slot is free.
         * The fixed and separately primed ROM pages keep their own slots. */
        unsigned alternate=index^((gb_native_decode_mask+1)>>1);
        if(alternate>=GB_NATIVE_BANK_PAGE_COUNT&&
                (!gb_native_decoded_tags[alternate]||gb_native_decoded_tags[alternate]==tag))index=alternate;
    }
#endif
    unsigned mapped_offset=pc&0xf00,limit=(pc&0x3f00)==0x3f00?253:256;
    GbNativeDecoded *page=gb_native_decoded[index];
    source=mapped_page+mapped_offset;
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    request->prime_bank=gb_native_prime_bank;
    /* Count work that will actually decode bytes. Cache hits on slice and
     * event boundaries do not make a bank a better candidate. */
    if(gb_native_prime_bank==(unsigned)-1&&pc>=0x4000&&gb_native_prime_storage&&
            bank<GB_NATIVE_SWITCH_PRIME_BANKS&&bank<preloaded_bytes/GB_NATIVE_FIXED_ROM_BYTES&&
            (gb_native_decoded_tags[index]!=tag||
             page[pc&255].handler==gb9288_native_lazy_dispatch)){
        if(gb_native_switch_decode_work[bank]!=65535)
            gb_native_switch_decode_work[bank]++;
        if(gb_native_switch_decode_work[bank]>gb_native_switch_decode_work[gb_native_prime_candidate])
            gb_native_prime_candidate=bank;
    }
#endif
    if(gb_native_decoded_tags[index]!=tag){
#ifdef GB_NATIVE_PINNED_BANKS
        /* A primed page can supersede a hashed slot for the same ROM page.
         * Clear its shortcut only when this slot still owns it. */
        unsigned old=gb_native_decoded_tags[index]-1;
        unsigned old_bank=old>>7,old_page=old&127;
        if(old_bank<GB_NATIVE_PINNED_BANK_COUNT&&old_page>=GB_NATIVE_BANK_PAGE_COUNT){
            const GbNativeDecoded **hint=gb_native_banked_pages+old_bank*GB_NATIVE_BANK_PAGE_COUNT+old_page;
            if(*hint==page)*hint=NULL;
        }
#endif
        gb_native_decode_misses++;
#if defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_LAZY_DECODE)
        /* Lazy entries do not use the operand until the opcode is decoded. */
        gb9288_native_init_decode_page(page);
#else
#ifdef GB_ENABLE_FAST_FETCH
        for(i=256;i<GB_NATIVE_DECODE_ENTRIES;i++)page[i].handler=gb9288_native_lazy_dispatch;
#endif
#ifdef GB_ENABLE_LAZY_DECODE
        for(i=0;i<256;i++){page[i].handler=gb9288_native_lazy_dispatch;page[i].immediate=0;}
#endif
#endif
#ifdef GB_ENABLE_LAZY_DECODE
        gb_native_decoded_tags[index]=tag;
    }else gb_native_decode_hits++;
    {unsigned left=16;
#ifdef GB_ENABLE_NATIVE_BLOCKS
        unsigned start=pc&255,compile=page[start].handler==gb9288_native_lazy_dispatch;
#endif
        for(i=pc&255;i<256&&left--&&page[i].handler==gb9288_native_lazy_dispatch;i+=length){
#else
        for(i=0;i<256;i++){
#endif
            GbNativeDecoded *entry=page+i;
            unsigned op=source[i];
#ifdef GB_ENABLE_NATIVE_PLAIN_DECODE
            unsigned classification=gb_native_decode_class[op];
            length=classification>>GB_DECODE_LENGTH_SHIFT;
#else
            length=gb_native_lengths[op];
#endif
            if(i>=limit){entry->handler=gb9288_native_dispatch[0xd3];entry->immediate=0;}
            else{
#ifdef GB_NATIVE_REPEAT_LOOP
                if((op==0x18||(op&0xe7)==0x20)&&i+1<limit&&preloaded_rom&&preloaded_bytes>=rom_size&&
                        gb_repeat_candidate(source+i,i)){
                    unsigned near=gb_native_near_indices[op];
                    entry->immediate=source[i+1];
                    gb9288_native_decode_branch(entry,source+i,op,pc&0xff00,i,near);
                    if(entry->handler==gb9288_native_near_dispatch[near-1]){
                        entry->handler=gb9288_native_repeat_dispatch[near-1];
                        goto decoded_instruction;
                    }
                }
#endif
                unsigned kind=0;
#ifdef GB_NATIVE_STAT_WAIT
                if(op==0xf0&&i+6<=limit&&source[i+1]==IO_STAT&&source[i+2]==0xe6&&
                        source[i+3]==2&&source[i+4]==0x20&&source[i+5]==0xfa){
                    entry->handler=gb9288_native_stat_wait_dispatch;
                    entry->immediate=IO_STAT;
                    gb_native_stat_wait_seen=1;
                    goto decoded_instruction;
                }
#endif
#ifdef GB_NATIVE_VRAM_COPY_LOOP
                static const uint8_t copy_loop[]={0x0a,0x22,0x03,0x1b,0x7a,0xb3,0x20};
                if(op==0x0a&&i+8<=limit&&!memcmp(source+i,copy_loop,sizeof(copy_loop))){
                    entry->handler=gb9288_native_vram_copy_dispatch;
                    entry->immediate=(uint16_t)((pc&0xff00u)+i+8+(int8_t)source[i+7]);
                    goto decoded_instruction;
                }
#endif
#ifdef GB_NATIVE_STACK_ACCESS
                if(op==0xf5&&i+2<=limit&&source[i+1]==0x33){
                    entry->handler=gb9288_native_push_byte_dispatch[0];
                    goto decoded_instruction;
                }
                if((op==0xf8||op==0x21)&&i+length+3<=limit&&
                        source[i+length]==0x7e&&source[i+length+1]==0xf5&&source[i+length+2]==0x33){
                    unsigned operand=source[i+1];
                    if(op==0x21)operand|=(unsigned)source[i+2]<<8;
                    if(op==0xf8||(operand>=0xc000&&operand<0xe000)){
                        entry->handler=gb9288_native_push_byte_dispatch[op==0xf8?1:2];
                        entry->immediate=operand;
                        goto decoded_instruction;
                    }
                }
#endif
#ifdef GB_NATIVE_INDEXED_RECORD
                if(op==0xc5){
                    uintptr_t record=gb9288_native_indexed_record(source+i,limit-i,&entry->immediate);
                    if(record){
                        entry->handler=record;
                        goto decoded_instruction;
                    }
                }
#endif
#ifdef GB_NATIVE_STACK_ACCESS
                if(op==0xf8){
                    uintptr_t access=gb9288_native_stack_access(source+i,limit-i);
                    if(access){
                        entry->handler=access;
                        entry->immediate=source[i+1];
                        goto decoded_instruction;
                    }
                }
#endif
#ifdef GB_NATIVE_STRIDED_TILE_COPY
                if(op==0xc5&&i+GB_NATIVE_STRIDED_TILE_BYTES<=limit&&gb9288_native_strided_tile_shape(source+i)){
                    entry->handler=gb9288_native_strided_tile_dispatch;
                    entry->immediate=3+((unsigned)source[i+14]|(unsigned)source[i+15]<<8);
                    break;
                }
#endif
#ifdef GB_NATIVE_MBC3_BANK
                if((op==0xf0||op==0xf1)&&pc<0x4000&&!is_demo&&g->mbc==3&&!g->cart_is_mbc3O){
                    const uint8_t *code=source+i;
                    if(op==0xf0&&i+13<=limit&&code[1]>=0x80&&code[1]!=0xff&&code[2]==0xf5&&
                            code[3]==0x3e&&code[4]>0&&code[4]<0x80&&!(code[4]&~g->num_rom_banks_mask)&&
                            code[5]==0xe0&&code[6]==code[1]&&code[7]==0xea&&(code[9]&0xe0)==0x20&&
                            code[10]==0xcd&&(code[12]&0xc0)==0x40){
                        entry->handler=gb9288_native_mbc3_wrapper_dispatch[0];
                        entry->immediate=code[1]|(uint32_t)code[4]<<8|(uint32_t)code[11]<<16|(uint32_t)code[12]<<24;
                        goto decoded_instruction;
                    }
                    if(op==0xf1&&i+7<=limit&&code[1]==0xe0&&code[2]>=0x80&&code[2]!=0xff&&
                            code[3]==0xea&&(code[5]&0xe0)==0x20&&code[6]==0xc9){
                        entry->handler=gb9288_native_mbc3_wrapper_dispatch[1];
                        entry->immediate=code[2]|(uint32_t)g->num_rom_banks_mask<<8;
                        goto decoded_instruction;
                    }
                }
#endif
#ifdef GB_ENABLE_NATIVE_PLAIN_DECODE
                if(!(classification&GB_DECODE_SPECIAL)){
                    entry->handler=GB_NATIVE_OPCODE_DISPATCH[op];
                    if(length>1){
                        entry->immediate=source[i+1];
                        if(length==3)entry->immediate|=(uint32_t)source[i+2]<<8;
                    }
#if defined(GB_ENABLE_SUPERINSTRUCTIONS) && !defined(GB_DISABLE_SUPERINSTRUCTIONS)
                    if(classification&GB_DECODE_COMBINED)gb9288_native_super_try(g,source,page,i,limit,op,length);
#endif
                    goto decoded_instruction;
                }
#endif
#ifdef GB_NATIVE_CB_ARITHMETIC
                if(op==0xcb&&i+6<=limit&&source[i+1]==0x37&&source[i+2]==0xe6&&source[i+4]==0xfe){
                    entry->handler=gb9288_native_nibble_compare_dispatch;
                    entry->immediate=source[i+3]|(uint32_t)source[i+5]<<8;
                    goto decoded_instruction;
                }
                if(op==0xcb&&i+9<=limit&&source[i+1]==0x27&&source[i+2]==0xcb&&source[i+3]==0x27&&
                        source[i+4]==0x4f&&source[i+5]==0xcb&&source[i+6]==0x27&&source[i+7]==0x81&&source[i+8]==0x80){
                    entry->handler=gb9288_native_shift_add_dispatch;
                    entry->immediate=0;
                    goto decoded_instruction;
                }
#endif
#ifdef GB_NATIVE_SHORT_SPECIAL_DECODE
                if(op==0xcb){
                    entry->immediate=source[i+1];
                    entry->handler=GB_NATIVE_CB_DISPATCH[entry->immediate];
                    goto decoded_instruction;
                }
#ifdef GB_ENABLE_NEAR_JUMPS
                unsigned near=gb_native_near_indices[op];
                if(near&&!(classification&GB_DECODE_COMBINED)){
                    entry->handler=GB_NATIVE_OPCODE_DISPATCH[op];
                    entry->immediate=source[i+1];
                    if(length==3)entry->immediate|=(uint32_t)source[i+2]<<8;
                    gb9288_native_decode_branch(entry,source+i,op,pc&0xff00,i,near);
                    goto decoded_instruction;
                }
#endif
#endif
#ifdef GB_ENABLE_SLIM_DECODE
                if(gb9288_native_pointer_op(op)){
                    entry->immediate=gb9288_native_operand(g,source+i,&kind);
                }else{
                    entry->immediate=length>1?source[i+1]:0;
                    if(length==3)entry->immediate|=(uint32_t)source[i+2]<<8;
                }
#else
                entry->immediate=gb9288_native_operand(g,source+i,&kind);
#endif
                entry->handler=kind?GB_NATIVE_POINTER_DISPATCH[kind-1]:GB_NATIVE_OPCODE_DISPATCH[op];
#ifdef GB_NATIVE_JOYPAD
                if(!kind&&((op==0xe0&&source[i+1]==IO_JOYP)||(op==0xea&&entry->immediate==0xff00u))){
                    unsigned first=i+length,end=first;
                    while(end+2<=limit&&end-first<20&&source[end]==0xf0&&source[end+1]==IO_JOYP)end+=2;
                    entry->handler=gb9288_native_joypad_dispatch[op==0xea];
                    if(end-first>=12)entry->handler=gb9288_native_joypad_read_dispatch[2*(end-first==20)+(op==0xea)];
                    entry->immediate=(uint32_t)(uintptr_t)&g->direct.joypad;
                }
#endif
#if defined(GB_NATIVE_DEFERRED_DRAW) && defined(GB_ENABLE_MAPPED_SCROLL_WRITES)
                if(kind&&gb9288_native_scroll_store(source+i))
                    entry->handler=gb9288_native_scroll_dispatch[op==0xea];
#endif
#ifndef GB_NATIVE_SHORT_SPECIAL_DECODE
                if(op==0xcb)entry->handler=GB_NATIVE_CB_DISPATCH[source[i+1]];
#endif
#ifdef GB_NATIVE_LOAD_WORD
                if(op==0xfa&&kind==3){
                    uintptr_t load=gb9288_native_load_word(g,source+i,limit-i,&entry->immediate);
                    if(load)entry->handler=load;
                }
#endif
#ifdef GB_NATIVE_RAM_OR
                if(op==0x7e&&i+2<limit&&
                   source[i+1]>=0xb0&&source[i+1]<=0xb5&&source[i+2]==0x77)
                    entry->handler=gb9288_native_ram_or_dispatch[source[i+1]-0xb0];
#endif
#ifdef GB_NATIVE_COUNTER_PAIR
                if(op==0xfa&&kind==3){
                    uintptr_t pair=gb9288_native_counter_pair(source+i,limit-i,&entry->immediate);
                    if(pair)entry->handler=pair;
                }
#endif
#ifdef GB_NATIVE_NIBBLE_READ
                if(op==0x7e){
                    uintptr_t nibble=gb9288_native_nibble_read(source+i,limit-i,&entry->immediate);
                    if(nibble)entry->handler=nibble;
                }
#endif
#ifdef GB_NATIVE_BIT_READER
                if(op==0xfa&&kind==3&&gb9288_native_bit_reader(source+i,limit-i,&entry->immediate))
                    entry->handler=gb9288_native_bit_reader_dispatch;
#ifdef GB_NATIVE_BIT_READER_CALL
                if(op==0xcd&&mapped_offset+i<=4093){
                    uint32_t packed;
                    uintptr_t call=gb9288_native_call_handler(entry->immediate,&packed);
                    if(call){
#ifdef GB_NATIVE_BIT_READER_TWICE
                        if(i+7<=limit){
                            unsigned copy=source[i+3];
                            if((copy&0xc7)==0x47&&copy<0x70&&source[i+4]==0xcd&&
                                    source[i+5]==source[i+1]&&source[i+6]==source[i+2])
                                for(unsigned bit=0;bit<8;bit++)
                                    if(call==gb9288_native_bit_reader_pair_dispatch[bit]){
                                        call=gb9288_native_bit_reader_twice_dispatch[((copy>>3)&7)*8+bit];
                                        break;
                                    }
                        }
#endif
                        entry->handler=call;entry->immediate=packed;
                    }
                }
#endif
#endif
#ifdef GB_NATIVE_SHIFT_SUBTRACT
                if(op==0xea&&kind==4&&i+32<=limit&&source[i+3]==0xcb&&source[i+4]==0x15&&
                        gb9288_native_shift_subtract(source+i))
                    entry->handler=gb9288_native_shift_subtract_dispatch;
#endif
#ifdef GB_NATIVE_WRAM_ADD_STORE
                if(op==0xfa&&kind==3&&i+5<=limit&&(source[i+2]&0xe0)==0xc0&&
                        source[i+3]==0x86&&source[i+4]==0x22&&entry->handler==GB_NATIVE_POINTER_DISPATCH[2])
                    entry->handler=gb9288_native_wram_add_store_dispatch;
#endif
#ifdef GB_NATIVE_IO_ADDS_COPY
                if(op==0xf0&&kind==1&&i+15<=limit&&gb9288_native_io_adds_copy(source+i)){
                    page[i+2].immediate=source[i+3];
                    page[i+7].immediate=(uint32_t)(uintptr_t)(g->hram_io+source[i+8]);
                    page[i+9].immediate=source[i+10];
                    entry->handler=gb9288_native_io_adds_copy_dispatch;
                }
#endif
#ifdef GB_NATIVE_MBC3_BANK
                /* A fixed-bank instruction stays in its decoded ROM after
                 * changing the switched bank. Uncached banks go through C. */
                if(op==0xea&&!kind&&pc<0x4000&&(entry->immediate&0xe000)==0x2000&&
                   g->mbc==3&&!g->cart_is_mbc3O&&!is_demo){
                    entry->handler=gb9288_native_mbc3_bank_dispatch;
                    entry->immediate=g->num_rom_banks_mask;
                }
#endif
#ifdef GB_ENABLE_NEAR_JUMPS
#ifndef GB_NATIVE_SHORT_SPECIAL_DECODE
                unsigned near=gb_native_near_indices[op];
#endif
                gb9288_native_decode_branch(entry,source+i,op,pc&0xff00,i,near);
#elif defined(PEANUT_GB_FAST_LOOPS)
                gb9288_native_decode_branch(entry,source+i,op,pc&0xff00,i,0);
#endif
#ifdef GB_ENABLE_IO_CHAINS
                if(op==0xf0&&kind==1)gb9288_native_io_chain(g,source,page,i,limit);
#endif
#if defined(GB_ENABLE_NATIVE_VRAM) && defined(PEANUT_GB_FAST_LOOPS)
                /* Preserve the existing bulk-fill accelerator at its store. */
                if(op==0x22&&(((pc&0xff00)+i)&4095)>=1&&(((pc&0xff00)+i)&4095)<=4087&&
                   gb9288_fill_register_loop(source+i))entry->handler=gb9288_native_dispatch[0xd3];
#endif
#ifdef GB_ENABLE_NATIVE_LOOPS
                /* The immediate-fill loop also has a native WRAM store.
                 * Return to its whole-loop accelerator at that store rather
                 * than interpreting the six instructions for every byte. */
#ifdef PEANUT_GB_FAST_LOOPS
                if(op==0x36&&(((pc&0xff00)+i)&4095)>=1&&(((pc&0xff00)+i)&4095)<=4087&&
                        source[i+2]==0x23&&source[i+3]==0x0b&&gb9288_fill_counter_pair(source+i+4)&&source[i+6]==0x20&&source[i+7]==0xf8)
                    entry->handler=gb9288_native_dispatch[0xd3];
#endif
#ifdef GB_ENABLE_SLIM_DECODE
                if((op&0xcf)==0x0b||(op&0xc7)==5)
#endif
                {uintptr_t loop=gb9288_native_loop_handler(source+i,(pc&0xff00)+i);if(loop)entry->handler=loop;}
#else
                if(op==0x0b||op==0x1b||op==0x2b)entry->handler=gb9288_native_dispatch[0xd3];
#endif
#ifdef PEANUT_GB_BULK_TRANSFERS
                /* The portable loop proves the current memory and event bounds. */
                if(op==0x1a||op==0x22||op==0x2a||op==0xbd||op==0xd1){
                    unsigned bytes=4096-(((pc&0xff00)+i)&4095);
                    unsigned bulk=gb9288_bulk_kind(source+i,bytes);
#ifdef GB_NATIVE_STACK_ROWS
                    if(bulk==GB_BULK_STACK_ROWS&&i<=251){
                        entry->handler=gb9288_native_stack_rows_dispatch;
#ifdef GB_NATIVE_STACK_ROW_PAIRS
                        if(i+10<=limit&&!memcmp(source+i,source+i+5,5))
                            entry->handler=gb9288_native_stack_row_pairs_dispatch;
#endif
                        bulk=0;
                    }
#endif
#ifdef GB_DISABLE_BULK_STACK_ROWS
                    if(bulk==GB_BULK_STACK_ROWS)bulk=0;
#endif
#ifdef GB_NATIVE_STRIDE_FILL
                    if(bulk==GB_BULK_STRIDE&&i+6<=limit){
                        entry->handler=gb9288_native_stride_fill_dispatch;
                        bulk=0;
                    }
#endif
                    if(bulk)entry->handler=gb9288_native_dispatch[0xd3];
                }
#endif
#ifdef GB_NATIVE_TABLE_SCAN
                /* Search a byte-pair table with a sentinel on the first byte
                 * and a register key. Either exit uses the ordinary opcodes. */
                if(op==0x2a&&i+9<=limit&&source[i+1]==0xfe&&source[i+3]==0x28&&
                        (source[i+5]&0xfc)==0xb8&&source[i+6]==0x2a&&
                        source[i+7]==0x20&&source[i+8]==(uint8_t)-9){
                    entry->handler=gb9288_native_table_scan_dispatch[source[i+5]&3];
                    entry->immediate=source[i+2];
                }
#endif
#if defined(GB_ENABLE_SUPERINSTRUCTIONS) && !defined(GB_DISABLE_SUPERINSTRUCTIONS)
                if(
#ifdef GB_ENABLE_NATIVE_PLAIN_DECODE
                    (classification&GB_DECODE_COMBINED)&&
#endif
                    entry->handler==(kind?GB_NATIVE_POINTER_DISPATCH[kind-1]:GB_NATIVE_OPCODE_DISPATCH[op])&&
                    (kind||!gb9288_native_pointer_op(op)))
                    gb9288_native_super_try(g,source,page,i,limit,op,length);
#endif
#ifdef GB_ENABLE_NATIVE_PLAIN_DECODE
                decoded_instruction:;
#endif
#ifdef GB_ENABLE_BLOCK_DECODE
#ifdef GB_ENABLE_NATIVE_PLAIN_DECODE
                if(classification&GB_DECODE_BLOCK_END)break;
#else
                if(!gb9288_native_supported[op]||gb_native_flow_end[op])break;
#endif
#endif
            }
        }
#ifdef GB_ENABLE_LAZY_DECODE
#ifdef GB_ENABLE_NATIVE_BLOCKS
        if(compile)gb9288_block_install(source,page,start,limit,tag);
#endif
    }
#else
        gb_native_decoded_tags[index]=tag;
    }else gb_native_decode_hits++;
#endif
    request->page=pc>>8;request->decoded=page;
#ifndef GB_NATIVE_MAPPED_DECODE
    request->mapped_bank=bank;
#endif
#ifdef GB_NATIVE_PINNED_BANKS
    if(pinned)gb_native_banked_pages[bank*GB_NATIVE_BANK_PAGE_COUNT+(pc>>8)]=page;
#endif
#ifdef GB_NATIVE_FIXED_DECODE_PAGES
    if(pc<0x4000&&gb_native_decode_mask){
        uintptr_t pointer=(uintptr_t)request->decoded;
#ifdef GB_NATIVE_PINNED_DECODE_PAGES
        /* ROM preloading pins bank zero through the life of this decode
         * cache. The low bit permits eliding the repeated ROM page check. */
        if(preloaded_rom&&preloaded_bytes>=16384&&bank_map[0]==preloaded_rom&&
           mapped_page==preloaded_rom+((pc>>12)*4096)&&
           (!g->gb_bootrom_read||g->hram_io[IO_BOOT]))pointer|=1u;
#endif
        gb_native_fixed_pages[pc>>8]=pointer;
    }
#endif
}

static __attribute__((noinline)) void gb9288_native_decode(GbNativeCpuRequest *request){
    unsigned pc=request->g->cpu_reg.pc.reg;
    unsigned bank=gb9288_native_switch_bank(request->g);
#if defined(GB_NATIVE_PINNED_DECODE_PAGES) && defined(GB_NATIVE_MAPPED_DECODE)
    /* On slice entry and after a bridge, an already decoded, resident ROM
     * page can reuse the same pinned hint used by the assembly dispatcher. */
    unsigned page=pc>>8;
    const GbNativeDecoded *decoded=NULL;
    if(pc<0x4000){
        uintptr_t hint=gb_native_fixed_pages[page];
        if(hint&1u)decoded=(const GbNativeDecoded *)(hint&~(uintptr_t)1);
    }
#ifdef GB_NATIVE_PINNED_BANKS
    else if(pc<0x8000&&bank<GB_NATIVE_PINNED_BANK_COUNT)
        decoded=gb_native_banked_pages[bank*GB_NATIVE_BANK_PAGE_COUNT+page];
#endif
    if(decoded&&decoded[pc&255].handler!=gb9288_native_lazy_dispatch){
        request->page=page;
        request->decoded=decoded;
        request->switch_bank=bank;
        request->decode_mask=gb_native_decode_mask;
        request->decode_pool=gb_native_decoded[0];
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
        request->prime_bank=gb_native_prime_bank;
#endif
        gb_native_decode_hits++;
        return;
    }
#endif
    gb9288_native_decode_at(request,pc,read_map[pc>>12],bank);
}

#ifdef GB_NATIVE_IDLE_DECODE
static inline unsigned gb9288_native_prime_limit(void){
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    if(gb_native_prime_address>=GB_NATIVE_FIXED_ROM_BYTES){
        unsigned bank=gb_native_prime_candidate;
        if(gb_native_prime_storage&&gb_native_switch_decode_work[bank]>=GB_NATIVE_SWITCH_PRIME_MIN_WORK&&
                bank<preloaded_bytes/GB_NATIVE_FIXED_ROM_BYTES&&
                bank_map[bank]==preloaded_rom+bank*GB_NATIVE_FIXED_ROM_BYTES)
            return GB_NATIVE_SWITCH_PRIME_END;
    }
#endif
    return GB_NATIVE_FIXED_ROM_BYTES;
}

static inline int gb9288_native_prime_available(void){
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    if(gb_native_prime_address>=GB_NATIVE_SWITCH_PRIME_END)return 0;
#else
    if(gb_native_prime_address>=GB_NATIVE_FIXED_ROM_BYTES)return 0;
#endif
    if(!gb_native_decode_mask||!preloaded_rom||preloaded_bytes<GB_NATIVE_FIXED_ROM_BYTES||
            gb_native_prime_address>=gb9288_native_prime_limit()||bank_map[0]!=preloaded_rom||
            (gb.gb_bootrom_read&&!gb.hram_io[IO_BOOT]))return 0;
    for(unsigned page=0;page<4;page++)
        if(read_map[page]!=preloaded_rom+page*4096)return 0;
    return 1;
}

/* A caller with an idle time budget can check its clock after each decode
 * request. The pinned pages belong to this ROM until the CPU cache resets. */
static __attribute__((noinline)) unsigned gb9288_native_prime(unsigned addresses){
    unsigned start=gb_native_prime_address,limit=gb9288_native_prime_limit(),bank=0,slot_offset=0;
    if(!addresses||start>=limit)return 0;
#ifdef GB_NATIVE_IDLE_SWITCH_DECODE
    if(start>=GB_NATIVE_FIXED_ROM_BYTES){
        bank=gb_native_prime_bank=gb_native_prime_candidate;
        slot_offset=GB_NATIVE_DECODE_PAGES-64;
    }
#endif
    const uint8_t *rom=preloaded_rom+bank*GB_NATIVE_FIXED_ROM_BYTES;
    unsigned count=limit-start;
    if(count>addresses)count=addresses;
    for(unsigned end=start+count;gb_native_prime_address<end;){
        unsigned pc=gb_native_prime_address++,page=pc>>8;
        unsigned index=page+slot_offset;
        if(gb_native_decoded_tags[index]!=1+(bank<<7)+page||
                gb_native_decoded[index][pc&255].handler==gb9288_native_lazy_dispatch){
            GbNativeCpuRequest request={.g=&gb};
            gb9288_native_decode_at(&request,pc,rom+(pc&0x3000),bank);
            break;
        }
    }
    return gb_native_prime_address-start;
}
#endif

static inline __attribute__((always_inline)) void gb9288_native_resume(GbNativeCpuRequest *request){
    struct gb_s *g=request->g;unsigned pc=g->cpu_reg.pc.reg;
#ifdef GB_NATIVE_MAPPED_DECODE
    unsigned bank=gb9288_native_switch_bank(g),previous_bank=request->switch_bank;
    request->switch_bank=bank;
    /* The native mapper changes banks only during a fixed-ROM instruction.
     * A cached switched page still belongs to the bank found at the last lookup. */
    if(pc<0x8000&&request->page==(pc>>8)&&(pc<0x4000||previous_bank==bank))return;
#else
    if(pc<0x8000&&request->page==(pc>>8)){
        unsigned bank=pc<0x4000?0:gb9288_native_switch_bank(g);
        if(request->mapped_bank==bank)return;
    }
#endif
    gb9288_native_decode(request);
}
static struct {uint32_t calls,instructions,cold_calls,cold_instructions;} gb_native_cpu_stats;
static uint32_t gb_native_event_calls;
#ifdef GB_PROFILE_NATIVE_FALLBACKS
static uint32_t gb_native_cold_opcodes[257],gb_native_cold_boundaries;
static uint32_t gb_native_cold_io_writes[256],gb_native_cold_write_regions[16];
static uint32_t gb_native_cold_io_reads[256],gb_native_cold_io_read_sites[64][2];
#endif
static inline __attribute__((always_inline)) unsigned gb9288_native_cpu_eligible(struct gb_s *g,struct cpu_registers_s *r){
    unsigned pc=r->pc.reg,offset=pc&4095,op,address;const uint8_t *page;
    if(g->timer_next<=32)return 0;
    page=read_map[pc>>12];if(!page)return 0;op=page[offset];
    if(!gb9288_native_supported[op])return 0;
    /* Keep complete polling and bulk-fill loops in their C accelerators. */
#ifdef PEANUT_GB_FAST_LOOPS
    if(op==0xf0&&gb9288_ly_poll_length(page+offset,4096-offset))return 0;
    if((op&0xe7)==0x20&&offset<4095&&gb9288_ly_poll_branch(page+offset,offset))return 0;
#endif
    if((op&0xe7)==0x20&&offset<4095&&page[offset+1]==0xfa)return 0;
    if((op>=0x70&&op<=0x77&&op!=0x76)||op==0x22||op==0x32||op==0x34||op==0x35||op==0x36)address=r->hl.reg;
    else if(op==2)address=r->bc.reg;
    else if(op==0x12)address=r->de.reg;
    else return 1;
    return (address>=0xc000&&address<0xf000)||(address>=0xff80&&address<0xffff);
}
#ifdef GB_NATIVE_DEFERRED_DRAW
/* R7 counts down to the first peripheral event or VBlank. The outstanding draw occurs when R7
 * reaches draw_cutoff. Display and clock observers settle the elapsed
 * cycles before reading or modifying the hardware state. */
static void gb9288_native_start_draw(GbNativeCpuRequest *request){
    struct gb_s *g=request->g;
    request->draw_cutoff=request->draw_elapsed=0;
    if(request->stop||request->cold||!request->remaining||!__gb_lcd_render_visible(g))return;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    if(!__gb_lcd_batch_active(g)||g->display.lcd_draw_line!=draw_line)return;
#else
    if(!gb9288_ly_wait_can_batch(g))return;
#endif
    unsigned line=g->hram_io[IO_LY],count=g->counter.lcd_count;
    unsigned first=__gb_visible_deadline(line,count,1),end=(LCD_HEIGHT-line)*LCD_LINE_CYCLES-count;
    if(g->timer_pending>=first||g->timer_next!=first-g->timer_pending)return;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    end=__gb_limit_peripheral(g,end);
#endif
    if(first>=end)return;
    request->draw_cutoff=end-first;
    request->deadline+=request->draw_cutoff;
}
static __attribute__((noinline)) void gb9288_native_flush_draw(struct gb_s *g,unsigned cycles){
    if(cycles<g->timer_next){
        g->timer_pending+=cycles;
        g->timer_next-=cycles;
        return;
    }
    unsigned line=g->hram_io[IO_LY],count=g->counter.lcd_count;
    unsigned elapsed=g->timer_pending+cycles,end=(LCD_HEIGHT-line)*LCD_LINE_CYCLES-count;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    end=__gb_limit_peripheral(g,end);
#endif
    if(elapsed<end){
        gb9288_advance_visible_lines(g,line,count,elapsed);
        return;
    }
    /* Stop immediately before the peripheral event so the ordinary timer
     * step handles its interrupt and any simultaneous VBlank. */
    gb9288_advance_visible_lines(g,line,count,end-1);
    g->timer_pending=elapsed-end+1;
    __gb_sync_timers(g);
}
#endif
#ifdef GB_NATIVE_STAT_WAIT
static inline void gb9288_native_set_stat_origin(GbNativeCpuRequest *request){
    const struct gb_s *g=request->g;
    if(!gb_native_stat_wait_seen){
        request->stat_origin=0;
        return;
    }
    request->stat_origin=__gb_lcd_batch_active(g)?g->counter.lcd_count+g->timer_pending+
        request->draw_elapsed+request->deadline:~0u;
}
#endif
static inline __attribute__((always_inline)) void gb9288_native_set_deadline(GbNativeCpuRequest *request){
    request->cycles=0;
    request->deadline=request->g->timer_next;
#ifdef GB_NATIVE_DEFERRED_DRAW
    gb9288_native_start_draw(request);
#endif
#ifdef GB_NATIVE_STAT_WAIT
    gb9288_native_set_stat_origin(request);
#endif
}
static inline __attribute__((always_inline)) unsigned gb9288_native_commit_clock(GbNativeCpuRequest *request){
#ifdef GB_NATIVE_DEFERRED_DRAW
    if(request->draw_cutoff){gb9288_native_flush_draw(request->g,request->draw_elapsed+request->cycles);return 1;}
#endif
    struct gb_s *g=request->g;
    g->timer_pending+=request->cycles;
    g->timer_next-=request->cycles;
    return 0;
}
static inline __attribute__((always_inline)) GbNativeCpuRequest gb9288_native_request(
        struct gb_s *g,struct cpu_registers_s *r,unsigned budget){
    GbNativeCpuRequest request={r,read_map,g->timer_next,budget,0,g->hram_io,0,g,budget,0,
        g->gb_halt||(g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR)),~0u,NULL,1};
    request.vram=g->vram;
    return request;
}
static inline __attribute__((always_inline)) unsigned gb9288_native_run_request(GbNativeCpuRequest *request){
    gb9288_native_decode(request);
    unsigned count=gb9288_native_execute(request);
    gb_native_cpu_stats.calls++;gb_native_cpu_stats.instructions+=count;
    return count;
}
static unsigned gb9288_native_cpu_block(struct gb_s *g,struct cpu_registers_s *r,unsigned budget){
#ifdef GB_NATIVE_DRAW_ACROSS_SLICES
    if(g==&gb)gb9288_native_finish_slice();
#endif
    GbNativeCpuRequest request=gb9288_native_request(g,r,budget);
    gb9288_native_set_deadline(&request);
    unsigned count=gb9288_native_run_request(&request);
    gb9288_native_commit_clock(&request);
    return count;
}
#ifdef GB_NATIVE_DRAW_ACROSS_SLICES
static void gb9288_native_finish_slice(void){
    if(gb_native_slice_draw.cutoff){
        gb_native_slice_draw.cutoff=0;
        gb9288_native_flush_draw(&gb,gb_native_slice_draw.elapsed);
    }
}
static unsigned gb9288_native_cpu_slice(unsigned budget){
    if(gb.cpu_error)budget=1;
    GbNativeCpuRequest request=gb9288_native_request(&gb,&gb.cpu_reg,budget);
    if(gb_native_slice_draw.cutoff){
        request.draw_cutoff=gb_native_slice_draw.cutoff;
        request.draw_elapsed=gb_native_slice_draw.elapsed;
        request.deadline=request.deadline+request.draw_cutoff-request.draw_elapsed;
        gb_native_slice_draw.cutoff=0;
#ifdef GB_NATIVE_STAT_WAIT
        gb9288_native_set_stat_origin(&request);
#endif
    }else gb9288_native_set_deadline(&request);
    unsigned count=gb9288_native_run_request(&request);
    if(request.draw_cutoff&&count==budget&&!request.stop&&!request.cold){
        unsigned elapsed=request.draw_elapsed+request.cycles;
        if(elapsed<gb.timer_next+request.draw_cutoff){
            gb_native_slice_draw.cutoff=request.draw_cutoff;
            gb_native_slice_draw.elapsed=elapsed;
            return count;
        }
    }
    gb9288_native_commit_clock(&request);
    return count;
}
#endif
#if defined(GB_ENABLE_NATIVE_DEFERRED_RAM_BULK) && defined(GB_NATIVE_DEFERRED_DRAW) && \
    defined(PEANUT_GB_BULK_TRANSFERS) && defined(PEANUT_GB_FAST_LOOPS)
#define GB_NATIVE_DEFERRED_RAM_BULK 1
/* RAM moves leave the scheduled scanlines intact. Use the same deadline
 * and elapsed clock as native instructions until a draw barrier settles them. */
static unsigned gb9288_native_bulk_ram(GbNativeCpuRequest *request){
    if(!request->draw_cutoff||request->stop||request->cold||
            request->cycles>=request->deadline||request->remaining<3)return 0;

    struct cpu_registers_s *r=request->cpu;
    unsigned pc=r->pc.reg;
    if(pc>=0x8000||!read_map[pc>>12])return 0;
    unsigned op=read_map[pc>>12][pc&4095];
    if(op!=0x1a&&op!=0x22&&op!=0x2a&&op!=0x36&&op!=0xbd)return 0;

    struct gb_s *g=request->g;
    if(g->gb_halt||(g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR)))return 0;
    unsigned deadline=request->deadline-request->cycles,elapsed;
    unsigned steps=gb9288_bulk_before_event(g,r,(uint16_t)pc,request->remaining,deadline,1,&elapsed);
    if(!steps&&(op==0x22||op==0x36)&&(r->hl.reg<0x8000||r->hl.reg>=0xa000))
        steps=gb9288_fill_before_event(g,r,(uint16_t)pc,op,request->remaining,deadline,1,&elapsed);
    if(!steps)return 0;

    elapsed+=request->cycles;
    request->deadline-=elapsed;
    request->draw_elapsed+=elapsed;
    request->remaining-=steps;
    request->cycles=0;
    gb9288_native_resume(request);
    return steps;
}
#endif
static inline unsigned gb9288_native_in_hram(const struct gb_s *g){
    return (unsigned)g->cpu_reg.pc.reg-0xff80u<0x7fu;
}

static __attribute__((noinline)) unsigned gb9288_native_run_hram(struct gb_s *g,unsigned budget){
    unsigned steps=0;
    do{steps+=__gb_run_cpu_cold(g,budget-steps);}
    while(steps<budget&&!g->gb_frame&&!g->cpu_error&&gb9288_native_in_hram(g));
    return steps;
}
#ifdef GB_NATIVE_REPEAT_LOOP
static void gb9288_native_cold_bridge(GbNativeCpuRequest *request);
static inline void gb9288_repeat_use_near_branch(GbNativeCpuRequest *request,unsigned pc,unsigned op){
    GbNativeDecoded *entry=(GbNativeDecoded *)request->decoded+(pc&255);
    entry->handler=gb9288_native_near_dispatch[gb_native_near_indices[op]-1];
}

/* The observation executes the original instructions. Replay can omit
 * them only when the same state plus the recorded inputs prove that they
 * will complete before any event that can change a dependency. */
static __attribute__((used,noinline)) void gb9288_native_repeat_bridge(GbNativeCpuRequest *request){
    struct gb_s *g=request->g;
    unsigned pc=request->cpu->pc.reg;
    const uint8_t *page=read_map[pc>>12];
    if(!page||pc>=0x8000||(pc&4095)==4095){gb9288_native_cold_bridge(request);return;}
    const uint8_t *code=page+(pc&4095);
    unsigned window=request->deadline-request->cycles;
    unsigned steps=1,clocks=12,repeats=0;
    if(g==&gb&&!(g->gb_bootrom_read&&!g->hram_io[IO_BOOT])){
        unsigned key=1+pc+((unsigned)(pc>=0x4000?g->selected_rom_bank:0)<<16);
        GbRepeatCache *cached=gb_repeat_cache+(((pc>>4)^(pc>>8)^(key>>16))&(GB_REPEAT_LOOPS-1));
        if(cached->key!=key){
            cached->key=key;
            cached->retry_frame=frame_count;
            cached->failures=cached->unsupported=0;
            cached->loop.steps=0;
        }
        GbRepeatLoop *loop=&cached->loop;
        if(cached->unsupported)gb9288_repeat_use_near_branch(request,pc,code[0]);
        else if(loop->steps&&gb_repeat_matches(g,loop)){
            unsigned time=(window-1)/loop->cycles,budget=request->remaining/loop->steps;
            repeats=time<budget?time:budget;
        }else if(request->remaining>=GB_REPEAT_STEPS&&window>24u*GB_REPEAT_STEPS&&
                (int32_t)(frame_count-cached->retry_frame)>=0){
            cached->retry_frame=frame_count+1;
            gb9288_native_commit_clock(request);
            GbRepeatLoop sample;
            unsigned count=gb_repeat_observe(g,&sample);
            if(sample.steps){
                *loop=sample;
                cached->failures=0;
            }else if(!loop->steps&&(!sample.valid||++cached->failures==2)){
                /* Keep unproven code on the ordinary branch path. A proof
                 * for a different input can still be used after it returns. */
                cached->unsupported=1;
                gb9288_repeat_use_near_branch(request,pc,code[0]);
            }
            if(!count)count=__gb_run_cpu_cold(g,1);
            request->remaining-=count;
            request->stop=g->gb_frame||g->cpu_error;
            request->cold=g->gb_halt||(g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR));
            gb9288_native_set_deadline(request);
            gb9288_native_resume(request);
            return;
        }
        if(repeats){
            gb_repeat_publish(g,loop);
            steps=repeats*loop->steps;
            clocks=repeats*loop->cycles;
            gb_repeat_iterations+=repeats;
        }
    }
    if(!repeats)request->cpu->pc.reg=(uint16_t)(pc+2+(int8_t)code[1]);
    unsigned elapsed=request->cycles+clocks;
#ifdef GB_NATIVE_DEFERRED_DRAW
    if(request->draw_cutoff)request->draw_elapsed+=elapsed;
    else
#endif
    {g->timer_pending+=elapsed;g->timer_next-=elapsed;}
    request->deadline-=elapsed;
    request->cycles=0;
    request->remaining-=steps;
}
#endif
static __attribute__((used,noinline)) void gb9288_native_cold_bridge(GbNativeCpuRequest *request){
    struct gb_s *g=request->g;unsigned count;
#ifdef GB_NATIVE_DEFERRED_RAM_BULK
    if(gb9288_native_bulk_ram(request))return;
#endif
    gb9288_native_commit_clock(request);
#ifdef GB_PROFILE_NATIVE_FALLBACKS
    {unsigned pc=g->cpu_reg.pc.reg,op=256,offset=pc&4095;
    const uint8_t *page=read_map[pc>>12];
    if(page){
        op=page[offset];
        if((op==0xea&&offset<=4093)||(op==0xe0&&offset<=4094)){
            unsigned address=page[offset+1]|(op==0xe0?0xff00u:(unsigned)page[offset+2]<<8);
            gb_native_cold_write_regions[address>>12]++;
            if(address>=0xff00)gb_native_cold_io_writes[address&255]++;
        }
        if(op==0xf0&&offset<=4094){
            gb_native_cold_io_reads[page[offset+1]]++;
            uint32_t site=1+pc+(pc>=0x4000&&pc<0x8000?gb9288_native_switch_bank(g)<<16:0);
            for(unsigned probe=0;probe<64;probe++){
                uint32_t *entry=gb_native_cold_io_read_sites[((site>>2)+probe)&63];
                if(!entry[0]||entry[0]==site){entry[0]=site;entry[1]++;break;}
            }
        }
    }
    else if(pc>=0xff80)op=g->hram_io[pc&255];
    gb_native_cold_opcodes[op]++;if(g->timer_next<=32)gb_native_cold_boundaries++;}
#endif
#ifdef GB_NATIVE_LY_WAIT_EXIT
    count=request->cold?0:gb9288_poll_exit(g,&g->cpu_reg,request->remaining);
    if(!count)
#endif
        count=__gb_run_cpu_cold(g,request->remaining);
    request->remaining-=count;
    gb_native_cpu_stats.cold_calls++;gb_native_cpu_stats.cold_instructions+=count;
    request->stop=g->gb_frame||g->cpu_error;
    request->cold=g->gb_halt||(g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR));
    gb9288_native_set_deadline(request);
    gb9288_native_resume(request);
}
static __attribute__((used,noinline)) void gb9288_native_decode_bridge(GbNativeCpuRequest *request){
#ifdef GB_NATIVE_DEFERRED_DRAW
    if(request->draw_cutoff){
        request->draw_elapsed+=request->cycles;
        request->deadline-=request->cycles;
    }else
#endif
    {
        gb9288_native_commit_clock(request);
        request->deadline=request->g->timer_next;
    }
    request->cycles=0;
    gb9288_native_decode(request);
}
#if defined(GB_ENABLE_NATIVE_DRAW_EVENT) && defined(PEANUT_GB_LCD_EVENT_BATCH) && \
    defined(PEANUT_GB_FAST_HALT) && !defined(PEANUT_GB_PERF_PHASES)
#define GB_NATIVE_DRAW_EVENT 1
/* An ordinary native deadline often crosses exactly one visible draw. The
 * portable LCD path still handles VBlank and other hardware events. */
static unsigned gb9288_native_draw_event(struct gb_s *g){
    if((g->hram_io[IO_TAC]&IO_TAC_ENABLE_MASK)||__gb_serial_clocked(g)||
       g->display.lcd_draw_line!=draw_line||!__gb_lcd_render_visible(g)||!__gb_lcd_batch_active(g))return 0;
    unsigned start=g->counter.lcd_count,pending=g->timer_pending,count=start+pending;
    unsigned line=g->hram_io[IO_LY],stat=g->hram_io[IO_STAT];
    if(start>=LCD_MODE2_OAM_SCAN_END){
        if(count<LCD_LINE_CYCLES+LCD_MODE2_OAM_SCAN_END||line>=LCD_HEIGHT-1)return 0;
        count-=LCD_LINE_CYCLES;
        line++;
        stat=(stat&~STAT_LYC_COINC)|(line==g->hram_io[IO_LYC]?STAT_LYC_COINC:0);
    }
    if(count<LCD_MODE2_OAM_SCAN_END||count>=LCD_LINE_CYCLES)return 0;
    __gb_idle_clock(g,pending);
    g->timer_pending=0;
    g->counter.lcd_count=count;
    g->hram_io[IO_LY]=(uint8_t)line;
    g->hram_io[IO_STAT]=(uint8_t)((stat&~STAT_MODE)|__gb_visible_mode(count));
    __gb_draw_line(g);
    g->timer_next=LCD_LINE_CYCLES-count+(line<LCD_HEIGHT-1?LCD_MODE2_OAM_SCAN_END:0);
    return 1;
}
#endif
static __attribute__((used,noinline)) void gb9288_native_event_bridge(GbNativeCpuRequest *request){
    struct gb_s *g=request->g;
    if(!gb9288_native_commit_clock(request)){
#ifdef GB_NATIVE_DRAW_EVENT
        if(!gb9288_native_draw_event(g))
#endif
            __gb_sync_timers(g);
    }
    gb_native_event_calls++;
    request->stop=g->gb_frame||g->cpu_error;
    request->cold=g->gb_halt||(g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR));
    gb9288_native_set_deadline(request);
    gb9288_native_resume(request);
}
#endif
