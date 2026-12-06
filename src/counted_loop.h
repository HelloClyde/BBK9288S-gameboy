#ifndef GB9288_COUNTED_LOOP_H
#define GB9288_COUNTED_LOOP_H

enum {
    GB_COUNTED_ADD=1, GB_COUNTED_INDEXED, GB_COUNTED_FILL, GB_COUNTED_REGISTER_FILL,
    GB_COUNTED_EQUAL, GB_COUNTED_EMPTY_SLOTS, GB_COUNTED_RING_FILL, GB_COUNTED_EMPTY_PAGES,
    GB_COUNTED_BANKED_SLOTS, GB_COUNTED_ROTATE_PAIRS
};
#define GB_COUNTED_RING_OPERAND (1u<<31)
#define GB_COUNTED_PAGE_OPERAND (1u<<30)
#define GB_COUNTED_BANKED_OPERAND (1u<<29)
typedef struct {
    unsigned kind,length,steps,cycles;
    unsigned value,stride,table,skip_equal,limit;
} GbCountedLoop;

static unsigned gb9288_counted_decode(const uint8_t *code,unsigned size,unsigned pc,GbCountedLoop *loop){
    if(code[0]==0xcd&&size>=8&&code[3]==0x2c&&code[4]==0x2c&&
            code[5]==0x3d&&code[6]==0x20&&code[7]==0xf8){
        unsigned target=code[1]|((unsigned)code[2]<<8);
        if(target<0x4000&&(target&4095)<=4089&&read_map[target>>12]){
            const uint8_t *leaf=read_map[target>>12]+(target&4095);
            if(leaf[0]==0xcb&&(leaf[1]==6||leaf[1]==14)&&leaf[2]==0x2c&&
                    leaf[3]==0xcb&&leaf[4]==leaf[1]&&leaf[5]==0x2d&&leaf[6]==0xc9){
                *loop=(GbCountedLoop){.kind=GB_COUNTED_ROTATE_PAIRS,.value=target};
                return 1;
            }
        }
    }
    if(code[0]==0x19&&size>=4&&code[1]==0x05&&code[2]==0x20&&code[3]==0xfc){
        *loop=(GbCountedLoop){.kind=GB_COUNTED_ADD,.length=4,.steps=3,.cycles=24};
        return 1;
    }
    static const uint8_t register_fill[]={0x70,0x19,0x7d,0xb9,0x20,0xfa};
    if(code[0]==0x70&&size>=sizeof(register_fill)&&!memcmp(code,register_fill,sizeof(register_fill))){
        *loop=(GbCountedLoop){.kind=GB_COUNTED_REGISTER_FILL,.length=6,.steps=5,.cycles=36};
        return 1;
    }
    if(code[0]==0x36&&size>=15&&code[2]==0x3e&&code[4]==0x85&&code[5]==0xfe&&
            code[7]==0x38&&code[8]==2&&code[9]==0xd6&&code[10]==code[6]&&
            code[11]==0x6f&&code[12]==0x0d&&code[13]==0x20&&code[14]==0xf1){
        *loop=(GbCountedLoop){.kind=GB_COUNTED_RING_FILL,.length=15,.steps=9,.cycles=68,
            .value=code[1]};
        return 1;
    }
    if(code[0]==0x2e&&size>=16&&code[2]==0xcb&&(code[3]&0xc7)==0x46&&
            code[4]==0x28&&code[5]<110){
        unsigned tail=6+code[5],length=tail+10;
        static const uint8_t increment[]={0x34,0x7e,0x67,0xfe};
        if(length<=size&&code[tail]==0x21&&!memcmp(code+tail+3,increment,sizeof(increment))&&
                code[length-2]==0x20&&code[length-1]==(uint8_t)(0u-length)){
            *loop=(GbCountedLoop){.kind=GB_COUNTED_EMPTY_PAGES,.value=code[1],
                .stride=1u<<((code[3]>>3)&7)};
            return 1;
        }
    }
    if(code[0]==0x79&&size>=18&&code[1]==0xea&&code[4]==0x21&&code[7]==9&&
            code[8]==0x7e&&code[9]==0xa7&&code[10]==0x28&&code[11]<110){
        static const uint8_t next[]={0x0d,0x79,0xfe,0xff,0x20};
        unsigned length=18+code[11];
        if(length<=size&&!memcmp(code+length-6,next,sizeof(next))&&
                code[length-1]==(uint8_t)(0u-length)){
            *loop=(GbCountedLoop){.kind=GB_COUNTED_EMPTY_SLOTS,.length=length,.steps=11,.cycles=92};
            return 1;
        }
    }
    if(code[0]==0xd5&&size>=16&&pc<0x4000&&code[1]==0xcd&&code[4]==0x1e&&
            code[6]==0x1a&&code[7]==0xa7&&code[8]==0x28&&code[9]<110){
        static const uint8_t advance[]={0xd1,0x14,0x1d,0xc8,0x18};
        unsigned length=16+code[9],target=code[2]|((unsigned)code[3]<<8);
        if(length<=size&&target<0x4000&&(target&4095)<=4090&&read_map[target>>12]&&
                !memcmp(code+length-6,advance,sizeof(advance))&&code[length-1]==(uint8_t)(0u-length)){
            const uint8_t *leaf=read_map[target>>12]+(target&4095);
            if(leaf[0]==0x3e&&leaf[2]==0xea&&(leaf[4]&0xe0)==0x20&&leaf[5]==0xc9){
                *loop=(GbCountedLoop){.kind=GB_COUNTED_BANKED_SLOTS,.value=leaf[1],.stride=code[5]};
                return 1;
            }
        }
    }
    if(code[0]==0x1a&&size>=14&&code[1]==0xbe&&code[2]==0x28&&code[3]>=2&&
            code[3]<128&&code[4]==0x77&&code[5]==0xe2){
        static const uint8_t next[]={0x2c,0x1c,0x0c,0x79,0xfe};
        unsigned tail=4+code[3],length=tail+8;
        if(length<=128&&length<=size&&!memcmp(code+tail,next,sizeof(next))&&code[tail+6]==0x20&&
                code[tail+7]==(uint8_t)(0u-length)){
            unsigned write_form=code[3]==2;
            if(code[3]==8&&code[6]==0x79&&code[7]==0xfe&&code[9]==0x20&&code[10]==1&&code[11]==4)
                write_form=2;
            *loop=(GbCountedLoop){.kind=GB_COUNTED_EQUAL,.length=length,.steps=9,.cycles=64,
                .value=write_form};
            return 1;
        }
    }
    if(code[0]==0x7d&&size>=12&&code[1]==0xfe&&code[3]==0xd2&&code[6]==0x3e&&code[8]==0x77){
        unsigned end=9;
        while(end<size&&end<17&&code[end]==0x23)end++;
        unsigned stride=end-9,length=end+2;
        if(stride&&length<=size&&code[end]==0x18&&code[end+1]==(uint8_t)(0u-length)&&
                (code[4]|(unsigned)code[5]<<8)==(uint16_t)(pc+length)){
            *loop=(GbCountedLoop){.kind=GB_COUNTED_FILL,.length=length,.steps=6+stride,
                .cycles=52+8*stride,.limit=code[2],.value=code[7],.stride=stride};
            return 1;
        }
    }
    if(code[0]!=0xc5||size<15||code[1]!=6||code[2]||code[3]!=0x21||
            code[6]!=9||code[7]!=0x7e)return 0;

    /* PUSH BC; index a RAM byte by C; skip work on an inactive entry;
     * POP BC; increment C and decrement the B loop counter. */
    unsigned tail,value,skip_equal,cycles;
    if(code[8]==0xa7&&code[9]==0x28&&code[10]<128){
        tail=11+code[10];value=0;skip_equal=1;cycles=88;
    }else if(code[8]==0xfe&&code[10]==0x20&&code[11]<128){
        tail=12+code[11];value=code[9];skip_equal=0;cycles=92;
    }else if(code[8]==0xfe&&code[10]==0xcc){
        tail=13;value=code[9];skip_equal=0;cycles=92;
    }else return 0;
    if(tail+5>size||code[tail]!=0xc1||code[tail+1]!=0x0c||code[tail+2]!=5)return 0;

    unsigned end=tail+3,length=end+2;
    if(code[end]==0x20&&pc==(uint16_t)(pc+length+(int8_t)code[end+1]))cycles+=12;
    else if(code[end]==0xc2&&length<size&&pc==(code[end+1]|(unsigned)code[end+2]<<8)){
        length++;cycles+=16;
    }else return 0;
    *loop=(GbCountedLoop){.kind=GB_COUNTED_INDEXED,.length=length,.steps=11,.cycles=cycles,
        .value=value,.table=code[4]|(unsigned)code[5]<<8,.skip_equal=skip_equal};
    return 1;
}

