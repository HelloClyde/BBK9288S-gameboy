#define GB_HOST 1
#define GB_ENABLE_PACKED_SPRITES 1
#include "../src/emulator.h"
#include <assert.h>
static uint8_t background[GB_VIDEO_GAME_PITCH] GB_VIDEO_ALIGN4;
static uint8_t actual[GB_VIDEO_GAME_PITCH] GB_VIDEO_ALIGN4,expected[GB_VIDEO_GAME_PITCH] GB_VIDEO_ALIGN4;
enum { SAMPLE_MASK=(1<<GB_VIDEO_GAME_BPP)-1 };
static unsigned pixel_at(const uint8_t *line,unsigned x){
    unsigned bit=x*GB_VIDEO_GAME_BPP;
    return (line[bit/8]>>(8-GB_VIDEO_GAME_BPP-(bit&7)))&SAMPLE_MASK;
}
static void write_pixel(uint8_t *line,unsigned x,unsigned value){
    unsigned bit=x*GB_VIDEO_GAME_BPP,shift=8-GB_VIDEO_GAME_BPP-(bit&7);
    line[bit/8]=(uint8_t)((line[bit/8]&~(SAMPLE_MASK<<shift))|(value<<shift));
}
static unsigned sample_shade(unsigned color){return (3-color)*(GB_VIDEO_GAME_BPP==2?1:5);}

static void reference_sprite(uint8_t *line,unsigned x,unsigned flags,unsigned row){
    if(!x||x>=168)return;
    unsigned low=row&255,high=row>>8;
    for(unsigned i=0;i<8;i++){
        int dest=(int)x-8+(int)i;
        unsigned bit=flags&OBJ_FLIP_X?i:7-i;
        unsigned color=((low>>bit)&1)|((high>>bit&1)<<1);
        if(dest<0||dest>=160||!color)continue;
        unsigned old=pixel_at(line,(unsigned)dest);
        if((flags&OBJ_PRIORITY)&&old!=sample_shade(gb.display.bg_palette[0]))continue;
        unsigned value=sample_shade(gb.display.sp_palette[color+(flags&OBJ_PALETTE?4:0)]);
        write_pixel(line,(unsigned)dest,value);
    }
}

#ifdef GB_PACKED_SPRITE_STRIPS
static void test_sprite_strips(void){
    static const unsigned positions[]={0,8,32,56,72};
    uint32_t commands[5];
    for(unsigned palette=0;palette<4;palette++){
        __gb_write(&gb,0xff47,(uint8_t)palette);
        __gb_write(&gb,0xff48,(uint8_t)(0xe4^palette*17));
        __gb_write(&gb,0xff49,(uint8_t)(0x1b^palette*17));
        packed_sprite_palettes(&gb);
        for(unsigned x=8;x<=88;x+=2){
            memcpy(actual,background,sizeof(actual));
            memcpy(expected,background,sizeof(expected));
            for(unsigned s=0;s<5;s++){
                unsigned flags=(s&1?OBJ_FLIP_X:0)|(s&2?OBJ_PALETTE:0)|(palette&1?OBJ_PRIORITY:0);
                unsigned row=0x6b5au^(s*0x2b17u);
                unsigned sprite_x=x+positions[s];
                commands[s]=(uint32_t)flags<<24|sprite_x<<16|(uint16_t)row;
                reference_sprite(expected,sprite_x,flags,(uint16_t)row);
            }
            assert(packed_draw_sprite_strip(actual,gb.hram_io[IO_LY],commands,5));
            assert(!memcmp(actual,expected,sizeof(actual)));
        }
    }
    memcpy(actual,background,sizeof(actual));
    commands[1]-=2u<<16; /* Overlap with the first object. */
    assert(!packed_draw_sprite_strip(actual,gb.hram_io[IO_LY],commands,5));
    assert(!memcmp(actual,background,sizeof(actual)));
    commands[1]+=2u<<16;
    commands[1]^=(uint32_t)OBJ_PRIORITY<<24;
    assert(!packed_draw_sprite_strip(actual,gb.hram_io[IO_LY],commands,5));
    assert(!memcmp(actual,background,sizeof(actual)));
    puts("PASS: sprite strips at all even alignments, including the LCD edges, moving rows, shade priority and overlap fallback");
}
#endif

