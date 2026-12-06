#ifndef GB9288_PACKED_LCD_H
#define GB9288_PACKED_LCD_H
#ifdef GB_PROFILE_RENDER_COUNTS
static uint32_t gb_render_counts[10];
#define GB_RENDER_COUNT(index) (gb_render_counts[index]++)
#else
#define GB_RENDER_COUNT(index) ((void)0)
#endif
#ifdef GB_ENABLE_OUTLINED_PPU
#define GB_PACKED_OUTLINE __attribute__((noinline))
#else
#define GB_PACKED_OUTLINE
#endif
/* Render in the LCD's packed format. Cache background-only rows so moving
 * OAM sprites do not force the static map to be decoded again. */
static uint32_t video_epoch[2]={1,1},map_epoch[2][32],oam_epoch=1;
#if defined(GB_ENABLE_HALT_BACKGROUND_SWEEP) && defined(GB_ENABLE_HALT_VIEWPORT) && \
    defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_WORLD_BACKGROUND) && \
    defined(GB_ENABLE_CIRCULAR_WORLD_COPY) && defined(GB_ENABLE_NARROW_RENDER_KEYS) && \
    defined(GB_ENABLE_DIRECT_BACKGROUND_ROWS) && defined(GB_ENABLE_SHARED_SPRITE_COMMANDS)
#define GB_HALT_BACKGROUND_SWEEP 1
#endif
#if defined(GB_HALT_BACKGROUND_SWEEP) && defined(GB_ENABLE_FULL_WINDOW_SWEEP) && \
    defined(GB_ENABLE_FULL_WINDOW_ROWS) && defined(GB_ENABLE_CONSTANT_BG_PALETTE)
#define GB_FULL_WINDOW_SWEEP 1
#endif
#if defined(GB_ENABLE_HALT_SPRITE_CACHE) && defined(PEANUT_GB_PACKED_HALT_DRAW) && \
    defined(GB_ENABLE_SHARED_SPRITE_COMMANDS) && PEANUT_GB_HIGH_LCD_ACCURACY
#define GB_HALT_SPRITE_CACHE 1
#endif
#if defined(GB_FULL_WINDOW_SWEEP) && defined(GB_HALT_SPRITE_CACHE) && defined(GB_ENABLE_SWEEP_SPRITE_LIST)
#define GB_FULL_WINDOW_BAND_REUSE 1
typedef struct {
    uint32_t viewport, window, first_map, last_map, tiles, sprites;
} PackedFullWindowBand;
static PackedFullWindowBand packed_full_window_bands[LCD_HEIGHT/8];
static uint32_t packed_full_window_valid;
static inline unsigned packed_window_band_mask(unsigned first,unsigned end){
    return ((1u<<((end+7)>>3))-1u)^((1u<<(first>>3))-1u);
}
static inline void packed_window_invalidate(unsigned first,unsigned end){
    if(packed_full_window_valid)packed_full_window_valid&=~packed_window_band_mask(first,end);
}
#else
#define packed_window_invalidate(first,end) ((void)0)
#endif
#ifdef GB_HALT_SPRITE_CACHE
static uint32_t packed_sprite_versions[144],packed_sprite_generation,packed_sprite_sweep;
static struct { uint32_t oam,tiles,settings; } packed_sprite_inputs;
static void packed_clear_sprite_versions(void){
    memset(packed_sprite_versions,0,sizeof(packed_sprite_versions));
    packed_sprite_generation=0;
#ifdef GB_FULL_WINDOW_BAND_REUSE
    packed_full_window_valid=0;
#endif
}
#else
#define packed_clear_sprite_versions() ((void)0)
#endif
typedef struct { uint32_t tiles,viewport,window,bg_map,win_map; } PackedBackgroundTag;
static PackedBackgroundTag background_tags[144];
static uint8_t background_cache[GB_VIDEO_GAME_BYTES] GB_VIDEO_ALIGN4;
#ifdef GB_ENABLE_TWO_BIT_GAME
typedef gb_video_half_t PackedTileRow;
static uint8_t packed_tile_table[256] GB_VIDEO_ALIGN4;
enum { GB_TILE_LOOKUP_BITS=8 };
#else
typedef gb_video_word_t PackedTileRow;
static uint16_t packed_tile_table[256];
enum { GB_TILE_LOOKUP_BITS=16 };
#endif
static unsigned packed_palette_key=256;
#if defined(GB_ENABLE_COMPLEMENTARY_BG_PALETTE) && defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_WORLD_BACKGROUND)
#define GB_COMPLEMENTARY_BG_PALETTE 1
static inline unsigned packed_palette_inverted(unsigned palette){
    return ((uint8_t)palette^packed_palette_key)==255;
}
#endif
static PackedTileRow packed_tile_cache[3072];
static uint8_t packed_tile_valid[3072],packed_tile_epoch=1;
#ifdef GB_ENABLE_ALIGNED_TILE_ROWS
typedef char GbPackedTileAlignment[(offsetof(struct gb_s,vram)%2==0&&__alignof__(struct gb_s)>=2)?1:-1];
#endif
/* A tile row starts at an even VRAM byte address. */
static inline __attribute__((always_inline)) unsigned packed_tile_planes(const struct gb_s *g,unsigned address){
#ifdef GB_ENABLE_ALIGNED_TILE_ROWS
    return *(const gb_video_half_t *)(g->vram+address);
#else
    return (unsigned)g->vram[address]|(unsigned)g->vram[address+1]<<8;
#endif
}
#ifdef GB_ENABLE_WORLD_BACKGROUND
/* Cache the two complete 256-pixel maps independently of the viewport. A
 * moving camera can reuse decoded world rows rather than decode tiles again. */
#if defined(GB_ENABLE_PADDED_WORLD_SEAM) && defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
#define GB_PADDED_WORLD_SEAM 1
enum { PACKED_WORLD_WORDS=256/GB_VIDEO_WORD_PIXELS, PACKED_WORLD_STRIDE=PACKED_WORLD_WORDS+1 };
#else
enum { PACKED_WORLD_WORDS=256/GB_VIDEO_WORD_PIXELS, PACKED_WORLD_STRIDE=PACKED_WORLD_WORDS };
#endif
static gb_video_word_t packed_world_pixels[512][PACKED_WORLD_STRIDE];
#if defined(GB_ENABLE_WINDOW_STRIP_CACHE) && defined(GB_ENABLE_WINDOW_STRIP_SWEEP) && defined(GB_ENABLE_TWO_BIT_GAME)
#define GB_WINDOW_STRIP_CACHE 1
enum { PACKED_WINDOW_BANDS=32 };
typedef struct {
    uint32_t tiles,map;
    unsigned key;
    PackedTileRow rows[8][8] GB_VIDEO_ALIGN4;
} PackedWindowBand;
#ifdef GB_HEAP_PACKED_RENDER_CACHES
static PackedWindowBand *packed_window_bands;
#else
static PackedWindowBand packed_window_bands[PACKED_WINDOW_BANDS];
#endif
#endif
#if defined(GB_ENABLE_HALF_BYTE_WORLD_ROWS) && defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
#define GB_HALF_BYTE_WORLD_ROWS 1
static gb_video_word_t packed_world_half_pixels[512][PACKED_WORLD_STRIDE];
static uint8_t packed_world_half_valid[512] GB_VIDEO_ALIGN4;
#endif
#ifdef GB_ENABLE_COMPACT_WORLD_ROWS
typedef struct { uint32_t data_epoch,map_epoch; uint16_t key; } PackedWorldTag;
static PackedWorldTag packed_world_tags[512];
#if defined(GB_ENABLE_SCROLL_WORLD_BANDS) && defined(GB_ENABLE_SCROLL_SWEEP_DIRECT)
#define GB_SCROLL_WORLD_BANDS 1
/* A tag here covers the requested pixels in all eight rows of a tile row. */
static struct {uint32_t data,version;unsigned key;} packed_scroll_bands[64];
#endif
#if defined(GB_ENABLE_WORLD_PREFIX_CACHE) && defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
#define GB_PACKED_WORLD_PREFIX 1
/* Tile addressing and palette occupy the low nine bits of a row key. */
enum { PACKED_PREFIX_KEY=1u<<9, PACKED_PREFIX_TILES=160/8 };
#endif
#ifdef GB_ENABLE_INCREMENTAL_WORLD_ROWS
#define GB_PACKED_INCREMENTAL_WORLD 1
/* All eight pixel rows share the same tile IDs. Remember one map edit so
 * independently requested scanlines can repair only the tiles it changed. */
enum { PACKED_WORLD_MAX_CHANGES=8 };
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
/* Each 256-byte group contains 16 tiles. The physical group modulo 16
 * equals the tile ID's high nibble for both addressing modes. */
static uint32_t packed_world_tile_epochs[2][16];
static uint32_t packed_world_tile_reset[2];
static struct { uint32_t before,now; unsigned mask; } packed_world_tile_changes[2];
#if defined(GB_ENABLE_OBJECT_TILE_CACHE) && PEANUT_GB_IS_LITTLE_ENDIAN
#define GB_OBJECT_TILE_CACHE 1
enum { PACKED_OBJECT_TILES=128 };
typedef struct { uint32_t color,keep; } PackedObjectTileRow;
typedef struct {
    unsigned key;
    uint32_t version;
    PackedObjectTileRow rows[8];
} PackedObjectTile;
#ifdef GB_HEAP_PACKED_RENDER_CACHES
static PackedObjectTile *packed_object_tiles;
#else
static PackedObjectTile packed_object_tiles[PACKED_OBJECT_TILES];
#endif
static void packed_clear_object_tiles(void){
#ifdef GB_HEAP_PACKED_RENDER_CACHES
    if(!packed_object_tiles)return;
#endif
    for(unsigned slot=0;slot<PACKED_OBJECT_TILES;slot++)packed_object_tiles[slot].key=0;
}
#endif
#endif
#ifdef GB_PACKED_WORLD_TILE_REPAIR
typedef struct { uint32_t tile,before; } PackedWorldTileRun;
static PackedWorldTileRun packed_world_tile_runs[2];
#ifdef GB_PACKED_WORLD_TILE_HISTORY
/* The active run ends at video_epoch. Remember the last write to each
 * other tile when its run ends, so several changed tiles can be repaired. */
static uint32_t packed_world_tile_history[2][256];
typedef struct {
    uint32_t before,now;
    uint8_t mode,count,columns[PACKED_WORLD_MAX_CHANGES];
} PackedWorldTileChanges;
static uint32_t packed_tile_columns[256];
#endif
#endif
#if defined(GB_ENABLE_WORLD_UNIFORM_TILE_ROWS) && defined(GB_ENABLE_TWO_BIT_GAME)
#define GB_WORLD_UNIFORM_TILE_ROWS 1
#endif
typedef struct {
    uint32_t before,after,generation;
    uint8_t tiles[32],columns[PACKED_WORLD_MAX_CHANGES];
    uint8_t count;
#ifdef GB_WORLD_UNIFORM_TILE_ROWS
    uint8_t uniform;
#endif
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
    uint16_t all_groups,prefix_groups;
#endif
#ifdef GB_PACKED_WORLD_TILE_REPAIR
    uint16_t watched_tile;
    uint8_t watched_columns[PACKED_WORLD_MAX_CHANGES],watched_count;
#endif
#ifdef GB_PACKED_WORLD_TILE_HISTORY
    PackedWorldTileChanges changed_tiles;
    uint8_t distinct_count, distinct_tiles[32];
    uint32_t distinct_columns[32];
#endif
} PackedWorldChanges;
static PackedWorldChanges packed_world_changes[64];
static uint32_t packed_world_map_generation=1;
#endif
#else
static uint32_t packed_world_epochs[512],packed_world_maps[512];
static uint16_t packed_world_keys[512];
#endif
#if defined(GB_ENABLE_SHIFTED_WORLD_BACKGROUND) && !defined(GB_ENABLE_TWO_BIT_GAME)
#define GB_PACKED_SHIFTED_WORLD 1
static gb_video_word_t packed_world_shifted[512][32];
static uint8_t packed_world_shifted_valid[512];
#endif
static void packed_world_clear(void){
#ifdef GB_FULL_WINDOW_BAND_REUSE
    packed_full_window_valid=0;
#endif
#ifdef GB_WINDOW_STRIP_CACHE
    if(packed_window_bands)memset(packed_window_bands,0,PACKED_WINDOW_BANDS*sizeof(*packed_window_bands));
#endif
#ifdef GB_ENABLE_COMPACT_WORLD_ROWS
    memset(packed_world_tags,0,sizeof(packed_world_tags));
#ifdef GB_SCROLL_WORLD_BANDS
    memset(packed_scroll_bands,0,sizeof(packed_scroll_bands));
#endif
#ifdef GB_ENABLE_INCREMENTAL_WORLD_ROWS
    memset(packed_world_changes,0,sizeof(packed_world_changes));
#endif
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
    memset(packed_world_tile_epochs,0,sizeof(packed_world_tile_epochs));
    memset(packed_world_tile_reset,0,sizeof(packed_world_tile_reset));
    memset(packed_world_tile_changes,0,sizeof(packed_world_tile_changes));
#ifdef GB_OBJECT_TILE_CACHE
    packed_clear_object_tiles();
#endif
#endif
#ifdef GB_PACKED_WORLD_TILE_REPAIR
    memset(packed_world_tile_runs,0,sizeof(packed_world_tile_runs));
#endif
#ifdef GB_PACKED_WORLD_TILE_HISTORY
    memset(packed_world_tile_history,0,sizeof(packed_world_tile_history));
#endif
#else
    memset(packed_world_epochs,0,sizeof(packed_world_epochs));
#endif
}
#else
#define packed_world_clear() ((void)0)
#endif
#ifdef GB_HEAP_PACKED_RENDER_CACHES
/* Keep the optional caches outside the fixed D300 image. If the heap is
 * tight, the original strip and object loops can still draw every pixel. */
static void packed_open_optional_caches(void){
#ifdef GB_WINDOW_STRIP_CACHE
    packed_window_bands=bb9288_malloc(PACKED_WINDOW_BANDS*sizeof(*packed_window_bands));
    if(packed_window_bands==(void *)(intptr_t)-1)packed_window_bands=NULL;
    if(packed_window_bands)memset(packed_window_bands,0,PACKED_WINDOW_BANDS*sizeof(*packed_window_bands));
#endif
#ifdef GB_OBJECT_TILE_CACHE
    packed_object_tiles=bb9288_malloc(PACKED_OBJECT_TILES*sizeof(*packed_object_tiles));
    if(packed_object_tiles==(void *)(intptr_t)-1)packed_object_tiles=NULL;
    packed_clear_object_tiles();
#endif
}
static void packed_close_optional_caches(void){
#ifdef GB_WINDOW_STRIP_CACHE
    if(packed_window_bands)bb9288_free(packed_window_bands);
    packed_window_bands=NULL;
#endif
#ifdef GB_OBJECT_TILE_CACHE
    if(packed_object_tiles)bb9288_free(packed_object_tiles);
    packed_object_tiles=NULL;
#endif
}
#endif
static void packed_tile_cache_changed(void){
    if(++packed_tile_epoch==0){memset(packed_tile_valid,0,sizeof(packed_tile_valid));packed_tile_epoch=1;}
}
static inline __attribute__((always_inline)) unsigned packed_shade(unsigned colour){
    unsigned p=(~colour)&3;
    return GB_VIDEO_GAME_BPP==2?p:p|(p<<2);
}
static inline __attribute__((always_inline)) void gb9288_bg_epochs_changed(void){
    video_epoch[0]++;video_epoch[1]++;
    if(!video_epoch[0]||!video_epoch[1]){
        memset(background_tags,0,sizeof(background_tags));packed_world_clear();
        packed_clear_sprite_versions();video_epoch[0]=video_epoch[1]=1;
    }
}
static inline __attribute__((always_inline)) void gb9288_bg_all_tiles_changed(void){
    gb9288_bg_epochs_changed();
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
    packed_world_tile_reset[0]=video_epoch[0];
    packed_world_tile_reset[1]=video_epoch[1];
#endif
}
static inline __attribute__((always_inline)) void gb9288_video_changed(void){
#ifdef GB_FULL_WINDOW_BAND_REUSE
    packed_full_window_valid=0;
#endif
#ifdef PEANUT_GB_PACKED_HALT_DRAW
    packed_halt_valid=0;
#endif
#ifdef GB_PACKED_INCREMENTAL_WORLD
    /* A bulk writer or checkpoint restore may have changed a whole map
     * without publishing its individual row versions. */
    if(++packed_world_map_generation==0){
        memset(packed_world_changes,0,sizeof(packed_world_changes));
        packed_world_map_generation=1;
    }
#endif
    gb9288_bg_all_tiles_changed();packed_tile_cache_changed();
}
static inline __attribute__((always_inline)) void gb9288_oam_changed(void){
    if(++oam_epoch==0){
        oam_epoch=1;packed_clear_sprite_versions();
#ifdef PEANUT_GB_PACKED_HALT_DRAW
        packed_halt_valid=0;
#endif
    }
}
static void gb9288_invalidate_video_cache(void){
    gb9288_video_changed();gb9288_oam_changed();
#ifdef PEANUT_GB_PACKED_HALT_DRAW
    packed_frame_dirty=1;
#endif
    memset(packed_line_valid,0,sizeof(packed_line_valid));
}
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
static inline __attribute__((always_inline)) void packed_record_tile_write(unsigned mode,unsigned offset){
    packed_world_tile_epochs[mode][(offset>>8)&15]=video_epoch[mode];
#ifdef GB_PACKED_WORLD_TILE_REPAIR
    unsigned tile=(offset>>4)&255;
    PackedWorldTileRun *run=packed_world_tile_runs+mode;
    if(run->tile!=tile){
#ifdef GB_PACKED_WORLD_TILE_HISTORY
        packed_world_tile_history[mode][run->tile]=video_epoch[mode]-1;
#endif
        run->tile=tile;
        run->before=video_epoch[mode]-1;
    }
#endif
}
#endif
static __attribute__((noinline)) void gb9288_vram_changed(unsigned offset){
#ifdef PEANUT_GB_PACKED_HALT_DRAW
        packed_halt_valid=0;
#endif
        if(offset<0x1800)packed_tile_valid[offset>>1]=0;
        /* Sprite-only tile writes below 8800 do not affect signed BG tiles.
         * Track the two maps separately so a hidden window map stays cheap. */
        if(offset<0x800){
            if(++video_epoch[1]==0){
                memset(background_tags,0,sizeof(background_tags));packed_world_clear();
                packed_clear_sprite_versions();video_epoch[1]=1;
            }
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
            packed_record_tile_write(1,offset);
#endif
        }
        else if(offset<0x1000){
            gb9288_bg_epochs_changed();
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
            packed_record_tile_write(0,offset);
            packed_record_tile_write(1,offset);
#endif
        }
        else if(offset<0x1800){
            if(++video_epoch[0]==0){memset(background_tags,0,sizeof(background_tags));packed_world_clear();video_epoch[0]=1;}
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
            packed_record_tile_write(0,offset);
#endif
        }
        else if(++map_epoch[(offset>>10)&1][(offset>>5)&31]==0){
#ifdef GB_PACKED_INCREMENTAL_WORLD
            packed_world_changes[(offset&0x7e0)>>5].generation=0;
#endif
            gb9288_bg_all_tiles_changed();
        }
}
static inline __attribute__((always_inline)) void gb9288_vram_write(struct gb_s *g,unsigned offset,uint8_t value){
    if(g->vram[offset]!=value){g->vram[offset]=value;gb9288_vram_changed(offset);}
}
static inline unsigned packed_pixel(const uint8_t *pixels,unsigned x){
#ifdef GB_ENABLE_TWO_BIT_GAME
    return (pixels[x>>2]>>(6-(x&3)*2))&3;
#else
    return x&1?pixels[x>>1]&15:pixels[x>>1]>>4;
#endif
}

