#ifndef GB9288_EMULATOR_H
#define GB9288_EMULATOR_H
#include "platform.h"
#include "profile.h"
#if defined(GB_ENABLE_AUDIO) && !defined(GB_HOST) && !defined(GB_PROFILE_FINE_CLOCK)
#define GB_PROFILE_FINE_CLOCK 1
#endif
#include "perf.h"
#include "video.h"
#define ENABLE_SOUND 0
#define PEANUT_GB_12_COLOUR 0
struct gb_s;
#ifdef GB_ENABLE_AUDIO
#define PEANUT_GB_RUNTIME_AUDIO 1
static inline int gb9288_audio_enabled(struct gb_s *);
static inline void gb9288_audio_count(struct gb_s *,uint_fast32_t);
static unsigned gb9288_audio_read(struct gb_s *,unsigned);
static void gb9288_audio_write(struct gb_s *,unsigned,unsigned);
static void gb9288_audio_reset_divider(struct gb_s *);
#if !defined(GB_HOST) && !defined(GB_NATIVE_CORE_TEST) && !defined(GB_DISABLE_PACKED_LCD) && defined(GB_ENABLE_WORLD_BACKGROUND)
#define GB_HEAP_PACKED_RENDER_CACHES 1
#endif
#endif
static void draw_line(struct gb_s *,const uint8_t *,uint_fast8_t);
#ifdef GB_PROFILE_SUPERS
struct cpu_registers_s;
static void gb_profile_super_opcode(struct gb_s *,struct cpu_registers_s *,unsigned);
#endif
#ifndef GB_DISABLE_FAST_HALT
#define PEANUT_GB_FAST_HALT 1
#endif
#ifndef GB_DISABLE_FAST_ALU
#define PEANUT_GB_FAST_ALU 1
#endif
#ifndef GB_DISABLE_PACKED_LCD
#define PEANUT_GB_PACKED_LCD 1
#if defined(GB_ENABLE_WORLD_TILE_EPOCHS) && defined(GB_ENABLE_WORLD_BACKGROUND) && \
    defined(GB_ENABLE_COMPACT_WORLD_ROWS) && defined(GB_ENABLE_INCREMENTAL_WORLD_ROWS)
