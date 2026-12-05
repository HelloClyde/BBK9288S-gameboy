/* Runs on the S1C33 CPU, including the actual inline assembly and ABI. */
#include "9288s_sdk.h"
#include "../src/video.h"
#include "../src/runtime.c"
static gb_video_word_t source[4800],destination[4802];
static uint8_t pixels[164] GB_VIDEO_ALIGN4,packed[88] GB_VIDEO_ALIGN4;
volatile unsigned native_video_checks;
/* Unpaced component benchmarks: no GUI timer or frame limiter. The scalar
 * functions preserve the original frontend algorithms as the reference. */
bb9288_word_t benchmark_scalar_blit(unsigned repetitions){
    volatile uint8_t *vram=(volatile uint8_t *)0x003c0000u;unsigned r,i;
    for(r=0;r<repetitions;r++)for(i=0;i<GB_VIDEO_FRAME_BYTES;i++)vram[i]=((uint8_t *)source)[i];
    return 0x5a17;
}
bb9288_word_t benchmark_full_word_blit(unsigned repetitions){
    unsigned r;for(r=0;r<repetitions;r++)gb_copy_video_words((volatile gb_video_word_t *)0x003c0000u,source,GB_VIDEO_FRAME_BYTES/4);
    return 0x5a17;
}
bb9288_word_t benchmark_game_word_blit(unsigned repetitions){
    unsigned r;for(r=0;r<repetitions;r++)gb_copy_video_words((volatile gb_video_word_t *)0x003c0000u,source,GB_VIDEO_GAME_BYTES/4);
    return 0x5a17;
}
bb9288_word_t benchmark_scalar_pack(unsigned repetitions){
    static const uint8_t shades[4]={15,10,5,0};unsigned r,x;
    for(r=0;r<repetitions;r++){
        __asm__ volatile("" : : : "memory");
        for(x=0;x<160;x+=2)packed[x/2]=(uint8_t)((shades[pixels[x]&3]<<4)|shades[pixels[x+1]&3]);
    }
    return 0x5a17;
}
bb9288_word_t benchmark_parallel_pack(unsigned repetitions){
    unsigned r;for(r=0;r<repetitions;r++){
        __asm__ volatile("" : : : "memory");gb_pack_scanline(packed,pixels);
    }
    return 0x5a17;
}
bb9288_word_t App_Main(void){
    static const unsigned sizes[]={0,1,2,3,4,5,6,7,8,9,15,16,17,31,32,33,2879,2880,2881,4799,4800};
    unsigned i,n,s,p,x,si,di;
    for(i=0;i<4800;i++)source[i]=0x92880000u+i;
    for(s=0;s<sizeof(sizes)/sizeof(sizes[0]);s++){
        n=sizes[s];for(i=0;i<4802;i++)destination[i]=0xdeadbeefu;
        gb_copy_video_words(destination+1,source,n);
        if(destination[0]!=0xdeadbeefu)return -1;
        for(i=0;i<n;i++)if(destination[i+1]!=source[i])return -2;
        for(i=n+1;i<4802;i++)if(destination[i]!=0xdeadbeefu)return -3;
        native_video_checks++;
    }
    for(p=0;p<256;p++)for(si=0;si<4;si++)for(di=0;di<4;di++){
        for(x=0;x<160;x++)pixels[si+x]=(uint8_t)(((p>>((x&3)*2))&3)|((x*37)&0xfc));
        for(x=0;x<88;x++)packed[x]=0x69;
        gb_pack_scanline(packed+4+di,pixels+si);
        for(x=0;x<80;x++){
            unsigned a=(3-(pixels[si+x*2]&3))*5,b=(3-(pixels[si+x*2+1]&3))*5;
            if(packed[4+di+x]!=(a<<4|b))return -4;
        }
        for(x=0;x<4+di;x++)if(packed[x]!=0x69)return -5;
        for(x=84+di;x<88;x++)if(packed[x]!=0x69)return -6;
        native_video_checks++;
    }
    return 0x5a17;
}