static inline void packed_put_pixel(uint8_t *pixels,unsigned x,unsigned shade){
#ifdef GB_ENABLE_TWO_BIT_GAME
    unsigned shift=6-(x&3)*2;uint8_t *p=pixels+(x>>2);
    *p=(uint8_t)((*p&~(3u<<shift))|(shade<<shift));
#else
    uint8_t *p=pixels+(x>>1);
    if(x&1)*p=(uint8_t)((*p&0xf0)|shade);
    else *p=(uint8_t)((*p&15)|(shade<<4));
#endif
}
#ifdef GB_COMPLEMENTARY_BG_PALETTE
static inline void packed_invert_game_row(uint8_t *pixels){
    gb_video_word_t *words=(gb_video_word_t *)pixels;
    for(unsigned i=0;i<GB_VIDEO_GAME_WORDS;i++)words[i]=~words[i];
}

static void packed_invert_span(uint8_t *pixels,unsigned start,unsigned count){
    unsigned end=start+count;
    while(start<end&&(start&3)){
        pixels[start>>2]^=(uint8_t)(3u<<(6-2*(start&3)));
        start++;
    }
    while(end-start>=4){
        pixels[start>>2]^=255;
        start+=4;
    }
    while(start<end){
        pixels[start>>2]^=(uint8_t)(3u<<(6-2*(start&3)));
        start++;
    }
}
#endif
static inline __attribute__((always_inline)) unsigned gb9288_pixel_bg0(const uint8_t *pixels,unsigned x,unsigned colour){
    return packed_pixel(pixels,x)==packed_shade(colour);
}
static inline __attribute__((always_inline)) void gb9288_pixel_set(uint8_t *pixels,unsigned x,unsigned colour){
    packed_put_pixel(pixels,x,packed_shade(colour));
}
static inline unsigned packed_palette_key_for(const uint8_t *colors,uint8_t value){
#ifdef GB_ENABLE_NARROW_RENDER_KEYS
    /* The IO write path updates these four decoded entries from the byte. */
    (void)colors;return value;
#else
    (void)value;return colors[0]|colors[1]<<2|colors[2]<<4|colors[3]<<6;
#endif
}
#if defined(GB_ENABLE_CONSTANT_BG_PALETTE) && defined(GB_ENABLE_TWO_BIT_GAME)
#define GB_CONSTANT_BG_PALETTE 1
static inline unsigned packed_flat_bg_palette(uint8_t key){
    return ((key^(key>>2))&0x3fu)==0;
}

static inline void packed_fill_bg_span(uint8_t *out,unsigned start,unsigned count,unsigned key){
    unsigned shade=packed_shade(key&3u),end=start+count;
    while(start<end&&(start&15u))packed_put_pixel(out,start++,shade);
    gb_video_word_t word=shade*0x55555555u;
    while(end-start>=16){
        ((gb_video_word_t *)out)[start>>4]=word;
        start+=16;
    }
    while(start<end)packed_put_pixel(out,start++,shade);
}

static inline unsigned packed_flat_bg_unchanged(uint32_t previous,uint32_t key){
    /* A visible, solid background already covers the whole line. Changes
     * to map contents, scroll positions or window placement cannot alter it. */
    const uint32_t mask=0xff000000u|((uint32_t)LCDC_BG_ENABLE<<16);
    return (previous&mask)==(key&mask);
}
#endif
#if defined(GB_ENABLE_BG_PAIR_PALETTE) && defined(GB_ENABLE_TWO_BIT_GAME) && PEANUT_GB_IS_LITTLE_ENDIAN
#define GB_BG_PAIR_PALETTE 1
static void packed_build_bg_palette(const uint8_t *colors){
    gb_video_word_t right_pairs[4],left_pairs[4][4];
    /* Each planar byte is split into two pixel pairs. For one high-plane
     * nibble, four adjacent entries have the same left pair. */
    for(unsigned high=0;high<4;high++){
        gb_video_word_t right=0;
        for(unsigned low=0;low<4;low++){
            unsigned left_color=(high&2)|(low>>1),right_color=((high&1)<<1)|(low&1);
            unsigned pair=(packed_shade(colors[left_color])<<2)|packed_shade(colors[right_color]);
            left_pairs[high][low]=pair*0x10101010u;
            right|=(gb_video_word_t)pair<<(low*8);
        }
        right_pairs[high]=right;
    }
    gb_video_word_t *out=(gb_video_word_t *)packed_tile_table;
    for(unsigned high=0;high<16;high++){
        const gb_video_word_t *left=left_pairs[high>>2];
        gb_video_word_t right=right_pairs[high&3];
        *out++=left[0]|right;
        *out++=left[1]|right;
        *out++=left[2]|right;
        *out++=left[3]|right;
    }
}
#endif
static inline __attribute__((always_inline)) void packed_set_palette(const uint8_t *colors,unsigned key){
    GB_RENDER_COUNT(8);
#ifdef GB_BG_PAIR_PALETTE
    packed_build_bg_palette(colors);
#else
    for(unsigned i=0;i<256;i++){
        unsigned c[4];for(unsigned j=0;j<4;j++)c[j]=packed_shade(colors[((i>>(3-j))&1)|((i>>(6-j))&2)]);
#ifdef GB_ENABLE_TWO_BIT_GAME
        packed_tile_table[i]=(uint8_t)((c[0]<<6)|(c[1]<<4)|(c[2]<<2)|c[3]);
#else
        packed_tile_table[i]=(uint16_t)((c[0]<<4)|c[1]|(c[2]<<12)|(c[3]<<8));
#endif
    }
#endif
    packed_palette_key=key;packed_tile_cache_changed();
}

static GB_PACKED_OUTLINE unsigned packed_palette(struct gb_s *g){
    const uint8_t *colors=g->display.bg_palette;
    unsigned key=packed_palette_key_for(colors,g->hram_io[IO_BGP]);
    if(key==packed_palette_key)return key;
#ifdef GB_COMPLEMENTARY_BG_PALETTE
    /* A complementary palette only inverts the two bits of each pixel.
     * Keep the decoded tiles and maps in the current palette. */
    if(packed_palette_inverted(key))return key;
#endif
#ifdef GB_CONSTANT_BG_PALETTE
    /* No tile lookup is needed for this palette. Leave the previous lookup
     * and its decoded tile rows available for the next nonuniform palette. */
    if(packed_flat_bg_palette((uint8_t)key))return key;
#endif
    packed_set_palette(colors,key);
    return key;
}
static __attribute__((noinline)) PackedTileRow packed_decode_tile_row(struct gb_s *g,unsigned index){
#ifdef GB_ENABLE_BATCHED_TILE_ROWS
    /* The map uses a tile's eight rows together. Resolve them against the
     * same palette, with individual tags for later VRAM writes. */
    unsigned first=index&~7u,count=8;
#else
    unsigned first=index,count=1;
#endif
    unsigned epoch=packed_tile_epoch;
    for(unsigned row=first;row<first+count;row++){
        unsigned planes=packed_tile_planes(g,row*2);
        PackedTileRow word=(PackedTileRow)(packed_tile_table[((planes>>4)&15)|((planes>>8)&0xf0)]|
                (uint32_t)packed_tile_table[(planes&15)|((planes>>4)&0xf0)]<<GB_TILE_LOOKUP_BITS);
        packed_tile_cache[row]=word;
        packed_tile_valid[row]=epoch;
    }
    return packed_tile_cache[index];
}
#ifdef GB_ENABLE_TWO_BIT_GAME
/* Pixel order is high bits first within each byte. Word shifts handle the
 * byte offset, then the lane masks carry pixel pairs across byte boundaries. */
#define GB_SHIFTED_COPY2(PHASE,BYTE_SHIFT,PIXEL_SHIFT) \
static __attribute__((noinline)) void packed_copy2_##PHASE(gb_video_word_t *out,const gb_video_word_t *p,unsigned words){ \
    uint32_t low=*p++; \
    while(words--){ \
        uint32_t high=*p++,word=(BYTE_SHIFT)?(low>>(BYTE_SHIFT))|(high<<((32-(BYTE_SHIFT))&31)):low; \
        if(PIXEL_SHIFT){ \
            uint32_t mask=0x01010101u*((1u<<(PIXEL_SHIFT))-1),next=high>>(BYTE_SHIFT); \
            uint32_t neighbor=(word>>(16-(PIXEL_SHIFT)))|(next<<(16+(PIXEL_SHIFT))); \
            word=((word<<(PIXEL_SHIFT))&~mask)|(neighbor&mask); \
        } \
        *out++=word;low=high; \
    } \
}
#if defined(GB_ENABLE_NATIVE_TWO_PIXEL_COPY) && !defined(GB_HOST)
/* Reverse each loaded word once so any non-byte offset can be formed by
 * joining a left shift of the current word and a right shift of the next. */
#define GB_NATIVE_SHIFT_COPY2(PHASE,LEFT,RIGHT) \
static __attribute__((noinline)) void packed_copy2_##PHASE( \
        gb_video_word_t *out,const gb_video_word_t *src,unsigned words){ \
    if(!words)return; \
    uint32_t word,next,neighbor; \
    __asm__ volatile( \
        "ld.w %[word], [%[src]]+\n\t" \
        ".if " #LEFT " > 6\n\t" \
        "swap %[word], %[word]\n\t" \
        ".endif\n\t" \
        "1:\n\t" \
        "ld.w %[next], [%[src]]+\n\t" \
        ".if " #LEFT " <= 6\n\t" \
        "ld.ub %[neighbor], %[next]\n\t" \
        "srl %[neighbor], 8 - " #LEFT "\n\t" \
        "swap %[word], %[word]\n\t" \
        "sll %[word], " #LEFT "\n\t" \
        ".else\n\t" \
        "swap %[next], %[next]\n\t" \
        "ld.w %[neighbor], %[next]\n\t" \
        ".rept " #RIGHT " / 8\n\t" \
        "srl %[neighbor], 8\n\t" \
        ".endr\n\t" \
        "srl %[neighbor], " #RIGHT " - (" #RIGHT " / 8) * 8\n\t" \
        ".rept " #LEFT " / 8\n\t" \
        "sll %[word], 8\n\t" \
        ".endr\n\t" \
        "sll %[word], " #LEFT " - (" #LEFT " / 8) * 8\n\t" \
        ".endif\n\t" \
        "or %[word], %[neighbor]\n\t" \
        "swap %[word], %[word]\n\t" \
        "ld.w [%[out]]+, %[word]\n\t" \
        "sub %[words], 1\n\t" \
        "jrne.d 1b\n\t" \
        "ld.w %[word], %[next]" \
        : [word]"=&r"(word),[next]"=&r"(next),[neighbor]"=&r"(neighbor), \
          [src]"+&r"(src),[out]"+&r"(out),[words]"+&r"(words) \
        : : "memory","cc"); \
}
GB_NATIVE_SHIFT_COPY2(1,2,30)
GB_NATIVE_SHIFT_COPY2(2,4,28)
GB_NATIVE_SHIFT_COPY2(3,6,26)
GB_NATIVE_SHIFT_COPY2(5,10,22)
GB_NATIVE_SHIFT_COPY2(6,12,20)
GB_NATIVE_SHIFT_COPY2(7,14,18)
GB_NATIVE_SHIFT_COPY2(9,18,14)
GB_NATIVE_SHIFT_COPY2(10,20,12)
GB_NATIVE_SHIFT_COPY2(11,22,10)
GB_NATIVE_SHIFT_COPY2(13,26,6)
GB_NATIVE_SHIFT_COPY2(14,28,4)
GB_NATIVE_SHIFT_COPY2(15,30,2)
#undef GB_NATIVE_SHIFT_COPY2
#else
GB_SHIFTED_COPY2(1,0,2)
GB_SHIFTED_COPY2(2,0,4)
GB_SHIFTED_COPY2(3,0,6)
GB_SHIFTED_COPY2(5,8,2)
GB_SHIFTED_COPY2(6,8,4)
GB_SHIFTED_COPY2(7,8,6)
GB_SHIFTED_COPY2(9,16,2)
GB_SHIFTED_COPY2(10,16,4)
GB_SHIFTED_COPY2(11,16,6)
GB_SHIFTED_COPY2(13,24,2)
GB_SHIFTED_COPY2(14,24,4)
GB_SHIFTED_COPY2(15,24,6)
#endif
#if defined(GB_ENABLE_NATIVE_BYTE_PHASE_COPY) && !defined(GB_HOST)
/* The source words and destination are aligned. Byte reversal moves an
 * isolated byte across a word without three consecutive eight-bit shifts. */
static __attribute__((noinline)) void packed_copy2_4(gb_video_word_t *out,const gb_video_word_t *src,unsigned words){
    if(!words)return;
    uint32_t carry,next,pixels;
    __asm__ volatile(
        "ld.w %[carry], [%[src]]+\n\t"
        "1:\n\t"
        "ld.w %[next], [%[src]]+\n\t"
        "srl %[carry], 8\n\t"
        "ld.ub %[pixels], %[next]\n\t"
        "swap %[pixels], %[pixels]\n\t"
        "or %[pixels], %[carry]\n\t"
        "ld.w [%[out]]+, %[pixels]\n\t"
        "sub %[words], 1\n\t"
        "jrne.d 1b\n\t"
        "ld.w %[carry], %[next]"
        : [carry]"=&r"(carry),[next]"=&r"(next),[pixels]"=&r"(pixels),
          [src]"+&r"(src),[out]"+&r"(out),[words]"+&r"(words)
        : : "memory","cc");
}

static __attribute__((noinline)) void packed_copy2_8(gb_video_word_t *out,const gb_video_word_t *src,unsigned words){
    if(!words)return;
    const gb_video_half_t *source=(const gb_video_half_t *)src+1;
    gb_video_half_t *dest=(gb_video_half_t *)out;
    uint32_t low,high;
    __asm__ volatile(
        "1:\n\t"
        "ld.uh %[low], [%[src]]+\n\t"
        "ld.uh %[high], [%[src]]+\n\t"
        "ld.h [%[out]]+, %[low]\n\t"
        "sub %[words], 1\n\t"
        "jrne.d 1b\n\t"
        "ld.h [%[out]]+, %[high]"
        : [low]"=&r"(low),[high]"=&r"(high),
          [src]"+&r"(source),[out]"+&r"(dest),[words]"+&r"(words)
        : : "memory","cc");
}

static __attribute__((noinline)) void packed_copy2_12(gb_video_word_t *out,const gb_video_word_t *src,unsigned words){
    if(!words)return;
    uint32_t carry,next,pixels;
    __asm__ volatile(
        "ld.w %[carry], [%[src]]+\n\t"
        "swap %[carry], %[carry]\n\t"
        "ld.ub %[carry], %[carry]\n\t"
        "1:\n\t"
        "ld.w %[pixels], [%[src]]+\n\t"
        "swap %[next], %[pixels]\n\t"
        "sll %[pixels], 8\n\t"
        "or %[pixels], %[carry]\n\t"
        "ld.w [%[out]]+, %[pixels]\n\t"
        "sub %[words], 1\n\t"
        "jrne.d 1b\n\t"
        "ld.ub %[carry], %[next]"
        : [carry]"=&r"(carry),[next]"=&r"(next),[pixels]"=&r"(pixels),
          [src]"+&r"(src),[out]"+&r"(out),[words]"+&r"(words)
        : : "memory","cc");
}
#else
GB_SHIFTED_COPY2(4,8,0)
GB_SHIFTED_COPY2(8,16,0)
GB_SHIFTED_COPY2(12,24,0)
#endif
#undef GB_SHIFTED_COPY2