#define GB_PACKED_WORLD_TILE_EPOCHS 1
#ifdef GB_ENABLE_WORLD_TILE_REPAIR
#define GB_PACKED_WORLD_TILE_REPAIR 1
#ifdef GB_ENABLE_WORLD_TILE_HISTORY
#define GB_PACKED_WORLD_TILE_HISTORY 1
#endif
#endif
#endif
struct gb_s;
static uint8_t *gb9288_packed_background(struct gb_s *);
static void gb9288_packed_line_done(struct gb_s *,uint_fast8_t);
static unsigned packed_line_reused;
static uint8_t packed_line_valid[144];
static const uint8_t *gb9288_packed_sprites(struct gb_s *,uint8_t *);
#ifdef GB_ENABLE_PACKED_SPRITES
#define PEANUT_GB_PACKED_SPRITES 1
static void gb9288_packed_draw_sprites(struct gb_s *,uint8_t *);
#ifdef GB_ENABLE_PACKED_HALT_DRAW
#define PEANUT_GB_PACKED_HALT_DRAW 1
static void gb9288_packed_halt_draw(struct gb_s *,unsigned);
#ifdef GB_ENABLE_LY_PACKED_RANGE
static void gb9288_packed_draw_range(struct gb_s *,unsigned,unsigned);
#endif
static void publish_line(uint_fast8_t);
static unsigned packed_halt_valid, packed_frame_dirty=1;
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
static unsigned packed_halt_first;
#endif
#endif
#endif
static inline __attribute__((always_inline)) void gb9288_vram_write(struct gb_s *,unsigned,uint8_t);
static inline __attribute__((always_inline)) void gb9288_video_changed(void);
static inline __attribute__((always_inline)) void gb9288_oam_changed(void);
static inline __attribute__((always_inline)) unsigned gb9288_pixel_bg0(const uint8_t *,unsigned,unsigned);
static inline __attribute__((always_inline)) void gb9288_pixel_set(uint8_t *,unsigned,unsigned);
#endif
#ifndef GB_DISABLE_TILE_RENDERER
#define PEANUT_GB_TILE_RENDERER 1
#endif
#ifndef GB_DISABLE_BATCH_TIMING
#define PEANUT_GB_BATCH_TIMING 1
#endif
#ifndef GB_DISABLE_CPU_LOOP
#define PEANUT_GB_CPU_LOOP 1
#if defined(GB_ENABLE_LOCAL_REGISTERS) && !defined(GB_DISABLE_LOCAL_REGISTERS)
#define PEANUT_GB_LOCAL_REGISTERS 1
#endif
#endif
#ifndef GB_DISABLE_THREADED_DISPATCH
#define PEANUT_GB_THREADED_DISPATCH 1
#endif
#if !defined(GB_HOST) && defined(GB_ENABLE_NATIVE_CPU) && defined(PEANUT_GB_CPU_LOOP) && defined(PEANUT_GB_BATCH_TIMING) && defined(PEANUT_GB_FAST_ALU)
#define PEANUT_GB_NATIVE_CPU 1
struct gb_s;struct cpu_registers_s;
static unsigned gb9288_native_cpu_block(struct gb_s *,struct cpu_registers_s *,unsigned);
static void gb9288_native_cpu_reset(void);
static void gb9288_native_cpu_close(void);
static inline __attribute__((always_inline)) unsigned gb9288_native_cpu_eligible(struct gb_s *,struct cpu_registers_s *);
#include "generated/native_cpu.h"
#endif
#if !defined(GB_HOST) && defined(GB_ENABLE_NATIVE_JIT) && !defined(GB_DISABLE_NATIVE_JIT) && defined(PEANUT_GB_CPU_LOOP) && defined(PEANUT_GB_BATCH_TIMING)
#define PEANUT_GB_NATIVE_JIT 1
struct gb_s;struct cpu_registers_s;
static unsigned gb9288_native_block(struct gb_s *,struct cpu_registers_s *,unsigned);
#endif
#if !defined(GB_DISABLE_FAST_LOOPS) && defined(PEANUT_GB_CPU_LOOP) && defined(PEANUT_GB_BATCH_TIMING) && !defined(GB_DISABLE_FAST_MEMORY)
#define PEANUT_GB_FAST_LOOPS 1
struct gb_s;
struct cpu_registers_s;
static inline __attribute__((always_inline)) unsigned gb9288_delay_loop(struct gb_s *,struct cpu_registers_s *,uint16_t,unsigned,unsigned);
static inline __attribute__((always_inline)) unsigned gb9288_delay8_loop(struct gb_s *,struct cpu_registers_s *,uint16_t,unsigned,unsigned);
static inline __attribute__((always_inline)) unsigned gb9288_fill_loop(struct gb_s *,struct cpu_registers_s *,uint16_t,unsigned,unsigned);
static inline __attribute__((always_inline)) unsigned gb9288_poll_loop(struct gb_s *,struct cpu_registers_s *,unsigned,unsigned,unsigned,unsigned *);
#if defined(GB_ENABLE_BULK_TRANSFERS) && defined(PEANUT_GB_FAST_ALU)
#define PEANUT_GB_BULK_TRANSFERS 1
static unsigned gb9288_bulk_execute(struct gb_s *,struct cpu_registers_s *,uint16_t,unsigned);
#endif
#endif
#ifndef GB_DISABLE_FAST_MEMORY
#define PEANUT_GB_FAST_MEMORY 1
struct gb_s;
static inline __attribute__((always_inline)) uint8_t gb9288_read_fast(struct gb_s *,uint16_t);
static inline __attribute__((always_inline)) void gb9288_write_fast(struct gb_s *,uint_fast16_t,uint8_t);
#if defined(GB_ENABLE_MAPPED_OAM_DMA) && defined(PEANUT_GB_PACKED_LCD)
#define PEANUT_GB_MAPPED_OAM_DMA 1
static unsigned gb9288_dma_oam(struct gb_s *,uint16_t);
#endif
#endif
#include "../third_party/peanut_gb/peanut_gb.h"
#include "demo_rom.h"

#define PATH_CAP 520
#define CACHE_SLOTS 8
#define GB_Y 0
static struct gb_s gb;
#ifdef GB_ENABLE_AUDIO
#include "audio.h"
#endif
static uint8_t frame[GB_VIDEO_FRAME_BYTES] GB_VIDEO_ALIGN4;
/* Publish only complete GB images while CPU work is split across GUI turns. */
#if defined(GB_ENABLE_FRAME_BUFFER_SWAP) && defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
#define GB_FRAME_BUFFER_SWAP 1
typedef uint8_t GbGamePixels[GB_VIDEO_GAME_BYTES];
static GbGamePixels frame_storage[2] GB_VIDEO_ALIGN4;
static GbGamePixels *render_buffer=frame_storage,*presented_buffer=frame_storage+1;
#define render_frame (*render_buffer)
#define complete_frame (*presented_buffer)
#if defined(GB_ENABLE_DIRTY_LCD_ROWS) && defined(GB_ENABLE_TWO_BIT_GAME)
#define GB_DIRTY_LCD_ROWS 1
typedef uint8_t GbWrittenRows[LCD_HEIGHT];
static GbWrittenRows written_rows[2] GB_VIDEO_ALIGN4;
static GbWrittenRows *working_rows=written_rows,*completed_rows=written_rows+1;
static int complete_pixels_dirty;
#define render_written (*working_rows)
#else
static uint8_t render_written[LCD_HEIGHT] GB_VIDEO_ALIGN4;
#endif

static inline void gb_copy_previous_game_row(unsigned line){
    if(render_written[line])return;
    gb_copy_video_words((gb_video_word_t *)render_frame+line*GB_VIDEO_GAME_WORDS,
                        (const gb_video_word_t *)complete_frame+line*GB_VIDEO_GAME_WORDS,GB_VIDEO_GAME_WORDS);
}

