/* Fixed-width digest shared by the host and C33 device benchmarks. */
static uint32_t digest_bytes(uint32_t h,const void *p,unsigned n){
    const uint8_t *b=p;while(n--){h^=*b++;h*=16777619u;}return h;
}
/* Hash the same four-bit image bytes regardless of the LCD packing used. */
static uint32_t game_image_digest(void){
    uint32_t h=2166136261u;
#ifdef GB_ENABLE_TWO_BIT_GAME
    for(unsigned i=0;i<sizeof(complete_frame);i++){
        uint8_t packed=complete_frame[i];
        uint8_t pair[]={gb_expand_game_pair(packed>>4),gb_expand_game_pair(packed&15)};
        h=digest_bytes(h,pair,sizeof(pair));
    }
    return h;
#else
    return digest_bytes(h,complete_frame,sizeof(complete_frame));
#endif
}
static uint32_t state_digest(void){
    uint32_t words[]={gb.cpu_reg.a,gb.cpu_reg.f.reg,gb.cpu_reg.bc.reg,gb.cpu_reg.de.reg,
        gb.cpu_reg.hl.reg,gb.cpu_reg.sp.reg,gb.cpu_reg.pc.reg,
        gb.gb_halt,gb.gb_ime,gb.gb_frame,gb.lcd_blank,gb.cart_is_mbc3O,
        (uint32_t)gb.mbc,gb.cart_ram,gb.num_rom_banks_mask,gb.num_ram_banks,
        gb.selected_rom_bank,gb.cart_ram_bank,gb.enable_cart_ram,gb.cart_mode_select,
        gb.counter.lcd_count,gb.counter.div_count,gb.counter.tima_count,
        gb.counter.serial_count,gb.counter.rtc_count,gb.counter.lcd_off_count,
        gb.display.window_clear,gb.display.WY,gb.display.frame_skip_count,
        gb.display.interlace_count,gb.direct.frame_skip,gb.direct.interlace,gb.direct.joypad};
    uint32_t h=digest_bytes(2166136261u,words,sizeof(words));
    h=digest_bytes(h,gb.wram,sizeof(gb.wram));h=digest_bytes(h,gb.vram,sizeof(gb.vram));
    h=digest_bytes(h,gb.oam,sizeof(gb.oam));h=digest_bytes(h,gb.hram_io,sizeof(gb.hram_io));
    h=digest_bytes(h,gb.rtc_real.bytes,5);h=digest_bytes(h,gb.rtc_latched.bytes,5);
    h=digest_bytes(h,gb.display.bg_palette,4);h=digest_bytes(h,gb.display.sp_palette,8);
    return digest_bytes(h,ram,ram_size);
}
