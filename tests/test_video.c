/* Compare the packed implementation with the scalar pixel definition. */
#define GB_HOST 1
#define GB_ENABLE_DIRTY_LCD_ROWS 1
#include "../src/video.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t input[164] GB_VIDEO_ALIGN4;
static uint8_t output[88] GB_VIDEO_ALIGN4;
static uint8_t reference[80];
static gb_video_word_t source[4808],destination[4810];
int main(void){
    static const uint8_t shades[4]={15,10,5,0};
    unsigned pattern,x,misin,misout,n,i;uint32_t seed=0x9288;
    for(pattern=0;pattern<65536;pattern++){
        for(x=0;x<160;x++)input[x]=(uint8_t)(((pattern>>((x&7)*2))&3)|((x*37)&0xfc));
        for(x=0;x<160;x+=2)reference[x/2]=(uint8_t)((shades[input[x]&3]<<4)|shades[input[x+1]&3]);
        memset(output,0x69,sizeof(output));gb_pack_scanline(output+4,input);
        assert(!memcmp(output+4,reference,80));
        for(i=0;i<4;i++){assert(output[i]==0x69);assert(output[84+i]==0x69);}
    }
    for(misin=0;misin<4;misin++)for(misout=0;misout<4;misout++){
        for(x=0;x<160;x++){seed=seed*1664525u+1013904223u;input[misin+x]=(uint8_t)(seed>>24);}
        for(x=0;x<160;x+=2)reference[x/2]=(uint8_t)((shades[input[misin+x]&3]<<4)|shades[input[misin+x+1]&3]);
        memset(output,0x69,sizeof(output));gb_pack_scanline(output+4+misout,input+misin);
        assert(!memcmp(output+4+misout,reference,80));
        for(i=0;i<4+misout;i++)assert(output[i]==0x69);
        for(i=84+misout;i<sizeof(output);i++)assert(output[i]==0x69);
    }
    for(i=0;i<4808;i++)source[i]=0x92880000u+i;
    for(n=0;n<=4800;n++){
        for(i=0;i<4810;i++)destination[i]=0xdeadbeefu;
        gb_copy_video_words(destination+1,source,n);
        assert(destination[0]==0xdeadbeefu);assert(destination[n+1]==0xdeadbeefu);
        assert(!memcmp(destination+1,source,n*4));
    }
    /* Repeated game-only blits must leave the virtual keyboard untouched. */
    for(i=0;i<4810;i++)destination[i]=0xdeadbeefu;
    gb_copy_video_words(destination,source,GB_VIDEO_GAME_BYTES/4);
    for(i=GB_VIDEO_GAME_BYTES/4;i<4810;i++)assert(destination[i]==0xdeadbeefu);

    uint8_t rows[GB_VIDEO_GAME_LINES] GB_VIDEO_ALIGN4;
    for(unsigned pass=0;pass<260;pass++){
        for(i=0;i<GB_VIDEO_GAME_LINES;i++){
            seed=seed*1664525u+1013904223u;
            if(pass<2)rows[i]=(uint8_t)pass;
            else if(pass==2)rows[i]=(i==0||i==GB_VIDEO_GAME_LINES-1);
            else rows[i]=(seed>>24)<pass-3;
        }
        for(i=0;i<4810;i++)destination[i]=0xdeadbeefu;
        gb_copy_game_rows(destination,source,rows);
        for(i=0;i<GB_VIDEO_GAME_BYTES/4;i++)
            assert(destination[i]==(rows[i/GB_VIDEO_GAME_WORDS]?source[i]:0xdeadbeefu));
        for(i=GB_VIDEO_GAME_BYTES/4;i<4810;i++)assert(destination[i]==0xdeadbeefu);
    }
    puts("PASS: packed pixels, alignment, video copy lengths and tails, dirty rows and keyboard preservation");
    return 0;
}