static __attribute__((noinline)) void gb_materialize_render_buffer(void){
    unsigned line=0;
    while(line<LCD_HEIGHT){
        if(!(line&3)&&((const gb_video_word_t *)render_written)[line>>2]==0x01010101u){
            line+=4;
            continue;
        }
        if(render_written[line]){line++;continue;}
        unsigned first=line;
        do{line++;}while(line<LCD_HEIGHT&&!render_written[line]);
        gb_copy_video_words((gb_video_word_t *)render_frame+first*GB_VIDEO_GAME_WORDS,
            (const gb_video_word_t *)complete_frame+first*GB_VIDEO_GAME_WORDS,(line-first)*GB_VIDEO_GAME_WORDS);
    }
}

static inline void gb_commit_render_buffer(void){
#ifdef GB_DIRTY_LCD_ROWS
    /* Apply sparse changes to the completed image at the frame boundary. */
    const gb_video_word_t *marks=(const gb_video_word_t *)render_written;
    uint32_t written=0;
    for(unsigned i=0;i<LCD_HEIGHT/4;i++)written+=marks[i];
    written=(written*0x01010101u)>>24;
    if(written<LCD_HEIGHT/2){
        gb_copy_game_rows((volatile gb_video_word_t *)complete_frame,
                          (const gb_video_word_t *)render_frame,render_written);
    }else
#endif
    {
        gb_materialize_render_buffer();
        GbGamePixels *finished=render_buffer;
        render_buffer=presented_buffer;
        presented_buffer=finished;
    }
#ifdef GB_DIRTY_LCD_ROWS
    GbWrittenRows *finished_rows=working_rows;
    working_rows=completed_rows;
    completed_rows=finished_rows;
    complete_pixels_dirty=1;
#endif
    memset(render_written,0,sizeof(render_written));
}
#else
static uint8_t render_frame[GB_VIDEO_GAME_BYTES] GB_VIDEO_ALIGN4;
static uint8_t complete_frame[GB_VIDEO_GAME_BYTES] GB_VIDEO_ALIGN4;
#endif
static unsigned frame_active,frame_steps;
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
static uint32_t frame_compute_ticks;
#endif
enum { GB_CART_RAM_MAX_BYTES=128*1024 };
#ifdef GB_HOST
static uint8_t ram[GB_CART_RAM_MAX_BYTES];
#elif defined(GB_NATIVE_CORE_TEST)
/* The bare QEMU harness reserves this range below its saved states. */
static uint8_t *const ram=(void *)0x022c0000;
#else
/* Allocate the cartridge's actual save size so the D300 loader does not
 * reserve the largest supported cartridge in the fixed application area. */
static uint8_t *ram;
#endif
static uint8_t cache[CACHE_SLOTS][16384];
static uint8_t *bank_map[512] __attribute__((used));
/* Each non-null entry covers 4 KiB of side-effect-free reads. ROM cache
 * changes and cartridge control writes refresh the affected entries. */
static const uint8_t *read_map[16];
static int slot_bank[CACHE_SLOTS],next_slot;
static IoFile *rom_file;
static uint8_t *preloaded_rom;
enum { GB_ROM_PRELOAD_MAX_BYTES=1024*1024 };
static uint32_t preloaded_bytes;
static uint32_t rom_size,ram_size,frame_count,cache_misses;
static uint32_t saved_ram_hash,snapshot_rom_hash;
static int snapshot_rom_hashed;
static volatile uint32_t rendered_frame_count,game_present_count,video_submit_count;
static int loaded,is_demo,rtc_cart,core_fault;
static int ram_dirty __attribute__((used));
static const char *emu_error;
static char rom_path[PATH_CAP],save_path[PATH_CAP],rom_title[17];

