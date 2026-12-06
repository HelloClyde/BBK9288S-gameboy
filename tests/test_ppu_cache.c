#define GB_HOST 1
#include "../src/emulator.h"
#include "state_digest.h"
static uint32_t seed=0x9288;
static unsigned random_value(void){seed=seed*1664525u+1013904223u;return seed>>8;}
static void draw_band_span(unsigned first,unsigned end){
#ifdef GB_ENABLE_LY_PACKED_RANGE
    gb9288_packed_draw_range(&gb,first,end);
#else
    for(unsigned line=first;line<end;line++){
        gb.hram_io[IO_LY]=(uint8_t)line;
        __gb_draw_line(&gb);
    }
#endif
}
int main(void){
    unsigned frame_number,line,i;
    if(!emulator_open(NULL))return 1;
    gb.direct.frame_skip=gb.direct.interlace=false;
    for(i=0;i<8192;i++)__gb_write(&gb,0x8000+i,(uint8_t)random_value());
    for(frame_number=0;frame_number<1000;frame_number++){
        switch(frame_number%10){
        case 0:case 1:for(i=0;i<160;i++)__gb_write(&gb,0xfe00+i,(uint8_t)random_value());break;
        case 2:for(i=0;i<32;i++)__gb_write(&gb,0x8000+random_value()%8192,(uint8_t)random_value());break;
        case 3:for(i=0;i<8;i++)__gb_write(&gb,0xfe00+random_value()%160,(uint8_t)random_value());break;
        case 4:__gb_write(&gb,0xff47,(uint8_t)random_value());__gb_write(&gb,0xff48,(uint8_t)random_value());__gb_write(&gb,0xff49,(uint8_t)random_value());break;
        case 5:gb.hram_io[IO_SCX]=(uint8_t)random_value();gb.hram_io[IO_SCY]=(uint8_t)random_value();break;
        case 6:gb.hram_io[IO_LCDC]=(uint8_t)random_value();break;
        case 7:gb.display.WY=(uint8_t)(random_value()%150);gb.hram_io[IO_WX]=(uint8_t)random_value();break;
        default:break;
        }
        gb.display.window_clear=0;
#ifdef GB_ENABLE_LY_PACKED_RANGE
        for(line=0;line<144;){
            unsigned end=line+1+(line+frame_number*7)%37;
            if(end>144)end=144;
            if((frame_number&7)==0&&line>=72){gb9288_packed_halt_draw(&gb,line);break;}
            gb9288_packed_draw_range(&gb,line,end);
            line=end;
        }
#else
        for(line=0;line<144;line++){gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);}
#endif
        printf("%u %08x %u\n",frame_number,game_image_digest(),gb.display.window_clear);
    }
    /* Exercise repeated edits to the same map row between scanlines,
     * followed by changing the viewport to revisit older cache entries. */
    gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_TILE_SELECT|LCDC_BG_ENABLE;
    for(frame_number=0;frame_number<48;frame_number++){
        uint16_t address=(frame_number&1)?0x9c00:0x9800;
        if(frame_number&1)gb.hram_io[IO_LCDC]|=LCDC_BG_MAP;
        else gb.hram_io[IO_LCDC]&=(uint8_t)~LCDC_BG_MAP;
        gb.hram_io[IO_SCX]=(uint8_t)(frame_number*53u);
        gb.hram_io[IO_SCY]=0;
        for(line=0;line<144;line++){
            if(line==3||line==7){
                unsigned changes=1+frame_number%12;
                for(i=0;i<changes;i++)__gb_write(&gb,address+(i*7+line)%32,(uint8_t)random_value());
            }
            if(line==4&&frame_number%5==0){
                memset(gb.vram+address-0x8000,(int)frame_number,32);
#ifdef PEANUT_GB_PACKED_LCD
                gb9288_video_changed();
#endif
            }
            gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);
        }
        printf("map %u %08x\n",frame_number,game_image_digest());
    }
    /* Draw just the left edge first, then scroll into the remainder of the
     * same world row. Some ranges have also received a single map edit. */
    gb.hram_io[IO_SCY]=0;
    for(frame_number=0;frame_number<72;frame_number++){
        unsigned stage=frame_number%3,group=frame_number/3;
        if(stage==0){
            gb.hram_io[IO_LCDC]=(uint8_t)(LCDC_ENABLE|LCDC_BG_ENABLE|((group&2)?LCDC_TILE_SELECT:0));
            __gb_write(&gb,0x8000+group*2,(uint8_t)random_value());
            __gb_write(&gb,0x9000+group*2,(uint8_t)random_value());
        }
        if(stage==1&&(group&1))__gb_write(&gb,0x9814+group%12,(uint8_t)random_value());
        gb.hram_io[IO_SCX]=stage==2?(uint8_t)(1+11*group):0;
        for(line=0;line<144;line++){gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);}
        printf("scroll %u %08x\n",frame_number,game_image_digest());
    }
    /* Change sprite inputs during rendering, then return to the prior mode
     * so the ordinary path cannot reuse commands from an older line. */
    for(i=0;i<160;i++)__gb_write(&gb,0xfe00+i,0);
    for(frame_number=0;frame_number<24;frame_number++){
        uint8_t lcdc=LCDC_ENABLE|LCDC_TILE_SELECT|LCDC_BG_ENABLE|LCDC_OBJ_ENABLE;
        __gb_write(&gb,0xff40,lcdc);
        __gb_write(&gb,0xfe00,32);__gb_write(&gb,0xfe01,40);
        __gb_write(&gb,0xff48,0xe4);
        for(line=0;line<144;line++){
            if(line==20)__gb_write(&gb,0xfe01,(uint8_t)(55+frame_number%3));
            if(line==22)__gb_write(&gb,0x800c,(uint8_t)(0x80>>frame_number%4));
            if(line==23)__gb_write(&gb,0xff48,0x1b);
            if(line==24)__gb_write(&gb,0xff40,lcdc|LCDC_OBJ_SIZE);
            if(line==25)__gb_write(&gb,0xff40,(lcdc|LCDC_OBJ_SIZE)&~LCDC_OBJ_ENABLE);
            if(line==26)__gb_write(&gb,0xff40,lcdc|LCDC_OBJ_SIZE);
            if(line==28)__gb_write(&gb,0xfe00,42);
            gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);
        }
        printf("sprites %u %08x\n",frame_number,game_image_digest());
    }
    /* Solid palettes can reuse the previous background through scroll and
     * map changes, but the pixels must be filled again after invalidation. */
    static const uint8_t window_positions[]={0,6,7,8,9,16,166,167};
