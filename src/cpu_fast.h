#ifndef GB9288_CPU_FAST_H
#define GB9288_CPU_FAST_H
static inline __attribute__((always_inline)) unsigned gb9288_delay8_loop(struct gb_s *g,struct cpu_registers_s *r,uint16_t pc,unsigned opcode,unsigned budget){
    const uint8_t *code;uint8_t *counter;unsigned index=(opcode>>3)&7,value,count,limit;
    if(g->timer_next<=16||budget<2)return 0;
    if(pc>=0xff80&&pc<=0xfffd)code=g->hram_io+(pc&255);
    else{
        unsigned offset=pc&4095;
        if(offset>4093||!read_map[pc>>12])return 0;
        code=read_map[pc>>12]+offset;
    }
    if(code[1]!=0x20||code[2]!=0xfd)return 0;
    switch(index){
    case 0:counter=&r->bc.bytes.b;break;case 1:counter=&r->bc.bytes.c;break;
    case 2:counter=&r->de.bytes.d;break;case 3:counter=&r->de.bytes.e;break;
    case 4:counter=&r->hl.bytes.h;break;case 5:counter=&r->hl.bytes.l;break;
    case 7:counter=&r->a;break;default:return 0;
    }
    value=*counter;count=(unsigned)(g->timer_next-1)/16;limit=budget/2;if(count>limit)count=limit;
    limit=value?value-1:255;if(count>limit)count=limit;if(!count)return 0;
    value=(value-count)&255;*counter=(uint8_t)value;
    r->f.reg=(uint8_t)((r->f.reg&31)|64|((value&15)==15?32:0));r->pc.reg=pc;
    g->timer_pending+=count*16;g->timer_next-=count*16;return count*2;
}
static inline unsigned gb9288_ly_poll_length(const uint8_t *code,unsigned available){
    unsigned length;
    if(available<5||code[0]!=0xf0||code[1]!=IO_LY)return 0;
    if(code[2]==0xfe)length=6;
    else if(code[2]>=0xb8&&code[2]<=0xbd)length=5;
    else return 0;
    if(available<length||(code[length-2]&0xe7)!=0x20||code[length-1]!=(uint8_t)(0u-length))return 0;
    return length;
}

static inline unsigned gb9288_ly_poll_branch(const uint8_t *code,unsigned offset){
    unsigned length=256u-code[1];
    return (length==5||length==6)&&offset>=length-2&&
           gb9288_ly_poll_length(code-(length-2),length)==length;
}

static inline unsigned gb9288_ly_compare_flags(unsigned value,unsigned compared){
    return 64|(value==compared?128:0)|(value<compared?16:0)|
            ((value&15)<(compared&15)?32:0);
}

static inline unsigned gb9288_ly_poll_operand(const uint8_t *code,const struct cpu_registers_s *r){
    switch(code[2]){
    case 0xb8:return r->bc.bytes.b;
    case 0xb9:return r->bc.bytes.c;
    case 0xba:return r->de.bytes.d;
    case 0xbb:return r->de.bytes.e;
    case 0xbc:return r->hl.bytes.h;
    case 0xbd:return r->hl.bytes.l;
    default:return code[3];
    }
}

#if defined(GB_ENABLE_LY_POLL_LINES) && defined(PEANUT_GB_LCD_EVENT_BATCH) && defined(PEANUT_GB_FAST_HALT)
static inline unsigned gb9288_ly_wait_can_batch(const struct gb_s *g){
    return __gb_lcd_batch_active(g)&&!(g->hram_io[IO_TAC]&IO_TAC_ENABLE_MASK)&&
           !__gb_serial_clocked(g)&&!(g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR))&&
           g->display.lcd_draw_line==draw_line;
}