#if defined(GB_ENABLE_WORLD_BACKGROUND) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
typedef void (*PackedCopy2)(gb_video_word_t *,const gb_video_word_t *,unsigned);
static const PackedCopy2 packed_copy2_shifted[16]={
    NULL,packed_copy2_1,packed_copy2_2,packed_copy2_3,
    packed_copy2_4,packed_copy2_5,packed_copy2_6,packed_copy2_7,
    packed_copy2_8,packed_copy2_9,packed_copy2_10,packed_copy2_11,
    packed_copy2_12,packed_copy2_13,packed_copy2_14,packed_copy2_15
};

#if defined(GB_ENABLE_NATIVE_VIEWPORT_COPY) && defined(GB_ENABLE_NATIVE_BYTE_PHASE_COPY) && defined(GB_PADDED_WORLD_SEAM) && !defined(GB_HOST)
#define GB_NATIVE_VIEWPORT_COPY 1
#include "generated/packed_band_copy.h"

#endif

/* A full background row starts at an aligned destination. Keep the output
 * aligned through the 256-pixel wrap, joining the two source words at the seam. */
static __attribute__((noinline)) void packed_copy_world2(uint8_t *dest,const uint8_t *source,unsigned x){
    gb_video_word_t *out=(gb_video_word_t *)dest;
    const gb_video_word_t *in=(const gb_video_word_t *)source;
    unsigned start=x/GB_VIDEO_WORD_PIXELS,phase=x&(GB_VIDEO_WORD_PIXELS-1);
    unsigned to_end=PACKED_WORLD_WORDS-start;
#ifdef GB_NATIVE_VIEWPORT_COPY
    if((phase&3)==0){
        unsigned cut=to_end<GB_VIDEO_GAME_WORDS?to_end:GB_VIDEO_GAME_WORDS;
        packed_band_copy[phase>>2][cut](out,cut==GB_VIDEO_GAME_WORDS?in+start:in,1);
        return;
    }
#endif
    if(!phase){
        unsigned first=to_end<GB_VIDEO_GAME_WORDS?to_end:GB_VIDEO_GAME_WORDS;
        gb_copy_video_words(out,in+start,first);
        if(first<GB_VIDEO_GAME_WORDS)gb_copy_video_words(out+first,in,GB_VIDEO_GAME_WORDS-first);
        return;
    }
    PackedCopy2 copy=packed_copy2_shifted[phase];
#ifdef GB_PADDED_WORLD_SEAM
    unsigned first=to_end<GB_VIDEO_GAME_WORDS?to_end:GB_VIDEO_GAME_WORDS;
    copy(out,in+start,first);
    if(first<GB_VIDEO_GAME_WORDS)copy(out+first,in,GB_VIDEO_GAME_WORDS-first);
#else
    if(to_end>GB_VIDEO_GAME_WORDS){
        copy(out,in+start,GB_VIDEO_GAME_WORDS);
        return;
    }
    if(to_end>1)copy(out,in+start,to_end-1);
    gb_video_word_t seam[2]={in[PACKED_WORLD_WORDS-1],in[0]};
    copy(out+to_end-1,seam,1);
    if(to_end<GB_VIDEO_GAME_WORDS)copy(out+to_end,in,GB_VIDEO_GAME_WORDS-to_end);
#endif
}
#endif

static void packed_copy_pixels(uint8_t *dest,unsigned dx,const uint8_t *source,unsigned sx,unsigned count){
    while((dx&15)&&count){
        packed_put_pixel(dest,dx++,packed_pixel(source,sx++));count--;
    }
    if(count>=16){
        gb_video_word_t *out=(gb_video_word_t *)(dest+(dx>>2));
        const gb_video_word_t *in=(const gb_video_word_t *)(source+((sx>>2)&~3u));
        unsigned words=count/16;
        switch(sx&15){
        case 0:gb_copy_video_words(out,in,words);break;
        case 1:packed_copy2_1(out,in,words);break;
        case 2:packed_copy2_2(out,in,words);break;
        case 3:packed_copy2_3(out,in,words);break;
        case 4:packed_copy2_4(out,in,words);break;
        case 5:packed_copy2_5(out,in,words);break;
        case 6:packed_copy2_6(out,in,words);break;
        case 7:packed_copy2_7(out,in,words);break;
        case 8:packed_copy2_8(out,in,words);break;
        case 9:packed_copy2_9(out,in,words);break;
        case 10:packed_copy2_10(out,in,words);break;
        case 11:packed_copy2_11(out,in,words);break;
        case 12:packed_copy2_12(out,in,words);break;
        case 13:packed_copy2_13(out,in,words);break;
        case 14:packed_copy2_14(out,in,words);break;
        case 15:packed_copy2_15(out,in,words);break;
        }
        dx+=words*16;sx+=words*16;count&=15;
    }
    while(count--)packed_put_pixel(dest,dx++,packed_pixel(source,sx++));
}
#else
#ifdef GB_ENABLE_SPECIALIZED_PIXEL_COPY
/* C33 shifts accept at most eight positions. Keep each viewport phase
 * constant so the compiler emits fixed shifts outside a variable-shift loop. */
#define GB_SHIFTED_COPY(PHASE,SHIFT,ODD) \
static __attribute__((noinline)) void packed_copy_phase_##PHASE(gb_video_word_t *out,const gb_video_word_t *p,unsigned n){ \
    uint32_t low=*p++; \
    while(n--){uint32_t high=*p++,word=(SHIFT)?(low>>(SHIFT))|(high<<((32-(SHIFT))&31)):low; \
        if(ODD){uint32_t next=high>>(SHIFT);word=((word<<4)&0xf0f0f0f0u)|((word>>12)&0x000f0f0fu)|((next&0xf0u)<<20);} \
        *out++=word;low=high;} \
}
GB_SHIFTED_COPY(1,0,1)
GB_SHIFTED_COPY(2,8,0)
GB_SHIFTED_COPY(3,8,1)
GB_SHIFTED_COPY(4,16,0)
GB_SHIFTED_COPY(5,16,1)
GB_SHIFTED_COPY(6,24,0)
GB_SHIFTED_COPY(7,24,1)
#undef GB_SHIFTED_COPY
#endif
static void packed_copy_pixels(uint8_t *dest,unsigned dx,const uint8_t *source,unsigned sx,unsigned count){
    /* Whole aligned tile rows are the common camera/window case. The clipped
     * path also preserves the untouched nibble at either edge. */
    if(!((dx|sx|count)&7)){
        gb_copy_video_words((volatile gb_video_word_t *)(dest+(dx>>1)),(const gb_video_word_t *)(source+(sx>>1)),count/8);return;
    }
    while((dx&7)&&count){
        unsigned value=packed_pixel(source,sx++);uint8_t *p=dest+(dx>>1);
        if(dx++&1)*p=(uint8_t)((*p&0xf0)|value);else *p=(uint8_t)((*p&15)|(value<<4));count--;
    }
    if(count>=8){
        if(!(sx&7))gb_copy_video_words((volatile gb_video_word_t *)(dest+(dx>>1)),(const gb_video_word_t *)(source+(sx>>1)),count/8);
        else{
#ifdef GB_ENABLE_SPECIALIZED_PIXEL_COPY
        const gb_video_word_t *p=(const gb_video_word_t *)(source+((sx>>1)&~3u));gb_video_word_t *out=(gb_video_word_t *)(dest+(dx>>1));
        switch(sx&7){
        case 1:packed_copy_phase_1(out,p,count/8);break;case 2:packed_copy_phase_2(out,p,count/8);break;
        case 3:packed_copy_phase_3(out,p,count/8);break;case 4:packed_copy_phase_4(out,p,count/8);break;
        case 5:packed_copy_phase_5(out,p,count/8);break;case 6:packed_copy_phase_6(out,p,count/8);break;
        case 7:packed_copy_phase_7(out,p,count/8);break;}
#else
        const uint32_t *p=(const uint32_t *)(source+((sx>>1)&~3u));
        uint32_t *out=(uint32_t *)(dest+(dx>>1));unsigned shift=((sx>>1)&3)*8,n=count/8,odd=sx&1;
        uint32_t low=*p++;
        while(n--){
            uint32_t high=(shift||odd)?*p:0,word=shift?(low>>shift)|(high<<(32-shift)):low;
            if(odd){unsigned next=shift?high>>shift:high;
                word=((word<<4)&0xf0f0f0f0u)|((word>>12)&0x000f0f0fu)|((next&0xf0u)<<20);}
            *out++=word;low=high;p++;
        }
#endif
        }
        {unsigned n=count&~7u;dx+=n;sx+=n;count-=n;}
    }
    while(count--){
        unsigned value=packed_pixel(source,sx++);uint8_t *p=dest+(dx>>1);
        if(dx++&1)*p=(uint8_t)((*p&0xf0)|value);else *p=(uint8_t)((*p&15)|(value<<4));
    }
}
#endif
#ifdef GB_ENABLE_WORLD_BACKGROUND
static __attribute__((noinline)) unsigned packed_map_uniform_tile(const uint8_t *tiles){
    unsigned tile=tiles[0];
    if((uintptr_t)tiles&3){
        for(unsigned i=1;i<32;i++)if(tiles[i]!=tile)return 256;
    }else{
        const gb_video_word_t *words=(const gb_video_word_t *)tiles;
        uint32_t repeated=tile*0x01010101u;
        for(unsigned i=0;i<8;i++)if(words[i]!=repeated)return 256;
    }
    return tile;
}

#ifdef GB_ENABLE_COMPACT_WORLD_ROWS
static inline __attribute__((always_inline)) void packed_world_build_span(struct gb_s *g,PackedTileRow *out,
        unsigned map,unsigned row,unsigned mode,unsigned begin,unsigned end){
    unsigned invert=mode?0:128;
    unsigned first=(mode?VRAM_TILES_1:VRAM_TILES_2)/2+row;
    const PackedTileRow *values=packed_tile_cache+first;
    const uint8_t *tags=packed_tile_valid+first;
    unsigned epoch=packed_tile_epoch;
#if defined(GB_ENABLE_WORLD_TILE_PAIRS) && defined(GB_ENABLE_TWO_BIT_GAME) && PEANUT_GB_IS_LITTLE_ENDIAN
    gb_video_word_t *pairs=(gb_video_word_t *)(out+begin);
    unsigned last_tiles=~0u;
    uint32_t pixels=0;
    for(unsigned column=begin;column<end;column+=2){
        unsigned tiles=packed_tile_planes(g,map+column);
        if(tiles!=last_tiles){
            unsigned left=((uint8_t)tiles^invert)*8,right=((tiles>>8)^invert)*8;
            uint32_t low=tags[left]==epoch?values[left]:packed_decode_tile_row(g,first+left);
            uint32_t high=left==right?low:
                (tags[right]==epoch?values[right]:packed_decode_tile_row(g,first+right));
            pixels=low|(high<<16);
            last_tiles=tiles;
        }
        *pairs++=pixels;
    }
#else
    const uint8_t *tiles=g->vram+map+begin;
    out+=begin;
    for(unsigned column=begin;column<end;column++){
        unsigned offset=(*tiles++^invert)*8;
        *out++=tags[offset]==epoch?values[offset]:packed_decode_tile_row(g,first+offset);
    }
#endif
}

static __attribute__((noinline)) void packed_world_build(struct gb_s *g,PackedTileRow *out,
        unsigned map,unsigned row,unsigned mode){
    packed_world_build_span(g,out,map,row,mode,0,32);
}
#ifdef GB_PACKED_WORLD_PREFIX
static __attribute__((noinline)) void packed_world_build_prefix(struct gb_s *g,PackedTileRow *out,
        unsigned map,unsigned row,unsigned mode){
    packed_world_build_span(g,out,map,row,mode,0,PACKED_PREFIX_TILES);
}

static __attribute__((noinline)) void packed_world_build_tail(struct gb_s *g,PackedTileRow *out,
        unsigned map,unsigned row,unsigned mode){
    packed_world_build_span(g,out,map,row,mode,PACKED_PREFIX_TILES,32);
}
#endif
#ifdef GB_ENABLE_INCREMENTAL_WORLD_ROWS
#ifdef GB_WORLD_UNIFORM_TILE_ROWS
static __attribute__((noinline)) void packed_world_fill_tile(struct gb_s *g,PackedTileRow *out,
        unsigned index,unsigned columns){
    uint32_t pixels=packed_tile_valid[index]==packed_tile_epoch?
        packed_tile_cache[index]:packed_decode_tile_row(g,index);
    gb_video_word_t *pairs=(gb_video_word_t *)out;
    uint32_t repeated=pixels|(pixels<<16);
    for(unsigned i=0;i<columns/2;i++)pairs[i]=repeated;
}
#endif
static __attribute__((noinline)) void packed_world_track_map(PackedWorldChanges *changes,
        const uint8_t *tiles,uint32_t version){
    unsigned count=0;
    if(changes->generation==packed_world_map_generation){
        for(unsigned column=0;column<32;column+=2){
#ifdef GB_ENABLE_ALIGNED_TILE_ROWS
            unsigned before=*(const gb_video_half_t *)(changes->tiles+column);
            unsigned after=*(const gb_video_half_t *)(tiles+column);
            if(before==after)continue;
#endif
            for(unsigned byte=column;byte<column+2;byte++)if(changes->tiles[byte]!=tiles[byte]){
                if(count<PACKED_WORLD_MAX_CHANGES)changes->columns[count]=(uint8_t)byte;
                count++;
            }
            if(count>PACKED_WORLD_MAX_CHANGES)break;
        }
    }else count=PACKED_WORLD_MAX_CHANGES+1;
    memcpy(changes->tiles,tiles,32);
#ifdef GB_WORLD_UNIFORM_TILE_ROWS
    changes->uniform=packed_map_uniform_tile(changes->tiles)<256;
#endif
    changes->before=changes->after;
    changes->after=version;
    changes->count=(uint8_t)count;
    changes->generation=packed_world_map_generation;
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
    changes->all_groups=0;
#endif
#ifdef GB_PACKED_WORLD_TILE_REPAIR
    changes->watched_tile=0;
#endif
#ifdef GB_PACKED_WORLD_TILE_HISTORY
    changes->changed_tiles.now=0;
    changes->distinct_count=0;
#endif
}

#ifdef GB_PACKED_WORLD_TILE_REPAIR
static __attribute__((noinline)) unsigned packed_world_watch_tile(PackedWorldChanges *map,unsigned tile){
    if(map->watched_tile!=tile+1){
        unsigned count=0;
        for(unsigned column=0;column<32;column++){
            if(map->tiles[column]!=tile)continue;
            if(count==PACKED_WORLD_MAX_CHANGES){count++;break;}
            map->watched_columns[count++]=(uint8_t)column;
        }
        map->watched_count=(uint8_t)count;
        map->watched_tile=(uint16_t)(tile+1);
    }
    return map->watched_count;
}

#ifdef GB_PACKED_WORLD_TILE_HISTORY
static __attribute__((noinline)) void packed_world_index_map(PackedWorldChanges *map){
    uint32_t bit=1;
    unsigned count=0;
    for(unsigned column=0;column<32;column++,bit<<=1){
        unsigned tile=map->tiles[column];
        if(!packed_tile_columns[tile])map->distinct_tiles[count++]=(uint8_t)tile;
        packed_tile_columns[tile]|=bit;
    }
    for(unsigned index=0;index<count;index++){
        unsigned tile=map->distinct_tiles[index];
        map->distinct_columns[index]=packed_tile_columns[tile];
        packed_tile_columns[tile]=0;
    }
    map->distinct_count=(uint8_t)count;
}

static __attribute__((noinline)) const PackedWorldTileChanges *packed_world_recent_tile_changes(
        PackedWorldChanges *map,unsigned mode,uint32_t before){
    PackedWorldTileChanges *changes=&map->changed_tiles;
    uint32_t now=video_epoch[mode];
    if(changes->before==before&&changes->now==now&&changes->mode==mode)return changes;
    const uint32_t *history=packed_world_tile_history[mode];
    unsigned active=packed_world_tile_runs[mode].tile,count=0;
    if(!map->distinct_count)packed_world_index_map(map);
    uint32_t columns=0;
    for(unsigned index=0;index<map->distinct_count;index++){
        unsigned tile=map->distinct_tiles[index];
        if(tile==active||history[tile]>before)columns|=map->distinct_columns[index];
    }
    while(columns&&count<PACKED_WORLD_MAX_CHANGES){
        changes->columns[count++]=(uint8_t)__builtin_ctz(columns);
        columns&=columns-1;
    }
    changes->before=before;
    changes->now=now;
    changes->mode=(uint8_t)mode;
    changes->count=(uint8_t)(count+(columns!=0));
    return changes;
}

