#ifndef GB9288_PACKED_SPRITES_H
#define GB9288_PACKED_SPRITES_H
/* Four-pixel palette/alpha lookup; independent of tile contents and ROM. */
static uint32_t packed_sprite_table[2][2][256],packed_sprite_bgword;
static unsigned packed_sprite_palette_keys[2]={256,256},packed_sprite_bgkey=16;
static uint8_t packed_sprite_bgmask[256];
enum { GB_SPRITE_GROUP_BITS=4*GB_VIDEO_GAME_BPP };
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_COMBINED_SPRITE_MASKS)
/* Space the groups so that one shift and OR joins both pixels and opacity. */
#define GB_SPRITE_COMBINED_MASKS 1
enum { GB_SPRITE_MASK_SHIFT=16 };
#else
enum { GB_SPRITE_MASK_SHIFT=GB_SPRITE_GROUP_BITS };
#endif
#if defined(GB_ENABLE_ADJACENT_SPRITE_PAIRS) && defined(GB_SPRITE_COMBINED_MASKS) && \
        defined(GB_ENABLE_SHARED_SPRITE_COMMANDS) && PEANUT_GB_IS_LITTLE_ENDIAN
#define GB_PACKED_SPRITE_PAIRS 1
#endif
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_SPRITE_PAIR_PALETTES)
static void packed_build_sprite_palette2(unsigned palette,const uint8_t *colors){
#ifdef GB_SPRITE_COMBINED_MASKS
    uint32_t pair[16],flipped_pair[16];
#else
    uint16_t pair[16],flipped_pair[16];
#endif
    for(unsigned bits=0;bits<16;bits++){
        unsigned left=((bits>>1)&1)|((bits>>2)&2),right=(bits&1)|((bits>>1)&2);
        unsigned left_pixel=packed_shade(colors[left])|(left?3u<<GB_SPRITE_MASK_SHIFT:0);
        unsigned right_pixel=packed_shade(colors[right])|(right?3u<<GB_SPRITE_MASK_SHIFT:0);
        pair[bits]=(left_pixel<<2)|right_pixel;
        flipped_pair[bits]=(right_pixel<<2)|left_pixel;
    }
    uint32_t *normal=packed_sprite_table[palette][0],*flipped=packed_sprite_table[palette][1];
    for(unsigned high=0;high<16;high++){
        unsigned left_high=high&12,right_high=(high&3)<<2;
        for(unsigned low_left=0;low_left<4;low_left++){
            unsigned left=pair[left_high|low_left]<<4,reverse_left=flipped_pair[left_high|low_left];
            for(unsigned low_right=0;low_right<4;low_right++){
                *normal++=left|pair[right_high|low_right];
                *flipped++=reverse_left|(unsigned)flipped_pair[right_high|low_right]<<4;
            }
        }
    }
}
#endif
static void packed_sprite_palettes(struct gb_s *g){
    unsigned shade=packed_shade(g->display.bg_palette[0]);
    for(unsigned palette=0;palette<2;palette++){
        const uint8_t *p=g->display.sp_palette+palette*4;
        unsigned key=packed_palette_key_for(p,g->hram_io[IO_OBP0+palette]);
        if(key==packed_sprite_palette_keys[palette])continue;
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_SPRITE_PAIR_PALETTES)
        packed_build_sprite_palette2(palette,p);
#else
        for(unsigned flip=0;flip<2;flip++)for(unsigned i=0;i<256;i++){
            unsigned pixels=0,mask=0;
            for(unsigned j=0;j<4;j++){
                unsigned bit=flip?j:3-j,c=((i>>bit)&1)|((i>>(bit+3))&2);
                unsigned shift=GB_VIDEO_GAME_BPP==2?(3-j)*2:(j>>1)*8+(j&1?0:4);
                pixels|=packed_shade(p[c])<<shift;
                if(c)mask|=((1u<<GB_VIDEO_GAME_BPP)-1)<<shift;
            }
            packed_sprite_table[palette][flip][i]=pixels|(mask<<GB_SPRITE_MASK_SHIFT);
        }
#endif
        packed_sprite_palette_keys[palette]=key;
    }
    if(shade!=packed_sprite_bgkey){
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_SPRITE_PAIR_PALETTES)
        for(unsigned i=0;i<256;i++){
            unsigned different=i^(shade*0x55u);
            unsigned same=~(different|(different>>1))&0x55u;
            packed_sprite_bgmask[i]=(uint8_t)(same|(same<<1));
        }