static inline __attribute__((always_inline)) void gb9288_advance_visible_lines(struct gb_s *g,
        unsigned line,unsigned before,unsigned elapsed){
    unsigned total=before+elapsed,passed=__gb_visible_lines(total);
    unsigned last_line=line+passed,last_cycle=total-passed*LCD_LINE_CYCLES;
    unsigned render=__gb_lcd_render_visible(g);
    if(render){
        unsigned draw=line+(before>=LCD_MODE2_OAM_SCAN_END);
        unsigned end=last_line+(last_cycle>=LCD_MODE2_OAM_SCAN_END);
#if defined(GB_ENABLE_LY_PACKED_RANGE) && defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
        if(end>=draw+4&&!g->direct.interlace){
#ifdef GB_ENABLE_VISIBLE_RANGE_REUSE
            /* A range ending at line 143 can publish and reuse a complete
             * cached suffix, just like the existing HALT renderer. */
            if(end==LCD_HEIGHT)gb9288_packed_halt_draw(g,draw);
            else
#endif
                gb9288_packed_draw_range(g,draw,end);
        }else
#endif
        for(;draw<end;draw++){
            g->hram_io[IO_LY]=(uint8_t)draw;
            __gb_draw_line(g);
        }
    }
    __gb_idle_clock(g,elapsed);
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    /* Deferred drawing stops at the first serial, TIMA or LYC event. */
    if(g->hram_io[IO_TAC]&IO_TAC_ENABLE_MASK)__gb_advance_tima(g,elapsed);
    if(__gb_serial_clocked(g))g->counter.serial_count+=elapsed;
#endif
    g->counter.lcd_count=last_cycle;
    g->hram_io[IO_LY]=(uint8_t)last_line;
    unsigned stat=g->hram_io[IO_STAT];
    if(passed)stat=__gb_visible_lyc(g,stat,line,last_line);
    g->hram_io[IO_STAT]=(uint8_t)((stat&~STAT_MODE)|__gb_visible_mode(last_cycle));
    g->timer_pending=0;
    /* The entire span was proven visible and batchable by the caller. */
    g->timer_next=__gb_limit_peripheral(g,__gb_visible_deadline(last_line,last_cycle,render));
}

/* A taken JR NZ can leave the CPU in the proven loop through many visible
 * lines. Stop before the first read that can exit it. */
static __attribute__((noinline)) unsigned gb9288_poll_visible_lines(struct gb_s *g,
        struct cpu_registers_s *r,unsigned compared,unsigned period,unsigned current_cycles,unsigned budget){
    if(!gb9288_ly_wait_can_batch(g))return 0;
    unsigned line=g->hram_io[IO_LY],before=g->counter.lcd_count,pending=g->timer_pending;
    unsigned stop=compared>line&&compared<LCD_HEIGHT?compared:LCD_HEIGHT;
    unsigned start=before+pending+current_cycles;
    unsigned limit=before+__gb_limit_lyc(g,(stop-line)*LCD_LINE_CYCLES-before);
    if(start+period>=limit)return 0;
    unsigned room=limit-start-1;
    unsigned count=period==32?room/32:room/28;
    if(count>budget/3)count=budget/3;
    unsigned cycles=count*period;
    if(cycles<g->timer_next)return 0;

    unsigned last=line+__gb_visible_lines(start+cycles-period);
    r->a=(uint8_t)last;
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(last,compared));
    gb9288_advance_visible_lines(g,line,before,pending+cycles);
    return count*3;
}

#ifdef GB_ENABLE_NATIVE_LY_WAIT_EXIT
#define GB_NATIVE_LY_WAIT_EXIT 1
static unsigned gb9288_native_run_hram(struct gb_s *,unsigned);
/* Run whole LY polling iterations within the budget and before VBlank.
 * Leave PC at the first read when the wait extends beyond this batch. */
