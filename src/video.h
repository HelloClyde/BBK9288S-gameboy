#ifndef GB9288_VIDEO_H
#define GB9288_VIDEO_H
#include <stdint.h>

/* GCC/Clang may_alias keeps packed reads of the byte framebuffer legal under
 * strict aliasing. Both supported toolchains use little-endian 32-bit words. */
typedef uint32_t gb_video_word_t __attribute__((__may_alias__));
typedef uint16_t gb_video_half_t __attribute__((__may_alias__));
#define GB_VIDEO_ALIGN4 __attribute__((aligned(4)))
enum {
#ifdef GB_ENABLE_TWO_BIT_GAME
    GB_VIDEO_GAME_BPP=2,
#else
    GB_VIDEO_GAME_BPP=4,
#endif
    GB_VIDEO_PITCH=80, GB_VIDEO_FRAME_BYTES=80*240, GB_VIDEO_GAME_LINES=144,
    GB_VIDEO_GAME_UI_BYTES=80*GB_VIDEO_GAME_LINES, GB_VIDEO_GAME_PITCH=160*GB_VIDEO_GAME_BPP/8,
    GB_VIDEO_GAME_BYTES=GB_VIDEO_GAME_PITCH*GB_VIDEO_GAME_LINES,
    GB_VIDEO_GAME_WORDS=GB_VIDEO_GAME_PITCH/4, GB_VIDEO_WORD_PIXELS=32/GB_VIDEO_GAME_BPP
};

#ifdef GB_ENABLE_TWO_BIT_GAME
static inline uint8_t gb_expand_game_pair(uint8_t pair){
    static const uint8_t shades[16]={
        0x00,0x05,0x0a,0x0f,0x50,0x55,0x5a,0x5f,
        0xa0,0xa5,0xaa,0xaf,0xf0,0xf5,0xfa,0xff
    };
    return shades[pair];
}

static void gb_expand_game_pixels(uint8_t *out,const uint8_t *pixels,unsigned bytes){
    while(bytes--){
        uint8_t packed=*pixels++;
        *out++=gb_expand_game_pair(packed>>4);
        *out++=gb_expand_game_pair(packed&15);
    }
}

static void gb_compact_game_pixels(uint8_t *out,const uint8_t *pixels,unsigned bytes){
    while(bytes--){
        unsigned first=*pixels++,second=*pixels++;
        *out++=(uint8_t)(((first&0x30)<<2)|((first&3)<<4)|((second&0x30)>>2)|(second&3));
    }
}
#endif

static inline uint32_t gb_pack_four(uint32_t pixels){
    uint32_t shades,pairs;
    /* Four byte lanes in parallel: 0,1,2,3 -> 15,10,5,0.
     * Keep palette/layer flag bits out of the conversion. */
    shades=(~pixels)&0x03030303u;
    shades|=shades<<2;
    pairs=((shades<<4)&0x00f000f0u)|((shades>>8)&0x000f000fu);
    return (pairs|(pairs>>8))&0xffffu;
}

static void gb_pack_scanline(uint8_t *out,const uint8_t *pixels){
    unsigned i;
#ifdef GB_ENABLE_TWO_BIT_GAME
    for(i=0;i<160;i+=4){
        unsigned packed=((pixels[i]&3)<<6)|((pixels[i+1]&3)<<4)|
                        ((pixels[i+2]&3)<<2)|(pixels[i+3]&3);
        *out++=(uint8_t)~packed;
    }
#else
    if(((uintptr_t)out|(uintptr_t)pixels)&3u){
        /* Safe fallback for callers outside the aligned Peanut-GB renderer. */
        static const uint8_t shades[4]={15,10,5,0};
        for(i=0;i<160;i+=2)*out++=(uint8_t)((shades[pixels[i]&3]<<4)|shades[pixels[i+1]&3]);
    }else{
        const gb_video_word_t *src=(const gb_video_word_t *)pixels;
        gb_video_word_t *dst=(gb_video_word_t *)out;
        for(i=0;i<20;i++){
            uint32_t low=gb_pack_four(src[0]),high=gb_pack_four(src[1]);
            *dst++=low|(high<<16);src+=2;
        }
    }
#endif
}

/* Explicit S1C33 postincrement avoids the LLVM backend's repeated EXT+offset
 * sequences. Pointer outputs and the memory clobber describe every effect;
 * no fixed register (especially the firmware-owned R15) is touched. */
static __attribute__((noinline)) void gb_copy_video_words(
        volatile gb_video_word_t *dst,const gb_video_word_t *src,unsigned words){
#ifndef GB_HOST
    uint32_t scratch;
    while(words>=8){
#ifdef GB_ENABLE_BATCHED_VIDEO_COPY
        uint32_t b,c,d;
        /* Load adjacent SDRAM words together before writing to LCD RAM. */
        __asm__ volatile(
            "ld.w %0, [%4]+\n\tld.w %1, [%4]+\n\tld.w %2, [%4]+\n\tld.w %3, [%4]+\n\t"
            "ld.w [%5]+, %0\n\tld.w [%5]+, %1\n\tld.w [%5]+, %2\n\tld.w [%5]+, %3\n\t"
            "ld.w %0, [%4]+\n\tld.w %1, [%4]+\n\tld.w %2, [%4]+\n\tld.w %3, [%4]+\n\t"
            "ld.w [%5]+, %0\n\tld.w [%5]+, %1\n\tld.w [%5]+, %2\n\tld.w [%5]+, %3"
            : "=&r"(scratch), "=&r"(b), "=&r"(c), "=&r"(d), "+r"(src), "+r"(dst) : : "memory");
#else
        __asm__ volatile(
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0\n\t"
            "ld.w %0, [%1]+\n\tld.w [%2]+, %0"
            : "=&r"(scratch), "+r"(src), "+r"(dst) : : "memory");
#endif
        words-=8;
    }
    while(words--){
        __asm__ volatile("ld.w %0, [%1]+\n\tld.w [%2]+, %0"
            : "=&r"(scratch), "+r"(src), "+r"(dst) : : "memory");
    }
#else
    while(words>=8){
        dst[0]=src[0];dst[1]=src[1];dst[2]=src[2];dst[3]=src[3];
        dst[4]=src[4];dst[5]=src[5];dst[6]=src[6];dst[7]=src[7];
        src+=8;dst+=8;words-=8;
    }
    while(words--)*dst++=*src++;
#endif
}
#ifdef GB_ENABLE_DIRTY_LCD_ROWS
/* The renderer supplies aligned 0/1 row marks for the completed buffer. */
static __attribute__((noinline)) void gb_copy_game_rows(volatile gb_video_word_t *dst,
        const gb_video_word_t *src,const uint8_t *rows){
    const gb_video_word_t *groups=(const gb_video_word_t *)rows;
    unsigned line=0;
    while(line<GB_VIDEO_GAME_LINES){
        if(!(line&3u)&&!groups[line>>2]){line+=4;continue;}
        if(!rows[line]){line++;continue;}
        unsigned first=line++;
        while(line<GB_VIDEO_GAME_LINES){
            if(!(line&3u)&&groups[line>>2]==0x01010101u){line+=4;continue;}
            if(!rows[line])break;
            line++;
        }
        gb_copy_video_words(dst+first*GB_VIDEO_GAME_WORDS,src+first*GB_VIDEO_GAME_WORDS,
                            (line-first)*GB_VIDEO_GAME_WORDS);
    }
}
#endif
#endif
