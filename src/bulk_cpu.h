#ifndef GB9288_BULK_CPU_H
#define GB9288_BULK_CPU_H

enum { GB_BULK_COPY_BC=1, GB_BULK_COPY_C, GB_BULK_STACK_ROWS, GB_BULK_STRIDE, GB_BULK_FILL8,
       GB_BULK_COPY2_BC, GB_BULK_COPY_C_FROM_DE, GB_BULK_COPY_D_FROM_BC, GB_BULK_FILL_STRIDE4 };

static unsigned gb9288_bulk_kind(const uint8_t *code,unsigned bytes){
    if(bytes<4)return 0;
    switch(code[0]){
    case 0x0a:
        /* LD A,(BC); INC BC; LD (HL+),A; DEC D; JR NZ back. */
        return bytes>=6&&code[1]==0x03&&code[2]==0x22&&code[3]==0x15&&
               code[4]==0x20&&code[5]==0xfa?GB_BULK_COPY_D_FROM_BC:0;
    case 0x1a:
        /* LD A,(DE); INC DE; LD (HL+),A; DEC C; JR NZ back. */
        return bytes>=6&&code[1]==0x13&&code[2]==0x22&&code[3]==0x0d&&
               code[4]==0x20&&code[5]==0xfa?GB_BULK_COPY_C_FROM_DE:0;
    case 0x22:
        if(bytes>=7&&code[1]==0x23&&code[2]==0x23&&code[3]==0x23&&
                code[4]==5&&code[5]==0x20&&code[6]==0xf9)return GB_BULK_FILL_STRIDE4;
        /* LD (HL+),A; DEC B/C/D/E; JR NZ back. */
        return (code[1]&0xe7)==5&&code[2]==0x20&&code[3]==0xfc?GB_BULK_FILL8:0;
    case 0x2a:
        /* LD A,(HL+); LD (DE),A; INC DE; decrement count; JR NZ. */
        if(bytes<6||code[1]!=0x12||code[2]!=0x13)return 0;
        if(code[3]==0x0d&&code[4]==0x20&&code[5]==0xfa)return GB_BULK_COPY_C;
        if(bytes>=8&&code[3]==0x0b&&code[4]==0x79&&code[5]==0xb0&&
           code[6]==0x20&&code[7]==0xf8)return GB_BULK_COPY_BC;
        /* The same copy loop can emit each source byte twice. */
        if(bytes>=10&&code[3]==0x12&&code[4]==0x13&&code[5]==0x0b&&code[6]==0x79&&
           code[7]==0xb0&&code[8]==0x20&&code[9]==0xf6)return GB_BULK_COPY2_BC;
        return 0;
    case 0xd1:
        /* POP DE; LD (HL),E; INC L; LD (HL),D; INC L. */
        return bytes>=5&&code[1]==0x73&&code[2]==0x2c&&code[3]==0x72&&code[4]==0x2c?
            GB_BULK_STACK_ROWS:0;
    case 0xbd:
        /* CP L; RET Z; LD (HL),B; ADD HL,DE; JR back. */
        return bytes>=6&&code[1]==0xc8&&code[2]==0x70&&code[3]==0x19&&code[4]==0x18&&
               code[5]==0xfa?GB_BULK_STRIDE:0;
    default:return 0;
    }
}

static inline unsigned gb9288_bulk_min(unsigned a,unsigned b){return a<b?a:b;}

static const uint8_t *gb9288_bulk_source(struct gb_s *g,unsigned address,unsigned *limit){
    const uint8_t *page=read_map[address>>12];
    if(page){*limit=4096-(address&4095);return page+(address&4095);}
    if(address>=0xff80&&address<0xffff){*limit=0xffff-address;return g->hram_io+(address&255);}
    return NULL;
}

