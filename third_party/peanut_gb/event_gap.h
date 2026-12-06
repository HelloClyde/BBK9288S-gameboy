/* Bound idle execution by the next peripheral event, using absolute line
 * positions. A scanline is 456 cycles; mode boundaries are 80 and 252. */
static uint_fast32_t __gb_event_gap(uint_fast32_t target,uint_fast32_t current){
    return current>=target?1:target-current;
}
static inline unsigned __gb_serial_clocked(const struct gb_s *gb){
    unsigned sc=gb->hram_io[IO_SC];
    if(!(sc&SERIAL_SC_TX_START))return 0;
#ifdef GB_ENABLE_IDLE_EXTERNAL_SERIAL
    /* An unplugged link cannot supply edges to an external-clock transfer. */
    return (sc&SERIAL_SC_CLOCK_SRC)||gb->gb_serial_tx||gb->gb_serial_rx;
#else
    return 1;
#endif
}
#if defined(GB_ENABLE_LCD_EVENT_BATCH) && defined(PEANUT_GB_BATCH_TIMING) && ENABLE_LCD
#define PEANUT_GB_LCD_EVENT_BATCH 1
#ifdef GB_ENABLE_LYC_EVENT_BATCH
#define PEANUT_GB_LYC_EVENT_BATCH 1
#define GB_LCD_UNBATCHED_STAT_IRQS (STAT_MODE_0_INTR|STAT_MODE_1_INTR|STAT_MODE_2_INTR)
#else
#define GB_LCD_UNBATCHED_STAT_IRQS (STAT_MODE_0_INTR|STAT_MODE_1_INTR|STAT_MODE_2_INTR|STAT_LYC_INTR)
#endif
static inline unsigned __gb_visible_mode(uint_fast32_t cycles){
    if(cycles<LCD_MODE2_OAM_SCAN_END)return IO_STAT_MODE_OAM_SCAN;
    return cycles<LCD_MODE3_LCD_DRAW_END?IO_STAT_MODE_LCD_DRAW:IO_STAT_MODE_HBLANK;
}

static inline unsigned __gb_lcd_batch_active(const struct gb_s *gb){
    unsigned status=gb->hram_io[IO_STAT];
    return !gb->gb_halt&&(gb->hram_io[IO_LCDC]&LCDC_ENABLE)&&gb->hram_io[IO_LY]<LCD_HEIGHT&&
        !(status&GB_LCD_UNBATCHED_STAT_IRQS)&&gb->counter.lcd_count<LCD_LINE_CYCLES&&
        (status&STAT_MODE)==__gb_visible_mode(gb->counter.lcd_count);
}

/* Report coincidence on the final line and latch an interrupt on entry
 * to the comparison line, even when one span advances several lines. */
static inline unsigned __gb_visible_lyc(struct gb_s *gb,unsigned stat,unsigned first,unsigned last){
    unsigned lyc=gb->hram_io[IO_LYC];
#ifdef PEANUT_GB_LYC_EVENT_BATCH
    if((stat&STAT_LYC_INTR)&&first<lyc&&lyc<=last)gb->hram_io[IO_IF]|=LCDC_INTR;
#else
    (void)first;
#endif
    return (stat&~STAT_LYC_COINC)|(last==lyc?STAT_LYC_COINC:0);
}

static inline unsigned __gb_lcd_render_visible(const struct gb_s *gb){
    return !gb->lcd_blank&&gb->display.lcd_draw_line&&(!gb->direct.frame_skip||gb->display.frame_skip_count);
}

static inline uint_fast32_t __gb_visible_deadline(unsigned line,uint_fast32_t count,unsigned render){
    if(!render)return (LCD_HEIGHT-line)*LCD_LINE_CYCLES-count;
    if(count<LCD_MODE2_OAM_SCAN_END)return LCD_MODE2_OAM_SCAN_END-count;
    return LCD_LINE_CYCLES-count+(line<LCD_HEIGHT-1?LCD_MODE2_OAM_SCAN_END:0);
}
#ifdef GB_ENABLE_VBLANK_EVENT_BATCH
#define PEANUT_GB_VBLANK_EVENT_BATCH 1
static inline unsigned __gb_vblank_batch_active(const struct gb_s *gb){
    unsigned line=gb->hram_io[IO_LY];
    return !gb->gb_halt&&(gb->hram_io[IO_LCDC]&LCDC_ENABLE)&&line>=LCD_HEIGHT&&line<LCD_VERT_LINES&&
        (gb->hram_io[IO_STAT]&STAT_MODE)==IO_STAT_MODE_VBLANK&&gb->counter.lcd_count<LCD_LINE_CYCLES;
}