#if defined(GB_ENABLE_MAPPED_CART_RAM) && !defined(GB_DISABLE_FAST_MEMORY)
static uint8_t ram_read(struct gb_s *,uint_fast32_t);
static void ram_write(struct gb_s *,uint_fast32_t,uint8_t);
static inline uint8_t *gb9288_mapped_cart_byte(unsigned address){
    const uint8_t *base=read_map[10];
    unsigned offset=address-0xa000u;
    return base&&offset<CRAM_BANK_SIZE?(uint8_t *)base+offset:NULL;
}
static void refresh_cart_read_map(struct gb_s *g){
    const uint8_t *mapped=NULL;
    if(g->gb_cart_ram_read==ram_read&&g->gb_cart_ram_write==ram_write&&
       g->cart_ram&&g->enable_cart_ram&&g->num_ram_banks&&g->mbc!=2&&
       !(g->mbc==3&&g->cart_ram_bank>=8)){
        unsigned bank=0;
        if((g->mbc!=1||g->cart_mode_select)&&g->cart_ram_bank<g->num_ram_banks)bank=g->cart_ram_bank;
        unsigned base=bank*CRAM_BANK_SIZE;
        if(base+CRAM_BANK_SIZE<=ram_size)mapped=ram+base;
    }
    read_map[10]=mapped;
    read_map[11]=mapped?mapped+4096:NULL;
}
#endif
static inline void refresh_switch_read_map(struct gb_s *g){
    unsigned i,bank=g->selected_rom_bank;
    if(g->mbc==1 && g->cart_mode_select)bank&=0x1f;
    const uint8_t *selected=is_demo?(bank<2?demo_rom+bank*16384:NULL):(bank<512?bank_map[bank]:NULL);
    for(i=0;i<4;i++)read_map[i+4]=selected?selected+i*4096:NULL;
}
static void refresh_read_map(struct gb_s *g){
    const uint8_t *zero=is_demo?demo_rom:bank_map[0];
    for(unsigned i=0;i<4;i++)read_map[i]=zero?zero+i*4096:NULL;
    refresh_switch_read_map(g);
    if(g->gb_bootrom_read && !g->hram_io[IO_BOOT])read_map[0]=NULL;
    read_map[8]=g->vram;read_map[9]=g->vram+4096;
#if defined(GB_ENABLE_MAPPED_CART_RAM) && !defined(GB_DISABLE_FAST_MEMORY)
    refresh_cart_read_map(g);
#else
    read_map[10]=read_map[11]=NULL;
#endif
    read_map[12]=g->wram;read_map[13]=g->wram+4096;
    read_map[14]=g->wram;read_map[15]=NULL;
}
#ifndef GB_DISABLE_FAST_MEMORY
#ifdef GB_NATIVE_REPEAT_LOOP
#include "repeat_loop.h"
#endif
static inline __attribute__((always_inline)) uint8_t gb9288_read_fast(struct gb_s *g,uint16_t address){
    const uint8_t *p=read_map[address>>12];
#ifdef GB_NATIVE_REPEAT_LOOP
    if(gb_repeat_recording)gb_repeat_read(g,address,p);
#endif
    if(p)return p[address&4095];
    return __gb_read_slow(g,address);
}
static inline __attribute__((always_inline)) void gb9288_write_fast(struct gb_s *g,uint_fast16_t address,uint8_t value){
#ifdef GB_NATIVE_REPEAT_LOOP
    if(gb_repeat_recording)gb_repeat_write(g,address,value);
#endif
    if(address>=0x8000 && address<0xa000){
#ifdef PEANUT_GB_PACKED_LCD
        gb9288_vram_write(g,address-0x8000,value);
#else
        g->vram[address-0x8000]=value;
#endif
        return;
    }
    if(address>=0xc000 && address<0xfe00){g->wram[(address-0xc000)&8191]=value;return;}
    if(address>=0xff80 && address<0xffff){g->hram_io[address-0xff00]=value;return;}
    __gb_write_slow(g,address,value);
    if(address<0x8000){
        refresh_switch_read_map(g);
#ifdef GB_ENABLE_MAPPED_CART_RAM
        if((address&0x6000)!=0x2000)refresh_cart_read_map(g);
#endif
    }
    else if(address==0xff50)refresh_read_map(g);
}
#endif
#ifdef PEANUT_GB_MAPPED_OAM_DMA
/* DMA starts on a 256-byte boundary and copies 160 bytes, so a mapped
 * source is contiguous within one page. Unmapped I/O uses ordinary reads. */
static unsigned gb9288_dma_oam(struct gb_s *g,uint16_t address){
    const uint8_t *page=read_map[address>>12];
    if(!page||(((uintptr_t)page|(uintptr_t)g->oam)&3))return 0;
    const gb_video_word_t *source=(const gb_video_word_t *)(page+(address&4095));
    gb_video_word_t *destination=(gb_video_word_t *)g->oam;
    uint32_t changed=0;
    for(unsigned word=0;word<OAM_SIZE/4;word++){
        uint32_t value=source[word];
        changed|=destination[word]^value;
        destination[word]=value;
    }
    if(changed)gb9288_oam_changed();
    return 1;
}
#endif
#ifdef PEANUT_GB_FAST_LOOPS
#if defined(GB_ENABLE_LY_PACKED_RANGE) && defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
static void gb9288_packed_draw_range(struct gb_s *,unsigned,unsigned);
#endif
#include "cpu_fast.h"
#endif
#ifdef PEANUT_GB_PACKED_LCD
#include "packed_lcd.h"
#endif
#ifdef PEANUT_GB_NATIVE_JIT
#include "native_jit.h"
#endif
#ifdef PEANUT_GB_NATIVE_CPU
#include "native_cpu.h"
#endif
#ifdef GB_PROFILE_SUPERS
#include "opcode_profile.h"
#endif