static uint8_t *gb9288_bulk_destination(struct gb_s *g,unsigned address,unsigned *limit){
    if(address>=0x8000&&address<0xa000){*limit=0xa000-address;return g->vram+address-0x8000;}
    if(address>=0xc000&&address<0xe000){*limit=0xe000-address;return g->wram+address-0xc000;}
    if(address>=0xe000&&address<0xfe00){*limit=0xfe00-address;return g->wram+address-0xe000;}
    if(address>=0xff80&&address<0xffff){*limit=0xffff-address;return g->hram_io+(address&255);}
#ifdef GB_ENABLE_MAPPED_CART_RAM
    uint8_t *cart=gb9288_mapped_cart_byte(address);
    if(cart){*limit=0xc000-address;return cart;}
#endif
    return NULL;
}

static void gb9288_bulk_store(struct gb_s *g,uint8_t *dest,unsigned address,uint8_t value){
#ifdef PEANUT_GB_PACKED_LCD
    if(address>=0x8000&&address<0xa000){
        gb9288_vram_write(g,address-0x8000,value);
        return;
    }
#else
    (void)g;(void)address;
#endif
#ifdef GB_ENABLE_MAPPED_CART_RAM
    if(address>=0xa000&&address<0xc000&&*dest!=value)ram_dirty=1;
#endif
    *dest=value;
}

static unsigned gb9288_bulk_stride(struct cpu_registers_s *r,struct gb_s *g,unsigned limit){
    unsigned address=r->hl.reg,stride=r->de.reg,previous=address,sum=address,count=0;
    while(count<limit&&address-0xc000u<0x2000u&&(uint8_t)address!=r->a){
        g->wram[address-0xc000]=r->bc.bytes.b;
        previous=address;sum=address+stride;address=(uint16_t)sum;
        count++;
    }
    if(count){
        r->hl.reg=(uint16_t)address;
        r->f.reg=(uint8_t)((r->f.reg&15)|(((sum^previous^stride)&0x1000)>>7)|((sum>>12)&16));
    }
    return count;
}

static unsigned gb9288_bulk_stack(struct cpu_registers_s *r,struct gb_s *g,
        const uint8_t *code,unsigned bytes,unsigned capacity){
    unsigned dest_limit,source_limit,address=r->hl.reg;
    const uint8_t *source=gb9288_bulk_source(g,r->sp.reg,&source_limit);
    uint8_t *dest=gb9288_bulk_destination(g,address,&dest_limit);
    if(!source||!dest)return 0;
    capacity=gb9288_bulk_min(capacity,gb9288_bulk_min(source_limit,dest_limit)/2);
    capacity=gb9288_bulk_min(capacity,(256-r->hl.bytes.l)/2);
    unsigned count=0;
    while(count<capacity&&bytes>=5&&code[0]==0xd1&&code[1]==0x73&&code[2]==0x2c&&
          code[3]==0x72&&code[4]==0x2c){
        uint8_t low=source[0],high=source[1];
        gb9288_bulk_store(g,dest,address,low);
        gb9288_bulk_store(g,dest+1,address+1,high);
        r->de.bytes.e=low;r->de.bytes.d=high;
        source+=2;dest+=2;address+=2;code+=5;bytes-=5;count++;
    }
    if(count){
        r->sp.reg=(uint16_t)(r->sp.reg+count*2);
        r->hl.bytes.l=(uint8_t)address;
        r->f.reg=(uint8_t)((r->f.reg&31)|pgb_inc_flags[r->hl.bytes.l]);
    }
    return count;
}