#else
        unsigned pixel_mask=(1u<<GB_VIDEO_GAME_BPP)-1;
        for(unsigned i=0;i<256;i++){
            unsigned mask=0;
            for(unsigned j=0;j<8;j+=GB_VIDEO_GAME_BPP)
                if(((i>>j)&pixel_mask)==shade)mask|=pixel_mask<<j;
            packed_sprite_bgmask[i]=(uint8_t)mask;
        }
#endif
        packed_sprite_bgword=shade*(GB_VIDEO_GAME_BPP==2?0x55555555u:0x11111111u);
        packed_sprite_bgkey=shade;
    }
}
static inline void packed_sprite_byte(uint8_t *p,unsigned data,unsigned mask,unsigned behind){
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_SKIP_EMPTY_SPRITE_BYTES)
    mask=(uint8_t)mask;
    if(!mask)return;
#endif
    unsigned old=*p;if(behind)mask&=packed_sprite_bgmask[old];
    *p=(uint8_t)((old&~mask)|(data&mask));
}
#ifdef GB_ENABLE_TWO_BIT_GAME
#ifdef GB_ENABLE_OBJECT_SWEEP
static inline __attribute__((always_inline)) unsigned packed_sprite_shifted_pixels(unsigned pair,unsigned shift){
#ifdef GB_HOST
    return __builtin_bswap32(__builtin_bswap32(pair)>>shift);
#else
    __asm__("swap %0, %0" : "+r"(pair) : : "cc");
    pair>>=shift;
    __asm__("swap %0, %0" : "+r"(pair) : : "cc");
    return pair;
#endif
}
#endif
static inline unsigned packed_sprite_shift2(unsigned pair,unsigned phase){
    switch(phase){
#ifdef GB_ENABLE_OBJECT_SWEEP
    case 1:return packed_sprite_shifted_pixels(pair,2);
    case 2:return packed_sprite_shifted_pixels(pair,4);
    default:return packed_sprite_shifted_pixels(pair,6);
#else
    case 1:return ((pair>>2)&0x003f3fu)|((pair<<14)&0xc0c000u);
    case 2:return ((pair>>4)&0x000f0fu)|((pair<<12)&0xf0f000u);
    default:return ((pair>>6)&0x000303u)|((pair<<10)&0xfcfc00u);
#endif
    }
}

static inline void packed_sprite_row2(uint8_t *pixels,unsigned x,unsigned data,unsigned mask,unsigned behind){
    int byte_x=(int)(x>>2)-2;
    unsigned inside=x>=8&&x<=160;
    if(inside&&!(x&7)){
        gb_video_half_t *out=(gb_video_half_t *)(pixels+byte_x);
        unsigned old=*out;
        if(behind){
            unsigned same=old^packed_sprite_bgword;
            same=(~(same|(same>>1)))&0x5555u;
            mask&=same|(same<<1);
        }
        *out=(gb_video_half_t)((old&~mask)|(data&mask));
        return;
    }
    unsigned phase=x&3,bytes=2+(phase!=0);
    if(phase){
        data=packed_sprite_shift2(data,phase);
        mask=packed_sprite_shift2(mask,phase);
    }
#ifdef GB_ENABLE_INTERIOR_SPRITE_ROWS
    if(inside){
        uint8_t *out=pixels+byte_x;
        packed_sprite_byte(out,data,mask,behind);
        packed_sprite_byte(out+1,data>>8,mask>>8,behind);
        if(phase)packed_sprite_byte(out+2,data>>16,mask>>16,behind);
        return;
    }
#endif
    for(unsigned i=0;i<bytes;i++,byte_x++,data>>=8,mask>>=8)
        if((unsigned)byte_x<GB_VIDEO_GAME_PITCH)
            packed_sprite_byte(pixels+byte_x,data&255,mask&255,behind);
}
#if defined(GB_ENABLE_OBJECT_SWEEP) && defined(GB_SPRITE_COMBINED_MASKS) && \
    defined(GB_PACKED_SPRITE_ROWS) && defined(GB_ENABLE_SPRITE_LIST_REUSE)
