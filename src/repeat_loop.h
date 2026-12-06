#ifndef GB9288_REPEAT_LOOP_H
#define GB9288_REPEAT_LOOP_H

enum { GB_REPEAT_CELLS=48, GB_REPEAT_LOOPS=32, GB_REPEAT_STEPS=160 };

typedef struct {
    uint16_t offset;
    uint8_t value,output;
} GbRepeatCell;

typedef struct {
    struct cpu_registers_s cpu;
    uint16_t bank,cycles,steps;
    uint8_t count,inputs,joypad,ime,valid;
    GbRepeatCell cells[GB_REPEAT_CELLS];
} GbRepeatLoop;

typedef struct {
    unsigned key;
    uint32_t retry_frame,seen_frame;
    struct cpu_registers_s seen_cpu;
    uint8_t failures,unsupported,changing_states;
    GbRepeatLoop loop;
} GbRepeatCache;

typedef char GbRepeatCellOffsetFits[sizeof(struct gb_s)<=65536?1:-1];

static GbRepeatLoop *gb_repeat_recording;
static GbRepeatCache gb_repeat_cache[GB_REPEAT_LOOPS];
static uint32_t gb_repeat_iterations __attribute__((used));

static inline uint8_t *gb_repeat_memory(struct gb_s *g,unsigned address){
    if(address>=0xc000&&address<0xfe00)return g->wram+((address-0xc000)&8191);
    /* JOYP writes only replace the input latch in this core. The current
     * input byte is one of the loop's prerequisites. */
    if(address==0xff00||(address>=0xff80&&address<0xffff))return g->hram_io+(address&255);
    return NULL;
}

static void gb_repeat_touch(struct gb_s *g,unsigned address,unsigned writing){
    GbRepeatLoop *loop=gb_repeat_recording;
    uint8_t *cell=gb_repeat_memory(g,address);
    if(!cell){loop->valid=0;return;}
    unsigned offset=(unsigned)(cell-(uint8_t *)g);
    for(unsigned i=0;i<loop->count;i++)if(loop->cells[i].offset==offset)return;
    if(loop->count==GB_REPEAT_CELLS){loop->valid=0;return;}
    loop->cells[loop->count++]=(GbRepeatCell){(uint16_t)offset,*cell,(uint8_t)writing};
}

static __attribute__((noinline)) void gb_repeat_read(struct gb_s *g,unsigned address,const uint8_t *mapped){
    if(!gb_repeat_recording->valid)return;
    if(address>=0x8000){gb_repeat_touch(g,address,0);return;}
    unsigned bank=address<0x4000?0:g->selected_rom_bank;
    if(g->mbc==1&&g->cart_mode_select)bank&=31;
    if(bank>=preloaded_bytes/16384||mapped!=preloaded_rom+bank*16384+(address&0x3000))
        gb_repeat_recording->valid=0;
}

static __attribute__((noinline)) void gb_repeat_write(struct gb_s *g,unsigned address,uint8_t value){
    if(!gb_repeat_recording->valid)return;
    /* Standard MBC3 bank selection only changes the ROM mapping. The
     * proof also requires the original bank on return to the branch. */
    if(address>=0x2000&&address<0x4000&&g->mbc==3&&!g->cart_is_mbc3O){
        unsigned bank=value&127u;
        bank=(bank?bank:1u)&g->num_rom_banks_mask;
        if(bank<preloaded_bytes/16384&&bank_map[bank]==preloaded_rom+bank*16384)return;
    }
    gb_repeat_touch(g,address,1);
}

static int gb_repeat_matches(struct gb_s *g,const GbRepeatLoop *loop){
    if(g->selected_rom_bank!=loop->bank||g->gb_ime!=loop->ime||g->direct.joypad!=loop->joypad||
            memcmp(&loop->cpu,&g->cpu_reg,sizeof(loop->cpu)))return 0;
    for(unsigned i=0;i<loop->inputs;i++){
        const GbRepeatCell *cell=loop->cells+i;
        if(((const uint8_t *)g)[cell->offset]!=cell->value)return 0;
    }
    return 1;
}

