/* Private, fixed-width benchmark snapshots. Not a user save-state feature. */
#define GB_CP_FIELDS(X) \
 X(cpu_reg.a) X(cpu_reg.f.reg) X(cpu_reg.bc.reg) X(cpu_reg.de.reg) \
 X(cpu_reg.hl.reg) X(cpu_reg.sp.reg) X(cpu_reg.pc.reg) \
 X(gb_halt) X(gb_ime) X(gb_frame) X(lcd_blank) X(cart_is_mbc3O) \
 X(mbc) X(cart_ram) X(num_rom_banks_mask) X(num_ram_banks) \
 X(selected_rom_bank) X(cart_ram_bank) X(enable_cart_ram) X(cart_mode_select) \
 X(counter.lcd_count) X(counter.div_count) X(counter.tima_count) \
 X(counter.serial_count) X(counter.rtc_count) X(counter.lcd_off_count) \
 X(display.window_clear) X(display.WY) X(display.frame_skip_count) \
 X(display.interlace_count) X(direct.frame_skip) X(direct.interlace) X(direct.joypad)

#define GB_CP_ARRAYS(X) \
 X(gb.wram,sizeof(gb.wram)) X(gb.vram,sizeof(gb.vram)) \
 X(gb.oam,sizeof(gb.oam)) X(gb.hram_io,sizeof(gb.hram_io)) \
 X(gb.rtc_real.bytes,5) X(gb.rtc_latched.bytes,5) \
 X(gb.display.bg_palette,4) X(gb.display.sp_palette,8) \
 X(ram,ram_size)

#ifdef GB_HOST
static int checkpoint_write_picture(IoFile *f,const uint8_t *pixels){
#ifdef GB_ENABLE_TWO_BIT_GAME
    uint8_t line[GB_VIDEO_PITCH];
    for(unsigned y=0;y<144;y++){
        gb_expand_game_pixels(line,pixels+y*GB_VIDEO_GAME_PITCH,GB_VIDEO_GAME_PITCH);
        if(io_write(line,sizeof(line),f)!=sizeof(line))return 0;
    }
    return 1;
#else
    return io_write(pixels,GB_VIDEO_GAME_UI_BYTES,f)==GB_VIDEO_GAME_UI_BYTES;
#endif
}
static int checkpoint_write(IoFile *f){
    uint32_t header[4]={0x47425331,1,rom_size,ram_size},values[33];unsigned i=0;
#define GB_CP_GET(field) values[i++]=(uint32_t)gb.field;
    GB_CP_FIELDS(GB_CP_GET)
#undef GB_CP_GET
    if(io_write(header,sizeof(header),f)!=sizeof(header)||io_write(values,sizeof(values),f)!=sizeof(values))return 0;
#define GB_CP_WRITE(data,size) if(io_write(data,size,f)!=(size))return 0;
    GB_CP_ARRAYS(GB_CP_WRITE)
#undef GB_CP_WRITE
#ifdef GB_FRAME_BUFFER_SWAP
    gb_materialize_render_buffer();
#endif
    return checkpoint_write_picture(f,render_frame)&&checkpoint_write_picture(f,complete_frame);
}
#endif
static int checkpoint_read_picture(IoFile *f,uint8_t *pixels){
#ifdef GB_ENABLE_TWO_BIT_GAME
    if(io_read(frame,GB_VIDEO_GAME_UI_BYTES,f)!=GB_VIDEO_GAME_UI_BYTES)return 0;
    gb_compact_game_pixels(pixels,frame,GB_VIDEO_GAME_BYTES);
    return 1;
#else
    return io_read(pixels,GB_VIDEO_GAME_UI_BYTES,f)==GB_VIDEO_GAME_UI_BYTES;
#endif
}
static int checkpoint_read(IoFile *f){
    uint32_t header[4],values[33];unsigned i=0;
    if(io_read(header,sizeof(header),f)!=sizeof(header)||header[0]!=0x47425331||header[1]!=1||header[2]!=rom_size||header[3]!=ram_size)return 0;
    if(io_read(values,sizeof(values),f)!=sizeof(values))return 0;
    emulator_sync_draw();
#define GB_CP_SET(field) gb.field=values[i++];
    GB_CP_FIELDS(GB_CP_SET)
#undef GB_CP_SET
#define GB_CP_READ(data,size) if(io_read(data,size,f)!=(size))return 0;
    GB_CP_ARRAYS(GB_CP_READ)
#undef GB_CP_READ
    if(!checkpoint_read_picture(f,render_frame)||!checkpoint_read_picture(f,complete_frame))return 0;
#ifdef GB_FRAME_BUFFER_SWAP
    memset(render_written,1,sizeof(render_written));
#endif
    gb.cpu_error=false;
#ifdef PEANUT_GB_BATCH_TIMING
    gb.timer_pending=0;__gb_update_deadline(&gb);
#endif
    refresh_read_map(&gb);
#ifdef PEANUT_GB_PACKED_LCD
    gb9288_invalidate_video_cache();
#endif
    frame_count=frame_active=frame_steps=0;rendered_frame_count=game_present_count=video_submit_count=0;
    core_fault=ram_dirty=0;
#ifdef GB_ENABLE_TWO_BIT_GAME
    gb_expand_game_pixels(frame,complete_frame,GB_VIDEO_GAME_BYTES);
#else
    memcpy(frame,complete_frame,sizeof(complete_frame));
#endif
    return 1;
}