#define GB_OBJECT_SWEEP 1
enum { PACKED_OBJECT_SWEEP_MIN_ROWS=8 };

#ifdef GB_OBJECT_TILE_CACHE
static __attribute__((noinline)) void packed_decode_object_rows(PackedObjectTileRow *rows,
        const uint8_t *planes,const uint32_t *table,unsigned phase,unsigned flip){
    unsigned shift=phase*2;
    for(unsigned row=0;row<8;row++,planes+=2){
        unsigned low=planes[0],high=planes[1];
        unsigned left=(low>>4)|(high&0xf0u),right=(low&15u)|((high&15u)<<4);
        uint32_t first=table[left],second=table[right];
        uint32_t colors=flip?second|(first<<8):first|(second<<8);
        unsigned mask=colors>>16,ink=(uint16_t)colors&mask;
        if(shift){
            ink=packed_sprite_shifted_pixels(ink,shift);
            mask=packed_sprite_shifted_pixels(mask,shift);
        }
        rows[row].color=ink;
        rows[row].keep=~mask;
    }
}

/* Use the VRAM write epochs, including bulk writes, to reuse all eight
 * decoded rows at this palette, orientation and sub-tile X position. */
static const PackedObjectTileRow *packed_object_tile(struct gb_s *g,unsigned tile,
        unsigned palette,unsigned flip,unsigned phase,const uint32_t *table){
    unsigned slot=(tile*17+phase*7+flip*13+palette*29)&(PACKED_OBJECT_TILES-1);
    unsigned key=1+tile+(packed_sprite_palette_keys[palette]<<8)+(flip<<17)+(phase<<18);
#ifdef GB_PACKED_WORLD_TILE_HISTORY
    uint32_t version=tile==packed_world_tile_runs[1].tile?
        video_epoch[1]:packed_world_tile_history[1][tile];
#else
    uint32_t version=packed_world_tile_epochs[1][tile>>4];
#endif
    if(version<packed_world_tile_reset[1])version=packed_world_tile_reset[1];
    PackedObjectTile *cached=packed_object_tiles+slot;
    if(cached->key!=key||cached->version!=version){
        packed_decode_object_rows(cached->rows,g->vram+tile*16,table,phase,flip);
        cached->key=key;
        cached->version=version;
    }
    return cached->rows;
}

static __attribute__((noinline)) void packed_draw_front_span(struct gb_s *g,unsigned x,
        unsigned address,int step,unsigned first,unsigned end,unsigned palette,unsigned flip){
    const uint32_t *table=packed_sprite_table[palette][flip];
    unsigned phase=x&7,word_x=(x-8)>>3;
    uint8_t *frame=render_frame;
    unsigned output=first*GB_VIDEO_GAME_PITCH+word_x*sizeof(gb_video_half_t);
    int increment=step>0?1:-1;
    for(unsigned line=first;line<end;){
        unsigned row=(address>>1)&7,rows=step>0?8-row:row+1;
        unsigned stop=line+rows;
        if(stop>end)stop=end;
        const PackedObjectTileRow *tile=packed_object_tile(g,address>>4,palette,flip,phase,table);
        if(!phase){
            for(;line<stop;line++,row+=increment,output+=GB_VIDEO_GAME_PITCH){
                gb_video_half_t *out=(gb_video_half_t *)(frame+output);
                *out=(gb_video_half_t)((*out&tile[row].keep)|tile[row].color);
            }
        }else if(!(word_x&1u)){
            for(;line<stop;line++,row+=increment,output+=GB_VIDEO_GAME_PITCH){
                gb_video_word_t *pair=(gb_video_word_t *)(frame+output);
                *pair=(*pair&tile[row].keep)|tile[row].color;
            }
        }else{
            for(;line<stop;line++,row+=increment,output+=GB_VIDEO_GAME_PITCH){
                gb_video_half_t *out=(gb_video_half_t *)(frame+output);
                unsigned keep=tile[row].keep,color=tile[row].color;
                out[0]=(gb_video_half_t)((out[0]&keep)|color);
                out[1]=(gb_video_half_t)((out[1]&(keep>>16))|(color>>16));
            }
        }
        /* The next reversed span starts on row seven of the preceding tile. */
        address=(address&~15u)+(step>0?16:-2);
    }
}
#endif

