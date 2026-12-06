/* While the CPU is idle and no timer/serial/STAT event can wake it, the
 * remaining visible lines have stable inputs. Advance directly to VBlank,
 * keeping callback clocks at the same points as ordinary event stepping. */
static void __gb_idle_clock(struct gb_s *gb,uint_fast32_t cycles){
#ifdef PEANUT_GB_RUNTIME_AUDIO
    gb9288_audio_count(gb,cycles);
#endif
    uint_fast32_t div=gb->counter.div_count+cycles;
    gb->hram_io[IO_DIV]+=(uint8_t)(div>>8);gb->counter.div_count=div&255;
    if(gb->mbc==3&&!(gb->rtc_real.reg.high&0x40)){
        gb->counter.rtc_count+=cycles;
        while(gb->counter.rtc_count>=RTC_CYCLES){
            gb->counter.rtc_count-=RTC_CYCLES;
            if(gb->rtc_real.reg.sec==63){gb->rtc_real.reg.sec=0;continue;}
            if(++gb->rtc_real.reg.sec!=60)continue;gb->rtc_real.reg.sec=0;
            if(gb->rtc_real.reg.min==63){gb->rtc_real.reg.min=0;continue;}
            if(++gb->rtc_real.reg.min!=60)continue;gb->rtc_real.reg.min=0;
            if(gb->rtc_real.reg.hour==31){gb->rtc_real.reg.hour=0;continue;}
            if(++gb->rtc_real.reg.hour!=24)continue;gb->rtc_real.reg.hour=0;
            if(++gb->rtc_real.reg.yday!=0)continue;
            if(gb->rtc_real.reg.high&1)gb->rtc_real.reg.high|=0x80;
            gb->rtc_real.reg.high^=1;
        }
    }
}
static __attribute__((noinline)) unsigned __gb_fast_halt_visible(struct gb_s *gb,uint_fast32_t incoming){
    unsigned first=gb->hram_io[IO_LY],count=gb->counter.lcd_count,mode=gb->hram_io[IO_STAT]&STAT_MODE;
    uint_fast32_t elapsed,last=0;unsigned line,render;
    if(gb->gb_frame||!(gb->hram_io[IO_LCDC]&LCDC_ENABLE)||first>=144||count>=456||
        (gb->hram_io[IO_TAC]&IO_TAC_ENABLE_MASK)||__gb_serial_clocked(gb)||
        (gb->hram_io[IO_STAT]&0x78)||(gb->hram_io[IO_IF]&gb->hram_io[IO_IE]))return 0;
    if((count<80&&mode!=IO_STAT_MODE_OAM_SCAN)||(count>=80&&count<252&&mode!=IO_STAT_MODE_LCD_DRAW)||
        (count>=252&&mode!=IO_STAT_MODE_HBLANK))return 0;
    elapsed=(144-first)*456u-count;if(incoming>elapsed)return 0;
    render=!gb->lcd_blank&&gb->display.lcd_draw_line&&!(gb->direct.frame_skip&&!gb->display.frame_skip_count);
#if defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
    if(render&&!gb->direct.interlace&&gb->display.lcd_draw_line==draw_line){
        /* The built-in renderer does not inspect the intermediate clock or
         * LCD mode. Fold the time advance into the VBlank transition. */
        GB_PHASE_START(ppu_start);
        gb9288_packed_halt_draw(gb,first+(mode!=IO_STAT_MODE_OAM_SCAN));
        GB_PHASE_ADD(ppu,ppu_start);
        render=0;
    }
#endif
    if(render)for(line=first;line<144;line++){
        uint_fast32_t target;
        if(line==first&&mode!=IO_STAT_MODE_OAM_SCAN)continue;
        target=(line-first)*456u+80-count;__gb_idle_clock(gb,target-last);last=target;
        gb->hram_io[IO_LY]=(uint8_t)line;gb->counter.lcd_count=80;
        if(line!=first)gb->hram_io[IO_STAT]=(gb->hram_io[IO_STAT]&~STAT_LYC_COINC)|(line==gb->hram_io[IO_LYC]?STAT_LYC_COINC:0);
        gb->hram_io[IO_STAT]=(gb->hram_io[IO_STAT]&~STAT_MODE)|IO_STAT_MODE_LCD_DRAW;
#ifdef PEANUT_GB_PERF_PHASES
        {GB_PHASE_START(ppu_start);
#endif
        __gb_draw_line(gb);
#ifdef PEANUT_GB_PERF_PHASES
        GB_PHASE_ADD(ppu,ppu_start);}
#endif
    }
    __gb_idle_clock(gb,elapsed-last);gb->counter.lcd_count=0;gb->hram_io[IO_LY]=144;
    gb->hram_io[IO_STAT]=(gb->hram_io[IO_STAT]&~(STAT_MODE|STAT_LYC_COINC))|IO_STAT_MODE_VBLANK|
        (gb->hram_io[IO_LYC]==144?STAT_LYC_COINC:0);
    gb->hram_io[IO_IF]|=VBLANK_INTR;gb->gb_frame=true;gb->lcd_blank=false;
    if(gb->direct.frame_skip)gb->display.frame_skip_count=!gb->display.frame_skip_count;
    if(gb->direct.interlace&&(!gb->direct.frame_skip||gb->display.frame_skip_count))
        gb->display.interlace_count=!gb->display.interlace_count;
    return 1;
}