#ifdef GB_IDLE_VIDEO_PRIME
    PackedIdleVideo idle_video={0};
    unsigned primed=0;
    __gb_write(&gb,0xff47,0xe4);
    for(unsigned i=0;i<16;i++)packed_idle_video_prepare(&idle_video,&gb);
    __gb_write(&gb,0xff47,0x90);
    packed_palette(&gb);
    packed_idle_video_prepare(&idle_video,&gb);
#endif
    for(unsigned shade=0;shade<4;shade++)
        for(unsigned position=0;position<sizeof(window_positions);position++)
            for(unsigned pass=0;pass<3;pass++){
                gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_WINDOW_ENABLE|LCDC_OBJ_ENABLE|LCDC_TILE_SELECT;
                if(!(position&1))gb.hram_io[IO_LCDC]|=LCDC_BG_ENABLE;
                gb.hram_io[IO_WX]=window_positions[position];gb.display.WY=3;gb.display.window_clear=0;
                gb.hram_io[IO_SCX]=(uint8_t)(21+position*7+pass*17);gb.hram_io[IO_SCY]=0;
                __gb_write(&gb,0xff47,pass==2?0xe4:(uint8_t)(shade*0x55u));
                __gb_write(&gb,0x9800+position,(uint8_t)(0x11+shade*5+pass));
                if(pass==1){
                    memset(render_frame,0x5a,sizeof(render_frame));
#ifdef PEANUT_GB_PACKED_LCD
                    gb9288_invalidate_video_cache();
#endif
                }
#ifdef GB_IDLE_VIDEO_PRIME
                uint32_t before=state_digest(),image=game_image_digest();
                packed_idle_video_prepare(&idle_video,&gb);
                if(!shade&&!position&&!pass&&packed_palette_key!=0xe4)return 4;
                for(unsigned row=0;row<17+position;row++){
                    unsigned result=packed_idle_video_row(&idle_video,&gb);
                    if(result==PACKED_IDLE_DONE)break;
                    primed+=result==PACKED_IDLE_PREPARED;
                }
                if(state_digest()!=before||game_image_digest()!=image)return 2;
#endif
#ifdef GB_ENABLE_LY_PACKED_RANGE
                gb9288_packed_draw_range(&gb,0,144);
#else
                for(line=0;line<144;line++){gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);}
