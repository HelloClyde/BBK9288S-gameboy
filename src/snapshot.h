#ifndef GB9288_SNAPSHOT_H
#define GB9288_SNAPSHOT_H
#ifndef GB_ENABLE_AUDIO
#include "gb_apu.h"
#endif

/* Version 1 uses little-endian integers and contains only guest state.
 * ROM mappings, callbacks, playback buffers and native caches are rebuilt. */
typedef struct {
    uint32_t checksum,magic,version,rom_hash,rom_bytes,ram_bytes,video_bytes,generation;
} GbSnapshotHeader;

typedef struct {
    GbSnapshotHeader header;
    uint32_t frames,steps,lcd_count,div_count,tima_count,serial_count,rtc_count,lcd_off_count;
    uint32_t audio_div_phase,audio_sample_phase;
    struct cpu_registers_s cpu;
    uint16_t rom_bank;
    uint8_t ram_bank,ram_enabled,cart_mode,in_frame,halted,ime,frame_done,lcd_blank;
    uint8_t interlace,skip_frame,interlace_count,skip_count,joypad,window_line,window_y,has_audio;
    union cart_rtc rtc_latched,rtc_real;
    GbApu apu;
    uint8_t bg_palette[4],sp_palette[8];
    uint8_t io[HRAM_IO_SIZE],wram[WRAM_SIZE],vram[VRAM_SIZE],oam[OAM_SIZE];
    uint8_t completed[GB_VIDEO_GAME_BYTES],rendering[GB_VIDEO_GAME_BYTES];
    uint8_t cartridge_ram[];
} GbSnapshot;

enum { GB_SNAPSHOT_MAGIC=0x53534247, GB_SNAPSHOT_VERSION=1 };

static __attribute__((noinline)) void snapshot_path(char *path,unsigned slot){
    static const char hex[]="0123456789ABCDEF";
    size_t directory=str_length(rom_path);
    while(directory&&rom_path[directory-1]!='\\'&&rom_path[directory-1]!='/')directory--;
    memcpy(path,rom_path,directory);
    for(unsigned i=0;i<8;i++)path[directory+i]=hex[(snapshot_rom_hash>>(28-4*i))&15u];
    memcpy(path+directory+8,slot?".STB":".STA",5);
}

static uint32_t snapshot_checksum(const GbSnapshot *state,unsigned size){
    const unsigned offset=sizeof(state->header.checksum);
    return file_hash(2166136261u,(const uint8_t *)state+offset,size-offset);
}

static __attribute__((noinline)) int snapshot_identify_rom(void){
    if(snapshot_rom_hashed)return 1;
    uint8_t block[1024];
    unsigned bytes=preloaded_bytes;
    uint32_t hash=2166136261u;
    if(bytes)hash=file_hash(hash,preloaded_rom,bytes);
    if(bytes<rom_size){
        if(io_seek(rom_file,bytes,0)!=0)return 0;
        while(bytes<rom_size){
            unsigned count=rom_size-bytes;
            if(count>sizeof(block))count=sizeof(block);
            if(io_read(block,count,rom_file)!=count)return 0;
            hash=file_hash(hash,block,count);
            bytes+=count;
        }
    }
    snapshot_rom_hash=hash;
    snapshot_rom_hashed=1;
    return 1;
}

static int snapshot_header_matches(const GbSnapshotHeader *header){
    return header->magic==GB_SNAPSHOT_MAGIC&&header->version==GB_SNAPSHOT_VERSION&&
        header->rom_hash==snapshot_rom_hash&&header->rom_bytes==rom_size&&
        header->ram_bytes==ram_size&&header->video_bytes==GB_VIDEO_GAME_BYTES;
}

static __attribute__((noinline)) int snapshot_read_header(const char *path,GbSnapshotHeader *header){
    IoFile *file=io_open(path,"rb");
    if(!io_valid(file))return 0;
    int read=io_read(header,sizeof(*header),file)==sizeof(*header);
    if(io_close(file)!=0)read=0;
    return read&&snapshot_header_matches(header)?1:-1;
}

static __attribute__((noinline)) int snapshot_read(const char *path,GbSnapshot *state,unsigned size){
    int result=read_exact(path,(uint8_t *)state,size);
    if(result!=1)return result;
    if(!snapshot_header_matches(&state->header)||state->header.checksum!=snapshot_checksum(state,size))return -1;
    if(state->steps>40000||state->rom_bank>=512||state->io[IO_LY]>153||
        state->lcd_count>=LCD_LINE_CYCLES||state->div_count>=DIV_CYCLES||
        state->tima_count>=1024||state->serial_count>=4096||
        state->rtc_count>=RTC_CYCLES||state->lcd_off_count>=LCD_FRAME_CYCLES+LCD_LINE_CYCLES||
        state->audio_div_phase>=GB_APU_DIV_PERIOD||state->audio_sample_phase>=65536||
        state->apu.active>15||state->apu.sequence>7)return -1;
    for(unsigned i=0;i<sizeof(state->bg_palette);i++)if(state->bg_palette[i]>3)return -1;
    for(unsigned i=0;i<sizeof(state->sp_palette);i++)if(state->sp_palette[i]>3)return -1;
    return 1;
}