/* The decoded operand carries loop timing and constants without rereading
 * the entire instruction sequence. */
static inline uint32_t gb9288_counted_operand(const GbCountedLoop *loop){
    /* The single-opcode fallback still reads the original immediate byte. */
    if(loop->kind==GB_COUNTED_RING_FILL)return GB_COUNTED_RING_OPERAND|loop->value;
    if(loop->kind==GB_COUNTED_EMPTY_PAGES)return GB_COUNTED_PAGE_OPERAND|loop->value|(loop->stride<<8);
    if(loop->kind==GB_COUNTED_BANKED_SLOTS)return GB_COUNTED_BANKED_OPERAND|loop->value|(loop->stride<<8);
    if(loop->kind==GB_COUNTED_ROTATE_PAIRS)return loop->value;
    return loop->kind|(loop->length<<3)|((loop->cycles/4)<<11)|(loop->steps<<16)|
        (loop->value<<20)|(loop->skip_equal<<28);
}

static inline unsigned gb9288_counted_limit(const GbNativeCpuRequest *request,const GbCountedLoop *loop,unsigned count){
    unsigned clocks=request->deadline-request->cycles-1;
    if(count*loop->cycles>clocks)count=gb9288_native_batch_divide(clocks>>2,loop->cycles>>2);
    if(count*loop->steps>request->remaining)count=gb9288_native_batch_divide(request->remaining,loop->steps);
    return count;
}