static unsigned gb9288_bulk_copy(struct cpu_registers_s *r,struct gb_s *g,unsigned kind,unsigned capacity,unsigned finish){
    unsigned from_de=kind==GB_BULK_COPY_C_FROM_DE;
    unsigned from_bc=kind==GB_BULK_COPY_D_FROM_BC;
    uint16_t *source_reg=from_bc?&r->bc.reg:from_de?&r->de.reg:&r->hl.reg;
    uint16_t *dest_reg=(from_de||from_bc)?&r->hl.reg:&r->de.reg;
    uint8_t *counter8=from_bc?&r->de.bytes.d:&r->bc.bytes.c;
    unsigned dest_limit,source_limit,address=*dest_reg;
    const uint8_t *source=gb9288_bulk_source(g,*source_reg,&source_limit);
    uint8_t *dest=gb9288_bulk_destination(g,address,&dest_limit);
    if(!source||!dest)return 0;

    unsigned doubled=kind==GB_BULK_COPY2_BC,full_counter=kind==GB_BULK_COPY_BC||doubled;
    unsigned counter=full_counter?r->bc.reg:*counter8;
    if(!counter)counter=full_counter?65536:256;
    unsigned count=gb9288_bulk_min(capacity,counter-!finish);
    count=gb9288_bulk_min(count,gb9288_bulk_min(source_limit,dest_limit>>doubled));
    if(!count)return 0;

    uint8_t value=0;
    unsigned tracked=address>=0x8000&&address<0xa000;
#ifdef PEANUT_GB_PACKED_LCD
    /* Large transfers with the LCD off can invalidate the decode cache once. */
    if(tracked&&count>=8&&!(g->hram_io[IO_LCDC]&LCDC_ENABLE)){
        gb9288_video_changed();tracked=0;
    }
#endif
#ifdef GB_ENABLE_MAPPED_CART_RAM
    if(address>=0xa000&&address<0xc000&&!ram_dirty)tracked=1;
#endif
    if(doubled){
        for(unsigned i=0;i<count;i++){
            value=source[i];
            if(tracked){
                gb9288_bulk_store(g,dest+i*2,address+i*2,value);
                gb9288_bulk_store(g,dest+i*2+1,address+i*2+1,value);
            }else dest[i*2]=dest[i*2+1]=value;
        }
    }else if(tracked){
        for(unsigned i=0;i<count;i++){
            value=source[i];gb9288_bulk_store(g,dest+i,address+i,value);
        }
    }else{
        uintptr_t from=(uintptr_t)source,to=(uintptr_t)dest;
        if(to+count<=from||from+count<=to)memcpy(dest,source,count);
        else for(unsigned i=0;i<count;i++)dest[i]=source[i];
        value=dest[count-1];
    }
    *source_reg=(uint16_t)(*source_reg+count);*dest_reg=(uint16_t)(*dest_reg+(count<<doubled));
    if(full_counter){
        r->bc.reg=(uint16_t)(counter-count);
        r->a=r->bc.bytes.b|r->bc.bytes.c;r->f.reg=r->a?0:128;
    }else{
        *counter8=(uint8_t)(counter-count);
        r->a=value;r->f.reg=(uint8_t)((r->f.reg&31)|pgb_dec_flags[*counter8]);
    }
    return count;
}

static unsigned gb9288_bulk_fill8(struct cpu_registers_s *r,struct gb_s *g,unsigned opcode,unsigned capacity,unsigned finish,unsigned stride4){
    uint8_t *counter;
    switch(opcode){
    case 0x05:counter=&r->bc.bytes.b;break;
    case 0x0d:counter=&r->bc.bytes.c;break;
    case 0x15:counter=&r->de.bytes.d;break;
    default:counter=&r->de.bytes.e;break;
    }
    unsigned address=r->hl.reg,dest_limit;
    uint8_t *dest=gb9288_bulk_destination(g,address,&dest_limit);
    if(!dest)return 0;
    if(stride4){
        if((address<0xc000||address>=0xfe00)&&
                !(address>=0x9800&&address<0xa000))return 0;
        dest_limit=(dest_limit+3)/4;
    }
    unsigned remaining=(*counter?*counter:256)-!finish;
    unsigned count=gb9288_bulk_min(gb9288_bulk_min(remaining,dest_limit),capacity);
    if(!count)return 0;

    unsigned tracked=address>=0x8000&&address<0xa000;
#ifdef GB_ENABLE_MAPPED_CART_RAM
    if(address>=0xa000&&address<0xc000&&!ram_dirty)tracked=1;
#endif
    if(stride4){
        if(tracked){
            for(unsigned i=0;i<count;i++)gb9288_bulk_store(g,dest+i*4,address+i*4,r->a);
        }else for(unsigned i=0;i<count;i++)dest[i*4]=r->a;
    }else if(tracked){
        for(unsigned i=0;i<count;i++)gb9288_bulk_store(g,dest+i,address+i,r->a);
    }else memset(dest,r->a,count);
    r->hl.reg=(uint16_t)(r->hl.reg+(count<<(stride4?2:0)));
    *counter=(uint8_t)(*counter-count);
    r->f.reg=(uint8_t)((r->f.reg&31)|pgb_dec_flags[*counter]);
    return count;
}