static __attribute__((noinline)) unsigned packed_world_repair_recent_tiles(struct gb_s *g,
        PackedTileRow *out,PackedWorldChanges *map,unsigned mode,unsigned row,unsigned columns,uint32_t before){
    const PackedWorldTileChanges *changes=packed_world_recent_tile_changes(map,mode,before);
    if(changes->count>PACKED_WORLD_MAX_CHANGES)return 0;
    unsigned base=(mode?VRAM_TILES_1:VRAM_TILES_2)/2+row,invert=mode?0:128;
    for(unsigned i=0;i<changes->count&&changes->columns[i]<columns;i++){
        unsigned column=changes->columns[i],index=base+(map->tiles[column]^invert)*8;
        out[column]=packed_tile_valid[index]==packed_tile_epoch?
            packed_tile_cache[index]:packed_decode_tile_row(g,index);
    }
    return 1;
}
#endif

static __attribute__((noinline)) unsigned packed_world_repair_tile(struct gb_s *g,PackedTileRow *out,
        unsigned map_row,unsigned row,unsigned key,uint32_t before,uint32_t map_version){
    unsigned mode=(key>>8)&1;
    PackedWorldChanges *map=&packed_world_changes[map_row];
    const PackedWorldTileRun *run=&packed_world_tile_runs[mode];
    if(!before||before<packed_world_tile_reset[mode]||
            map->generation!=packed_world_map_generation||map->after!=map_version)return 0;
    unsigned columns=32;
#ifdef GB_PACKED_WORLD_PREFIX
    if(key&PACKED_PREFIX_KEY)columns=PACKED_PREFIX_TILES;
#endif
    if(before<run->before){
#ifdef GB_PACKED_WORLD_TILE_HISTORY
        return packed_world_repair_recent_tiles(g,out,map,mode,row,columns,before);
#else
        return 0;
#endif
    }
    unsigned count=packed_world_watch_tile(map,run->tile);
    if(count>PACKED_WORLD_MAX_CHANGES)return 0;
    if(!count||map->watched_columns[0]>=columns)return 1;
    unsigned index=(mode?VRAM_TILES_1:VRAM_TILES_2)/2+(run->tile^(mode?0:128))*8+row;
    PackedTileRow pixels=packed_tile_valid[index]==packed_tile_epoch?
        packed_tile_cache[index]:packed_decode_tile_row(g,index);
    for(unsigned i=0;i<count&&map->watched_columns[i]<columns;i++)out[map->watched_columns[i]]=pixels;
    return 1;
}
#endif

#ifdef GB_PACKED_WORLD_TILE_EPOCHS
static __attribute__((noinline)) unsigned packed_world_tiles_unchanged(unsigned map_row,
        uint32_t map_version,unsigned key,uint32_t before){
    unsigned mode=(key>>8)&1;
    PackedWorldChanges *map=&packed_world_changes[map_row];
    if(!before||before<packed_world_tile_reset[mode]||
            map->generation!=packed_world_map_generation||map->after!=map_version)return 0;
    uint32_t now=video_epoch[mode];
    if(packed_world_tile_changes[mode].before!=before||packed_world_tile_changes[mode].now!=now){
        unsigned mask=0;
        for(unsigned group=0;group<16;group++)
            if(packed_world_tile_epochs[mode][group]>before)mask|=1u<<group;
        packed_world_tile_changes[mode].before=before;
        packed_world_tile_changes[mode].now=now;
        packed_world_tile_changes[mode].mask=mask;
    }
    if(!map->all_groups){
        unsigned groups=0;
#ifdef GB_PACKED_WORLD_PREFIX
        for(unsigned column=0;column<PACKED_PREFIX_TILES;column++)groups|=1u<<(map->tiles[column]>>4);
        map->prefix_groups=(uint16_t)groups;
        for(unsigned column=PACKED_PREFIX_TILES;column<32;column++)groups|=1u<<(map->tiles[column]>>4);
#else
        for(unsigned column=0;column<32;column++)groups|=1u<<(map->tiles[column]>>4);
#endif
        map->all_groups=(uint16_t)groups;
    }
    unsigned groups=map->all_groups;
#ifdef GB_PACKED_WORLD_PREFIX
    if(key&PACKED_PREFIX_KEY)groups=map->prefix_groups;
#endif
    if(!(groups&packed_world_tile_changes[mode].mask))return 1;
#ifdef GB_PACKED_WORLD_TILE_REPAIR
    const PackedWorldTileRun *run=&packed_world_tile_runs[mode];
    if(before>=run->before){
        if(!packed_world_watch_tile(map,run->tile))return 1;
#ifdef GB_PACKED_WORLD_PREFIX
        if((key&PACKED_PREFIX_KEY)&&map->watched_columns[0]>=PACKED_PREFIX_TILES)return 1;
#endif
    }
#ifdef GB_PACKED_WORLD_TILE_HISTORY
    else {
        const PackedWorldTileChanges *changes=packed_world_recent_tile_changes(map,mode,before);
        if(!changes->count)return 1;
#ifdef GB_PACKED_WORLD_PREFIX
        if((key&PACKED_PREFIX_KEY)&&changes->columns[0]>=PACKED_PREFIX_TILES)return 1;
#endif
    }
#endif
#endif
    return 0;
}
#endif

static __attribute__((noinline)) void packed_world_repair(struct gb_s *g,PackedTileRow *out,
        const PackedWorldChanges *changes,unsigned row,unsigned mode){
    unsigned invert=mode?0:128;
    unsigned first=(mode?VRAM_TILES_1:VRAM_TILES_2)/2+row;
    for(unsigned i=0;i<changes->count;i++){
        unsigned column=changes->columns[i];
        unsigned index=first+(changes->tiles[column]^invert)*8;
        out[column]=packed_tile_valid[index]==packed_tile_epoch?
            packed_tile_cache[index]:packed_decode_tile_row(g,index);
    }
}
#endif
#endif
static inline unsigned packed_world_request(unsigned key,unsigned x,unsigned start,unsigned count){
#ifdef GB_COMPLEMENTARY_BG_PALETTE
    if(packed_palette_inverted(key))key^=255;
#endif
#ifdef GB_PACKED_WORLD_PREFIX
    if(x==0&&start==0&&count==160)key|=PACKED_PREFIX_KEY;
#else
    (void)x;(void)start;(void)count;
#endif
    return key;
}

static inline __attribute__((always_inline)) void packed_world_row_changed(unsigned index){
#ifdef GB_SCROLL_WORLD_BANDS
    packed_scroll_bands[index>>3].data=0;
#endif
#ifdef GB_PACKED_SHIFTED_WORLD
    packed_world_shifted_valid[index]=0;
#endif
#ifdef GB_HALF_BYTE_WORLD_ROWS
    packed_world_half_valid[index]=0;
#endif
#ifdef GB_PADDED_WORLD_SEAM
    packed_world_pixels[index][PACKED_WORLD_WORDS]=packed_world_pixels[index][0];
#endif
    (void)index;
}

#ifdef GB_PACKED_WORLD_TILE_EPOCHS
/* These eight scanlines use the same map entries. Rows with a different
 * palette, tile-data version or map version keep their own tags. */
static __attribute__((noinline)) void packed_world_retag_band(unsigned index,const PackedWorldTag *tag,
        uint32_t data){
    uint32_t before=tag->data_epoch,version=tag->map_epoch;
    unsigned key=tag->key;
    PackedWorldTag *band=packed_world_tags+(index&~7u);
    for(unsigned row=0;row<8;row++)if(band[row].data_epoch==before&&
            band[row].map_epoch==version&&band[row].key==key)band[row].data_epoch=data;
}
#endif
static __attribute__((noinline)) const uint8_t *packed_world_row(struct gb_s *g,unsigned index,
        unsigned key,uint32_t map_version){
    unsigned mode=(key>>8)&1,map=VRAM_BMAP_1+(index>>3)*32,row=index&7;
    uint32_t data=video_epoch[mode];
    PackedTileRow *words=(PackedTileRow *)packed_world_pixels[index];
#ifdef GB_ENABLE_COMPACT_WORLD_ROWS
    PackedWorldTag *tag=packed_world_tags+index;
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
    if(tag->data_epoch!=data&&tag->map_epoch==map_version&&((tag->key^key)&511)==0){
        if(packed_world_tiles_unchanged(index>>3,map_version,tag->key,tag->data_epoch))
            packed_world_retag_band(index,tag,data);
#ifdef GB_PACKED_WORLD_TILE_REPAIR
        else if(packed_world_repair_tile(g,words,index>>3,row,tag->key,tag->data_epoch,map_version)){
            packed_world_row_changed(index);
            tag->data_epoch=data;
        }
#endif
    }
#endif
#ifdef GB_PACKED_WORLD_PREFIX
    if(tag->data_epoch==data&&tag->map_epoch==map_version&&tag->key==key)return (const uint8_t *)words;
    unsigned prefix=key&PACKED_PREFIX_KEY;
    unsigned old_prefix=tag->key&PACKED_PREFIX_KEY;
    key&=~PACKED_PREFIX_KEY;
    unsigned same_data=tag->data_epoch==data&&(tag->key&~PACKED_PREFIX_KEY)==key;
    if(same_data&&tag->map_epoch==map_version){
        if(old_prefix&&!prefix){
            packed_world_build_tail(g,words,map,row,mode);
            tag->key=(uint16_t)key;
            packed_world_row_changed(index);
        }
        return (const uint8_t *)words;
    }
#else
    unsigned same_data=tag->data_epoch==data&&tag->key==key;
    if(same_data&&tag->map_epoch==map_version)return (const uint8_t *)words;
#endif
    GB_RENDER_COUNT(6);
#ifdef GB_ENABLE_INCREMENTAL_WORLD_ROWS
    PackedWorldChanges *changes=&packed_world_changes[index>>3];
    if(changes->generation!=packed_world_map_generation||changes->after!=map_version)
        packed_world_track_map(changes,g->vram+map,map_version);
    if(same_data&&tag->map_epoch==changes->before&&changes->count<=PACKED_WORLD_MAX_CHANGES
#ifdef GB_PACKED_WORLD_PREFIX
            &&(!old_prefix||prefix)
#endif
            ){
        packed_world_repair(g,words,changes,row,mode);
#ifdef GB_PACKED_WORLD_PREFIX
        prefix=old_prefix;
#endif
    }else{
#endif
#ifdef GB_WORLD_UNIFORM_TILE_ROWS
        if(changes->uniform){
            unsigned tile=(mode?VRAM_TILES_1:VRAM_TILES_2)/2+(changes->tiles[0]^(mode?0:128))*8+row;
#ifdef GB_PACKED_WORLD_PREFIX
            packed_world_fill_tile(g,words,tile,prefix?PACKED_PREFIX_TILES:32);
#else
            packed_world_fill_tile(g,words,tile,32);
#endif
        }else
#endif
#ifdef GB_PACKED_WORLD_PREFIX
        if(prefix)packed_world_build_prefix(g,words,map,row,mode);
        else
#endif
        packed_world_build(g,words,map,row,mode);
#ifdef GB_ENABLE_INCREMENTAL_WORLD_ROWS
    }
#endif
    tag->data_epoch=data;tag->map_epoch=map_version;tag->key=(uint16_t)key;
#ifdef GB_PACKED_WORLD_PREFIX
    tag->key|=(uint16_t)prefix;
#endif
#else
    if(packed_world_epochs[index]==data&&packed_world_maps[index]==map_version&&packed_world_keys[index]==key)return (const uint8_t *)words;
    GB_RENDER_COUNT(6);
    {unsigned xormask=mode?0:128,base=mode?VRAM_TILES_1:VRAM_TILES_2,epoch=packed_tile_epoch,i;
    for(i=0;i<32;i++){
        unsigned tile=base+((g->vram[map+i]^xormask)<<4)+row*2,tile_index=tile>>1;
        words[i]=packed_tile_valid[tile_index]==epoch?packed_tile_cache[tile_index]:packed_decode_tile_row(g,tile_index);
    }}
    packed_world_epochs[index]=data;packed_world_maps[index]=map_version;packed_world_keys[index]=(uint16_t)key;
#endif
    packed_world_row_changed(index);
    return (const uint8_t *)words;
}
#if defined(GB_SCROLL_WORLD_BANDS) && defined(GB_ENABLE_INCREMENTAL_WORLD_ROWS)
/* A full band shares the same old map version. Apply each column edit to all
 * scanlines once, then publish the new version for both viewport paths. */
static __attribute__((noinline)) unsigned packed_world_repair_band(struct gb_s *g,unsigned band,
        unsigned key,uint32_t version){
    PackedWorldChanges *changes=packed_world_changes+band;
    if(changes->generation!=packed_world_map_generation||changes->after!=version)
        packed_world_track_map(changes,g->vram+VRAM_BMAP_1+band*32,version);
    if(changes->before!=packed_scroll_bands[band].version||changes->count>PACKED_WORLD_MAX_CHANGES)return 0;
    unsigned mode=(key>>8)&1,first=band*8;
    unsigned base=(mode?VRAM_TILES_1:VRAM_TILES_2)/2;
    for(unsigned i=0;i<changes->count;i++){
        unsigned column=changes->columns[i];
        unsigned tile=base+(changes->tiles[column]^(mode?0:128))*8;
        for(unsigned row=0;row<8;row++){
            PackedTileRow *pixels=(PackedTileRow *)packed_world_pixels[first+row];
            unsigned index=tile+row;
            pixels[column]=packed_tile_valid[index]==packed_tile_epoch?
                packed_tile_cache[index]:packed_decode_tile_row(g,index);
        }
    }
    for(unsigned row=first;row<first+8;row++){
        packed_world_tags[row].map_epoch=version;
        packed_world_row_changed(row);
        GB_RENDER_COUNT(6);
    }
    packed_scroll_bands[band].data=video_epoch[mode];
    packed_scroll_bands[band].version=version;
    packed_scroll_bands[band].key=key;
    return 1;
}
#endif
#if defined(GB_ENABLE_IDLE_VIDEO_PRIME) && defined(GB_CONSTANT_BG_PALETTE) && defined(GB_ENABLE_COMPACT_WORLD_ROWS)
#define GB_IDLE_VIDEO_PRIME 1
typedef struct {
    unsigned first,key,length,next,remaining;
    uint32_t tile_epoch,map_epochs[32];
} PackedIdlePlane;
typedef struct {
    PackedIdlePlane planes[2];
    unsigned next_plane,was_flat;
    unsigned observed_palette,palette_frames,stable_palette_plus_one;
} PackedIdleVideo;

static inline void packed_idle_plane(PackedIdlePlane *plane,unsigned first,unsigned key,unsigned length){
    if(!length){plane->length=plane->remaining=0;return;}
    const uint32_t *versions=map_epoch[first>>8];
    uint32_t tiles=video_epoch[(key>>8)&1];
    if(plane->first==first&&plane->key==key&&plane->length==length&&plane->tile_epoch==tiles&&
            !memcmp(plane->map_epochs,versions,sizeof(plane->map_epochs)))return;

    /* An unchanged plane can finish its current pass across several frames.
     * A new map version starts another pass without discarding its cursor. */
    if(plane->first!=first||plane->key!=key||plane->next>=length)plane->next=0;
    plane->first=first;
    plane->key=key;
    plane->length=length;
    plane->remaining=length;
    plane->tile_epoch=tiles;
    memcpy(plane->map_epochs,versions,sizeof(plane->map_epochs));
}

static void packed_idle_video_prepare(PackedIdleVideo *plan,struct gb_s *g){
    enum { STABLE_PALETTE_FRAMES=16 };
    unsigned lcdc=g->hram_io[IO_LCDC],wx=g->hram_io[IO_WX],wy=g->display.WY;
    unsigned palette=packed_palette_key_for(g->display.bg_palette,g->hram_io[IO_BGP]);
    unsigned flat=(lcdc&LCDC_ENABLE)&&packed_flat_bg_palette((uint8_t)palette);
    unsigned transition=plan->was_flat&&!flat&&(lcdc&LCDC_ENABLE);
    plan->was_flat=flat;
    if(flat||!(lcdc&LCDC_ENABLE))plan->palette_frames=0;
    else if(plan->observed_palette!=palette){
        plan->observed_palette=palette;
        plan->palette_frames=1;
    }else if(plan->palette_frames<STABLE_PALETTE_FRAMES){
        if(++plan->palette_frames==STABLE_PALETTE_FRAMES)plan->stable_palette_plus_one=palette+1;
    }
    if((!flat||(packed_palette_key>255&&!plan->stable_palette_plus_one))&&!transition){
        plan->planes[0].remaining=plan->planes[1].remaining=0;
        plan->planes[0].length=plan->planes[1].length=0;
        return;
    }

    /* A fade can briefly select intermediate palettes. Keep the most recent
     * sustained colors as a prediction while the lookup is out of use. */
    if(flat&&plan->stable_palette_plus_one){
        unsigned predicted=plan->stable_palette_plus_one-1;
        if(predicted!=packed_palette_key){
            uint8_t colors[4];
            for(unsigned i=0;i<4;i++)colors[i]=(uint8_t)((predicted>>(i*2))&3);
            packed_set_palette(colors,predicted);
        }
    }
    unsigned key=(flat?packed_palette_key:packed_palette(g))|((lcdc&LCDC_TILE_SELECT)?256u:0u);
    unsigned window=(lcdc&LCDC_WINDOW_ENABLE)&&wx<=LCD_WIDTH+6;
    unsigned window_rows=window&&wy<LCD_HEIGHT?LCD_HEIGHT-wy:0;
    unsigned bg_rows=(lcdc&LCDC_BG_ENABLE)?LCD_HEIGHT:0;
    if(bg_rows&&window&&wx<=7)bg_rows-=window_rows;
    packed_idle_plane(&plan->planes[0],((lcdc&LCDC_BG_MAP)?256u:0u)|g->hram_io[IO_SCY],
        packed_world_request(key,g->hram_io[IO_SCX],0,LCD_WIDTH),bg_rows);

    /* A window may be hidden below the display while its map is being
     * written. Prepare its first rows in alternation with the background. */
    if(window&&flat&&window_rows<LCD_HEIGHT/2)window_rows=LCD_HEIGHT/2;
    unsigned start=window&&wx>7?wx-7:0,skip=wx<7?7-wx:0;
    packed_idle_plane(&plan->planes[1],(lcdc&LCDC_WINDOW_MAP)?256u:0u,
        packed_world_request(key,skip,start,LCD_WIDTH-start),window_rows);
}