static __attribute__((noinline)) void snapshot_capture(GbSnapshot *state){
    emulator_sync_draw();
#ifdef PEANUT_GB_BATCH_TIMING
    __gb_sync_timers(&gb);
#endif
#ifdef GB_ENABLE_AUDIO
    if(gb_audio){
        gb_audio_render(&gb);
        state->apu=gb_audio->apu;
#ifdef GB_ENABLE_APU_LEVEL_CACHE
        state->apu.varying=0;
#endif
        state->audio_div_phase=gb_audio->div_phase;
        state->audio_sample_phase=gb_audio->sample_phase;
        state->has_audio=1;
    }
#endif
    state->cpu=gb.cpu_reg;
    state->rom_bank=gb.selected_rom_bank;
    state->ram_bank=gb.cart_ram_bank;
    state->ram_enabled=gb.enable_cart_ram;
    state->cart_mode=gb.cart_mode_select;
    state->rtc_latched=gb.rtc_latched;
    state->rtc_real=gb.rtc_real;
    state->halted=gb.gb_halt;
    state->ime=gb.gb_ime;
    state->frame_done=gb.gb_frame;
    state->lcd_blank=gb.lcd_blank;
    state->lcd_count=gb.counter.lcd_count;
    state->div_count=gb.counter.div_count;
    state->tima_count=gb.counter.tima_count;
    state->serial_count=gb.counter.serial_count;
    state->rtc_count=gb.counter.rtc_count;
    state->lcd_off_count=gb.counter.lcd_off_count;
    state->frames=frame_count;
    state->steps=frame_steps;
    state->in_frame=(uint8_t)frame_active;
    state->joypad=gb.direct.joypad;
    state->interlace=gb.direct.interlace;
    state->skip_frame=gb.direct.frame_skip;
    state->interlace_count=gb.display.interlace_count;
    state->skip_count=gb.display.frame_skip_count;
    state->window_line=gb.display.window_clear;
    state->window_y=gb.display.WY;
    memcpy(state->bg_palette,gb.display.bg_palette,sizeof(state->bg_palette));
    memcpy(state->sp_palette,gb.display.sp_palette,sizeof(state->sp_palette));
    memcpy(state->io,gb.hram_io,sizeof(state->io));
    memcpy(state->wram,gb.wram,sizeof(state->wram));
    memcpy(state->vram,gb.vram,sizeof(state->vram));
    memcpy(state->oam,gb.oam,sizeof(state->oam));
    if(ram_size)memcpy(state->cartridge_ram,ram,ram_size);
#ifdef GB_FRAME_BUFFER_SWAP
    gb_materialize_render_buffer();
#endif
    memcpy(state->completed,complete_frame,sizeof(state->completed));
    memcpy(state->rendering,render_frame,sizeof(state->rendering));
}

static __attribute__((noinline)) void snapshot_apply(const GbSnapshot *state){
    emulator_sync_draw();
    gb.cpu_reg=state->cpu;
    gb.selected_rom_bank=state->rom_bank;
    gb.cart_ram_bank=state->ram_bank;
    gb.enable_cart_ram=state->ram_enabled;
    gb.cart_mode_select=state->cart_mode;
    gb.rtc_latched=state->rtc_latched;
    gb.rtc_real=state->rtc_real;
    gb.gb_halt=state->halted!=0;
    gb.gb_ime=state->ime!=0;
    gb.gb_frame=state->frame_done!=0;
    gb.lcd_blank=state->lcd_blank!=0;
    gb.counter=(struct count_s){state->lcd_count,state->div_count,state->tima_count,
        state->serial_count,state->rtc_count,state->lcd_off_count};
    core_fault=gb.cpu_error=0;
    frame_count=state->frames;
    frame_steps=state->steps;
    frame_active=state->in_frame!=0;
    gb.direct.joypad=state->joypad;
    gb.direct.interlace=state->interlace!=0;
    gb.direct.frame_skip=state->skip_frame!=0;
    gb.display.interlace_count=state->interlace_count!=0;
    gb.display.frame_skip_count=state->skip_count!=0;
    gb.display.window_clear=state->window_line;
    gb.display.WY=state->window_y;
    memcpy(gb.display.bg_palette,state->bg_palette,sizeof(state->bg_palette));
    memcpy(gb.display.sp_palette,state->sp_palette,sizeof(state->sp_palette));
    memcpy(gb.hram_io,state->io,sizeof(state->io));
    memcpy(gb.wram,state->wram,sizeof(state->wram));
    memcpy(gb.vram,state->vram,sizeof(state->vram));
    memcpy(gb.oam,state->oam,sizeof(state->oam));
    if(ram_size)memcpy(ram,state->cartridge_ram,ram_size);
    ram_dirty=ram_size&&file_hash(2166136261u,ram,ram_size)!=saved_ram_hash;
    memcpy(complete_frame,state->completed,sizeof(state->completed));
    memcpy(render_frame,state->rendering,sizeof(state->rendering));
#ifdef GB_FRAME_BUFFER_SWAP
    memset(render_written,1,sizeof(render_written));
#endif
#ifdef PEANUT_GB_BATCH_TIMING
    gb.timer_pending=0;
    __gb_update_deadline(&gb);
#endif
#ifdef GB_ENABLE_AUDIO
    if(gb_audio){
        gb_audio_suspend();
        gb_audio->clocks=gb_audio->rendered=0;
        gb_audio->div_phase=((gb.hram_io[IO_DIV]&31u)<<8)|gb.counter.div_count;
        gb_audio->sample_phase=0;
        if(state->has_audio){
            gb_audio->apu=state->apu;
#ifdef GB_ENABLE_APU_LEVEL_CACHE
            gb_apu_restore_level_kinds(&gb_audio->apu,gb.hram_io);
#endif
            gb_audio->div_phase=state->audio_div_phase;
            gb_audio->sample_phase=state->audio_sample_phase;
        }else gb_apu_reset(&gb_audio->apu,gb.hram_io);
    }
#endif
    reset_execution_caches();
    refresh_read_map(&gb);
}