/* A byte overwritten before the loop first reads it contributes only an
 * output. Read-first bytes must match at both ends of the observed loop. */
static void gb_repeat_partition(struct gb_s *g,GbRepeatLoop *loop){
    unsigned remaining=loop->count,input=0;
    while(input<remaining){
        if(loop->cells[input].output){
            GbRepeatCell cell=loop->cells[input];
            cell.value=((const uint8_t *)g)[cell.offset];
            loop->cells[input]=loop->cells[--remaining];
            loop->cells[remaining]=cell;
        }else input++;
    }
    loop->inputs=input;
}

static void gb_repeat_publish(struct gb_s *g,const GbRepeatLoop *loop){
    for(unsigned i=loop->inputs;i<loop->count;i++){
        const GbRepeatCell *cell=loop->cells+i;
        ((uint8_t *)g)[cell->offset]=cell->value;
    }
}

/* Short busy waits already have direct accelerators. Observation is worth
 * trying for backward jumps over a region with several subroutine calls. */
static __attribute__((noinline)) int gb_repeat_candidate(const uint8_t *code,unsigned offset){
    unsigned distance=256u-code[1];
    if(distance<16||distance>128||offset+2<distance)return 0;
    /* A counter increment feeding the exit comparison does not leave the
     * same register state on consecutive trips around the loop. */
    unsigned move=code[-3];
    if(code[-2]==0xfe&&move>=0x78&&move<=0x7d&&
            (code[-4]&0xfe)==4+8*(move-0x78))return 0;
    const uint8_t *cursor=code+((int8_t)code[1]+2);
    unsigned calls=0;
    while(cursor<code){
        unsigned op=*cursor;
        if(op==0xcd||(op&0xe7)==0xc4)calls++;
        cursor+=gb_native_lengths[op];
    }
    return cursor==code&&calls>=2;
}

static uint16_t gb_repeat_cycle_stamp(const struct gb_s *g){
    return (uint16_t)(((unsigned)g->hram_io[IO_DIV]<<8)+g->counter.div_count+g->timer_pending);
}

static unsigned gb_repeat_observe(struct gb_s *g,GbRepeatLoop *loop){
    uint16_t start=gb_repeat_cycle_stamp(g);
    unsigned steps=0;
    *loop=(GbRepeatLoop){.cpu=g->cpu_reg,.bank=g->selected_rom_bank,
                        .joypad=g->direct.joypad,.ime=g->gb_ime,.valid=1};
    gb_repeat_recording=loop;
    do{
        unsigned pc=g->cpu_reg.pc.reg;
        const uint8_t *page=read_map[pc>>12];
        if(pc>=0x8000||!page||g->gb_halt||(g->gb_ime&&(g->hram_io[IO_IE]&g->hram_io[IO_IF]&ANY_INTR)))break;
        unsigned op=page[pc&4095];
        if(op==0x10||op==0x76||op==0xd9||op==0xf3||op==0xfb){loop->valid=0;break;}
        if(__gb_run_cpu_cold(g,1)!=1)break;
        steps++;
        if(g->cpu_reg.pc.reg==loop->cpu.pc.reg){
            unsigned cycles=(uint16_t)(gb_repeat_cycle_stamp(g)-start);
            if(loop->valid&&!g->gb_frame&&!g->cpu_error&&steps>=GB_NATIVE_REPEAT_MIN_STEPS&&cycles&&cycles<=steps*24){
                gb_repeat_partition(g,loop);
                if(gb_repeat_matches(g,loop)){
                    loop->cycles=(uint16_t)cycles;
                    loop->steps=(uint16_t)steps;
                }
            }
            break;
        }
    }while(loop->valid&&steps<GB_REPEAT_STEPS&&!g->gb_frame&&!g->cpu_error);
    gb_repeat_recording=NULL;
    return steps;
}
#endif