enum { PACKED_IDLE_DONE, PACKED_IDLE_CACHED, PACKED_IDLE_PREPARED };
static unsigned packed_idle_video_row(PackedIdleVideo *plan,struct gb_s *g){
    unsigned layer=plan->next_plane;
    if(!plan->planes[layer].remaining)layer^=1;
    PackedIdlePlane *plane=&plan->planes[layer];
    if(!plane->remaining)return PACKED_IDLE_DONE;
    plan->next_plane=layer^1;
    unsigned index=(plane->first&256)|((plane->first+plane->next)&255);
    if(++plane->next==plane->length)plane->next=0;
    plane->remaining--;
    uint32_t version=map_epoch[index>>8][(index>>3)&31];
    const PackedWorldTag *tag=&packed_world_tags[index];
    if(tag->data_epoch==video_epoch[(plane->key>>8)&1]&&tag->map_epoch==version&&
            (tag->key==plane->key||tag->key==(plane->key&511)))return PACKED_IDLE_CACHED;
    packed_world_row(g,index,plane->key,version);
    return PACKED_IDLE_PREPARED;
}
#endif
#ifdef GB_HALF_BYTE_WORLD_ROWS
/* A two-pixel circular shift lets every x=2 (mod 4) viewport use the
 * byte-aligned copier, including when the viewport moves within that phase. */
#if defined(GB_NATIVE_VIEWPORT_COPY) && defined(GB_ENABLE_NATIVE_TWO_PIXEL_COPY) && defined(GB_PADDED_WORLD_SEAM)
#define GB_TAKE_WORLD_PHASE2(A,B) \
    "ld.w %[" #B "], [%[src]]+\n\t" \
    "ld.ub %[nibble], %[" #B "]\n\t" \
    "srl %[nibble], 4\n\t" \
    "swap %[" #A "], %[" #A "]\n\t" \
    "sll %[" #A "], 4\n\t" \
    "or %[" #A "], %[nibble]\n\t" \
    "swap %[" #A "], %[" #A "]\n\t" \
    "ld.w [%[out]]+, %[" #A "]\n\t"
static __attribute__((noinline)) void packed_shift_world_half(gb_video_word_t *out,const gb_video_word_t *src){
    uint32_t a,b,nibble;
    __asm__ volatile(
        "ld.w %[a], [%[src]]+\n\t"
        ".rept 8\n\t"
        GB_TAKE_WORLD_PHASE2(a,b)
        GB_TAKE_WORLD_PHASE2(b,a)
        ".endr"
        : [a]"=&r"(a),[b]"=&r"(b),[nibble]"=&r"(nibble),[src]"+&r"(src),[out]"+&r"(out)
        : : "memory","cc");
}
#undef GB_TAKE_WORLD_PHASE2
#endif
static __attribute__((noinline)) const uint8_t *packed_world_half_row(unsigned index){
    const gb_video_word_t *source=packed_world_pixels[index];
    gb_video_word_t *dest=packed_world_half_pixels[index];
    if(!packed_world_half_valid[index]){
#ifdef GB_PADDED_WORLD_SEAM
#if defined(GB_NATIVE_VIEWPORT_COPY) && defined(GB_ENABLE_NATIVE_TWO_PIXEL_COPY)
        packed_shift_world_half(dest,source);
#else
        packed_copy2_2(dest,source,PACKED_WORLD_WORDS);
#endif
        dest[PACKED_WORLD_WORDS]=dest[0];
#else
        packed_copy2_2(dest,source,PACKED_WORLD_WORDS-1);
        const gb_video_word_t seam[2]={source[PACKED_WORLD_WORDS-1],source[0]};
        packed_copy2_2(dest+PACKED_WORLD_WORDS-1,seam,1);
#endif
        packed_world_half_valid[index]=1;
    }
    return (const uint8_t *)dest;
}
#endif
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
static inline void packed_world_copy_viewport(uint8_t *out,const uint8_t *pixels,unsigned index,unsigned x){
#ifdef GB_HALF_BYTE_WORLD_ROWS
    if((x&3)==2){pixels=packed_world_half_row(index);x-=2;}
#else
    (void)index;
#endif
    packed_copy_world2(out,pixels,x);
}
#endif
#ifdef GB_PACKED_SHIFTED_WORLD
/* Keep a one-pixel circular phase alongside each decoded world row. Odd
 * viewport offsets can then use byte shifts instead of merging nibbles on
 * every copied word. Invalidation follows the canonical row exactly. */
static __attribute__((noinline)) const uint8_t *packed_world_shifted_row(const uint8_t *pixels){
    const gb_video_word_t *src=(const gb_video_word_t *)pixels;
    unsigned index=(unsigned)(((uintptr_t)pixels-(uintptr_t)packed_world_pixels)>>7),i;
    gb_video_word_t *out=packed_world_shifted[index];
    if(!packed_world_shifted_valid[index]){
        GB_RENDER_COUNT(7);
        for(i=0;i<32;i++){
            uint32_t low=src[i],high=src[(i+1)&31];
            out[i]=((low<<4)&0xf0f0f0f0u)|((low>>12)&0x000f0f0fu)|((high&0xf0u)<<20);
        }
        packed_world_shifted_valid[index]=1;
    }
    return (const uint8_t *)out;
}
#endif
#endif
static void packed_span(struct gb_s *g,uint8_t *out,unsigned start,unsigned count,
        unsigned world_y,unsigned x,unsigned key,uint32_t map_version){
#if defined(GB_ENABLE_WINDOW_STRIP_SWEEP) && defined(GB_ENABLE_TWO_BIT_GAME)
    if(start>=96&&start<LCD_WIDTH&&!(start&7)&&!x&&count==LCD_WIDTH-start){
        /* A small aligned span needs fewer tiles than a cached map row. */
        unsigned mode=(key>>8)&1,epoch=packed_tile_epoch;
        const uint8_t *map=g->vram+VRAM_BMAP_1+(world_y>>3)*32;
        PackedTileRow *dst=(PackedTileRow *)out+(start>>3);
        unsigned base=(mode?VRAM_TILES_1:VRAM_TILES_2)/2+(world_y&7);
        unsigned invert=mode?0:128;
#ifdef GB_COMPLEMENTARY_BG_PALETTE
        PackedTileRow complement=packed_palette_inverted(key)?(PackedTileRow)~0u:0;
#else
        const PackedTileRow complement=0;
#endif
        for(unsigned column=0;column<count/8;column++){
            unsigned index=base+(map[column]^invert)*8;
            dst[column]=complement^(packed_tile_valid[index]==epoch?
                packed_tile_cache[index]:packed_decode_tile_row(g,index));
        }
        return;
    }
#endif
#ifdef GB_ENABLE_WORLD_BACKGROUND
    const uint8_t *pixels=packed_world_row(g,world_y,packed_world_request(key,x,start,count),map_version);
    unsigned first;
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
    if(start==0&&count==160){
        packed_world_copy_viewport(out,pixels,world_y,x);
#ifdef GB_COMPLEMENTARY_BG_PALETTE
        if(packed_palette_inverted(key))packed_invert_game_row(out);
#endif
        return;
    }
#endif
#ifdef GB_PACKED_SHIFTED_WORLD
    if((x^start)&1){pixels=packed_world_shifted_row(pixels);x=(x-1)&255;}
#endif
    first=256-x;
    if(first>count)first=count;
    packed_copy_pixels(out,start,pixels,x,first);
    if(first<count)packed_copy_pixels(out,start+first,pixels,0,count-first);
#ifdef GB_COMPLEMENTARY_BG_PALETTE
    if(packed_palette_inverted(key))packed_invert_span(out,start,count);
#endif
#else
    unsigned map=VRAM_BMAP_1+(world_y>>3)*32,row=world_y&7,column=x>>3,skip=x&7;
    PackedTileRow scratch[22] GB_VIDEO_ALIGN4;unsigned n=(skip+count+7)/8,i;
    unsigned xormask=(key>>8)?0:128;
    unsigned base=xormask?VRAM_TILES_2:VRAM_TILES_1,epoch=packed_tile_epoch;
    (void)map_version;
    PackedTileRow *words=(!skip&&!(start&7)&&!(count&7))?
            (PackedTileRow *)(out+start*GB_VIDEO_GAME_BPP/8):scratch;
    for(i=0;i<n;i++){
        unsigned tile=base+((g->vram[map+((column+i)&31)]^xormask)<<4)+row*2;
        unsigned index=tile>>1;
        words[i]=packed_tile_valid[index]==epoch?packed_tile_cache[index]:packed_decode_tile_row(g,index);
    }
    if(words==scratch){
#ifdef GB_ENABLE_TWO_BIT_GAME
        /* A full-word read can include the unused half of the last tile pair. */
        if(n&1)scratch[n]=0;
#endif
        packed_copy_pixels(out,start,(const uint8_t *)scratch,skip,count);
    }
#endif
}
#if PEANUT_GB_HIGH_LCD_ACCURACY
static uint32_t packed_line_sprites[144][MAX_SPRITES_LINE];
static uint16_t packed_line_palette[144];
static uint8_t packed_line_sprite_counts[144];
static uint8_t packed_sprites[144][MAX_SPRITES_LINE];
static uint8_t packed_sprite_counts[144] GB_VIDEO_ALIGN4,packed_oam_copy[OAM_SIZE];
static uint32_t packed_oam_epoch;
static unsigned packed_sprite_height;
#if defined(GB_ENABLE_SWEEP_SPRITE_LIST) && defined(GB_HALT_SPRITE_CACHE)
#define GB_SWEEP_SPRITE_LIST 1
#endif
#if defined(GB_ENABLE_PACKED_SPRITE_ROWS) && defined(GB_ENABLE_GLOBAL_SPRITE_SORT) && defined(GB_ENABLE_SHARED_SPRITE_COMMANDS)
#define GB_PACKED_SPRITE_ROWS 1
typedef struct { uint32_t command,row_base,row_xor; } PackedObjectRow;
static PackedObjectRow packed_object_rows[NUM_SPRITES];
#ifdef GB_ENABLE_SPRITE_LIST_REUSE
static uint8_t packed_sprite_order[NUM_SPRITES];
static unsigned packed_sprite_order_count;
#if defined(GB_ENABLE_PACKED_SPRITE_STRIPS) && defined(GB_HALT_SPRITE_CACHE) && \
    defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_COMBINED_SPRITE_MASKS) && \
    defined(GB_ENABLE_PACKED_SPRITES) && PEANUT_GB_IS_LITTLE_ENDIAN
#define GB_PACKED_SPRITE_STRIPS 1
static unsigned packed_sprite_group_translated;
#endif
#endif

static inline void packed_set_object_row(const uint8_t *o,unsigned number,unsigned height){
    unsigned y=o[0],tile=(o[2]&(height==16?254:255))*16u;
    unsigned flip=(o[3]&OBJ_FLIP_Y)!=0;
    /* XOR turns 2*LY into -2*LY-1. The base accounts for that last byte. */
    uint32_t row_base=flip?tile+2u*(height+y-17u)+1u:tile+32u-2u*y;
    uint32_t command=o[1]&&o[1]<168?((uint32_t)o[1]<<16)|((uint32_t)(o[3]&0xb0)<<24):0;
    packed_object_rows[number]=(PackedObjectRow){command,row_base,0u-(uint32_t)flip};
}