/* Alternate two copies so a failed or interrupted write leaves the last
 * verified snapshot available on filesystems without reliable rename. */
#if defined(__clang__) && !defined(GB_HOST)
/* Keep C33 stack-address arithmetic from clobbering branch flags here. */
__attribute__((optnone))
#endif
static __attribute__((noinline)) int emulator_snapshot(int restore){
    if(!loaded||is_demo||(!restore&&core_fault)){emu_error="当前不能使用快照";return 0;}
    if(!snapshot_identify_rom()){emu_error="无法校验 ROM";return 0;}
    unsigned size=sizeof(GbSnapshot)+ram_size;
#ifdef GB_HOST
    GbSnapshot *state=malloc(size);
#else
    GbSnapshot *state=bb9288_malloc(size);
#if defined(PEANUT_GB_NATIVE_CPU) && defined(GB_ENABLE_NATIVE_BLOCKS) && !defined(GB_NATIVE_CORE_TEST)
    if((!state||state==(void *)(intptr_t)-1)&&gb_block_arena){
        /* Decoded entries point into the translated code arena. Clear them
         * before releasing the optional cache to make room for the snapshot. */
        emulator_sync_draw();
        gb9288_native_cpu_reset();
        gb9288_blocks_close();
        state=bb9288_malloc(size);
    }
#endif
#endif
    if(!state||state==(void *)(intptr_t)-1){emu_error="快照内存不足";return 0;}
    int latest=-1,invalid=0,ok=0;
    uint32_t generation=0;
    char path[PATH_CAP];
    int available[2];
    for(int slot=0;slot<2;slot++){
        snapshot_path(path,(unsigned)slot);
        int result=restore?snapshot_read_header(path,&state->header):snapshot_read(path,state,size);
        available[slot]=result==1;
        if(result<0)invalid=1;
        if(result==1&&(latest<0||(uint32_t)(state->header.generation-generation)<0x80000000u)){
            latest=slot;
            generation=state->header.generation;
        }
    }
    if(restore){
        emu_error=invalid?"快照损坏或不兼容":"没有可恢复的快照";
        if(latest>=0){
            emu_error="快照读取失败";
            for(unsigned attempt=0;attempt<2;attempt++){
                unsigned slot=(unsigned)latest^attempt;
                if(!available[slot])continue;
                snapshot_path(path,slot);
                if(snapshot_read(path,state,size)!=1)continue;
                snapshot_apply(state);
                ok=1;
                break;
            }
        }
    }else{
        memset(state,0,size);
        state->header=(GbSnapshotHeader){.magic=GB_SNAPSHOT_MAGIC,.version=GB_SNAPSHOT_VERSION,
            .rom_hash=snapshot_rom_hash,.rom_bytes=rom_size,.ram_bytes=ram_size,
            .video_bytes=GB_VIDEO_GAME_BYTES,.generation=generation+1};
        snapshot_capture(state);
        state->header.checksum=snapshot_checksum(state,size);
        snapshot_path(path,latest==0?1:0);
        IoFile *file=io_open(path,"wb");
        if(io_valid(file)){
            ok=io_write(state,size,file)==size;
            io_flush();
            if(io_close(file)!=0)ok=0;
            io_flush();
            if(ok)ok=file_matches(path,(const uint8_t *)state,size);
        }
        if(!ok)emu_error="快照保存失败";
    }
#ifdef GB_HOST
    free(state);
#else
    bb9288_free(state);
#endif
    if(ok)emu_error=NULL;
    return ok;
}
#endif