#endif
                printf("palette %u %u %u %08x %u\n",shade,position,pass,game_image_digest(),gb.display.window_clear);
            }
#ifdef GB_IDLE_VIDEO_PRIME
    if(!primed)return 3;
#endif
    /* A full-width window may start inside a range, and later ranges must
     * continue its row counter while observing intervening tile changes. */
    static const uint8_t window_starts[]={0,3,71,143};
    for(frame_number=0;frame_number<32;frame_number++){
        unsigned map=frame_number&1,mode=(frame_number>>1)&1;
        uint16_t map_base=(uint16_t)(0x9800+map*1024);
        gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE|LCDC_OBJ_ENABLE|
            (map?LCDC_WINDOW_MAP:LCDC_BG_MAP)|(mode?LCDC_TILE_SELECT:0);
        gb.hram_io[IO_WX]=7;
        gb.display.WY=window_starts[(frame_number>>2)&3];
        gb.display.window_clear=(frame_number&16)?248:0;
        gb.hram_io[IO_SCX]=(uint8_t)(frame_number*7);
        gb.hram_io[IO_SCY]=(uint8_t)(frame_number*11);
        __gb_write(&gb,0xff47,0xe4);
        draw_band_span(0,74);
        for(i=0;i<4;i++)__gb_write(&gb,map_base+(gb.display.window_clear>>3)*32+i,(uint8_t)random_value());
        __gb_write(&gb,mode?0x8000:0x9000,(uint8_t)random_value());
        draw_band_span(74,98);
        draw_band_span(98,144);
        printf("full-window %u %08x %u\n",frame_number,game_image_digest(),gb.display.window_clear);
    }
    /* Keep a shifted window steady, then change one map row, a sprite and
     * part of a cached band between otherwise identical sweeps. */
    for(unsigned pass=0;pass<6;pass++){
        unsigned display=LCDC_ENABLE|LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE|LCDC_OBJ_ENABLE|LCDC_TILE_SELECT;
        gb.hram_io[IO_LCDC]=(uint8_t)display;
        gb.hram_io[IO_WX]=7;gb.display.WY=3;gb.display.window_clear=251;
        gb.hram_io[IO_SCX]=20;gb.hram_io[IO_SCY]=21;
        __gb_write(&gb,0xff47,0xe4);
        if(pass==2)__gb_write(&gb,0x9809,(uint8_t)(gb.vram[0x1809]^1));
        if(pass==3){
            __gb_write(&gb,0xfe00,72);
            __gb_write(&gb,0xfe01,24);
        }
        if(pass==4){
            draw_band_span(0,51);
            gb.hram_io[IO_LCDC]=(uint8_t)(display&~LCDC_WINDOW_ENABLE);
            draw_band_span(51,54);
            gb.hram_io[IO_LCDC]=(uint8_t)display;
            draw_band_span(54,144);
        }else draw_band_span(0,144);
        printf("reused-window %u %08x %u\n",pass,game_image_digest(),gb.display.window_clear);
    }
    /* Revisit uniform map rows through both tile addressing modes, then
     * replace a tile or add detail within the tile itself. */
    for(unsigned mode=0;mode<2;mode++)for(unsigned map=0;map<2;map++)
        for(unsigned shade=0;shade<4;shade++)for(unsigned pass=0;pass<3;pass++){
            unsigned tile=0xa5,base=(mode?VRAM_TILES_1:VRAM_TILES_2)+(tile^(mode?0:128))*16;
            unsigned map_address=0x9800+map*1024;
            gb.hram_io[IO_LCDC]=(uint8_t)(LCDC_ENABLE|LCDC_BG_ENABLE|LCDC_OBJ_ENABLE|
                (mode?LCDC_TILE_SELECT:0)|(map?LCDC_BG_MAP:0));
            gb.hram_io[IO_SCX]=(uint8_t)(21+shade*7+pass*17);
            gb.hram_io[IO_SCY]=(uint8_t)(249+mode*4+pass);
            gb.display.window_clear=0;
            __gb_write(&gb,0xff47,(uint8_t)(0xe4^(shade*0x33)));
            for(i=0;i<1024;i++)__gb_write(&gb,map_address+i,(uint8_t)(tile^(pass==2&&(i&31)==18)));
            for(i=0;i<8;i++){
                unsigned color=(shade+i)&3;
                uint8_t low=(color&1)?0xff:0,high=(color&2)?0xff:0;
                if(pass==1&&(i&1))low^=0x5a;
                __gb_write(&gb,0x8000+base+i*2,low);
                __gb_write(&gb,0x8001+base+i*2,high);
            }
#ifdef GB_ENABLE_LY_PACKED_RANGE
            gb9288_packed_draw_range(&gb,0,48);
            gb9288_packed_draw_range(&gb,48,144);
#else
            for(line=0;line<144;line++){gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);}