static unsigned gb9288_counted_fill(GbNativeCpuRequest *request,const GbCountedLoop *loop,unsigned *elapsed){
    struct cpu_registers_s *r=request->cpu;
    unsigned address=r->hl.reg,low=address&255;
    if(address<0xc000||address>=0xfe00||low>=loop->limit)return 0;
    unsigned count=gb9288_native_batch_divide(loop->limit-low+loop->stride-1,loop->stride);
    if(low+count*loop->stride>=256)count=gb9288_native_batch_divide(255-low,loop->stride);
    count=gb9288_counted_limit(request,loop,count);
    if(!count)return 0;
    uint8_t *dest=request->g->wram+(address&8191);
    for(unsigned n=0;n<count;n++)dest[n*loop->stride]=(uint8_t)loop->value;
    unsigned last=low+(count-1)*loop->stride;
    r->a=(uint8_t)loop->value;
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(last,loop->limit));
    r->hl.reg=(uint16_t)(address+count*loop->stride);
    *elapsed=count*loop->cycles;
    return count*loop->steps;
}

static unsigned gb9288_counted_register_fill(GbNativeCpuRequest *request,const GbCountedLoop *loop,unsigned *elapsed){
    struct cpu_registers_s *r=request->cpu;
    unsigned address=r->hl.reg,stride=r->de.reg,limit=r->bc.bytes.c;
    unsigned distance=(limit-address)&255;
    if(address<0xc000||address>=0xfe00||!stride||stride>distance)return 0;
    unsigned iterations=stride<32?gb9288_native_batch_divide(distance,stride):distance/stride;
    if(iterations*stride!=distance)return 0;
    unsigned count=gb9288_counted_limit(request,loop,iterations);
    if(!count)return 0;
    unsigned offset=address&8191,span=8192-offset;
    if(span>0xfe00-address)span=0xfe00-address;
    if((count-1)*stride>=span)count=1+(span-1)/stride;
    uint8_t *dest=request->g->wram+offset;
    for(unsigned n=0;n<count;n++)dest[n*stride]=r->bc.bytes.b;
    r->hl.reg=(uint16_t)(address+count*stride);
    r->a=r->hl.bytes.l;
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(r->a,limit));
    unsigned done=r->a==limit;
    if(done)r->pc.reg=(uint16_t)(r->pc.reg+loop->length);
    *elapsed=count*loop->cycles-(done?4:0);
    return count*loop->steps;
}