static __attribute__((noinline)) void packed_draw_object_span(struct gb_s *g,
        const uint8_t *object,unsigned first,unsigned end,unsigned height){
    unsigned x=object[1],flags=object[3];
    if(!x||x>=168)return;
    int top=(int)object[0]-16,bottom=top+(int)height;
    if(top>=(int)end||bottom<=(int)first)return;
    if(top>(int)first)first=(unsigned)top;
    if(bottom<(int)end)end=(unsigned)bottom;
    unsigned row=first-top,flip=(flags&OBJ_FLIP_X)!=0,behind=flags&OBJ_PRIORITY;
    unsigned flipped_y=(flags&OBJ_FLIP_Y)!=0;
    unsigned address=(object[2]&(height==16?254:255))*16+2*(flipped_y?height-1-row:row);
    int step=flipped_y?-2:2;
    unsigned palette=(flags&OBJ_PALETTE)!=0;
#ifdef GB_OBJECT_TILE_CACHE
    if(
#ifdef GB_HEAP_PACKED_RENDER_CACHES
        packed_object_tiles&&
#endif
        !behind&&x>=8&&x<=160){
        packed_draw_front_span(g,x,address,step,first,end,palette,flip);
        return;
    }
#endif
    const uint32_t *table=packed_sprite_table[palette][flip];
    uint8_t *pixels=render_frame+first*GB_VIDEO_GAME_PITCH;
    for(unsigned line=first;line<end;line++,pixels+=GB_VIDEO_GAME_PITCH,address+=step){
        unsigned planes=packed_tile_planes(g,address);
        unsigned left=((planes>>4)&15)|((planes>>8)&0xf0),right=(planes&15)|((planes>>4)&0xf0);
        uint32_t colors=table[flip?right:left]|(table[flip?left:right]<<8);
        if(colors>>16)packed_sprite_row2(pixels,x,(uint16_t)colors,colors>>16,behind);
    }
}

/* All of these rows are freshly composed. With room for every active
 * object on each row, one ordered pass over OAM preserves row priority. */
static __attribute__((noinline)) unsigned packed_draw_objects(struct gb_s *g,unsigned first,unsigned end){
    for(unsigned line=first;line<end;line++)
        if(packed_sprite_counts[line]==MAX_SPRITES_LINE)return 0;
    for(unsigned i=packed_sprite_order_count;i>0;i--)
        packed_draw_object_span(g,g->oam+packed_sprite_order[i-1]*4,first,end,packed_sprite_height);
    return 1;
}
#endif
#else
static __attribute__((noinline)) void packed_sprite_bytes4(uint8_t *p,uint32_t data,uint32_t mask,unsigned behind){
    unsigned i;
    if(behind)for(i=0;i<4;i++){packed_sprite_byte(p++,data&255,mask&255,1);data>>=8;mask>>=8;}
    else for(i=0;i<4;i++){packed_sprite_byte(p++,data&255,mask&255,0);data>>=8;mask>>=8;}
}
#endif
#if defined(GB_PACKED_SPRITE_STRIPS) || defined(GB_PACKED_SPRITE_PAIRS)
static inline uint32_t packed_sprite_reverse_word(uint32_t value){
#ifdef GB_HOST
    return __builtin_bswap32(value);
#else
    __asm__("swap %0, %0" : "+r"(value) : : "cc");
    return value;
#endif
}
#endif
#ifdef GB_PACKED_SPRITE_STRIPS
/* Keep an overlay in tile order so it can move horizontally with the objects.
 * Each accepted row has disjoint sprites and a single priority setting. */