static __attribute__((noinline)) unsigned gb9288_poll_exit(struct gb_s *g,struct cpu_registers_s *r,unsigned budget){
    unsigned pc=r->pc.reg,offset=pc&4095;
    if(pc>=0x8000){
        if(pc-0xff80u<0x7fu)return gb9288_native_run_hram(g,budget);
        return 0;
    }
    if(budget<3)return 0;
    const uint8_t *page=read_map[pc>>12];
    if(!page||page[offset]!=0xf0)return 0;
    const uint8_t *code=page+offset;
    unsigned length=gb9288_ly_poll_length(code,4096-offset);
    if(!length)return 0;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    if(!__gb_lcd_batch_active(g)||g->display.lcd_draw_line!=draw_line||
            (g->gb_ime&&(g->hram_io[IO_IF]&g->hram_io[IO_IE]&ANY_INTR)))return 0;
#else
    if(!gb9288_ly_wait_can_batch(g))return 0;
#endif
    unsigned line=g->hram_io[IO_LY],compared=gb9288_ly_poll_operand(code,r);
    unsigned before=g->counter.lcd_count,pending=g->timer_pending,start=before+pending;
    unsigned vblank=(LCD_HEIGHT-line)*LCD_LINE_CYCLES;
#ifdef PEANUT_GB_TIMER_OVERFLOW_BATCH
    vblank=before+__gb_limit_peripheral(g,vblank-before);
#else
    vblank=before+__gb_limit_lyc(g,vblank-before);
#endif
    if(start>=vblank)return 0;
    /* LY increases until the frame boundary. Find the earliest scanline
     * that can make the branch fall through, then preserve its read value. */
    unsigned ly=line+__gb_visible_lines(start),stop=LCD_HEIGHT;
    unsigned branch=code[length-2];
    if(branch==0x20&&compared>=ly)stop=compared;
    if(branch==0x28)stop=ly==compared?ly+1:ly;
    if(branch==0x30&&ly<compared)stop=ly;
    if(branch==0x38)stop=compared>ly?compared:ly;
    unsigned period=length==6?32:28,room=vblank-start-1;
    unsigned count=period==32?room/32:room/28,available=budget/3;
    if(count>available)count=available;
    if(stop<LCD_HEIGHT){
        unsigned target=(stop-line)*LCD_LINE_CYCLES;
        unsigned distance=target>start?target-start:0;
        unsigned taken=period==32?(distance+31)/32:(distance+27)/28;
        unsigned cycles=taken*period+period-4;
        if(taken<available&&cycles<=room){
            unsigned last=line+__gb_visible_lines(start+taken*period);
            r->a=(uint8_t)last;
            r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(last,compared));
            r->pc.reg=(uint16_t)(pc+length);
            gb9288_advance_visible_lines(g,line,before,pending+cycles);
            return (taken+1)*3;
        }
        if(count>taken)count=taken;
    }
    if(!count)return 0;
    unsigned cycles=count*period,last=line+__gb_visible_lines(start+cycles-period);
    r->a=(uint8_t)last;
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(last,compared));
    gb9288_advance_visible_lines(g,line,before,pending+cycles);
    return count*3;
}
#endif
#endif