/* Walk a register shadow and source together. The simple mismatch branches
 * can update APU registers at their original instruction time. */
static unsigned gb9288_counted_equal(GbNativeCpuRequest *request,const GbCountedLoop *loop,
        const uint8_t *code,unsigned *elapsed){
    struct gb_s *g=request->g;
    struct cpu_registers_s *r=request->cpu;
    unsigned hl=r->hl.reg,de=r->de.reg,c=r->bc.bytes.c;
    if(hl<0xc000||hl>=0xfe00||de<0xc000||de>=0xfe00)return 0;
    unsigned count=(loop->limit-c)&255,room=256-(hl&255);
    if(count>room)count=room;
    room=256-(de&255);
    if(count>room)count=room;
    uint8_t *left=g->wram+(hl&8191);
    const uint8_t *right=g->wram+(de&8191);
    unsigned n=0,clocks=0,steps=0,window=request->deadline-request->cycles;
    while(n<count){
        unsigned step=loop->steps,time=loop->cycles,offset=(c+n)&255;
        unsigned value=right[n],changed=left[n]!=value,inc=0;
        if(changed){
            if(!loop->value||offset<0x10||offset>0x3f)break;
            inc=loop->value==2&&offset==code[8];
            step+=loop->value==2?5+inc:2;
            time+=loop->value==2?36:12;
        }
        if(steps+step>request->remaining||clocks+time>=window)break;
        if(changed){
            left[n]=(uint8_t)value;
#ifdef PEANUT_GB_RUNTIME_AUDIO
            if(gb9288_audio_enabled(g)){
                uint32_t time=gb_audio_time(g)+request->cycles+clocks+32;
#ifdef GB_NATIVE_DEFERRED_DRAW
                time+=request->draw_elapsed;
#endif
                gb_audio_write_at(g,offset,value,time);
            }else
#endif
            g->hram_io[offset]=(uint8_t)value;
            r->bc.bytes.b=(uint8_t)(r->bc.bytes.b+inc);
        }
        clocks+=time;
        steps+=step;
        n++;
    }
    if(!steps)return 0;
    r->hl.bytes.l=(uint8_t)(hl+n);
    r->de.bytes.e=(uint8_t)(de+n);
    r->a=r->bc.bytes.c=(uint8_t)(c+n);
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(r->a,loop->limit));
    unsigned done=r->a==loop->limit;
    if(done)r->pc.reg=(uint16_t)(r->pc.reg+loop->length);
    *elapsed=clocks-(done?4:0);
    return steps;
}

/* Each iteration updates the low address byte within the current WRAM page. */
static unsigned gb9288_counted_ring_fill(GbNativeCpuRequest *request,const GbCountedLoop *loop,
        const uint8_t *code,unsigned *elapsed){
    struct cpu_registers_s *r=request->cpu;
    unsigned page=r->hl.reg&0xff00u;
    if(page<0xc000||page>=0xfe00)return 0;
    unsigned c=r->bc.bytes.c;
    unsigned count=gb9288_counted_limit(request,loop,c?c:256);
    if(count<2)return 0;

    uint8_t *dest=request->g->wram+(page&8191);
    unsigned low=r->hl.bytes.l,stride=code[3],modulus=code[6];
    unsigned wrapped=0,carry=0;
    for(unsigned n=0;n<count;n++){
        dest[low]=(uint8_t)loop->value;
        unsigned next=(uint8_t)(low+stride);
        carry=next<modulus;
        low=carry?next:next-modulus;
        wrapped+=!carry;
    }
    c=(uint8_t)(c-count);
    r->a=r->hl.bytes.l=(uint8_t)low;
    r->bc.bytes.c=(uint8_t)c;
    r->f.reg=(uint8_t)((r->f.reg&15)|pgb_dec_flags[c]|(carry<<4));
    if(!c)r->pc.reg=(uint16_t)(r->pc.reg+loop->length);
    *elapsed=count*64+wrapped*4-(c?0:4);
    return count*8+wrapped;
}