enum { PACKED_STRIP_WORDS=(MAX_SPRITES_LINE+1)/2 };
typedef struct {
    uint32_t command[MAX_SPRITES_LINE];
    uint32_t data[PACKED_STRIP_WORDS+1],mask[PACKED_STRIP_WORDS+1];
    uint16_t palettes;
    uint8_t count;
} PackedSpriteStrip;
static PackedSpriteStrip packed_sprite_strips[144];

static __attribute__((noinline)) unsigned packed_build_sprite_strip(PackedSpriteStrip *strip,
        const uint32_t *commands,unsigned count,uint32_t base,unsigned palettes){
    strip->count=0;
    memset(strip->data,0,sizeof(strip->data));
    memset(strip->mask,0,sizeof(strip->mask));
    unsigned behind=commands[0]>>31,previous=0;
    for(unsigned s=0;s<count;s++){
        uint32_t command=commands[s]-base;
        unsigned relative=(command>>16)&255;
        if((relative&7)||relative<previous||(command>>31)!=behind)return 0;
        previous=relative+8;
        unsigned planes=(uint16_t)command,flip=(command>>29)&1,palette=(command>>28)&1;
        const uint32_t *table=packed_sprite_table[palette][flip];
        unsigned first=((planes>>4)&15)|((planes>>8)&0xf0),second=(planes&15)|((planes>>4)&0xf0);
        uint32_t lo=table[flip?second:first],hi=table[flip?first:second],pair=lo|(hi<<8);
        unsigned index=relative>>4,half=(relative&8)?0:16;
        strip->command[s]=command;
        strip->data[index]|=(uint32_t)__builtin_bswap16((uint16_t)pair)<<half;
        strip->mask[index]|=(uint32_t)__builtin_bswap16((uint16_t)(pair>>16))<<half;
    }
    strip->palettes=(uint16_t)palettes;
    strip->count=(uint8_t)count;
    return 1;
}

static inline void packed_blend_sprite_strip_word(gb_video_word_t *out,uint32_t data,uint32_t mask,unsigned behind){
    if(!mask)return;
    uint32_t old=*out;
    if(behind){
        uint32_t matches=old^packed_sprite_bgword;
        matches=~(matches|(matches>>1))&0x55555555u;
        mask&=matches|(matches<<1);
    }
    *out=(old&~mask)|(data&mask);
}

/* Constant shifts avoid a loop for each variable shift on the C33. The
 * first pixel is in the high bits of each stored word. */
#define PACKED_SPRITE_STRIP_PHASE(PHASE) \
static __attribute__((noinline)) void packed_draw_strip_##PHASE(gb_video_word_t *out, \
        const PackedSpriteStrip *strip,unsigned words,unsigned behind){ \
    uint32_t previous_data=0,previous_mask=0; \
    for(unsigned i=0;i<words;i++){ \
        const uint32_t data=strip->data[i],mask=strip->mask[i]; \
        uint32_t aligned_data=data,aligned_mask=mask; \
        if(PHASE){ \
            aligned_data=(previous_data<<((32-2*(PHASE))&31))|(data>>(2*(PHASE))); \
            aligned_mask=(previous_mask<<((32-2*(PHASE))&31))|(mask>>(2*(PHASE))); \
        } \
        packed_blend_sprite_strip_word(out+i,packed_sprite_reverse_word(aligned_data), \
            packed_sprite_reverse_word(aligned_mask),behind); \
        previous_data=data; \
        previous_mask=mask; \
    } \
}
PACKED_SPRITE_STRIP_PHASE(0)
PACKED_SPRITE_STRIP_PHASE(2)
PACKED_SPRITE_STRIP_PHASE(4)
PACKED_SPRITE_STRIP_PHASE(6)
PACKED_SPRITE_STRIP_PHASE(8)
PACKED_SPRITE_STRIP_PHASE(10)
PACKED_SPRITE_STRIP_PHASE(12)
PACKED_SPRITE_STRIP_PHASE(14)
#undef PACKED_SPRITE_STRIP_PHASE

static void (*const packed_strip_phase[8])(gb_video_word_t *,const PackedSpriteStrip *,unsigned,unsigned)={
    packed_draw_strip_0,packed_draw_strip_2,packed_draw_strip_4,packed_draw_strip_6,
    packed_draw_strip_8,packed_draw_strip_10,packed_draw_strip_12,packed_draw_strip_14
};