static inline __attribute__((always_inline)) unsigned gb9288_poll_loop(struct gb_s *g,struct cpu_registers_s *r,unsigned branch,unsigned current_cycles,
        unsigned budget,unsigned *extra_cycles){
    uint16_t pc=r->pc.reg;unsigned offset=pc&4095,count;
    const uint8_t *page,*code;
    if(pc>=0x8000||offset>4091||budget<3)return 0;
    page=read_map[pc>>12];if(!page)return 0;code=page+offset;
    /* LDH A,(LY); CP register/immediate; JR condition,back. LY stays constant
     * before the next LCD event; no other register read is elided. */
    unsigned length=gb9288_ly_poll_length(code,4096-offset);
    if(!length||code[length-2]!=branch)return 0;
    if(r->a!=g->hram_io[IO_LY])return 0;
    unsigned compared=gb9288_ly_poll_operand(code,r),period=length==6?32:28;
    /* A caller may jump directly into the conditional branch. Prove its
     * flags already agree with the next compare before dropping iterations. */
    if((r->f.reg&240)!=gb9288_ly_compare_flags(r->a,compared))return 0;
#if defined(GB_ENABLE_LY_POLL_LINES) && defined(PEANUT_GB_LCD_EVENT_BATCH) && defined(PEANUT_GB_FAST_HALT)
    if(branch==0x20){
        unsigned fast=gb9288_poll_visible_lines(g,r,compared,period,current_cycles,budget);
        if(fast){*extra_cycles=0;return fast;}
    }
#endif
    unsigned deadline=g->timer_next;
    if(deadline<=current_cycles+period)return 0;
#ifdef PEANUT_GB_LCD_EVENT_BATCH
    /* Deferred LCD advancement does not make LY constant across scanlines. */
    if(__gb_lcd_register_batch_active(g)){
        uint_fast32_t position=g->counter.lcd_count+g->timer_pending;
        if(position+current_cycles+period>=LCD_LINE_CYCLES)return 0;
        unsigned until_ly=LCD_LINE_CYCLES-position;
        if(deadline>until_ly)deadline=until_ly;
    }
#endif
    count=length==6?(deadline-current_cycles-1)/32:(deadline-current_cycles-1)/28;
    if(count>budget/3)count=budget/3;
    *extra_cycles=count*period;return count*3;
}

static inline unsigned gb9288_fill_counter_pair(const uint8_t *code){
    return (code[0]==0x78&&code[1]==0xb1)||(code[0]==0x79&&code[1]==0xb0);
}

static inline unsigned gb9288_fill_register_loop(const uint8_t *code){
    return (code[-1]==0x7a||code[-1]==0xaf)&&code[1]==0x0b&&
           gb9288_fill_counter_pair(code+2)&&code[4]==0x20&&code[5]==0xf9;
}

static inline __attribute__((always_inline)) unsigned gb9288_fill_before_event(
        struct gb_s *g,struct cpu_registers_s *r,uint16_t pc,unsigned opcode,unsigned budget,
        unsigned deadline,unsigned finish,unsigned *elapsed){
    const uint8_t *page,*code;uint8_t *dest;unsigned offset=pc&4095;
    unsigned cycles,limit,count,value,address=r->hl.reg,left,word,flags=0;
    if(pc>=0x8000||offset<1||offset>4087)return 0;
    page=read_map[pc>>12];if(!page)return 0;code=page+offset;
    if(opcode==0x36){
        /* LD (HL),imm; INC HL; DEC BC; LD A,B; OR C; JR NZ,back. */
        if(code[2]!=0x23||code[3]!=0x0b||!gb9288_fill_counter_pair(code+4)||code[6]!=0x20||code[7]!=0xf8)return 0;
        value=code[1];cycles=48;
    }else{
        /* LD A,D or XOR A before the store. Complete taken iterations
         * return to the store with that same accumulator setup. */
        if(!gb9288_fill_register_loop(code))return 0;
        if(code[-1]==0xaf){value=0;flags=128;}
        else value=r->de.bytes.d;
        if(r->a!=value)return 0;
        cycles=40;
    }
    if(deadline<=cycles||budget<6)return 0;
    if(address>=0x8000&&address<0xa000){dest=g->vram+address-0x8000;limit=0xa000-address;}
    else if(address>=0xc000&&address<0xe000){dest=g->wram+address-0xc000;limit=0xe000-address;}
    else if(address>=0xe000&&address<0xfe00){dest=g->wram+address-0xe000;limit=0xfe00-address;}
#ifdef GB_ENABLE_MAPPED_CART_RAM
    else if((dest=gb9288_mapped_cart_byte(address))!=NULL)limit=0xc000-address;
#endif
    else return 0;
    count=(deadline-1)/cycles;if(count>limit)count=limit;
    limit=budget/6;if(count>limit)count=limit;
    unsigned counter=r->bc.reg?r->bc.reg:65536;
    limit=counter-!finish;if(count>limit)count=limit;
    if(!count)return 0;
#ifdef PEANUT_GB_PACKED_LCD
    if(address>=0x8000&&address<0xa000)gb9288_video_changed();
#endif
#ifdef GB_ENABLE_MAPPED_CART_RAM
    if(address>=0xa000&&address<0xc000&&!ram_dirty){
        for(unsigned i=0;i<count;i++)if(dest[i]!=value){ram_dirty=1;break;}
    }
#endif
    left=count;word=value*0x01010101u;
    while(left&&((uintptr_t)dest&3)){*dest++=(uint8_t)value;left--;}
    while(left>=4){*(gb_video_word_t *)dest=word;dest+=4;left-=4;}
    while(left--)*dest++=(uint8_t)value;
    r->bc.reg=(uint16_t)(r->bc.reg-count);
    r->hl.reg=(uint16_t)(address+count);
    r->a=opcode==0x36?(uint8_t)(r->bc.bytes.b|r->bc.bytes.c):(uint8_t)value;
    r->f.reg=(uint8_t)flags;r->pc.reg=pc;
    *elapsed=count*cycles;
    if(count==counter){
        /* The untaken branch also omits the accumulator reload at the
         * start of the next register-fill iteration. */
        r->a=0;r->f.reg=128;
        r->pc.reg=(uint16_t)(pc+(opcode==0x36?8:6));
        *elapsed-=opcode==0x36?4:8;
        return count*6-(opcode!=0x36);
    }
    return count*6;
}