enum { GB_BULK_KEEP_EXIT, GB_BULK_RAM_ONLY, GB_BULK_BEFORE_DRAW };
static inline __attribute__((always_inline)) unsigned gb9288_bulk_before_event(
        struct gb_s *g,struct cpu_registers_s *r,uint16_t pc,unsigned budget,
        unsigned deadline,unsigned mode,unsigned *elapsed){
    if(budget<3||deadline<=24||pc>=0x8000||!read_map[pc>>12])return 0;
    unsigned offset=pc&4095,bytes=4096-offset;
    const uint8_t *code=read_map[pc>>12]+offset;
    unsigned kind=gb9288_bulk_kind(code,bytes);
    if(!kind)return 0;
#ifdef GB_DISABLE_BULK_STACK_ROWS
    if(kind==GB_BULK_STACK_ROWS)return 0;
#endif
    if(mode==GB_BULK_RAM_ONLY){
        unsigned dest=kind==GB_BULK_COPY_BC||kind==GB_BULK_COPY_C||kind==GB_BULK_COPY2_BC?
            r->de.reg:r->hl.reg;
        if(dest>=0x8000&&dest<0xa000)return 0;
    }

    unsigned steps=5,cycles=40,capacity;
    unsigned before_event=deadline-1;
    switch(kind){
    case GB_BULK_COPY_BC:
        steps=7;cycles=52;capacity=gb9288_bulk_min(budget/7,before_event/52);break;
    case GB_BULK_COPY2_BC:
        steps=9;cycles=68;capacity=gb9288_bulk_min(budget/9,before_event/68);break;
    case GB_BULK_STACK_ROWS:
        cycles=36;capacity=gb9288_bulk_min(budget/5,before_event/36);break;
    case GB_BULK_FILL8:
        steps=3;cycles=24;capacity=gb9288_bulk_min(budget/3,before_event/24);break;
    case GB_BULK_FILL_STRIDE4:
        steps=6;cycles=48;capacity=gb9288_bulk_min(budget/6,before_event/48);break;
    default:
        capacity=gb9288_bulk_min(budget/5,before_event/40);break;
    }
    if(!capacity)return 0;

    unsigned finish=mode!=GB_BULK_KEEP_EXIT,count;
    if(kind==GB_BULK_STRIDE)count=gb9288_bulk_stride(r,g,capacity);
    else if(kind==GB_BULK_STACK_ROWS)count=gb9288_bulk_stack(r,g,code,bytes,capacity);
    else if(kind==GB_BULK_FILL8)count=gb9288_bulk_fill8(r,g,code[1],capacity,finish,0);
    else if(kind==GB_BULK_FILL_STRIDE4)count=gb9288_bulk_fill8(r,g,5,capacity,finish,1);
    else count=gb9288_bulk_copy(r,g,kind,capacity,finish);
    if(!count)return 0;
    r->pc.reg=(uint16_t)(pc+(kind==GB_BULK_STACK_ROWS?5*count:0));
    *elapsed=cycles*count;
    /* A RAM batch can retire the untaken loop branch at its shorter cost. */
    if(finish&&(r->f.reg&128)&&kind!=GB_BULK_STACK_ROWS&&kind!=GB_BULK_STRIDE){
        unsigned length=kind==GB_BULK_FILL8?4:kind==GB_BULK_COPY_BC?8:kind==GB_BULK_COPY2_BC?10:kind==GB_BULK_FILL_STRIDE4?7:6;
        r->pc.reg=(uint16_t)(pc+length);
        *elapsed-=4;
    }
    return steps*count;
}

static unsigned gb9288_bulk_execute(struct gb_s *g,struct cpu_registers_s *r,uint16_t pc,unsigned budget){
    unsigned elapsed;
    unsigned steps=gb9288_bulk_before_event(g,r,pc,budget,g->timer_next,GB_BULK_KEEP_EXIT,&elapsed);
    if(steps){
        g->timer_pending+=elapsed;
        g->timer_next-=elapsed;
    }
    return steps;
}

#endif