static inline uint_fast32_t __gb_vblank_deadline(const struct gb_s *gb){
    unsigned line=gb->hram_io[IO_LY],next=LCD_VERT_LINES,lyc=gb->hram_io[IO_LYC];
    if((gb->hram_io[IO_STAT]&STAT_LYC_INTR)&&lyc>line&&lyc<next)next=lyc;
    return (next-line)*LCD_LINE_CYCLES-gb->counter.lcd_count;
}
#endif

static inline unsigned __gb_lcd_register_batch_active(const struct gb_s *gb){
#ifdef PEANUT_GB_VBLANK_EVENT_BATCH
    if(__gb_vblank_batch_active(gb))return 1;
#endif
    return __gb_lcd_batch_active(gb);
}
#endif

static inline uint_fast32_t __gb_limit_lyc(const struct gb_s *gb,uint_fast32_t next){
#ifdef PEANUT_GB_LYC_EVENT_BATCH
    if((gb->hram_io[IO_STAT]&STAT_LYC_INTR)&&(gb->hram_io[IO_LCDC]&LCDC_ENABLE)){
        unsigned line=gb->hram_io[IO_LY],lyc=gb->hram_io[IO_LYC];
        if(line<lyc&&lyc<=LCD_HEIGHT){
            uint_fast32_t gap=__gb_event_gap((lyc-line)*LCD_LINE_CYCLES,gb->counter.lcd_count);
            if(gap<next)return gap;
        }
    }
#else
    (void)gb;
#endif
    return next;
}

#if defined(GB_ENABLE_TIMER_OVERFLOW_BATCH) && defined(PEANUT_GB_BATCH_TIMING)
#define PEANUT_GB_TIMER_OVERFLOW_BATCH 1
static inline unsigned __gb_tima_shift(unsigned tac){
    static const uint8_t shifts[4]={10,4,6,8};
    return shifts[tac&3];
}

static inline void __gb_advance_tima(struct gb_s *gb,uint_fast32_t cycles){
    unsigned shift=__gb_tima_shift(gb->hram_io[IO_TAC]);
    uint_fast32_t total=gb->counter.tima_count+cycles;
    uint_fast32_t ticks=total>>shift;
    gb->counter.tima_count=total&((1u<<shift)-1);
    unsigned tima=gb->hram_io[IO_TIMA],until_overflow=256u-tima;
    if(ticks>=until_overflow){
        gb->hram_io[IO_IF]|=TIMER_INTR;
        tima=gb->hram_io[IO_TMA];
        ticks-=until_overflow;
        if(ticks>=256u-tima)ticks%=256u-tima;
    }
    gb->hram_io[IO_TIMA]=(uint8_t)(tima+ticks);
}
#endif

static inline uint_fast32_t __gb_limit_peripheral(const struct gb_s *gb,uint_fast32_t next){
#ifndef PEANUT_GB_TIMER_OVERFLOW_BATCH
    static const uint_fast16_t rates[4]={1024,16,64,256};
#endif
    uint_fast32_t gap;
    if(gb->hram_io[IO_TAC]&IO_TAC_ENABLE_MASK){
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
        uint_fast32_t overflow=(256u-gb->hram_io[IO_TIMA])<<__gb_tima_shift(gb->hram_io[IO_TAC]);
        gap=__gb_event_gap(overflow,gb->counter.tima_count);
#else
        gap=__gb_event_gap(rates[gb->hram_io[IO_TAC]&3],gb->counter.tima_count);
#endif
        if(gap<next)next=gap;
    }
    if(__gb_serial_clocked(gb)){
        gap=gb->counter.serial_count==0&&gb->gb_serial_tx?1:__gb_event_gap(SERIAL_CYCLES,gb->counter.serial_count);
        if(gap<next)next=gap;
    }
    return __gb_limit_lyc(gb,next);
}

static uint_fast32_t __gb_next_event(struct gb_s *gb){
    uint_fast32_t next;
    if(!(gb->hram_io[IO_LCDC]&LCDC_ENABLE))next=__gb_event_gap(LCD_FRAME_CYCLES,gb->counter.lcd_off_count);
#ifdef PEANUT_GB_LCD_EVENT_BATCH
    else if(__gb_lcd_batch_active(gb))
        next=__gb_visible_deadline(gb->hram_io[IO_LY],gb->counter.lcd_count,__gb_lcd_render_visible(gb));
#ifdef PEANUT_GB_VBLANK_EVENT_BATCH
    else if(__gb_vblank_batch_active(gb))next=__gb_vblank_deadline(gb);
#endif
#endif
    else{
        unsigned mode=gb->hram_io[IO_STAT]&STAT_MODE;
        unsigned target=mode==IO_STAT_MODE_OAM_SCAN?LCD_MODE2_OAM_SCAN_END:
            mode==IO_STAT_MODE_LCD_DRAW?LCD_MODE3_LCD_DRAW_END:LCD_LINE_CYCLES;
        next=__gb_event_gap(target,gb->counter.lcd_count);
    }
    return __gb_limit_peripheral(gb,next);
}