#endif
            printf("solid-tile %u %u %u %u %08x\n",mode,map,shade,pass,game_image_digest());
        }
    /* Use the same animated tile in the visible portion and near the wrap.
     * Vary the view so both the cached prefix and shifted rows are exercised. */
    static const unsigned scroll[]={0,0,0,2,2,2,250,250,0,0,2,250};
    for(i=0;i<160;i++)__gb_write(&gb,0xfe00+i,0);
    __gb_write(&gb,0xfe00,80);
    __gb_write(&gb,0xfe02,0x90);
    __gb_write(&gb,0xff48,0xe4);
    for(unsigned mode=0;mode<2;mode++)for(unsigned map=0;map<2;map++){
        unsigned address=0x9800+map*1024,base=mode?VRAM_TILES_1:VRAM_TILES_2,invert=mode?0:128;
        const uint8_t tiles[]={0x90,0x91,0x92};
        gb.hram_io[IO_LCDC]=(uint8_t)(LCDC_ENABLE|LCDC_BG_ENABLE|LCDC_OBJ_ENABLE|
                (mode?LCDC_TILE_SELECT:0)|(map?LCDC_BG_MAP:0));
        gb.hram_io[IO_SCY]=4;
        __gb_write(&gb,0xff47,0xe4);
        for(i=0;i<1024;i++){
            unsigned col=i&31,tile=col%11==0?0:col>=20?2:1;
            __gb_write(&gb,address+i,tiles[tile]);
        }
        for(unsigned pass=0;pass<sizeof(scroll)/sizeof(scroll[0]);pass++){
            gb.hram_io[IO_SCX]=(uint8_t)scroll[pass];
            __gb_write(&gb,0xfe01,(uint8_t)(40+(pass&1)*13));
            if(pass==7||pass==9)__gb_write(&gb,address,tiles[pass==7?1:0]);
            if(pass==8)__gb_write(&gb,0xff47,0x1b);
            if(pass){
                unsigned changed=pass==2||pass==10?2:0;
                unsigned tile_address=0x8000+base+(tiles[changed]^invert)*16;
                for(i=0;i<16;i++)__gb_write(&gb,tile_address+i,(uint8_t)random_value());
                if(pass==5)__gb_write(&gb,0x8000+base+(tiles[1]^invert)*16,0x5e);
            }
#ifdef GB_ENABLE_LY_PACKED_RANGE
            gb9288_packed_draw_range(&gb,0,72);
            gb9288_packed_draw_range(&gb,72,144);
#else
            for(line=0;line<144;line++){gb.hram_io[IO_LY]=(uint8_t)line;__gb_draw_line(&gb);}
#endif
            printf("tile-edits %u %u %u %08x\n",mode,map,pass,game_image_digest());
        }
    }
    /* Warm complete tile rows, then replace just one cached scanline with
     * another palette. The next sweep must recover that row on a cache hit
     * for the surrounding rows. Also revisit the band across the map seam. */
    for(unsigned mode=0;mode<2;mode++)for(unsigned map=0;map<2;map++){
        gb.hram_io[IO_LCDC]=(uint8_t)(LCDC_ENABLE|LCDC_BG_ENABLE|
            (mode?LCDC_TILE_SELECT:0)|(map?LCDC_BG_MAP:0));
        __gb_write(&gb,0xff47,0xe4);
        for(unsigned pass=0;pass<4;pass++){
            gb.hram_io[IO_SCX]=(uint8_t)(112+pass*16);
            gb.hram_io[IO_SCY]=(uint8_t)(pass==3?249:0);
            if(pass==1){
                draw_band_span(0,42);
                __gb_write(&gb,0xff47,0x1b);
                draw_band_span(42,43);
                __gb_write(&gb,0xff47,0xe4);
                draw_band_span(43,144);
            }else{
                if(pass==3)__gb_write(&gb,0x9807+1024*map,0x90);
                draw_band_span(0,144);
            }
            printf("world-bands %u %u %u %08x\n",mode,map,pass,game_image_digest());
        }
    }
    /* Keep the viewport static while changing a narrow window and its objects. */
    for(unsigned columns=1;columns<=8;columns++){
        gb.hram_io[IO_LCDC]=LCDC_ENABLE|LCDC_BG_ENABLE|LCDC_WINDOW_ENABLE|
            LCDC_WINDOW_MAP|LCDC_OBJ_ENABLE|LCDC_OBJ_SIZE|((columns&1)?LCDC_TILE_SELECT:0);
        gb.hram_io[IO_SCX]=16;gb.hram_io[IO_SCY]=250;
        gb.hram_io[IO_WX]=(uint8_t)(167-8*columns);gb.display.WY=3;
        __gb_write(&gb,0xff47,0xe4);
        for(unsigned object=0;object<8;object++){
            __gb_write(&gb,0xfe00+object*4,39+object);
            __gb_write(&gb,0xfe01+object*4,108+object*5);
            __gb_write(&gb,0xfe02+object*4,0x20+object*2);
            __gb_write(&gb,0xfe03+object*4,(uint8_t)(object<<4));
        }
        for(unsigned pass=0;pass<4;pass++){
            gb.display.window_clear=0;
            if(pass==1)__gb_write(&gb,0xfe01,117);
            if(pass==3)__gb_write(&gb,0xff47,0x1b);
            draw_band_span(0,35);
            if(pass==2){
                __gb_write(&gb,0x820f,0xa5);
                __gb_write(&gb,0x9c80+columns-1,0x20);
                __gb_write(&gb,0xff49,0x39);
            }
            draw_band_span(35,144);
            printf("window-bands %u %u %08x %u\n",columns,pass,game_image_digest(),gb.display.window_clear);
        }
    }
    emulator_close();return 0;
}