/* Advance past consecutive empty WRAM slots. An active slot still runs the
 * ordinary interpreter body, including any bus side effects. */
static unsigned gb9288_counted_empty_slots(GbNativeCpuRequest *request,const GbCountedLoop *loop,
        const uint8_t *code,unsigned *elapsed){
    struct cpu_registers_s *r=request->cpu;
    unsigned scratch=code[2]|((unsigned)code[3]<<8);
    unsigned table=(uint16_t)((code[5]|((unsigned)code[6]<<8))+(r->bc.reg&0xff00u));
    if(scratch<0xc000||scratch>=0xfe00||table<0xc000||table>0xfd00)return 0;
    unsigned index=table&8191,slot=scratch&8191;
    if(index>8192-256||(slot>=index&&slot<index+256))return 0;

    unsigned c=r->bc.bytes.c;
    unsigned limit=gb9288_counted_limit(request,loop,c+1);
    if(limit<2)return 0;
    uint8_t *wram=request->g->wram;
    unsigned count=0;
    while(count<limit&&!wram[index+c-count])count++;
    if(count<2)return 0;

    unsigned last=c-count+1;
    wram[slot]=(uint8_t)last;
    r->hl.reg=(uint16_t)(table+last);
    c=(uint8_t)(last-1);
    r->a=r->bc.bytes.c=(uint8_t)c;
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(c,255));
    unsigned done=c==255;
    if(done)r->pc.reg=(uint16_t)(r->pc.reg+loop->length);
    *elapsed=count*loop->cycles-(done?4:0);
    return count*loop->steps;
}

/* A separate byte in WRAM supplies the page number for the next record. */
static unsigned gb9288_counted_empty_pages(GbNativeCpuRequest *request,
        const uint8_t *code,unsigned *elapsed){
    struct cpu_registers_s *r=request->cpu;
    unsigned tail=6+code[5],scratch=code[tail+1]|((unsigned)code[tail+2]<<8);
    if(scratch<0xc000||scratch>=0xfe00)return 0;
    const GbCountedLoop loop={.steps=9,.cycles=88};
    unsigned limit=gb9288_counted_limit(request,&loop,256);
    if(!limit)return 0;

    uint8_t *wram=request->g->wram;
    unsigned page=r->hl.bytes.h,counter=wram[scratch&8191],last=code[tail+7];
    unsigned offset=code[1],bit=1u<<((code[3]>>3)&7),count=0;
    do{
        unsigned address=(page<<8)|offset;
        if(address<0xc000||address>=0xfe00)break;
        unsigned index=address&8191;
        unsigned value=index==(scratch&8191)?counter:wram[index];
        if(value&bit)break;
        page=counter=(uint8_t)(counter+1);
        count++;
    }while(count<limit&&page!=last);
    if(!count)return 0;

    wram[scratch&8191]=(uint8_t)counter;
    r->hl.reg=(uint16_t)((page<<8)|(scratch&255));
    r->a=(uint8_t)page;
    r->f.reg=(uint8_t)((r->f.reg&15)|gb9288_ly_compare_flags(page,last));
    unsigned done=page==last;
    if(done)r->pc.reg=(uint16_t)(r->pc.reg+tail+10);
    *elapsed=count*loop.cycles-(done?4:0);
    return count*loop.steps;
}

/* The inactive branch changes no mapper state when the called routine
 * selects the current ROM bank. Both pushes still leave their RAM bytes. */