#if defined(GB_ENABLE_TIMED_HALT_BATCH) && defined(PEANUT_GB_TIMER_OVERFLOW_BATCH) && \
    defined(PEANUT_GB_LCD_EVENT_BATCH) && defined(PEANUT_GB_PACKED_HALT_DRAW) && \
    defined(GB_ENABLE_LY_PACKED_RANGE) && PEANUT_GB_HIGH_LCD_ACCURACY
#define PEANUT_GB_TIMED_HALT 1
/* With the CPU halted, draw up to the next wake event in one pass. Link
 * callbacks and scanline interrupts retain their ordinary timing path. */
static __attribute__((noinline)) unsigned __gb_fast_halt_timed(struct gb_s *gb,uint_fast32_t incoming){
    unsigned line=gb->hram_io[IO_LY],count=gb->counter.lcd_count,stat=gb->hram_io[IO_STAT];
    if(gb->gb_frame||!(gb->hram_io[IO_LCDC]&LCDC_ENABLE)||line>=LCD_HEIGHT||count>=LCD_LINE_CYCLES||
            (stat&GB_LCD_UNBATCHED_STAT_IRQS)||(stat&STAT_MODE)!=__gb_visible_mode(count)||
            (gb->hram_io[IO_IF]&gb->hram_io[IO_IE])||
            gb->gb_serial_tx||gb->gb_serial_rx)return 0;
    unsigned render=__gb_lcd_render_visible(gb);
    if(render&&(gb->display.lcd_draw_line!=draw_line||gb->direct.interlace))return 0;
    unsigned vblank=(LCD_HEIGHT-line)*LCD_LINE_CYCLES-count;
    unsigned elapsed=__gb_limit_peripheral(gb,vblank);
    if(elapsed<incoming||elapsed<LCD_LINE_CYCLES)return 0;
    unsigned total=count+elapsed,passed=__gb_visible_lines(total);
    unsigned next=line+passed,next_count=total-passed*LCD_LINE_CYCLES;
    if(render){
        unsigned first=line+(count>=LCD_MODE2_OAM_SCAN_END);
        unsigned end=next+(next_count>=LCD_MODE2_OAM_SCAN_END);
        GB_PHASE_START(ppu_start);
        if(first<end){
            if(end==LCD_HEIGHT)gb9288_packed_halt_draw(gb,first);
            else gb9288_packed_draw_range(gb,first,end);
        }
        GB_PHASE_ADD(ppu,ppu_start);
    }
    __gb_idle_clock(gb,elapsed);
    __gb_advance_serial(gb,elapsed);
    if(gb->hram_io[IO_TAC]&IO_TAC_ENABLE_MASK)__gb_advance_tima(gb,elapsed);
    gb->counter.lcd_count=next_count;
    gb->hram_io[IO_LY]=(uint8_t)next;
    stat=__gb_visible_lyc(gb,stat,line,next)&~STAT_MODE;
    if(next==LCD_HEIGHT){
        gb->hram_io[IO_STAT]=(uint8_t)(stat|IO_STAT_MODE_VBLANK);
        gb->hram_io[IO_IF]|=VBLANK_INTR;
        gb->gb_frame=true;gb->lcd_blank=false;
        if(gb->direct.frame_skip)gb->display.frame_skip_count=!gb->display.frame_skip_count;
        if(gb->direct.interlace&&(!gb->direct.frame_skip||gb->display.frame_skip_count))
            gb->display.interlace_count=!gb->display.interlace_count;
    }else gb->hram_io[IO_STAT]=(uint8_t)(stat|__gb_visible_mode(next_count));
    return 1;
}
#endif