static void reset_execution_caches(void){
#ifdef PEANUT_GB_NATIVE_CPU
    gb9288_native_cpu_reset();
#endif
#ifdef PEANUT_GB_NATIVE_JIT
    gb9288_jit_reset();
#endif
#ifdef PEANUT_GB_PACKED_LCD
    gb9288_invalidate_video_cache();
#endif
}
static void clear_cache(void){
    reset_execution_caches();
    unsigned i;memset(bank_map,0,sizeof(bank_map));memset(read_map,0,sizeof(read_map));
    for(i=0;i<CACHE_SLOTS;i++)slot_bank[i]=-1;
    next_slot=0;cache_misses=0;
}
static uint8_t rom_read(struct gb_s *g,uint_fast32_t address){
    unsigned bank=(unsigned)(address>>14),slot;uint8_t *data;
    (void)g;
    if(address>=rom_size)return 0xff;
    if(is_demo)return demo_rom[address];
    data=bank_map[bank];
    if(!data){
        PROFILE_START(io_start);
        slot=(unsigned)next_slot;next_slot=(next_slot+1)%CACHE_SLOTS;
        if(slot_bank[slot]>=0)bank_map[slot_bank[slot]]=NULL;
        slot_bank[slot]=-1;data=cache[slot];
        if(io_seek(rom_file,(long)(bank*16384u),0)!=0 || io_read(data,16384,rom_file)!=16384){
            refresh_read_map(g);g->cpu_error=true;core_fault=1;emu_error="ROM 读取失败";return 0xff;
        }
        bank_map[bank]=data;slot_bank[slot]=(int)bank;cache_misses++;
        refresh_read_map(g);
        PROFILE_ADD(rom_ticks,io_start);
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
        gb_profile.rom_misses++;
#endif
    }
    return data[address&16383];
}
static uint8_t ram_read(struct gb_s *g,uint_fast32_t address){(void)g;return address<ram_size?ram[address]:0xff;}
static void release_preload(void){
    if(!preloaded_rom)return;
#ifdef GB_HOST
    free(preloaded_rom);
#else
    tpDL_CRTLTable->CRTL_free(preloaded_rom);
#endif
    preloaded_rom=NULL;preloaded_bytes=0;
    memset(bank_map,0,sizeof(bank_map));memset(read_map,0,sizeof(read_map));
}
static void try_preload_rom(void){
#ifndef GB_DISABLE_ROM_PRELOAD
    uint8_t *data=NULL;unsigned bytes=rom_size,i;
    if(is_demo)return;if(bytes>GB_ROM_PRELOAD_MAX_BYTES)bytes=GB_ROM_PRELOAD_MAX_BYTES;
#ifndef GB_HOST
    if(!tpDL_CRTLTable||!tpDL_CRTLTable->CRTL_malloc||!tpDL_CRTLTable->CRTL_free)return;
#endif
    while(bytes>=32768){
#ifdef GB_HOST
        data=(uint8_t *)malloc(bytes);
#else
        data=(uint8_t *)tpDL_CRTLTable->CRTL_malloc(bytes);
#endif
        if(data&&data!=(uint8_t *)(intptr_t)-1)break;
        data=NULL;bytes/=2;
    }
    if(!data)return;
    preloaded_rom=data;preloaded_bytes=bytes;
    if(io_seek(rom_file,0,0)||io_read(data,bytes,rom_file)!=bytes){release_preload();clear_cache();return;}
    for(i=0;i<CACHE_SLOTS;i++)slot_bank[i]=-1;
    next_slot=0;
    for(i=0;i<bytes/16384;i++)bank_map[i]=data+i*16384;
#endif
}
static void ram_write(struct gb_s *g,uint_fast32_t address,uint8_t value){
    (void)g;if(address<ram_size && ram[address]!=value){ram[address]=value;ram_dirty=1;}
}
static void core_error(struct gb_s *g,enum gb_error_e e,uint16_t address){
    (void)e;(void)address;g->cpu_error=true;core_fault=1;emu_error="模拟核心遇到错误";
}
static void publish_line(uint_fast8_t line){
    if(line==143){
#if defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
        if(!packed_frame_dirty){
#ifdef GB_DIRTY_LCD_ROWS
            complete_pixels_dirty=0;
#endif
            rendered_frame_count++;return;
        }
        packed_frame_dirty=0;
#endif
#ifdef GB_FRAME_BUFFER_SWAP
        gb_commit_render_buffer();
#else
        gb_copy_video_words((volatile gb_video_word_t *)complete_frame,
                            (const gb_video_word_t *)render_frame,GB_VIDEO_GAME_BYTES/4);
#endif
#ifdef GB_HOST
#ifdef GB_ENABLE_TWO_BIT_GAME
        gb_expand_game_pixels(frame+GB_Y*GB_VIDEO_PITCH,complete_frame,GB_VIDEO_GAME_BYTES);
#else
        memcpy(frame+GB_Y*GB_VIDEO_PITCH,complete_frame,GB_VIDEO_GAME_BYTES);
#endif
#endif
        rendered_frame_count++;
    }
}
#ifdef PEANUT_GB_PACKED_LCD
static void gb9288_packed_line_done(struct gb_s *g,uint_fast8_t line){
#if defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
    if(!packed_line_reused){
#ifdef GB_FRAME_BUFFER_SWAP
        render_written[line]=1;
#endif
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
        if(line>=packed_halt_first)packed_halt_valid=0;
#else
        packed_halt_valid=0;
#endif
        packed_frame_dirty=1;
    }
#endif
    GB_PHASE_START(phase_pack_start);(void)g;packed_line_valid[line]=1;publish_line(line);GB_PHASE_ADD(pack,phase_pack_start);
}
#endif
static void draw_line(struct gb_s *g,const uint8_t *pixels,uint_fast8_t line){
    GB_PHASE_START(phase_pack_start);
    PROFILE_START(pack_start);
    (void)g;if(line>=144)return;
#ifdef GB_FULL_WINDOW_BAND_REUSE
    packed_window_invalidate(line,line+1);
#endif
#if defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
    packed_halt_valid=0;packed_frame_dirty=1;
#endif
#ifdef GB_FRAME_BUFFER_SWAP
    render_written[line]=1;
#endif
    gb_pack_scanline(render_frame+(unsigned)line*GB_VIDEO_GAME_PITCH,pixels);publish_line(line);
    PROFILE_ADD(pack_ticks,pack_start);
    GB_PHASE_ADD(pack,phase_pack_start);
}
/* Return 0=absent, 1=exact file, -1=present but unreadable/wrong size. */
static int read_exact(const char *path,uint8_t *out,unsigned size){
    IoFile *f=io_open(path,"rb");long n;int ok;
    if(!io_valid(f))return 0;
    if(io_seek(f,0,2)!=0){io_close(f);return -1;}n=io_tell(f);
    ok=n==(long)size && io_seek(f,0,0)==0 && io_read(out,size,f)==size;
    if(io_close(f)!=0)ok=0;return ok?1:-1;
}
static int file_matches(const char *path,const uint8_t *data,unsigned size){
    uint8_t block[256];unsigned n,pos=0;IoFile *f=io_open(path,"rb");int ok=1;
    if(!io_valid(f))return 0;
    if(io_seek(f,0,2)!=0 || io_tell(f)!=(long)size || io_seek(f,0,0)!=0)ok=0;
    while(ok&&pos<size){n=size-pos;if(n>sizeof(block))n=sizeof(block);
        if(io_read(block,n,f)!=n || memcmp(block,data+pos,n)!=0)ok=0;pos+=n;}
    if(io_close(f)!=0)ok=0;return ok;
}
static int copy_file_verified(const char *from,const char *to,unsigned size){
    IoFile *src,*dest;uint8_t block[256],check[256];unsigned pos=0,n;int ok=1;
    src=io_open(from,"rb");if(!io_valid(src))return 0;
    dest=io_open(to,"wb");if(!io_valid(dest)){io_close(src);return 0;}
    while(pos<size){n=size-pos;if(n>sizeof(block))n=sizeof(block);
        if(io_read(block,n,src)!=n||io_write(block,n,dest)!=n){ok=0;break;}pos+=n;}
    io_flush();if(io_close(src)!=0)ok=0;if(io_close(dest)!=0)ok=0;io_flush();if(!ok)return 0;
    src=io_open(from,"rb");dest=io_open(to,"rb");
    if(!io_valid(src)||!io_valid(dest)){if(io_valid(src))io_close(src);if(io_valid(dest))io_close(dest);return 0;}
    if(io_seek(dest,0,2)!=0||io_tell(dest)!=(long)size||io_seek(dest,0,0)!=0)ok=0;
    pos=0;while(ok&&pos<size){n=size-pos;if(n>sizeof(block))n=sizeof(block);
        if(io_read(block,n,src)!=n||io_read(check,n,dest)!=n||memcmp(block,check,n)!=0)ok=0;pos+=n;}
    if(io_close(src)!=0)ok=0;if(io_close(dest)!=0)ok=0;return ok;
}
static void side_path(char *out,const char *path,int kind){
    size_t n=str_length(path);const char *ext;
    if(n>=3&&path[n-3]=='R'&&path[n-2]=='T'&&path[n-1]=='C')ext=kind==0?"RTT":(kind==1?"RTB":"RTD");
    else ext=kind==0?"TMP":(kind==1?"BAK":"BAD");
    memcpy(out,path,n+1);memcpy(out+n-3,ext,4);
}
/* The firmware cannot reliably rename new long names. Verify a temporary
 * file, copy and verify the old main as a backup, then replace the main. */
