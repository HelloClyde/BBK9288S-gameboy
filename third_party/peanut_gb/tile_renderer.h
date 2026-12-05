/* Batched four-colour tile decoding for the 9288S front-end.
 * Pixel values and window bookkeeping match the original scanline renderer. */
typedef uint32_t pgb_tile_word __attribute__((__may_alias__));
static uint32_t pgb_background_table[256];
static unsigned pgb_background_palette=256;

static void __gb_tile_palette(struct gb_s *gb)
{
    const uint8_t *p=gb->display.bg_palette;
    unsigned key=p[0]|p[1]<<2|p[2]<<4|p[3]<<6,index,pixel;
    if(key==pgb_background_palette)return;
    for(index=0;index<256;index++){
        uint32_t word=0;
        for(pixel=0;pixel<4;pixel++){
            unsigned colour=((index>>(3-pixel))&1)|((index>>(6-pixel))&2);
            word|=(uint32_t)p[colour]<<(pixel*8);
        }
        pgb_background_table[index]=word;
    }
    pgb_background_palette=key;
}
static void __gb_tile_copy(uint8_t *out,const uint8_t *src,unsigned count)
{
    while(count&&((uintptr_t)out&3)){*out++=*src++;count--;}
    if(count>=4){
        const pgb_tile_word *s=(const pgb_tile_word *)((uintptr_t)src&~(uintptr_t)3);
        pgb_tile_word *d=(pgb_tile_word *)out;
        unsigned shift=((uintptr_t)src&3)*8,words=count/4,n=words;
        if(!shift){while(n--)*d++=*s++;}
        else {while(n--){*d++=s[0]>>shift|s[1]<<(32-shift);s++;}}
        out+=words*4;src+=words*4;count-=words*4;
    }
    while(count--)*out++=*src++;
}
static void __gb_tile_span(struct gb_s *gb,uint8_t *out,unsigned count,
        unsigned map,unsigned column,unsigned row,unsigned skip)
{
    pgb_tile_word scratch[42];unsigned n=(skip+count+7)/8,i;
    unsigned tile_xor=(gb->hram_io[IO_LCDC]&LCDC_TILE_SELECT)?0:128;
    unsigned tile_base=tile_xor?VRAM_TILES_2:VRAM_TILES_1;
    for(i=0;i<n;i++){
        unsigned index=gb->vram[map+((column+i)&31)];
        unsigned tile=tile_base+((index^tile_xor)<<4)+row*2;
        unsigned low=gb->vram[tile],high=gb->vram[tile+1];
        scratch[i*2]=pgb_background_table[(low>>4)|(high&0xf0)];
        scratch[i*2+1]=pgb_background_table[(low&15)|((high&15)<<4)];
    }
    __gb_tile_copy(out,(const uint8_t *)scratch+skip,count);
}
static void __gb_tile_background(struct gb_s *gb,uint8_t *pixels)
{
    unsigned lcdc=gb->hram_io[IO_LCDC],wx=gb->hram_io[IO_WX];
    __gb_tile_palette(gb);
    if(lcdc&LCDC_BG_ENABLE){
        unsigned y=(gb->hram_io[IO_LY]+gb->hram_io[IO_SCY])&255;
        unsigned x=gb->hram_io[IO_SCX];
        unsigned map=((lcdc&LCDC_BG_MAP)?VRAM_BMAP_2:VRAM_BMAP_1)+(y>>3)*32;
        __gb_tile_span(gb,pixels,160,map,x>>3,y&7,x&7);
    }else{
        pgb_tile_word *p=(pgb_tile_word *)pixels;unsigned i;
        for(i=0;i<40;i++)p[i]=0;
    }
    if((lcdc&LCDC_WINDOW_ENABLE)&&gb->hram_io[IO_LY]>=gb->display.WY&&wx<=166){
        unsigned start=wx<7?0:wx-7,skip=wx<7?7-wx:0;
        unsigned y=gb->display.window_clear;
        unsigned map=((lcdc&LCDC_WINDOW_MAP)?VRAM_BMAP_2:VRAM_BMAP_1)+(y>>3)*32;
        __gb_tile_span(gb,pixels+start,160-start,map,0,y&7,skip);
        gb->display.window_clear++;
    }
}