static __attribute__((noinline)) unsigned packed_draw_sprite_strip(uint8_t *pixels,unsigned line,
        const uint32_t *commands,unsigned count){
    unsigned left=(commands[0]>>16)&255,right=(commands[count-1]>>16)&255;
    if((left&1)||left<8||right>160||right-left>PACKED_STRIP_WORDS*16-8||((right-left)&7))return 0;
    uint32_t base=left<<16;
    unsigned palettes=packed_sprite_palette_keys[0]|(packed_sprite_palette_keys[1]<<8);
    PackedSpriteStrip *strip=packed_sprite_strips+line;
    unsigned same=strip->count==count&&strip->palettes==palettes;
    for(unsigned i=0;same&&i<count;i++)same=strip->command[i]+base==commands[i];
    if(!same&&!packed_build_sprite_strip(strip,commands,count,base,palettes))return 0;
    unsigned start=left-8,words=((start&15)+(right-left)+8+15)>>4;
    gb_video_word_t *out=(gb_video_word_t *)pixels+(start>>4);
    packed_strip_phase[(start>>1)&7](out,strip,words,commands[0]>>31);
    return 1;
}
#endif

#ifdef GB_PACKED_SPRITE_PAIRS
static inline __attribute__((always_inline)) uint32_t packed_pair_colors(uint32_t command){
    const uint32_t *table=packed_sprite_table[0][0];
    unsigned planes=(uint16_t)command;
    unsigned left=((planes>>4)&15)|((planes>>8)&0xf0);
    unsigned right=(planes&15)|((planes>>4)&0xf0);
    return table[left]|(table[right]<<8);
}

/* Work in visual pixel order while splitting a pair over two aligned words. */
static __attribute__((noinline)) void packed_draw_pair_fragment(gb_video_word_t *out,
        uint32_t data,uint32_t mask,unsigned pixels){
    unsigned shift=pixels*2,other=32-shift;
    data=packed_sprite_reverse_word(data);mask=packed_sprite_reverse_word(mask);
    uint32_t old=out[0];
    out[0]=old^((old^packed_sprite_reverse_word(data>>shift))&packed_sprite_reverse_word(mask>>shift));
    old=out[1];
    out[1]=old^((old^packed_sprite_reverse_word(data<<other))&packed_sprite_reverse_word(mask<<other));
}

static inline __attribute__((always_inline)) void packed_draw_sprite_pair(
        uint8_t *pixels,unsigned offset,uint32_t left,uint32_t right){
    uint32_t first=packed_pair_colors(left),second=packed_pair_colors(right);
    uint32_t data=(uint16_t)first|(second<<16),mask=(first>>16)|(second&0xffff0000u);
    gb_video_word_t *out=(gb_video_word_t *)pixels+(offset>>4);
    if(offset&15){
        packed_draw_pair_fragment(out,data,mask,offset&15);
        return;
    }
    uint32_t old=*out;
    *out=old^((old^data)&mask);
}
#endif