#ifdef GB_ENABLE_SPRITE_LIST_REUSE
static unsigned packed_reuse_sprite_lists(const uint8_t *oam,unsigned height){
    /* Y and height fix each line's membership. Check the current X order,
     * including the OAM index used to break ties, before using those lists. */
    for(unsigned i=0;i<OAM_SIZE;i+=4)
        if(oam[i]!=packed_oam_copy[i])return 0;
#ifdef GB_PACKED_SPRITE_STRIPS
    unsigned first=packed_sprite_order[0]*4;
    int shift=(int)oam[first+1]-packed_oam_copy[first+1];
    unsigned translated=packed_sprite_order_count!=0;
#endif
    unsigned previous=0;
    for(unsigned i=0;i<packed_sprite_order_count;i++){
        unsigned number=packed_sprite_order[i];
        const uint8_t *object=oam+number*4;
        unsigned key=((unsigned)object[1]<<8)|number;
        if(key<previous)return 0;
        previous=key;
#ifdef GB_PACKED_SPRITE_STRIPS
        if(translated){
            const uint8_t *old=packed_oam_copy+number*4;
            translated=(int)object[1]-old[1]==shift&&object[2]==old[2]&&object[3]==old[3];
        }
#endif
        packed_set_object_row(object,number,height);
    }
#ifdef GB_PACKED_SPRITE_STRIPS
    packed_sprite_group_translated=translated;
#endif
    return 1;
}
#endif
#endif
#ifdef GB_HALT_SPRITE_CACHE
static uint32_t packed_sprite_sweep_tag(struct gb_s *g,unsigned lcdc){
    const uint8_t *palette=g->display.sp_palette;
    uint32_t settings=(lcdc&(LCDC_OBJ_ENABLE|LCDC_OBJ_SIZE))<<16|
        packed_palette_key_for(palette,g->hram_io[IO_OBP0])|
        packed_palette_key_for(palette+4,g->hram_io[IO_OBP1])<<8;
    if(!packed_sprite_generation||packed_sprite_inputs.oam!=oam_epoch||
       packed_sprite_inputs.tiles!=video_epoch[1]||packed_sprite_inputs.settings!=settings){
        if(++packed_sprite_generation==0){packed_clear_sprite_versions();packed_sprite_generation=1;}
        packed_sprite_inputs.oam=oam_epoch;
        packed_sprite_inputs.tiles=video_epoch[1];
        packed_sprite_inputs.settings=settings;
    }
    return packed_sprite_generation;
}
#endif
static GB_PACKED_OUTLINE unsigned packed_sprites_unchanged(struct gb_s *g,unsigned line){
#ifdef GB_HALT_SPRITE_CACHE
    uint32_t version=packed_sprite_sweep;
#ifdef GB_ENABLE_SPRITE_LINE_CACHE
    /* An ordinary draw can reuse the same inputs as a HALT sweep. Recheck
     * the epochs and settings at every line because the CPU ran in between. */
    if(!version&&(g->hram_io[IO_LCDC]&LCDC_OBJ_ENABLE))version=packed_sprite_sweep_tag(g,g->hram_io[IO_LCDC]);
#endif
    if(version&&packed_line_valid[line]&&packed_sprite_versions[line]==version)
        return 1;
    packed_sprite_versions[line]=version;
#endif
#ifdef GB_ENABLE_SHARED_SPRITE_COMMANDS
    uint32_t *commands=packed_line_sprites[line];
    unsigned same=packed_line_valid[line];
#else
    uint32_t commands[MAX_SPRITES_LINE];
#endif
    uint8_t count=0;unsigned n=0,i,palette=0;
    const uint8_t *sprites;
    if(g->hram_io[IO_LCDC]&LCDC_OBJ_ENABLE){
#ifndef GB_PACKED_SPRITE_ROWS
        unsigned height=(g->hram_io[IO_LCDC]&LCDC_OBJ_SIZE)?16:8;
#endif
#ifdef GB_SWEEP_SPRITE_LIST
        if(packed_sprite_sweep){sprites=packed_sprites[line];count=packed_sprite_counts[line];}
        else
#endif
            sprites=gb9288_packed_sprites(g,&count);
        for(i=0;i<count;i++){
#ifdef GB_PACKED_SPRITE_ROWS
            const PackedObjectRow *object=packed_object_rows+sprites[i];
            uint32_t command=object->command;
            if(!command)continue;
            unsigned address=object->row_base+((line*2)^object->row_xor);
            uint32_t planes=packed_tile_planes(g,address);
            if(!planes)continue;
            command|=planes;
            if(commands[n]!=command){commands[n]=command;same=0;}
            n++;
#else
            const uint8_t *o=g->oam+sprites[i]*4;
            unsigned x=o[1],flags=o[3],tile=o[2]&(height==16?254:255),row=line+16-o[0],address;
            if(!x||x>=168)continue;
            if(flags&OBJ_FLIP_Y)row=height-1-row;
            address=tile*16+row*2;
#ifdef GB_ENABLE_SHARED_SPRITE_COMMANDS
            uint32_t planes=packed_tile_planes(g,address);
            if(!planes)continue;
            uint32_t command=planes|(uint32_t)x<<16|(uint32_t)(flags&0xb0)<<24;
            if(commands[n]!=command){commands[n]=command;same=0;}
            n++;
#else
            commands[n++]=packed_tile_planes(g,address)|
                (uint32_t)x<<16|(uint32_t)(flags&0xb0)<<24;
#endif
#endif
        }
    }
    /* An empty sprite row does not depend on either object palette. Apart
     * from avoiding false invalidations this keeps palette work out of the
     * common background-only rows. Constant shifts also suit the C33. */
    if(!n){unsigned same=packed_line_valid[line]&&!packed_line_sprite_counts[line];
        packed_line_sprite_counts[line]=0;return same;}
    {const uint8_t *p=g->display.sp_palette;
    palette=packed_palette_key_for(p,g->hram_io[IO_OBP0])|
            packed_palette_key_for(p+4,g->hram_io[IO_OBP1])<<8;}
#ifdef GB_PROFILE_RENDER_COUNTS
    gb_render_counts[9]+=n;
#endif
#ifdef GB_ENABLE_SHARED_SPRITE_COMMANDS
    same=same&&packed_line_sprite_counts[line]==n&&packed_line_palette[line]==palette;
    packed_line_sprite_counts[line]=(uint8_t)n;
    packed_line_palette[line]=(uint16_t)palette;
    return same;
#else
    {unsigned same=packed_line_valid[line]&&packed_line_sprite_counts[line]==n&&packed_line_palette[line]==palette;
    for(i=0;i<n;i++)if(packed_line_sprites[line][i]!=commands[i])same=0;
    if(!same){for(i=0;i<n;i++)packed_line_sprites[line][i]=commands[i];
        packed_line_sprite_counts[line]=(uint8_t)n;packed_line_palette[line]=(uint16_t)palette;}
    return same;}
#endif
}
#if defined(GB_ENABLE_DIRECT_BACKGROUND_ROWS) && defined(GB_ENABLE_SHARED_SPRITE_COMMANDS)
static inline void packed_restore_background(uint8_t *out,uint8_t *cached,unsigned had_sprites,unsigned has_sprites,unsigned line){
#ifdef GB_FRAME_BUFFER_SWAP
    if(!had_sprites)gb_copy_previous_game_row(line);
#else
    (void)line;
#endif
    if(had_sprites)gb_copy_video_words((volatile gb_video_word_t *)out,(const gb_video_word_t *)cached,GB_VIDEO_GAME_WORDS);
    else if(has_sprites)gb_copy_video_words((volatile gb_video_word_t *)cached,(const gb_video_word_t *)out,GB_VIDEO_GAME_WORDS);
}
#endif
#endif
#ifdef GB_ENABLE_HALT_VIEWPORT
static GB_PACKED_OUTLINE uint8_t *packed_background_row(struct gb_s *g,unsigned line,
        uint32_t key0,unsigned window_pos){
    unsigned lcdc=(key0>>16)&0xff,sx=(uint8_t)key0,sy=(uint8_t)(key0>>8);
    unsigned wx=(uint8_t)window_pos,wy=window_pos>>8;
#else
static GB_PACKED_OUTLINE uint8_t *gb9288_packed_background(struct gb_s *g){
    unsigned line=g->hram_io[IO_LY],lcdc=g->hram_io[IO_LCDC],wx=g->hram_io[IO_WX];
    unsigned sx=g->hram_io[IO_SCX],sy=g->hram_io[IO_SCY],wy=g->display.WY;
    uint32_t key0=sx|sy<<8|(lcdc&0x79)<<16|packed_palette(g)<<24;
#endif
#ifdef GB_FULL_WINDOW_BAND_REUSE
    packed_full_window_valid&=~(1u<<(line>>3));
#endif
    unsigned mode=(lcdc&LCDC_TILE_SELECT)?1:0,world_key=(key0>>24)|(mode<<8);
    unsigned window=(lcdc&LCDC_WINDOW_ENABLE)&&line>=wy&&wx<=166;
#ifdef GB_ENABLE_FULL_WINDOW_ROWS
    /* With the window starting at or left of pixel zero, none of the
     * background or its scroll position can affect this output row. */
    unsigned full_window=window&&wx<=7;
    if(full_window)key0&=0xffff0000u;
#else
    const unsigned full_window=0;
#endif
    unsigned draw_bg=(lcdc&LCDC_BG_ENABLE)&&!full_window;
#ifdef GB_CONSTANT_BG_PALETTE
    unsigned flat=packed_flat_bg_palette((uint8_t)world_key),flat_bg=flat&&(lcdc&LCDC_BG_ENABLE);
#else
    const unsigned flat_bg=0;
#endif
    unsigned bg_y=(line+sy)&255,bg_map=(lcdc&LCDC_BG_MAP)>>3,win_map=(lcdc&LCDC_WINDOW_MAP)>>6;
    uint32_t bg_epoch=draw_bg?map_epoch[bg_map][bg_y>>3]:0,tile_epoch=video_epoch[mode];
#ifdef GB_ENABLE_NARROW_RENDER_KEYS
    unsigned win_epoch=0;
    uint32_t key1=0;
    if(window){
        win_epoch=map_epoch[win_map][g->display.window_clear>>3];
        key1=0x01000000u|wx|wy<<8|g->display.window_clear<<16;
    }
#else
    unsigned win_epoch=map_epoch[win_map][g->display.window_clear>>3];
    uint32_t key1=wx|wy<<8|g->display.window_clear<<16;
#endif
    uint8_t *out=render_frame+line*GB_VIDEO_GAME_PITCH,*cached=background_cache+line*GB_VIDEO_GAME_PITCH;
    PackedBackgroundTag *tag=background_tags+line;
    unsigned sprites_same=0;packed_line_reused=0;
#if defined(GB_ENABLE_DIRECT_BACKGROUND_ROWS) && defined(GB_ENABLE_SHARED_SPRITE_COMMANDS) && PEANUT_GB_HIGH_LCD_ACCURACY
    unsigned had_sprites=packed_line_valid[line]&&packed_line_sprite_counts[line];
#endif
#ifdef GB_PROFILE_RENDER_COUNTS
    GB_RENDER_COUNT(0);
    if(tag->tiles!=tile_epoch)GB_RENDER_COUNT(1);
    if(tag->viewport!=key0||tag->window!=key1)GB_RENDER_COUNT(2);
    if((draw_bg&&tag->bg_map!=bg_epoch)||(window&&tag->win_map!=win_epoch))GB_RENDER_COUNT(3);
#endif
#ifdef GB_PROFILE_PHASES
    gb_phase.bg_calls++;
    if(tag->tiles!=tile_epoch)gb_phase.bg_data_misses++;
    if(tag->viewport!=key0||tag->window!=key1)gb_phase.bg_key_misses++;
    if((draw_bg&&tag->bg_map!=bg_epoch)||(window&&tag->win_map!=win_epoch))gb_phase.bg_map_misses++;
#endif
#if PEANUT_GB_HIGH_LCD_ACCURACY
    sprites_same=packed_sprites_unchanged(g,line);
#endif
#if defined(GB_PACKED_WORLD_TILE_EPOCHS) && defined(GB_ENABLE_WORLD_TILE_BACKGROUND_REUSE)
    if(!flat_bg&&tag->tiles!=tile_epoch&&tag->tiles&&tag->viewport==key0&&tag->window==key1&&
            (!draw_bg||(tag->bg_map==bg_epoch&&
                packed_world_tiles_unchanged(bg_map*32+(bg_y>>3),bg_epoch,
                    packed_world_request(mode<<8,sx,0,160),tag->tiles)))&&
            (!window||(tag->win_map==win_epoch&&packed_world_tiles_unchanged(
                win_map*32+(g->display.window_clear>>3),win_epoch,mode<<8,tag->tiles))))
        tag->tiles=tile_epoch;
#endif
    unsigned same_background=tag->tiles==tile_epoch&&tag->viewport==key0&&tag->window==key1&&
            (!draw_bg||tag->bg_map==bg_epoch)&&(!window||tag->win_map==win_epoch);
#ifdef GB_CONSTANT_BG_PALETTE
    same_background|=flat_bg&&packed_line_valid[line]&&packed_flat_bg_unchanged(tag->viewport,key0);
#endif
    if(same_background){
        if(sprites_same){GB_RENDER_COUNT(4);packed_line_reused=1;}
        else{
            GB_RENDER_COUNT(5);
#if defined(GB_ENABLE_DIRECT_BACKGROUND_ROWS) && defined(GB_ENABLE_SHARED_SPRITE_COMMANDS) && PEANUT_GB_HIGH_LCD_ACCURACY
            packed_restore_background(out,cached,had_sprites,packed_line_sprite_counts[line],line);
#else
            gb_copy_video_words((volatile gb_video_word_t *)out,(const gb_video_word_t *)cached,GB_VIDEO_GAME_WORDS);
#endif
        }
        if(window)g->display.window_clear++;return out;
    }
#if defined(GB_ENABLE_DIRECT_BACKGROUND_ROWS) && defined(GB_ENABLE_SHARED_SPRITE_COMMANDS) && PEANUT_GB_HIGH_LCD_ACCURACY
    /* Preserve a background copy only for rows that will be composited. */
    if(!packed_line_sprite_counts[line])cached=out;
#endif
#ifdef GB_CONSTANT_BG_PALETTE
    if(flat_bg)packed_fill_bg_span(cached,0,160,world_key);
    else
#endif
    if(draw_bg){
        packed_span(g,cached,0,160,bg_map*256+bg_y,sx,world_key,bg_epoch);
    }else if(!full_window){
        gb_video_word_t *p=(gb_video_word_t *)cached;
        for(unsigned i=0;i<GB_VIDEO_GAME_WORDS;i++)p[i]=0xffffffffu;
    }
    if(window){
        unsigned start=wx<7?0:wx-7,skip=wx<7?7-wx:0,y=g->display.window_clear;
#ifdef GB_CONSTANT_BG_PALETTE
        if(flat){
            if(!flat_bg)packed_fill_bg_span(cached,start,160-start,world_key);
        }else
#endif
            packed_span(g,cached,start,160-start,win_map*256+y,skip,world_key,win_epoch);
        g->display.window_clear++;
    }
    *tag=(PackedBackgroundTag){tile_epoch,key0,key1,bg_epoch,win_epoch};
    if(cached!=out)gb_copy_video_words((volatile gb_video_word_t *)out,(const gb_video_word_t *)cached,GB_VIDEO_GAME_WORDS);
    return out;
}
#ifdef GB_ENABLE_HALT_VIEWPORT
static uint8_t *gb9288_packed_background(struct gb_s *g){
    uint32_t key=g->hram_io[IO_SCX]|g->hram_io[IO_SCY]<<8|
        (g->hram_io[IO_LCDC]&0x79)<<16|packed_palette(g)<<24;
    unsigned window=g->hram_io[IO_WX]|g->display.WY<<8;
    return packed_background_row(g,g->hram_io[IO_LY],key,window);
}
#endif
#if PEANUT_GB_HIGH_LCD_ACCURACY
static void packed_rebuild_sprite_lists(const uint8_t *oam,unsigned height){
    memset(packed_sprite_counts,0,sizeof(packed_sprite_counts));
#ifdef GB_ENABLE_GLOBAL_SPRITE_SORT
    uint16_t order[NUM_SPRITES];unsigned used=0;
    /* Sort once, then append in priority order on each covered row. */
    for(unsigned s=0;s<NUM_SPRITES;s++){
        const uint8_t *object=oam+s*4;
        unsigned y=object[0];
        if(y>=160||y+height<=16)continue;
        unsigned key=((unsigned)object[1]<<8)|s,place=used++;
#ifdef GB_PACKED_SPRITE_ROWS
        packed_set_object_row(object,s,height);
#endif
        while(place&&order[place-1]>key){order[place]=order[place-1];place--;}
        order[place]=(uint16_t)key;
    }
#if defined(GB_PACKED_SPRITE_ROWS) && defined(GB_ENABLE_SPRITE_LIST_REUSE)
    packed_sprite_order_count=used;
#endif
    for(unsigned j=0;j<used;j++){
        unsigned number=order[j]&255;
        int first=(int)oam[number*4]-16,last=first+(int)height;
#if defined(GB_PACKED_SPRITE_ROWS) && defined(GB_ENABLE_SPRITE_LIST_REUSE)
        packed_sprite_order[j]=(uint8_t)number;
#endif
        if(first<0)first=0;
        if(last>144)last=144;
        for(int line=first;line<last;line++){
            unsigned n=packed_sprite_counts[line];
            if(n>=MAX_SPRITES_LINE)continue;
            packed_sprites[line][n]=(uint8_t)number;
            packed_sprite_counts[line]=(uint8_t)(n+1);
        }
    }
#else
    for(unsigned s=0;s<NUM_SPRITES;s++){
        int first=(int)oam[s*4]-16,last=first+(int)height;
        unsigned key=((unsigned)oam[s*4+1]<<8)|s;
        if(first<0)first=0;
        if(last>144)last=144;
        for(int line=first;line<last;line++){
            uint8_t *sprites=packed_sprites[line];
            unsigned n=packed_sprite_counts[line],place=n;
            while(place){
                unsigned previous=sprites[place-1];
                if((((unsigned)oam[previous*4+1]<<8)|previous)<key)break;
                place--;
            }
            if(place>=MAX_SPRITES_LINE)continue;
            for(unsigned i=n<MAX_SPRITES_LINE?n:MAX_SPRITES_LINE-1;i>place;i--)
                sprites[i]=sprites[i-1];
            sprites[place]=(uint8_t)s;
            if(n<MAX_SPRITES_LINE)packed_sprite_counts[line]=(uint8_t)(n+1);
        }
    }
#endif
}

static const uint8_t *gb9288_packed_sprites(struct gb_s *g,uint8_t *count){
    unsigned height=(g->hram_io[IO_LCDC]&LCDC_OBJ_SIZE)?16:8;
    if(packed_oam_epoch!=oam_epoch||packed_sprite_height!=height){
        if(packed_sprite_height!=height||memcmp(packed_oam_copy,g->oam,OAM_SIZE)){
#ifdef GB_PACKED_SPRITE_STRIPS
            packed_sprite_group_translated=0;
#endif
#if defined(GB_PACKED_SPRITE_ROWS) && defined(GB_ENABLE_SPRITE_LIST_REUSE)
            if(packed_sprite_height!=height||!packed_reuse_sprite_lists(g->oam,height))
#endif
                packed_rebuild_sprite_lists(g->oam,height);
            memcpy(packed_oam_copy,g->oam,OAM_SIZE);
            packed_sprite_height=height;
        }
        packed_oam_epoch=oam_epoch;
    }
    unsigned line=g->hram_io[IO_LY];
    *count=packed_sprite_counts[line];
    return packed_sprites[line];
}
#endif
#if defined(GB_ENABLE_PACKED_SPRITES) && PEANUT_GB_HIGH_LCD_ACCURACY
#include "packed_sprites.h"
#endif
#if defined(PEANUT_GB_PACKED_HALT_DRAW) && PEANUT_GB_HIGH_LCD_ACCURACY
/* During an uninterruptible HALT sweep, pixel inputs cannot change between
 * rows. Keep the dependencies of the last uninterrupted drawing range. */
static struct {
    uint32_t viewport, window, video[2], maps[2][32], objects_epoch;
    uint8_t palettes[12], objects[OAM_SIZE];
} packed_halt_frame;
#ifdef GB_PROFILE_HALT_REUSE
static uint32_t gb_halt_render_counts[3];
#endif

#ifdef GB_HALT_BACKGROUND_SWEEP
#if defined(GB_ENABLE_SOLID_TILE_SWEEP) && defined(GB_CONSTANT_BG_PALETTE)
#define GB_SOLID_TILE_SWEEP 1
static inline __attribute__((always_inline)) unsigned packed_sweep_fill_tile(
        struct gb_s *g,uint8_t *out,unsigned map,unsigned y,unsigned key,unsigned *uniform){
    unsigned group=y>>3;
    /* The low nine bits hold a tile ID or 256 for a mixed map row. */
    if((*uniform>>9)!=group){
        unsigned offset=VRAM_BMAP_1+map*1024+group*32;
        *uniform=(group<<9)|packed_map_uniform_tile(g->vram+offset);
    }
    unsigned tile=*uniform&511;
    if(tile>=256)return 0;
    unsigned mode=(key>>8)&1;
    unsigned address=(mode?VRAM_TILES_1:VRAM_TILES_2)+(tile^(mode?0:128))*16+(y&7)*2;
    unsigned planes=packed_tile_planes(g,address);
    if((planes^(planes>>1))&0x7f7f)return 0;
    unsigned color=(planes&1)|((planes>>7)&2);
    packed_fill_bg_span(out,0,160,key>>(color*2));
    return 1;
}
#endif
/* Both the background and an aligned full-width window can use one tile
 * plane across a fixed range. Publish only after the last scanline. */
static inline __attribute__((always_inline)) void packed_background_sweep_impl(
        struct gb_s *g,unsigned first,unsigned end,uint32_t key,unsigned flat,uint32_t window_key){
    unsigned window=window_key!=0;
    if(!window)packed_window_invalidate(first,end);
    unsigned mode=(key>>(16+4))&1,x=window?7u-(uint8_t)window_key:(uint8_t)key;
    unsigned y=window?g->display.window_clear:(uint8_t)((key>>8)+first);
    unsigned map=(window?key>>(16+6):key>>(16+3))&1,world_key=(key>>24)|(mode<<8);
    uint32_t tiles=video_epoch[mode];
#if defined(GB_PACKED_WORLD_TILE_EPOCHS) && defined(GB_ENABLE_WORLD_TILE_BACKGROUND_REUSE)
    uint32_t reusable_tiles=0;
    unsigned reusable_band=32,reusable_result=0;
#endif
#ifdef GB_SOLID_TILE_SWEEP
    unsigned uniform=~0u;
#endif
    const uint32_t *row_versions=map_epoch[map];
    PackedBackgroundTag *tag=background_tags+first;
    uint8_t *out=render_frame+first*GB_VIDEO_GAME_PITCH;
    uint8_t *cache=background_cache+first*GB_VIDEO_GAME_PITCH;
#ifdef GB_SWEEP_SPRITE_LIST
    unsigned objects=g->hram_io[IO_LCDC]&LCDC_OBJ_ENABLE;
#endif
    for(unsigned line=first;line<end;line++,tag++,out+=GB_VIDEO_GAME_PITCH,
            cache+=GB_VIDEO_GAME_PITCH,y=(y+1)&255){
        g->hram_io[IO_LY]=(uint8_t)line;
        GB_PHASE_START(background_start);
#ifdef GB_ENABLE_FLAT_SWEEP_FILL
        uint32_t map_version=flat?0:row_versions[y>>3];
#else
        uint32_t map_version=row_versions[y>>3];
#endif
        uint32_t row_window=window?window_key|(y<<16):0;
        unsigned same_map=(window?tag->win_map:tag->bg_map)==map_version;
        unsigned valid=packed_line_valid[line],previous_sprites=packed_line_sprite_counts[line];
        unsigned had_sprites=valid&&previous_sprites,sprites_same,has_sprites=0;
#ifdef GB_SWEEP_SPRITE_LIST
        if(!objects||!packed_sprite_counts[line]){
            sprites_same=valid&&!previous_sprites;
            if(previous_sprites)packed_line_sprite_counts[line]=0;
            packed_sprite_versions[line]=packed_sprite_sweep;
        }else
#endif
        {
            sprites_same=packed_sprites_unchanged(g,line);
            has_sprites=packed_line_sprite_counts[line];
        }
#if defined(GB_PACKED_WORLD_TILE_EPOCHS) && defined(GB_ENABLE_WORLD_TILE_BACKGROUND_REUSE)
        if(!flat&&tag->tiles!=tiles&&tag->viewport==key&&tag->window==row_window&&same_map){
            unsigned band=y>>3;
            /* A fixed viewport shares the same tile dependencies across a tile-map row. */
            if(reusable_band!=band||reusable_tiles!=tag->tiles){
                reusable_band=band;
                reusable_tiles=tag->tiles;
                reusable_result=packed_world_tiles_unchanged(map*32+band,map_version,
                        packed_world_request(world_key,x,0,160),tag->tiles);
            }
            if(reusable_result)tag->tiles=tiles;
        }
#endif
        unsigned same_background=tag->tiles==tiles&&tag->viewport==key&&tag->window==row_window&&same_map;
#ifdef GB_CONSTANT_BG_PALETTE
#ifdef GB_ENABLE_FLAT_SWEEP_FILL
        if(flat)same_background=valid&&packed_flat_bg_unchanged(tag->viewport,key);
#else
        same_background|=flat&&valid&&packed_flat_bg_unchanged(tag->viewport,key);
#endif
#endif
        GB_RENDER_COUNT(0);
#if defined(GB_PROFILE_RENDER_COUNTS) || defined(GB_PROFILE_PHASES)
        unsigned tiles_changed=tag->tiles!=tiles,viewport_changed=tag->viewport!=key||tag->window!=row_window;
        unsigned map_changed=!same_map;
#ifdef GB_PROFILE_RENDER_COUNTS
        gb_render_counts[1]+=tiles_changed;gb_render_counts[2]+=viewport_changed;gb_render_counts[3]+=map_changed;
#endif
#ifdef GB_PROFILE_PHASES
        gb_phase.bg_calls++;gb_phase.bg_data_misses+=tiles_changed;
        gb_phase.bg_key_misses+=viewport_changed;gb_phase.bg_map_misses+=map_changed;
#endif
#endif
        if(same_background&&sprites_same){
            GB_RENDER_COUNT(4);
            GB_PHASE_ADD(background,background_start);
            continue;
        }
#if defined(GB_CONSTANT_BG_PALETTE) && defined(GB_ENABLE_FLAT_SWEEP_FILL)
        if(flat){
            if(same_background)GB_RENDER_COUNT(5);
            /* A solid row is cheaper to fill than to restore from memory.
             * Keep the background copy for subsequent scanline draws. */
            packed_fill_bg_span(out,0,160,world_key);
            if(has_sprites&&(!same_background||!had_sprites))
                packed_fill_bg_span(cache,0,160,world_key);
            if(!same_background)*tag=(PackedBackgroundTag){0,key,0,0,0};
        }else
#endif
        if(same_background){
            GB_RENDER_COUNT(5);
            packed_restore_background(out,cache,had_sprites,has_sprites,line);
        }else{
            uint8_t *target=has_sprites?cache:out;
#ifdef GB_CONSTANT_BG_PALETTE
            if(flat)packed_fill_bg_span(target,0,160,world_key);
#ifdef GB_SOLID_TILE_SWEEP
            else if(!packed_sweep_fill_tile(g,target,map,y,world_key,&uniform))
#else
            else
#endif
#endif
            {
                unsigned index=map*256+y;
                const uint8_t *pixels=packed_world_row(g,index,packed_world_request(world_key,x,0,160),map_version);
                packed_world_copy_viewport(target,pixels,index,x);
#ifdef GB_COMPLEMENTARY_BG_PALETTE
                if(packed_palette_inverted(world_key))packed_invert_game_row(target);
#endif
            }
            if(has_sprites)gb_copy_video_words((volatile gb_video_word_t *)out,(const gb_video_word_t *)cache,GB_VIDEO_GAME_WORDS);
            *tag=(PackedBackgroundTag){tiles,key,row_window,window?0:map_version,window?map_version:0};
        }
        GB_PHASE_ADD(background,background_start);
        if(has_sprites){
            GB_PHASE_START(sprites_start);
            gb9288_packed_draw_sprites(g,out);
            GB_PHASE_ADD(sprites,sprites_start);
        }
        packed_line_valid[line]=1;
#ifdef GB_FRAME_BUFFER_SWAP
        render_written[line]=1;
#endif
#ifdef GB_ENABLE_LY_PACKED_RANGE
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
        if(line>=packed_halt_first)
#endif
            packed_halt_valid=0;
#endif
        packed_frame_dirty=1;
    }
    if(window)g->display.window_clear=(uint8_t)y;
    if(end==144){
        GB_PHASE_START(pack_start);
        publish_line(143);
        GB_PHASE_ADD(pack,pack_start);
    }
}

#if defined(GB_ENABLE_SCROLL_SWEEP_DIRECT) && defined(GB_SWEEP_SPRITE_LIST) && \
        defined(GB_ENABLE_COMPACT_WORLD_ROWS) && defined(GB_CONSTANT_BG_PALETTE)
#define GB_SCROLL_SWEEP_DIRECT 1
#if defined(GB_ENABLE_SCROLL_SWEEP_SPRITE_COMMANDS) && defined(GB_PACKED_SPRITE_ROWS)
static inline void packed_scrolling_sprite_commands(const struct gb_s *g,unsigned line){
    if(packed_line_valid[line]&&packed_sprite_versions[line]==packed_sprite_sweep)return;
    unsigned count=packed_sprite_counts[line],n=0;
    const uint8_t *sprites=packed_sprites[line];
    uint32_t *commands=packed_line_sprites[line];
    for(unsigned i=0;i<count;i++){
        const PackedObjectRow *object=packed_object_rows+sprites[i];
        if(!object->command)continue;
        unsigned address=object->row_base+((line*2)^object->row_xor);
        uint32_t planes=packed_tile_planes(g,address);
        if(planes)commands[n++]=object->command|planes;
    }
    packed_line_sprite_counts[line]=(uint8_t)n;
    packed_line_palette[line]=(uint16_t)packed_sprite_inputs.settings;
    packed_sprite_versions[line]=packed_sprite_sweep;
}
#endif
#if defined(GB_PADDED_WORLD_SEAM) && defined(GB_HALF_BYTE_WORLD_ROWS)
static __attribute__((noinline)) void packed_copy_aligned_viewport(gb_video_word_t *out,
        const gb_video_word_t *in,unsigned words){gb_copy_video_words(out,in,words);}
#endif
#ifdef GB_ENABLE_WINDOW_STRIP_SWEEP
/* An aligned window against the right edge needs only its visible tile rows.
 * Reuse the decoded tile cache for these rows before compositing objects. */
static inline unsigned packed_aligned_window_strip(unsigned wx){
    return wx>=103&&wx<=159&&((wx-7)&7)==0;
}
#ifdef GB_WINDOW_STRIP_CACHE
static void packed_copy_window_rows(PackedTileRow *out,const PackedTileRow (*source)[8],
        unsigned rows,unsigned columns){
    unsigned stride=GB_VIDEO_GAME_PITCH/sizeof(PackedTileRow);
    switch(columns){
#define GB_COPY_WINDOW_ROWS(COLUMNS, ASSIGN) \
    case COLUMNS: \
        for(;rows;rows--,out+=stride,source++){ \
            gb_video_word_t *dest=(gb_video_word_t *)out; \
            const gb_video_word_t *words=(const gb_video_word_t *)*source; \
            ASSIGN \
        } \
        break;
    GB_COPY_WINDOW_ROWS(2, dest[0]=words[0];)
    GB_COPY_WINDOW_ROWS(4, dest[0]=words[0];dest[1]=words[1];)
    GB_COPY_WINDOW_ROWS(6, dest[0]=words[0];dest[1]=words[1];dest[2]=words[2];)
    GB_COPY_WINDOW_ROWS(8, dest[0]=words[0];dest[1]=words[1];dest[2]=words[2];dest[3]=words[3];)
#undef GB_COPY_WINDOW_ROWS
    default:
        for(;rows;rows--,out+=stride,source++)
            for(unsigned column=0;column<columns;column++)out[column]=(*source)[column];
        break;
    }
}
#endif
static __attribute__((noinline)) void packed_draw_window_strip(struct gb_s *g,
        unsigned first,unsigned end,unsigned start,unsigned key){
    unsigned map=(key>>22)&1,mode=(key>>20)&1;
    unsigned base=(mode?VRAM_TILES_1:VRAM_TILES_2)/2;
    unsigned invert=mode?0:128,epoch=packed_tile_epoch;
    const uint8_t *window_map=g->vram+VRAM_BMAP_1+map*1024;
    unsigned y=g->display.window_clear,columns=(LCD_WIDTH-start)/8;
#ifdef GB_COMPLEMENTARY_BG_PALETTE
    PackedTileRow complement=packed_palette_inverted(key>>24)?(PackedTileRow)~0u:0;
#else
    const PackedTileRow complement=0;
#endif
    unsigned stride=GB_VIDEO_GAME_PITCH/sizeof(PackedTileRow);
    PackedTileRow *out=(PackedTileRow *)(render_frame+first*GB_VIDEO_GAME_PITCH)+(start>>3);
    g->display.window_clear+=(uint8_t)(end-first);
    while(first<end){
        unsigned tile_row=y&7,rows=8-tile_row;
        if(rows>end-first)rows=end-first;
        const uint8_t *tiles=window_map+(y>>3)*32;
#ifdef GB_WINDOW_STRIP_CACHE
#ifdef GB_HEAP_PACKED_RENDER_CACHES
        if(packed_window_bands)
#endif
        {
            unsigned band=y>>3,band_key=(key>>24)|(mode<<8)|(map<<9)|(columns<<10);
            uint32_t tile_version=video_epoch[mode],map_version=map_epoch[map][band];
            PackedWindowBand *cached=packed_window_bands+band;
            if(cached->key!=band_key||cached->tiles!=tile_version||cached->map!=map_version){
                for(unsigned column=0;column<columns;column++){
                    unsigned index=base+(tiles[column]^invert)*8;
                    for(unsigned row=0;row<8;row++,index++)
                        cached->rows[row][column]=complement^(packed_tile_valid[index]==epoch?
                            packed_tile_cache[index]:packed_decode_tile_row(g,index));
                }
                cached->key=band_key;
                cached->tiles=tile_version;
                cached->map=map_version;
            }
            packed_copy_window_rows(out,cached->rows+tile_row,rows,columns);
        }
#ifdef GB_HEAP_PACKED_RENDER_CACHES
        else
#endif
#endif
#if !defined(GB_WINDOW_STRIP_CACHE) || defined(GB_HEAP_PACKED_RENDER_CACHES)
        for(unsigned column=0;column<columns;column++){
            unsigned index=base+(tiles[column]^invert)*8+tile_row;
            PackedTileRow *pixels=out+column;
            for(unsigned row=0;row<rows;row++,index++,pixels+=stride)
                *pixels=complement^(packed_tile_valid[index]==epoch?
                    packed_tile_cache[index]:packed_decode_tile_row(g,index));
        }
#endif
        y=(y+rows)&255;first+=rows;out+=rows*stride;
    }
}
#endif
/* Compose a range directly from cached world rows, then overlay the window
 * and objects. The ordinary sweep can rebuild the screen-space cache when
 * a later range needs it. */
static __attribute__((noinline)) void packed_scrolling_sweep(struct gb_s *g,unsigned first,unsigned end,
        uint32_t key,unsigned window_pos){
    packed_window_invalidate(first,end);
    unsigned mode=(key>>20)&1,map=(key>>19)&1,x=(uint8_t)key,y=(uint8_t)((key>>8)+first);
    unsigned world_key=packed_world_request((key>>24)|(mode<<8),x,0,160);
    uint32_t tiles=video_epoch[mode];
#if defined(GB_PADDED_WORLD_SEAM) && defined(GB_HALF_BYTE_WORLD_ROWS)
    unsigned half=(x&3)==2,phase=(x&15)-2*half,offset=x/16;
    PackedCopy2 copy=phase?packed_copy2_shifted[phase]:packed_copy_aligned_viewport;
    unsigned before_wrap=PACKED_WORLD_WORDS-offset;
    if(before_wrap>GB_VIDEO_GAME_WORDS)before_wrap=GB_VIDEO_GAME_WORDS;
#ifdef GB_NATIVE_VIEWPORT_COPY
    PackedCopy2 wide=(phase&3)==0?packed_band_copy[phase>>2][before_wrap]:NULL;
#endif
#endif
    uint8_t *out=render_frame+first*GB_VIDEO_GAME_PITCH;
#ifdef GB_SCROLL_WORLD_BANDS
    const uint32_t *map_versions=map_epoch[map];
    unsigned line=first;
    do{
        unsigned index=map*256+y,band=index>>3;
        unsigned run=8-(y&7);
        if(run>end-line)run=end-line;
        unsigned stop=line+run;
        uint32_t version=map_versions[y>>3];
        unsigned same_band=packed_scroll_bands[band].data==tiles&&packed_scroll_bands[band].key==world_key;
        unsigned known=same_band&&packed_scroll_bands[band].version==version;
#ifdef GB_ENABLE_INCREMENTAL_WORLD_ROWS
        if(!known&&same_band&&run==8)known=packed_world_repair_band(g,band,world_key,version);
#endif
#if defined(GB_NATIVE_VIEWPORT_COPY) && defined(GB_HALF_BYTE_WORLD_ROWS)
        unsigned half_warm=0;
        if(known&&wide&&half&&run==8){
            /* A full eight-row strip starts at an aligned map row. */
            const gb_video_word_t *valid=(const gb_video_word_t *)(packed_world_half_valid+index);
            half_warm=valid[0]==0x01010101u&&valid[1]==0x01010101u;
        }
        if(known&&wide&&(!half||half_warm)){
            GB_PHASE_START(background_start);
            const gb_video_word_t *pixels=half?packed_world_half_pixels[index]:packed_world_pixels[index];
            if(before_wrap==GB_VIDEO_GAME_WORDS)pixels+=offset;
            wide((gb_video_word_t *)out,pixels,run);
#ifdef GB_PROFILE_RENDER_COUNTS
            gb_render_counts[0]+=run;
#endif
            GB_PHASE_ADD(background,background_start);
            line+=run;
            out+=run*GB_VIDEO_GAME_PITCH;
            y=(y+run)&255;
            continue;
        }
#endif
        const PackedWorldTag *cached=packed_world_tags+index;
        gb_video_word_t (*world)[PACKED_WORLD_STRIDE]=packed_world_pixels+index;
        for(;line<stop;line++,index++,cached++,world++,out+=GB_VIDEO_GAME_PITCH){
            GB_PHASE_START(background_start);
            const uint8_t *pixels=known||
                (cached->data_epoch==tiles&&cached->map_epoch==version&&cached->key==world_key)?
                (const uint8_t *)world:packed_world_row(g,index,world_key,version);
#else
    for(unsigned line=first;line<end;line++,y=(y+1)&255,out+=GB_VIDEO_GAME_PITCH){
        GB_PHASE_START(background_start);
        unsigned index=map*256+y;
        uint32_t version=map_epoch[map][y>>3];
        const PackedWorldTag *cached=packed_world_tags+index;
        const uint8_t *pixels=cached->data_epoch==tiles&&cached->map_epoch==version&&cached->key==world_key?
            (const uint8_t *)packed_world_pixels[index]:packed_world_row(g,index,world_key,version);
#endif
#if defined(GB_PADDED_WORLD_SEAM) && defined(GB_HALF_BYTE_WORLD_ROWS)
            if(half)pixels=packed_world_half_row(index);
            const gb_video_word_t *in=(const gb_video_word_t *)pixels;
            gb_video_word_t *view=(gb_video_word_t *)out;
#ifdef GB_NATIVE_VIEWPORT_COPY
            if(wide)wide(view,before_wrap==GB_VIDEO_GAME_WORDS?in+offset:in,1);
            else
#endif
            {
                copy(view,in+offset,before_wrap);
                if(before_wrap<GB_VIDEO_GAME_WORDS)copy(view+before_wrap,in,GB_VIDEO_GAME_WORDS-before_wrap);
            }
#else
            packed_world_copy_viewport(out,pixels,index,x);
#endif
            GB_RENDER_COUNT(0);
            GB_PHASE_ADD(background,background_start);
        }
#ifdef GB_SCROLL_WORLD_BANDS
        if(run==8&&!known){
            packed_scroll_bands[band].data=tiles;
            packed_scroll_bands[band].version=version;
            packed_scroll_bands[band].key=world_key;
        }
        y=(y+run)&255;
    }while(line<end);
#endif
    unsigned objects=g->hram_io[IO_LCDC]&LCDC_OBJ_ENABLE;
    PackedBackgroundTag *screen=background_tags+first;
    uint8_t *pixels=render_frame+first*GB_VIDEO_GAME_PITCH;
#ifdef GB_COMPLEMENTARY_BG_PALETTE
    if(packed_palette_inverted(key>>24)){
        for(unsigned scan=first;scan<end;scan++)
            packed_invert_game_row(render_frame+scan*GB_VIDEO_GAME_PITCH);
    }
#endif
#ifdef GB_ENABLE_WINDOW_STRIP_SWEEP
    unsigned window_first=window_pos>>8;
    if(window_first<end)
        packed_draw_window_strip(g,window_first<first?first:window_first,end,(uint8_t)window_pos-7u,key);
#else
    (void)window_pos;
#endif
#ifdef GB_OBJECT_SWEEP
    if(objects&&end-first>=PACKED_OBJECT_SWEEP_MIN_ROWS&&packed_draw_objects(g,first,end)){
        /* The object spans bypass the per-scanline sprite-command cache.
         * The frame pixels are still published below. */
        for(unsigned scan=first;scan<end;scan++,screen++){
            screen->tiles=0;
            screen->viewport=key;
            packed_line_valid[scan]=0;
        }
    }else
#endif
    for(unsigned scan=first;scan<end;scan++,screen++,pixels+=GB_VIDEO_GAME_PITCH){
        if(objects&&packed_sprite_counts[scan]){
#if defined(GB_ENABLE_SCROLL_SWEEP_SPRITE_COMMANDS) && defined(GB_PACKED_SPRITE_ROWS)
            packed_scrolling_sprite_commands(g,scan);
#else
            packed_sprites_unchanged(g,scan);
#endif
            if(packed_line_sprite_counts[scan]){
                g->hram_io[IO_LY]=(uint8_t)scan;
                GB_PHASE_START(sprites_start);
                gb9288_packed_draw_sprites(g,pixels);
                GB_PHASE_ADD(sprites,sprites_start);
            }
        }else{
            packed_line_sprite_counts[scan]=0;
            packed_sprite_versions[scan]=packed_sprite_sweep;
        }
        screen->tiles=0;
        screen->viewport=key;
        packed_line_valid[scan]=1;
    }
    g->hram_io[IO_LY]=(uint8_t)(end-1);
#ifdef GB_FRAME_BUFFER_SWAP
    memset(render_written+first,1,end-first);
#endif
#ifdef GB_ENABLE_LY_PACKED_RANGE
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
    if(end>packed_halt_first)
#endif
        packed_halt_valid=0;
#endif
    packed_frame_dirty=1;
    if(end==144)publish_line(143);
}
#endif

static __attribute__((noinline)) void packed_draw_background_sweep(struct gb_s *g,unsigned first,unsigned end,uint32_t key){
#ifdef GB_SCROLL_SWEEP_DIRECT
    if((background_tags[first].viewport^key)&65535u){
        packed_scrolling_sweep(g,first,end,key,144u<<8);
        return;
    }
#endif
    packed_background_sweep_impl(g,first,end,key,0,0);
}
#ifdef GB_CONSTANT_BG_PALETTE
static __attribute__((noinline)) void packed_flat_background_sweep(struct gb_s *g,unsigned first,unsigned end,uint32_t key){
    packed_background_sweep_impl(g,first,end,key,1,0);
}
#endif
#ifdef GB_FULL_WINDOW_SWEEP
#ifdef GB_FULL_WINDOW_BAND_REUSE
static __attribute__((noinline)) void packed_draw_full_window(struct gb_s *g,unsigned first,unsigned end,
        uint32_t key,unsigned window_pos){
    packed_background_sweep_impl(g,first,end,key&0xffff0000u,0,0x01000000u|window_pos);
}

static unsigned packed_window_sprite_version(struct gb_s *g,unsigned line){
    if(!(g->hram_io[IO_LCDC]&LCDC_OBJ_ENABLE))return 0;
    const gb_video_word_t *counts=(const gb_video_word_t *)(packed_sprite_counts+line);
    return (counts[0]|counts[1])?packed_sprite_sweep:0;
}

/* Both planes retain the completed pixels for unchanged screen bands. */
static inline void packed_draw_plane(struct gb_s *g,unsigned first,unsigned end,uint32_t key,uint32_t window_pos){
    if(window_pos)packed_draw_full_window(g,first,end,key,window_pos);
    else packed_draw_background_sweep(g,first,end,key);
}

static __attribute__((noinline)) void packed_plane_band_sweep(struct gb_s *g,unsigned first,unsigned end,
        uint32_t key,uint32_t window_pos){
    unsigned aligned_first=(first+7)&~7u,stop=end&~7u,window=window_pos!=0;
    if(aligned_first>=stop||!packed_sprite_sweep){
        packed_window_invalidate(first,end);
        packed_draw_plane(g,first,end,key,window_pos);
        return;
    }
    if(first<aligned_first){
        packed_window_invalidate(first,aligned_first);
        packed_draw_plane(g,first,aligned_first,key,window_pos);
        first=aligned_first;
    }
    unsigned mode=(key>>20)&1,map=(key>>(window?22:19))&1;
    unsigned y=window?g->display.window_clear:(uint8_t)((key>>8)+first);
    unsigned valid=packed_window_band_mask(first,stop);
    uint32_t tiles=video_epoch[mode],matches=0;
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
    unsigned x=window?7u-(uint8_t)window_pos:(uint8_t)key;
    unsigned world=packed_world_request((key>>24)|(mode<<8),x,0,160);
#endif
    if(window)key&=0xffff0000u;
    for(unsigned line=first;line<stop;line+=8,y=(y+8)&255u){
        unsigned index=line>>3,bit=1u<<index,first_band=y>>3,last_band=((y+7)&255u)>>3;
        uint32_t position=window?window_pos|(y<<16):0;
        uint32_t first_map=map_epoch[map][first_band],last_map=map_epoch[map][last_band];
        uint32_t sprites=packed_window_sprite_version(g,line);
        PackedFullWindowBand *cached=packed_full_window_bands+index;
        if((packed_full_window_valid&bit)&&cached->viewport==key&&cached->window==position&&
                cached->sprites==sprites&&cached->first_map==first_map&&cached->last_map==last_map&&
                (cached->tiles==tiles
#ifdef GB_PACKED_WORLD_TILE_EPOCHS
                ||(packed_world_tiles_unchanged(map*32+first_band,first_map,world,cached->tiles)&&
                    (first_band==last_band||packed_world_tiles_unchanged(map*32+last_band,last_map,world,cached->tiles)))
#endif
                ))matches|=bit;
        *cached=(PackedFullWindowBand){key,position,first_map,last_map,tiles,sprites};
    }
    while(first<stop){
        unsigned start=first,skip=matches&(1u<<(first>>3));
        do{first+=8;}while(first<stop&&!!(matches&(1u<<(first>>3)))==!!skip);
        if(skip){
            if(window)g->display.window_clear+=(uint8_t)(first-start);
            g->hram_io[IO_LY]=(uint8_t)(first-1);
            if(first==144){
                GB_PHASE_START(pack_start);
                publish_line(143);
                GB_PHASE_ADD(pack,pack_start);
            }
        }else packed_draw_plane(g,start,first,key,window_pos);
    }
    /* Background writers may have invalidated these bands while drawing. */
    packed_full_window_valid|=valid;
    if(stop<end){
        packed_window_invalidate(stop,end);
        packed_draw_plane(g,stop,end,key,window_pos);
    }
}

static inline void packed_full_window_sweep(struct gb_s *g,unsigned first,unsigned end,uint32_t key,unsigned window_pos){
    packed_plane_band_sweep(g,first,end,key,0x01000000u|window_pos);
}

#else
static __attribute__((noinline)) void packed_full_window_sweep(struct gb_s *g,unsigned first,unsigned end,
        uint32_t key,unsigned window_pos){
    packed_background_sweep_impl(g,first,end,key&0xffff0000u,0,0x01000000u|window_pos);
}
#endif
#endif
static inline void packed_background_sweep(struct gb_s *g,unsigned first,unsigned end,uint32_t key){
#ifdef GB_FULL_WINDOW_BAND_REUSE
    if(!((background_tags[first].viewport^key)&65535u)&&end-first>=8){
        packed_plane_band_sweep(g,first,end,key,0);
        return;
    }
#endif
    packed_draw_background_sweep(g,first,end,key);
}
#endif

/* Draw a range with no changes to VRAM, OAM, or display registers. The
 * caller already checked the draw callback, frame skipping, and interlace. */
static inline __attribute__((always_inline)) void packed_draw_fixed_range(struct gb_s *g,
        unsigned first,unsigned end,unsigned lcdc,uint32_t viewport,unsigned window_pos){
#ifdef GB_HALT_SPRITE_CACHE
    packed_sprite_sweep=packed_sprite_sweep_tag(g,lcdc);
#ifdef GB_SWEEP_SPRITE_LIST
    if(lcdc&LCDC_OBJ_ENABLE){
        uint8_t count;
        g->hram_io[IO_LY]=(uint8_t)first;
        (void)gb9288_packed_sprites(g,&count);
    }
#endif
#ifdef GB_ENABLE_SWEEP_SPRITE_PALETTES
    if(lcdc&LCDC_OBJ_ENABLE)packed_sprite_palettes(g);
#endif
#endif
#ifdef GB_ENABLE_HALT_VIEWPORT
    uint32_t row_key=(viewport&0x0079ffffu)|packed_palette(g)<<24;
#else
    (void)viewport;(void)window_pos;
#endif
#ifdef GB_HALT_BACKGROUND_SWEEP
    unsigned window_start=window_pos>>8;
    if((lcdc&(LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE))==(LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE)&&
            (uint8_t)window_pos<=166&&first<window_start&&window_start<end){
#ifdef GB_CONSTANT_BG_PALETTE
        if(packed_flat_bg_palette((uint8_t)(row_key>>24)))packed_flat_background_sweep(g,first,window_start,row_key);
        else
#endif
            packed_background_sweep(g,first,window_start,row_key);
        first=window_start;
    }
#if defined(GB_SCROLL_SWEEP_DIRECT) && defined(GB_ENABLE_WINDOW_STRIP_SWEEP)
    unsigned batch_window=(background_tags[first].viewport^row_key)&65535u;
#if defined(GB_ENABLE_STATIC_WINDOW_SWEEP) && defined(GB_OBJECT_SWEEP)
    batch_window|=end-first>=PACKED_OBJECT_SWEEP_MIN_ROWS&&(lcdc&LCDC_OBJ_ENABLE);
#endif
#endif
#ifdef GB_FULL_WINDOW_SWEEP
    unsigned wy=window_pos>>8;
    if((lcdc&(LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE))==(LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE)&&
            (uint8_t)window_pos<=7&&wy<end&&!packed_flat_bg_palette((uint8_t)(row_key>>24))){
        if(first<wy){packed_background_sweep(g,first,wy,row_key);first=wy;}
        packed_full_window_sweep(g,first,end,row_key,window_pos);
    }else
#endif
#if defined(GB_SCROLL_SWEEP_DIRECT) && defined(GB_ENABLE_WINDOW_STRIP_SWEEP)
    if((lcdc&(LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE))==(LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE)&&
            (window_pos>>8)<end&&packed_aligned_window_strip((uint8_t)window_pos)&&
            batch_window&&
            !packed_flat_bg_palette((uint8_t)(row_key>>24))){
        packed_scrolling_sweep(g,first,end,row_key,window_pos);
    }else
#endif
    if((lcdc&LCDC_BG_ENABLE)&&(!(lcdc&LCDC_WINDOW_ENABLE)||(uint8_t)window_pos>166||(window_pos>>8)>=end)){
#ifdef GB_CONSTANT_BG_PALETTE
        if(packed_flat_bg_palette((uint8_t)(row_key>>24)))packed_flat_background_sweep(g,first,end,row_key);
        else
#endif
            packed_background_sweep(g,first,end,row_key);
    }else
#endif
    for(unsigned line=first;line<end;line++){
        g->hram_io[IO_LY]=(uint8_t)line;
        GB_PHASE_START(background_start);
#ifdef GB_ENABLE_HALT_VIEWPORT
        uint8_t *pixels=packed_background_row(g,line,row_key,window_pos);
#else
        uint8_t *pixels=gb9288_packed_background(g);
#endif
        GB_PHASE_ADD(background,background_start);
        if(!packed_line_reused&&(lcdc&LCDC_OBJ_ENABLE)){
            GB_PHASE_START(sprites_start);
            gb9288_packed_draw_sprites(g,pixels);
            GB_PHASE_ADD(sprites,sprites_start);
        }
        gb9288_packed_line_done(g,line);
    }
#ifdef GB_HALT_SPRITE_CACHE
    packed_sprite_sweep=0;
#endif
}

#ifdef GB_ENABLE_LY_PACKED_RANGE
static __attribute__((noinline)) void gb9288_packed_draw_range(struct gb_s *g,unsigned first,unsigned end){
    unsigned lcdc=g->hram_io[IO_LCDC];
    uint32_t viewport=g->hram_io[IO_SCX]|(uint32_t)g->hram_io[IO_SCY]<<8|(uint32_t)lcdc<<16;
    unsigned window_pos=g->hram_io[IO_WX]|(unsigned)g->display.WY<<8;
    packed_draw_fixed_range(g,first,end,lcdc,viewport,window_pos);
}
#endif

static __attribute__((noinline)) void gb9288_packed_halt_draw(struct gb_s *g,unsigned first){
    if(first>=144)return;
    unsigned lcdc=g->hram_io[IO_LCDC];
    uint32_t viewport=g->hram_io[IO_SCX]|(uint32_t)g->hram_io[IO_SCY]<<8|(uint32_t)lcdc<<16;
    uint32_t window_key=g->hram_io[IO_WX]|(uint32_t)g->display.WY<<8|(uint32_t)g->display.window_clear<<16;
#ifdef GB_PROFILE_HALT_REUSE
    gb_halt_render_counts[first?1:0]++;
#endif
    unsigned reuse_candidate=!first&&packed_halt_frame.window==window_key;
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
    unsigned wy=g->display.WY,wx=g->hram_io[IO_WX],window_visible=(lcdc&LCDC_WINDOW_ENABLE)&&wx<=166&&wy<144;
    reuse_candidate=0;
    if(packed_halt_valid&&first>=packed_halt_first){
        unsigned old_first=packed_halt_first>wy?packed_halt_first:wy;
        unsigned omitted=window_visible&&first>old_first?first-old_first:0;
        uint8_t expected=(uint8_t)((packed_halt_frame.window>>16)+omitted);
        reuse_candidate=(packed_halt_frame.window&65535)==(window_key&65535)&&g->display.window_clear==expected;
    }
#endif
    if(reuse_candidate&&packed_halt_valid&&packed_halt_frame.viewport==viewport&&
       packed_halt_frame.video[0]==video_epoch[0]&&packed_halt_frame.video[1]==video_epoch[1]&&
       !memcmp(packed_halt_frame.palettes,g->display.bg_palette,4)&&
       (!(lcdc&LCDC_OBJ_ENABLE)||(!memcmp(packed_halt_frame.palettes+4,g->display.sp_palette,8)&&
        (packed_halt_frame.objects_epoch==oam_epoch||!memcmp(packed_halt_frame.objects,g->oam,OAM_SIZE))))&&
       !memcmp(packed_halt_frame.maps,map_epoch,sizeof(map_epoch))){
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
        if(window_visible)g->display.window_clear+=(uint8_t)(144-(first>wy?first:wy));
#else
        unsigned wx=g->hram_io[IO_WX], wy=g->display.WY;
        if((lcdc&LCDC_WINDOW_ENABLE)&&wx<=166&&wy<144)g->display.window_clear+=(uint8_t)(144-wy);
#endif
        packed_halt_frame.objects_epoch=oam_epoch;
        publish_line(143);
#ifdef GB_PROFILE_HALT_REUSE
        gb_halt_render_counts[2]++;
#endif
        return;
    }
    packed_draw_fixed_range(g,first,144,lcdc,viewport,window_key&65535);
#ifdef GB_ENABLE_HALT_SUFFIX_REUSE
    {
        packed_halt_first=first;
#else
    if(!first){
#endif
        packed_halt_frame.viewport=viewport;
        packed_halt_frame.window=window_key;
        packed_halt_frame.video[0]=video_epoch[0];
        packed_halt_frame.video[1]=video_epoch[1];
        packed_halt_frame.objects_epoch=oam_epoch;
        memcpy(packed_halt_frame.palettes,g->display.bg_palette,4);
        if(lcdc&LCDC_OBJ_ENABLE){
            memcpy(packed_halt_frame.palettes+4,g->display.sp_palette,8);
            memcpy(packed_halt_frame.objects,g->oam,OAM_SIZE);
        }
        memcpy(packed_halt_frame.maps,map_epoch,sizeof(map_epoch));
        packed_halt_valid=1;
    }
}
#endif
#endif