static inline __attribute__((always_inline)) unsigned gb9288_fill_loop(
        struct gb_s *g,struct cpu_registers_s *r,uint16_t pc,unsigned opcode,unsigned budget){
    unsigned elapsed;
    unsigned steps=gb9288_fill_before_event(g,r,pc,opcode,budget,g->timer_next,0,&elapsed);
    if(steps){
        g->timer_pending+=elapsed;
        g->timer_next-=elapsed;
    }
    return steps;
}

/* Recognize a pure GB countdown loop, never a particular ROM or address.
 * Execute whole iterations only before the next hardware event. Leaving
 * the final iteration to the interpreter preserves exit flags and timing. */
static inline __attribute__((always_inline)) unsigned gb9288_delay_loop(struct gb_s *g,struct cpu_registers_s *r,uint16_t pc,unsigned opcode,unsigned budget){
    const uint8_t *page,*code;unsigned offset,index,nops,cycles,count,limit,value;
    int displacement;
    if(pc>=0x8000)return 0;
    offset=pc&4095;
    if(offset<8||offset>4090)return 0;
    page=read_map[pc>>12];if(!page)return 0;code=page+offset;
    index=opcode>>4;
    if(code[1]!=0x78+index*2 || code[2]!=0xb1+index*2 || code[3]!=0x20)return 0;
    displacement=(int8_t)code[4];
    if(displacement>-5||displacement<-13)return 0;
    nops=(unsigned)(-displacement-5);
    for(count=1;count<=nops;count++)if(code[-(int)count]!=0)return 0;
    cycles=28+4*nops;
    if(g->timer_next<=cycles || budget<4+nops)return 0;
    count=(unsigned)(g->timer_next-1)/cycles;
    limit=budget/(4+nops);if(count>limit)count=limit;
    value=index==0?r->bc.reg:index==1?r->de.reg:r->hl.reg;
    limit=value?value-1:65535;if(count>limit)count=limit;
    if(!count)return 0;
    value=(value-count)&65535;
    if(index==0)r->bc.reg=(uint16_t)value;
    else if(index==1)r->de.reg=(uint16_t)value;
    else r->hl.reg=(uint16_t)value;
    r->a=(uint8_t)((value>>8)|(value&255));
    r->f.reg=0;r->pc.reg=pc;
    g->timer_pending+=count*cycles;g->timer_next-=count*cycles;
    return count*(4+nops);
}
#ifdef PEANUT_GB_BULK_TRANSFERS
#include "bulk_cpu.h"
#endif
#endif