static __attribute__((noinline)) void gb9288_packed_draw_sprites(struct gb_s *g,uint8_t *pixels){
#ifdef GB_ENABLE_SHARED_SPRITE_COMMANDS
    unsigned line=g->hram_io[IO_LY],count=packed_line_sprite_counts[line];
    const uint32_t *commands=packed_line_sprites[line];
#else
    uint8_t count;const uint8_t *sprites=gb9288_packed_sprites(g,&count);
    unsigned height=(g->hram_io[IO_LCDC]&LCDC_OBJ_SIZE)?16:8,line=g->hram_io[IO_LY];
#endif
    if(!count)return;
#if defined(GB_HALT_SPRITE_CACHE) && defined(GB_ENABLE_SWEEP_SPRITE_PALETTES)
    if(!packed_sprite_sweep)
#endif
        packed_sprite_palettes(g);
#ifdef GB_PACKED_SPRITE_STRIPS
    if(count>=3&&packed_sprite_sweep&&packed_sprite_group_translated&&
            packed_draw_sprite_strip(pixels,line,commands,count))return;
#endif
    for(int s=(int)count-1;s>=0;s--){
#ifdef GB_ENABLE_SHARED_SPRITE_COMMANDS
        uint32_t command=commands[s];
#ifdef GB_PACKED_SPRITE_PAIRS
        unsigned offset=(uint8_t)(command>>16)-16u;
        if(s&&offset<=LCD_WIDTH-16&&!(command>>24)){
            uint32_t left=commands[s-1];
            /* Both objects are visible, disjoint and use the normal palette-zero path. */
            if((left>>16)==(command>>16)-8){
                packed_draw_sprite_pair(pixels,offset,left,command);
                s--;
                continue;
            }
        }
#endif
        unsigned t1=command&255,t2=(command>>8)&255,x=(command>>16)&255,flags=command>>24;
#else
        const uint8_t *o=g->oam+sprites[s]*4;
        unsigned x=o[1],flags=o[3],tile=o[2]&(height==16?254:255),row=line+16-o[0];
        if(!x||x>=168)continue;if(flags&OBJ_FLIP_Y)row=height-1-row;
        unsigned planes=packed_tile_planes(g,tile*16+row*2),t1=(uint8_t)planes,t2=planes>>8;
#endif
        unsigned behind=flags&OBJ_PRIORITY;
        uint32_t data,mask;
#ifndef GB_ENABLE_TWO_BIT_GAME
        uint32_t tail_data=0,tail_mask=0;int byte_x;unsigned i;
#endif
        unsigned flip=(flags&OBJ_FLIP_X)?1:0,palette=(flags&OBJ_PALETTE)?1:0;
        unsigned first=(t1>>4)|(t2&0xf0),second=(t1&15)|((t2&15)<<4);
        unsigned lo=packed_sprite_table[palette][flip][flip?second:first];
        unsigned hi=packed_sprite_table[palette][flip][flip?first:second];
#ifdef GB_SPRITE_COMBINED_MASKS
        uint32_t combined=lo|(hi<<GB_SPRITE_GROUP_BITS);
        data=(uint16_t)combined;
        mask=combined>>GB_SPRITE_MASK_SHIFT;
#else
        const uint32_t group_mask=(1u<<GB_SPRITE_GROUP_BITS)-1;
        data=(lo&group_mask)|((hi&group_mask)<<GB_SPRITE_GROUP_BITS);
        mask=(lo>>GB_SPRITE_GROUP_BITS)|(hi&~group_mask);
#endif
        if(!mask)continue;
#ifdef GB_ENABLE_TWO_BIT_GAME
        packed_sprite_row2(pixels,x,data,mask,behind);
#else
        byte_x=(int)(x>>1)-4;
        if(x>=8&&x<=160&&!(x&7)){
            gb_video_word_t *p=(gb_video_word_t *)(pixels+byte_x);uint32_t old=*p;
            if(behind){uint32_t v=old^packed_sprite_bgword;v|=v>>1;v|=v>>2;v=(~v)&0x11111111u;v|=v<<1;v|=v<<2;mask&=v;}
            *p=(old&~mask)|(data&mask);continue;
        }
        if(x&1){
            tail_data=(data>>20)&0xf0;tail_mask=(mask>>20)&0xf0;
            data=((data>>4)&0x0f0f0f0fu)|((data<<12)&0xf0f0f000u);
            mask=((mask>>4)&0x0f0f0f0fu)|((mask<<12)&0xf0f0f000u);
        }
        if(x>=8&&x<=160){
            packed_sprite_bytes4(pixels+byte_x,data,mask,behind);
            if(x&1)packed_sprite_byte(pixels+byte_x+4,tail_data,tail_mask,behind);
        }else{
            for(i=0;i<4;i++){
                if(byte_x>=0&&byte_x<80)packed_sprite_byte(pixels+byte_x,data&255,mask&255,behind);
                byte_x++;data>>=8;mask>>=8;
            }
            if((x&1)&&byte_x>=0&&byte_x<80)packed_sprite_byte(pixels+byte_x,tail_data,tail_mask,behind);
        }
#endif
    }
}
#endif