static int commit_file(const char *path,const uint8_t *data,unsigned size){
    char tmp[PATH_CAP],bak[PATH_CAP],bad[PATH_CAP];size_t n=str_length(path);IoFile *f;int old,ok;long old_size=0;
    if(n+5>=PATH_CAP)return 0;
    side_path(tmp,path,0);side_path(bak,path,1);
    f=io_open(tmp,"wb");if(!io_valid(f))return 0;
    ok=io_write(data,size,f)==size;io_flush();if(io_close(f)!=0)ok=0;io_flush();
    if(!ok||!file_matches(tmp,data,size))return 0;
    f=io_open(path,"rb");old=io_valid(f);
    if(old){if(io_seek(f,0,2)!=0){io_close(f);return 0;}old_size=io_tell(f);io_close(f);if(old_size<0)return 0;}
    if(old&&old_size!=(long)size){
        /* Keep both the recovered backup and the damaged original. */
        side_path(bad,path,2);f=io_open(bad,"rb");
        if(io_valid(f)){io_close(f);return 0;}
        if(!copy_file_verified(path,bad,(unsigned)old_size))return 0;
    }else if(old&&!copy_file_verified(path,bak,size))return 0;
    f=io_open(path,"wb");if(!io_valid(f))return 0;
    ok=io_write(data,size,f)==size;io_flush();if(io_close(f)!=0)ok=0;io_flush();
    if(!ok||!file_matches(path,data,size))return 0;
    io_remove(tmp);return 1;
}
static int load_with_backup(const char *path,uint8_t *data,unsigned size){
    char bak[PATH_CAP];int r=read_exact(path,data,size),b;
    if(r==1)return 1;
    side_path(bak,path,1);b=read_exact(bak,data,size);
    if(b==1)return 1;
    return (r<0||b<0)?-1:0;
}
static uint32_t file_hash(uint32_t hash,const void *data,unsigned size){
    const uint8_t *bytes=data;
    while(size--)hash=(hash^*bytes++)*16777619u;
    return hash;
}
static void rtc_path(char *out){size_t n=str_length(save_path);memcpy(out,save_path,n+1);memcpy(out+n-3,"RTC",4);}
static inline void emulator_sync_draw(void){
#ifdef GB_NATIVE_DRAW_ACROSS_SLICES
    gb9288_native_finish_slice();
#endif
}
#ifdef GB_ENABLE_AUDIO
static int emulator_set_sound(int enabled){
    if(enabled==sound_enabled)return 1;
    emulator_sync_draw();
    sound_enabled=enabled;
    if(enabled){
        if(loaded&&!gb_audio_prepare()){sound_enabled=0;return 0;}
    }else gb_audio_release();
    if(loaded){
#ifdef PEANUT_GB_NATIVE_CPU
        gb9288_native_cpu_reset();
#endif
#ifdef PEANUT_GB_NATIVE_JIT
        gb9288_jit_reset();
#endif
    }
    return 1;
}
#endif
static int emulator_save(void){
    char p[PATH_CAP];
    if(!loaded||is_demo)return 1;
    emulator_sync_draw();
    if(ram_size && ram_dirty){
        if(!commit_file(save_path,ram,ram_size)){emu_error="保存失败，请检查目录";return 0;}
        saved_ram_hash=file_hash(2166136261u,ram,ram_size);
    }
    if(rtc_cart){
#ifdef PEANUT_GB_BATCH_TIMING
        __gb_sync_timers(&gb);
#endif
        rtc_path(p);
        if(!commit_file(p,gb.rtc_real.bytes,5)){emu_error="时钟保存失败";return 0;}
    }
    ram_dirty=0;return 1;
}
static void emulator_close(void){
    emulator_sync_draw();
#ifdef GB_ENABLE_AUDIO
    gb_audio_release();
#endif
#ifdef GB_HEAP_PACKED_RENDER_CACHES
    packed_close_optional_caches();
#endif
#ifdef PEANUT_GB_NATIVE_CPU
    gb9288_native_cpu_close();
#endif
    if(io_valid(rom_file))io_close(rom_file);rom_file=NULL;loaded=0;frame_active=frame_steps=0;
    release_preload();
#if !defined(GB_HOST) && !defined(GB_NATIVE_CORE_TEST)
    if(ram)bb9288_free(ram);
    ram=NULL;
    read_map[10]=read_map[11]=NULL;
#endif
    ram_size=0;
}
static int emulator_open(const char *path){
    uint8_t header[0x150];unsigned code,type;long size;size_t n,saves;int r;char p[PATH_CAP];
    emulator_close();clear_cache();emu_error=NULL;core_fault=0;ram_size=0;ram_dirty=0;frame_count=0;
    snapshot_rom_hashed=0;
    rendered_frame_count=game_present_count=video_submit_count=0;
    memset(&gb,0,sizeof(gb));memset(frame,255,sizeof(frame));
    memset(render_frame,255,sizeof(render_frame));memset(complete_frame,255,sizeof(complete_frame));
#ifdef GB_FRAME_BUFFER_SWAP
    memset(render_written,0,sizeof(render_written));
#endif
    is_demo=path==NULL;rom_size=sizeof(demo_rom);
    if(!is_demo){
        n=str_length(path);if(n<4 || n+9>=PATH_CAP){emu_error="ROM 路径过长";return 0;}
        memcpy(rom_path,path,n+1);memcpy(save_path,path,n+1);
        /* Strip only the final filename extension, including for names with dots. */
        while(n && save_path[n-1]!='.' && save_path[n-1]!='/' && save_path[n-1]!='\\')n--;
        if(!n || save_path[n-1]!='.')n=str_length(path)+1;
        memcpy(save_path+n-1,".SAV",5);
        rom_file=io_open(path,"rb");if(!io_valid(rom_file)){rom_file=NULL;emu_error="无法打开 ROM";return 0;}
        if(io_seek(rom_file,0,2)!=0){emu_error="无法读取 ROM 大小";goto fail;}size=io_tell(rom_file);
        if(size<32768 || size>8*1024*1024){emu_error="ROM 大小不支持";goto fail;}rom_size=(uint32_t)size;
    }
    for(code=0;code<sizeof(header);code++)header[code]=rom_read(&gb,code);
    if(core_fault)goto fail;
    if(header[0x143]==0xc0){emu_error="暂不支持 GBC 专用游戏";goto fail;}
    code=header[0x148];type=header[0x147];
    if(code>8 || header[0x149]>5){emu_error="ROM 容量标记无效";goto fail;}
    if(rom_size!=(32768u<<code)){emu_error="ROM 文件不完整或大小不符";goto fail;}
    if(!(type==0||type==1||type==2||type==3||type==5||type==6||type==8||type==9||
         type==0x0f||type==0x10||type==0x11||type==0x12||type==0x13||(type>=0x19&&type<=0x1e))){
        emu_error="不支持此卡带类型";goto fail;
    }
    r=gb_init(&gb,rom_read,ram_read,ram_write,core_error,NULL);
    if(r!=GB_INIT_NO_ERROR){emu_error=r==GB_INIT_INVALID_CHECKSUM?"ROM 头校验失败":"不支持此卡带";goto fail;}
    if(gb_get_save_size_s(&gb,&saves)!=0||saves>GB_CART_RAM_MAX_BYTES){emu_error="存档容量不支持";goto fail;}
    ram_size=(uint32_t)saves;
#if !defined(GB_HOST) && !defined(GB_NATIVE_CORE_TEST)
    if(ram_size){
        void *memory=bb9288_malloc(ram_size);
        if(!memory||memory==(void *)(intptr_t)-1){emu_error="存档内存不足";goto fail;}
        ram=memory;
    }
#endif
    if(ram_size)memset(ram,255,ram_size);
    rtc_cart=type==0x0f||type==0x10;
    if(!is_demo && ram_size && load_with_backup(save_path,ram,ram_size)<0){emu_error="存档损坏，请保留并检查";goto fail;}
    if(ram_size)saved_ram_hash=file_hash(2166136261u,ram,ram_size);
    if(!is_demo && rtc_cart){rtc_path(p);if(load_with_backup(p,gb.rtc_real.bytes,5)<0){emu_error="时钟文件损坏";goto fail;}}
    try_preload_rom();gb_get_rom_name(&gb,rom_title);gb_init_lcd(&gb,draw_line);
#ifdef GB_HEAP_PACKED_RENDER_CACHES
    packed_open_optional_caches();
#endif
    gb.direct.frame_skip=true;gb.direct.joypad=0xff;
    refresh_read_map(&gb);
#ifdef GB_ENABLE_AUDIO
    if(!gb_audio_prepare())sound_enabled=0;
#endif
    loaded=1;return 1;
fail:emulator_close();return 0;
}
#include "snapshot.h"
/* -1=error, 0=more CPU work remains, 1=one logical frame completed.
 * The watchdog counts the whole frame, not each individual slice. */