static unsigned gb9288_counted_banked_slots(GbNativeCpuRequest *request,
        const uint8_t *code,unsigned bank_value,unsigned *elapsed){
    struct gb_s *g=request->g;
    struct cpu_registers_s *r=request->cpu;
    unsigned bank;
    if(g->mbc==1&&g->num_rom_banks_mask<=31)bank=bank_value&31;
    else if(g->mbc==3&&!g->cart_is_mbc3O)bank=bank_value&127;
    else return 0;
    if(!bank)bank=1;
    if((bank&g->num_rom_banks_mask)!=g->selected_rom_bank)return 0;

    unsigned stack=(uint16_t)(r->sp.reg-4),stack_index=8192;
    uint8_t *data;
    if(stack>=0xff80&&stack<=0xfffb)data=g->hram_io+(stack&255);
    else if(stack>=0xc000&&stack<=0xfdfc&&(stack&8191)<=8188){
        stack_index=stack&8191;
        data=g->wram+stack_index;
    }else return 0;

    const GbCountedLoop loop={.steps=14,.cycles=152};
    unsigned e=r->de.bytes.e,d=r->de.bytes.d;
    unsigned limit=gb9288_counted_limit(request,&loop,e?e:256);
    unsigned count=0;
    while(count<limit){
        unsigned address=(d<<8)|code[5];
        if(address<0xc000||address>=0xfe00)break;
        unsigned offset=address&8191;
        if(offset-stack_index<4||g->wram[offset])break;
        d=(uint8_t)(d+1);
        count++;
    }
    if(!count)return 0;

    unsigned pc=r->pc.reg;
    e=(uint8_t)(e-count);
    data[0]=(uint8_t)(pc+4);data[1]=(uint8_t)((pc+4)>>8);
    data[2]=(uint8_t)(e+1);data[3]=(uint8_t)(d-1);
    r->de.reg=(uint16_t)((d<<8)|e);
    r->a=0;
    r->f.reg=(uint8_t)((r->f.reg&15)|pgb_dec_flags[e]);
    if(!e)r->pc.reg=(uint16_t)(pc+13+code[9]); /* Execute RET Z separately. */
    *elapsed=count*loop.cycles-(e?0:20);
    return count*loop.steps-(e?0:2);
}

/* CALL a fixed pair of circular memory rotates, then advance L twice. */
static unsigned gb9288_counted_rotates(GbNativeCpuRequest *request,unsigned target,unsigned *elapsed){
    struct gb_s *g=request->g;
    struct cpu_registers_s *r=request->cpu;
    unsigned page=r->hl.reg&0xff00u,stack=(uint16_t)(r->sp.reg-2);
    if(page<0xc000||page>=0xfe00)return 0;
    uint8_t *data;
    if(stack>=0xff80&&stack<=0xfffd)data=g->hram_io+(stack&255);
    else if(stack>=0xc000&&stack<=0xfdfd&&(stack&8191)!=8191){
        unsigned physical_page=page&8191,offset=stack&8191;
        if(offset<=physical_page+255&&offset+1>=physical_page)return 0;
        data=g->wram+offset;
    }else return 0;

    const GbCountedLoop loop={.steps=10,.cycles=104};
    unsigned count=gb9288_counted_limit(request,&loop,r->a?r->a:256);
    if(!count)return 0;

    const uint8_t *leaf=read_map[target>>12]+(target&4095);
    unsigned shift=leaf[1]==6?1:7,low=r->hl.bytes.l,last=0;
    uint8_t *dest=g->wram+(page&8191);
    for(unsigned i=0;i<2*count;i++){
        last=dest[low];
        dest[low]=(uint8_t)((last<<shift)|(last>>(8-shift)));
        low=(uint8_t)(low+1);
    }
    unsigned pc=r->pc.reg;
    data[0]=(uint8_t)(pc+3);data[1]=(uint8_t)((pc+3)>>8);
    r->hl.bytes.l=(uint8_t)low;
    r->a=(uint8_t)(r->a-count);
    unsigned carry=shift==1?last>>7:last&1;
    r->f.reg=(uint8_t)((r->f.reg&15)|pgb_dec_flags[r->a]|(carry<<4));
    if(!r->a)r->pc.reg=(uint16_t)(pc+8);
    *elapsed=count*loop.cycles-(r->a?0:4);
    return count*loop.steps;
}

