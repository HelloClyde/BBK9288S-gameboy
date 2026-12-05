#define GB_HOST 1
#include "../src/emulator.h"
#include <assert.h>
static uint32_t rng=0x92bb88;
static unsigned random_value(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static unsigned pixel(unsigned map,unsigned x,unsigned y){
    unsigned index=gb.vram[map+(y>>3)*32+((x>>3)&31)],tile,bit=7-(x&7);
    if(gb.hram_io[IO_LCDC]&LCDC_TILE_SELECT)tile=index*16;
    else tile=0x1000+(int8_t)index*16;
    tile+=(y&7)*2;
    return gb.display.bg_palette[((gb.vram[tile]>>bit)&1)|(((gb.vram[tile+1]>>bit)&1)<<1)];
}
int main(void){
    uint8_t actual[160] __attribute__((aligned(4))),expected[160];
    unsigned i,j,cases=0;
    assert(emulator_open(NULL));
    {uint8_t source[96] GB_VIDEO_ALIGN4,dest[96] GB_VIDEO_ALIGN4,reference[96];unsigned sx,dx,n,k;
    for(k=0;k<96;k++)source[k]=(uint8_t)random_value();
    for(sx=0;sx<GB_VIDEO_WORD_PIXELS;sx++)for(dx=0;dx<16;dx++)for(n=0;n<=160;n++){
        memset(dest,0xa5,sizeof(dest));memset(reference,0xa5,sizeof(reference));
        for(k=0;k<n;k++){
            unsigned dest_bit=(dx+k)*GB_VIDEO_GAME_BPP,src_bit=(sx+k)*GB_VIDEO_GAME_BPP;
            unsigned mask=(1u<<GB_VIDEO_GAME_BPP)-1,shift=8-GB_VIDEO_GAME_BPP-(dest_bit&7);
            unsigned value=(source[src_bit/8]>>(8-GB_VIDEO_GAME_BPP-(src_bit&7)))&mask;
            reference[dest_bit/8]=(uint8_t)((reference[dest_bit/8]&~(mask<<shift))|(value<<shift));
        }
        packed_copy_pixels(dest,dx,source,sx,n);assert(!memcmp(dest,reference,sizeof(dest)));
    }}
#if defined(GB_ENABLE_TWO_BIT_GAME) && defined(GB_ENABLE_WORLD_BACKGROUND) && defined(GB_ENABLE_CIRCULAR_WORLD_COPY)
    {uint8_t source[PACKED_WORLD_STRIDE*4] GB_VIDEO_ALIGN4,dest[GB_VIDEO_GAME_PITCH+8] GB_VIDEO_ALIGN4;
    for(unsigned pattern=0;pattern<16;pattern++){
        for(i=0;i<PACKED_WORLD_WORDS*4;i++)source[i]=(uint8_t)random_value();
#ifdef GB_PADDED_WORLD_SEAM
        memcpy(source+PACKED_WORLD_WORDS*4,source,4);
#endif
#ifdef GB_HALF_BYTE_WORLD_ROWS
        memcpy(packed_world_pixels[pattern],source,sizeof(source));
        packed_world_half_valid[pattern]=0;
#endif
        for(unsigned x=0;x<256;x++){
            memset(dest,0xa5,sizeof(dest));
#ifdef GB_HALF_BYTE_WORLD_ROWS
            packed_world_copy_viewport(dest+4,(const uint8_t *)packed_world_pixels[pattern],pattern,x);
#else
            packed_copy_world2(dest+4,source,x);
#endif
            for(i=0;i<4;i++)assert(dest[i]==0xa5&&dest[GB_VIDEO_GAME_PITCH+4+i]==0xa5);
            for(i=0;i<160;i++)assert(packed_pixel(dest+4,i)==packed_pixel(source,(x+i)&255));
        }
    }}
#endif
    for(i=0;i<sizeof(gb.vram);i++)gb.vram[i]=(uint8_t)random_value();
    for(i=0;i<65536;i++){
        unsigned lcdc=random_value()&255,wx=i&255,y=random_value()%144;
        unsigned sy=random_value()&255,sx=(i>>8)&255,wy=random_value()%160;
        unsigned window_line=random_value()&255,visible=(lcdc&LCDC_WINDOW_ENABLE)&&y>=wy&&wx<=166;
        gb.hram_io[IO_LCDC]=(uint8_t)lcdc;gb.hram_io[IO_WX]=(uint8_t)wx;
        gb.hram_io[IO_LY]=(uint8_t)y;gb.hram_io[IO_SCX]=(uint8_t)sx;gb.hram_io[IO_SCY]=(uint8_t)sy;
        gb.display.WY=(uint8_t)wy;gb.display.window_clear=(uint8_t)window_line;
        __gb_write(&gb,0xff47,(uint8_t)i);
        for(j=0;j<160;j++){
            expected[j]=(lcdc&LCDC_BG_ENABLE)?(uint8_t)pixel((lcdc&LCDC_BG_MAP)?VRAM_BMAP_2:VRAM_BMAP_1,(j+sx)&255,(y+sy)&255):0;
            if(visible&&((int)j>=(int)wx-7))expected[j]=(uint8_t)pixel((lcdc&LCDC_WINDOW_MAP)?VRAM_BMAP_2:VRAM_BMAP_1,j+7-wx,window_line);
        }
        __gb_tile_background(&gb,actual);
        assert(!memcmp(actual,expected,160));assert(gb.display.window_clear==(uint8_t)(window_line+visible));cases++;
        gb.display.window_clear=(uint8_t)window_line;
        {const uint8_t *packed=gb9288_packed_background(&gb);
        for(j=0;j<160;j++)assert(packed_pixel(packed,j)==(3-expected[j])*(GB_VIDEO_GAME_BPP==2?1:5));
        assert(gb.display.window_clear==(uint8_t)(window_line+visible));
        gb.display.window_clear=(uint8_t)window_line;packed=gb9288_packed_background(&gb);
        for(j=0;j<160;j++)assert(packed_pixel(packed,j)==(3-expected[j])*(GB_VIDEO_GAME_BPP==2?1:5));}
    }
    emulator_close();printf("PASS: %u randomized tile scanlines; palettes, all scroll/window X values, signed tiles, maps, clipping and window counter\n",cases);return 0;
}