#ifdef GB_PACKED_SPRITE_PAIRS
static void test_sprite_pairs(void){
    static const uint8_t flags[][2]={
        {0,0},{0,OBJ_FLIP_X},{OBJ_PRIORITY,OBJ_PRIORITY},{OBJ_PALETTE,OBJ_PALETTE}
    };
    uint8_t guarded[GB_VIDEO_GAME_PITCH+8] GB_VIDEO_ALIGN4;
    uint8_t *pixels=guarded+4;
    uint32_t random=0x9288;
    unsigned line=gb.hram_io[IO_LY];
    packed_line_sprite_counts[line]=2;
    for(unsigned palette=0;palette<256;palette++){
        __gb_write(&gb,0xff48,(uint8_t)palette);
        for(unsigned x=0;x<160;x++)for(unsigned variant=0;variant<sizeof(flags)/sizeof(*flags);variant++){
            uint16_t rows[2];
            memset(guarded,0x5a,sizeof(guarded));
            memcpy(pixels,background,sizeof(background));memcpy(expected,background,sizeof(expected));
            for(unsigned object=0;object<2;object++){
                random=random*1664525u+1013904223u;
                rows[object]=(uint16_t)(random>>16);
                packed_line_sprites[line][object]=(uint32_t)flags[variant][object]<<24|
                    (x+object*8)<<16|rows[object];
            }
            reference_sprite(expected,x+8,flags[variant][1],rows[1]);
            reference_sprite(expected,x,flags[variant][0],rows[0]);
            gb9288_packed_draw_sprites(&gb,pixels);
            assert(!memcmp(pixels,expected,sizeof(expected)));
            for(unsigned byte=0;byte<4;byte++)assert(guarded[byte]==0x5a&&pixels[GB_VIDEO_GAME_PITCH+byte]==0x5a);
        }
    }
    puts("PASS: 163840 adjacent sprite pairs at every alignment and palette, with clipping, priority and buffer guards");
}
#endif

int main(void){
    static const unsigned positions[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,160,161,162,163,164,165,166,167,168,255};
    unsigned row,p,i,cases=0;
    memset(&gb,0,sizeof(gb));gb.hram_io[IO_LCDC]=0x93;gb.hram_io[IO_LY]=8;
    gb.oam[0]=24;gb.oam[2]=1;
    __gb_write(&gb,0xff48,0xe4);__gb_write(&gb,0xff49,0x1b);
    for(i=0;i<160;i++){
        unsigned value=sample_shade((i*13+(i>>3))&3);
        write_pixel(background,i,value);
    }
    for(row=0;row<65536;row++){
        unsigned low=row&255,high=row>>8;gb.vram[16]=(uint8_t)low;gb.vram[17]=(uint8_t)high;
        __gb_write(&gb,0xff47,(uint8_t)(row>>14));
        for(p=0;p<sizeof(positions)/sizeof(positions[0]);p++){
            unsigned x=positions[p],attributes=(p+(row>>6))&7,flags=(attributes&1?OBJ_FLIP_X:0)|(attributes&2?OBJ_PALETTE:0)|(attributes&4?OBJ_PRIORITY:0);
            gb.oam[1]=(uint8_t)x;gb.oam[3]=(uint8_t)flags;gb9288_oam_changed();
            memcpy(actual,background,sizeof(actual));memcpy(expected,background,sizeof(expected));
            reference_sprite(expected,x,flags,row);
#ifdef GB_ENABLE_SHARED_SPRITE_COMMANDS
            packed_sprites_unchanged(&gb,gb.hram_io[IO_LY]);
#endif
            gb9288_packed_draw_sprites(&gb,actual);
            if(memcmp(actual,expected,sizeof(actual))){fprintf(stderr,"sprite mismatch row%04x x%u flags%02x\n",row,x,flags);return 1;}
            cases++;
        }
    }
#ifdef GB_PACKED_SPRITE_STRIPS
    test_sprite_strips();
#endif
#ifdef GB_PACKED_SPRITE_PAIRS
    test_sprite_pairs();
#endif
    printf("PASS: %u sprite rows; all 65536 bitplanes, alignment/clipping, palettes, flip, transparency and priority\n",cases);return 0;
}