static unsigned gb9288_counted_run(GbNativeCpuRequest *request,unsigned *elapsed){
    struct gb_s *g=request->g;
    struct cpu_registers_s *r=request->cpu;
    unsigned pc=r->pc.reg;
    const uint8_t *page=read_map[pc>>12];
    if(!page||pc>=0x8000||request->cycles>=request->deadline||
            (g->gb_bootrom_read&&!g->hram_io[IO_BOOT]))return 0;
    uint32_t operand=request->decoded[pc&255].immediate;
    const uint8_t *code=page+(pc&4095);
    if(code[0]==0xcd)return gb9288_counted_rotates(request,operand,elapsed);
    if(operand&GB_COUNTED_RING_OPERAND){
        const GbCountedLoop ring={.length=15,.steps=9,.cycles=68,.value=(uint8_t)operand};
        return gb9288_counted_ring_fill(request,&ring,code,elapsed);
    }
    if(operand&GB_COUNTED_PAGE_OPERAND)return gb9288_counted_empty_pages(request,code,elapsed);
    if(operand&GB_COUNTED_BANKED_OPERAND)
        return gb9288_counted_banked_slots(request,code,(uint8_t)operand,elapsed);
    GbCountedLoop loop={.kind=operand&7,.length=(operand>>3)&255,.steps=(operand>>16)&15,
        .cycles=(operand>>9)&124,.value=(operand>>20)&255,.skip_equal=(operand>>28)&1};
    if(loop.kind==GB_COUNTED_FILL){
        loop.limit=code[2];loop.stride=loop.length-11;
        return gb9288_counted_fill(request,&loop,elapsed);
    }
    if(loop.kind==GB_COUNTED_REGISTER_FILL)return gb9288_counted_register_fill(request,&loop,elapsed);
    if(loop.kind==GB_COUNTED_EQUAL){
        loop.limit=code[loop.length-3];
        return gb9288_counted_equal(request,&loop,code,elapsed);
    }
    if(loop.kind==GB_COUNTED_EMPTY_SLOTS)return gb9288_counted_empty_slots(request,&loop,code,elapsed);

    unsigned b=r->bc.bytes.b,c=r->bc.bytes.c,carry;
    unsigned count=gb9288_counted_limit(request,&loop,b?b:256);
    if(!count)return 0;
    if(loop.kind==GB_COUNTED_ADD){
        /* DEC B preserves the carry from the last ADD HL,DE. */
        r->hl.reg=(uint16_t)(r->hl.reg+count*(unsigned)r->de.reg);
        carry=r->hl.reg<r->de.reg;
    }else{
        loop.table=code[4]|((unsigned)code[5]<<8);
        unsigned index=loop.table&8191,stack=(uint16_t)(r->sp.reg-2);
        if(loop.table<0xc000||loop.table>0xfd00||index>8192-256)return 0;
        uint8_t *push;
        if(stack>=0xff80&&stack<0xfffe)push=g->hram_io+(stack&255);
        else if(stack>=0xc000&&stack<0xfdff){
            unsigned offset=stack&8191;
            if(offset==8191||(offset<=index+255&&offset+1>=index))return 0;
            push=g->wram+offset;
        }else return 0;
        const uint8_t *table=g->wram+index;
        unsigned n=0;
        while(n<count&&(table[(uint8_t)(c+n)]==loop.value)==loop.skip_equal)n++;
        if(!n)return 0;
        count=n;
        unsigned last=(uint8_t)(c+count-1);
        r->a=table[last];
        r->hl.reg=(uint16_t)(loop.table+last);
        push[0]=(uint8_t)last;
        push[1]=(uint8_t)(b-count+1);
        r->bc.bytes.c=(uint8_t)(c+count);
        carry=r->a<loop.value;
    }
    b=(uint8_t)(b-count);
    r->bc.bytes.b=(uint8_t)b;
    r->f.reg=(uint8_t)((r->f.reg&15)|64|(b?0:128)|((b&15)==15?32:0)|(carry?16:0));
    if(!b)r->pc.reg=(uint16_t)(pc+loop.length);
    *elapsed=count*loop.cycles-(b?0:4);
    return count*loop.steps;
}
#endif