static int emulator_slice(uint8_t pressed,unsigned budget){
    unsigned steps=0;
    PROFILE_START(slice_start);
    if(!loaded||core_fault)return -1;
    if(!budget)return 0;
    gb.direct.joypad=(uint8_t)~pressed;
    if(!frame_active){
        gb.gb_frame=false;frame_active=1;frame_steps=0;
#ifdef GB_PACED_NATIVE_BLOCKS
        gb9288_block_frame_begin();
#endif
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
        frame_compute_ticks=0;
#endif
    }
#ifdef PEANUT_GB_CPU_LOOP
    if(!gb.gb_frame&&!core_fault&&frame_steps<40000){
        unsigned available=40000-frame_steps;
        if(available>budget)available=budget;
#ifdef GB_NATIVE_DRAW_ACROSS_SLICES
        steps=gb9288_native_cpu_slice(available);
#else
        steps=__gb_run_cpu(&gb,available);
#endif
        frame_steps+=steps;
    }
#else
    while(!gb.gb_frame&&!core_fault&&steps<budget&&frame_steps<40000){
        __gb_step_cpu(&gb);steps++;frame_steps++;
    }
#endif
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
    {uint32_t ticks=profile_tick()-slice_start;
     gb_profile.frame_ticks+=ticks;frame_compute_ticks+=ticks;gb_profile.steps+=steps;}
#endif
    if(core_fault){emulator_sync_draw();frame_active=0;return -1;}
    if(!gb.gb_frame){
        if(frame_steps>=40000){emulator_sync_draw();frame_active=0;emu_error="模拟超时，已暂停";return -1;}
        return 0;
    }
    frame_active=0;frame_count++;
#ifdef GB_ENABLE_AUDIO
    if(gb_audio)gb_audio_render(&gb);
#endif
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
    gb_profile.frame_calls++;
    if(frame_compute_ticks>gb_profile.max_frame_ticks)gb_profile.max_frame_ticks=frame_compute_ticks;
#endif
    return 1;
}
static int emulator_frame(uint8_t pressed){
    int result;do{result=emulator_slice(pressed,40000);}while(result==0);
    return result>0;
}
#endif
