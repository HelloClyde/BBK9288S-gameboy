#include "ui_font.h"
enum { UI_HOME,UI_PLAY,UI_MENU,UI_HELP };
static int ui_mode,selection,quit_requested,paint_pending;
static uint8_t key_pressed,touch_pressed,physical_pressed;
static const char *notice;

static uint8_t game_controls(void){return key_pressed|touch_pressed|physical_pressed;}

typedef enum { MENU_RESUME, MENU_PICK_ROM, MENU_SAVE_SNAPSHOT, MENU_LOAD_SNAPSHOT, MENU_SOUND, MENU_HELP, MENU_EXIT } MenuAction;
typedef struct { const char *label; MenuAction action; } MenuItem;
typedef struct { const MenuItem *items; int count; } Menu;

enum { MENU_LEFT=8, MENU_WIDTH=144, MENU_TOP=26,
#ifdef GB_ENABLE_AUDIO
    MENU_ROW_HEIGHT=16
#else
    MENU_ROW_HEIGHT=19
#endif
};

static const MenuItem playing_menu[]={
    {"继续游戏",MENU_RESUME}, {"选择 ROM",MENU_PICK_ROM},
    {"保存快照",MENU_SAVE_SNAPSHOT}, {"恢复快照",MENU_LOAD_SNAPSHOT},
#ifdef GB_ENABLE_AUDIO
    {"声音：关",MENU_SOUND},
#endif
    {"操作说明",MENU_HELP}, {"退出游戏",MENU_EXIT}
};
static const MenuItem empty_menu[]={
    {"选择 ROM",MENU_PICK_ROM},
#ifdef GB_ENABLE_AUDIO
    {"声音：关",MENU_SOUND},
#endif
    {"操作说明",MENU_HELP},
    {"返回界面",MENU_RESUME}, {"退出",MENU_EXIT}
};

static Menu current_menu(void){
    if(loaded)return (Menu){playing_menu,sizeof(playing_menu)/sizeof(playing_menu[0])};
    return (Menu){empty_menu,sizeof(empty_menu)/sizeof(empty_menu[0])};
}
static void pixel(int x,int y,unsigned shade){
    uint8_t *p;unsigned shift;if((unsigned)x>=160||(unsigned)y>=240)return;
    p=frame+y*80+x/2;shift=(x&1)?0:4;*p=(uint8_t)((*p&~(15u<<shift))|(shade<<shift));
}
static void horizontal_span(int x,int right,int y,unsigned shade){
    if((unsigned)y>=240)return;
    if(x<0)x=0;
    if(right>160)right=160;
    if(x>=right)return;
    uint8_t *row=frame+y*GB_VIDEO_PITCH;
    if(x&1){
        row[x/2]=(uint8_t)((row[x/2]&0xf0)|shade);
        x++;
    }
    if(right&1){
        right--;
        row[right/2]=(uint8_t)((row[right/2]&15)|(shade<<4));
    }
    if(right>x)memset(row+x/2,shade|(shade<<4),(right-x)/2);
}

static void rectangle(int x,int y,int w,int h,unsigned shade){
    for(int row=y;row<y+h;row++)horizontal_span(x,x+w,row,shade);
}
static void border(int x,int y,int w,int h,unsigned c){rectangle(x,y,w,1,c);rectangle(x,y+h-1,w,1,c);rectangle(x,y,1,h,c);rectangle(x+w-1,y,1,h,c);}
static void circle(int cx,int cy,int radius,unsigned shade){
    int extent=radius,squared=radius*radius;
    for(int row=0;row<=radius;row++){
        while(extent*extent+row*row>squared)extent--;
        horizontal_span(cx-extent,cx+extent+1,cy+row,shade);
        if(row)horizontal_span(cx-extent,cx+extent+1,cy-row,shade);
    }
}
static void rounded(int x,int y,int w,int h,int r,unsigned shade){
    int extent=0,squared=r*r;
    for(int row=0;row<r;row++){
        int dy=r-row;
        while((extent+1)*(extent+1)+dy*dy<=squared)extent++;
        int inset=r-extent;
        horizontal_span(x+inset,x+w-inset,y+row,shade);
        horizontal_span(x+inset,x+w-inset,y+h-1-row,shade);
    }
    rectangle(x,y+r,w,h-2*r,shade);
}
static void glyph(int x,int y,unsigned code,unsigned shade){
    unsigned lo=0,hi=sizeof(font_codes)/sizeof(font_codes[0]),i,row,col;
    while(lo<hi){i=(lo+hi)/2;if(font_codes[i]<code)lo=i+1;else hi=i;}
    i=lo;if(i<sizeof(font_codes)/sizeof(font_codes[0])&&font_codes[i]==code)
        for(row=0;row<12;row++)for(col=0;col<12;col++)if(font_rows[i][row]&(1u<<(11-col)))pixel(x+(int)col,y+(int)row,shade);
}
static void text(int x,int y,const char *s,unsigned shade){
    unsigned code,c;int start=x;
    while(*s){c=(uint8_t)*s++;code=c;
        if(c>=0xe0 && *s && s[1]){code=(c&15)<<12;code|=((uint8_t)*s++&63)<<6;code|=(uint8_t)*s++&63;}
        else if(c>=0xc0&&*s){code=(c&31)<<6;code|=(uint8_t)*s++&63;}
        if(code=='\n'){x=start;y+=16;continue;}
        glyph(x,y,code,shade);
        x+=code<128?6:12;
    }
}
static void text_gbk(int x,int y,const char *s,unsigned shade){
    unsigned a,b,code;
    while(*s&&x<150){a=(uint8_t)*s++;code=a;
        if(a>=0xa1&&a<=0xf7&&*s){b=(uint8_t)*s++;code=(b>=0xa1&&b<=0xfe)?gbk_unicode[(a-0xa1)*94+b-0xa1]:'?';if(!code)code='?';}
        else if(a>=128){if(*s)s++;code='?';}
        if(x+(code<128?6:12)>154)break;glyph(x,y,code,shade);x+=code<128?6:12;
    }
}
static void button(int x,int y,int w,int h,const char *s){border(x,y,w,h,5);text(x+4,y+(h-12)/2,s,0);}
static void arrow(int cx,int cy,int direction,unsigned shade){
    int row,col,x,y;
    for(row=0;row<4;row++)for(col=-row;col<=row;col++){
        if(direction==0){x=cx+col;y=cy+row-2;}
        else if(direction==1){x=cx+col;y=cy-row+2;}
        else if(direction==2){x=cx+row-2;y=cy+col;}
        else{x=cx-row+2;y=cy+col;}
        pixel(x,y,shade);
    }
}
static void action_button(int cx,int cy,const char *label,int down,int dark){
    static const unsigned char a[7]={14,17,17,31,17,17,17},b[7]={30,17,17,30,17,17,30};
    const unsigned char *rows=*label=='A'?a:b;int x,y,offset=down?1:0;
    circle(cx,cy+2,15,6);circle(cx,cy,15,3);
    circle(cx,cy-1+offset,13,down?5:15);circle(cx,cy+1+offset,12,down?5:(dark?10:13));
    for(y=0;y<7;y++)for(x=0;x<5;x++)if(rows[y]&(16>>x))rectangle(cx-5+x*2,cy-7+y*2+offset,2,2,down?15:0);
}
static void small_button(int x,int y,int w,const char *label,int down){
    rounded(x,y+2,w,13,5,7);rounded(x,y,w,13,5,down?5:11);
    if(!down)rectangle(x+6,y,w-12,1,15);
    text(x+(w-(int)str_length(label)*6)/2,y+1,label,down?15:0);
}
static void render_controls_for_mask(uint8_t pressed){
    /* A quiet molded panel below the untouched 160x144 GB image. */
    memset(frame+144*80,0xdd,96*80);
    rectangle(0,144,160,1,3);rectangle(0,145,160,1,15);
    text(9,150,"GAME BOY",5);
    rounded(133,149,20,17,4,8);rounded(133,148,20,17,4,15);
    rectangle(138,152,10,1,4);rectangle(138,156,10,1,4);rectangle(138,160,10,1,4);
    /* Cross-shaped pad, with a recessed centre and separate arm feedback. */
    rounded(26,173,20,52,3,6);rounded(10,189,52,20,3,6);
    rounded(25,171,20,52,3,3);rounded(9,187,52,20,3,3);
    rectangle(27,172,16,49,12);rectangle(10,189,49,15,12);
    rectangle(28,173,14,1,15);rectangle(11,189,14,1,15);rectangle(45,189,14,1,15);
    if(pressed&JOYPAD_UP)rectangle(27,173,16,15,5);
    if(pressed&JOYPAD_DOWN)rectangle(27,205,16,16,5);
    if(pressed&JOYPAD_LEFT)rectangle(11,189,16,15,5);
    if(pressed&JOYPAD_RIGHT)rectangle(43,189,16,15,5);
    rectangle(27,189,16,15,10);circle(35,196,3,8);circle(35,195,2,12);
    arrow(35,180,0,(pressed&JOYPAD_UP)?15:2);arrow(35,213,1,(pressed&JOYPAD_DOWN)?15:2);
    arrow(18,196,2,(pressed&JOYPAD_LEFT)?15:2);arrow(52,196,3,(pressed&JOYPAD_RIGHT)?15:2);
    /* A sits above B, like a compact handheld console. */
    action_button(134,185,"A",(pressed&JOYPAD_A)!=0,0);
    action_button(98,202,"B",(pressed&JOYPAD_B)!=0,1);
    small_button(65,224,41,"SELECT",(pressed&JOYPAD_SELECT)!=0);
    small_button(113,224,40,"START",(pressed&JOYPAD_START)!=0);
}
static void render_controls(void){render_controls_for_mask(game_controls());}
#ifdef GB_ENABLE_TWO_BIT_GAME
static void copy_control_shades(volatile uint8_t *out,unsigned x,unsigned y,unsigned width,unsigned rows){
    /* Dither the interface shades only. The game already uses four levels. */
    static const uint8_t bias[2][2]={{0,3},{4,1}};
    static uint8_t pairs[2][256];
    static int ready;
    if(!ready){
        for(unsigned y=0;y<2;y++)for(unsigned i=0;i<256;i++){
            unsigned left=((i>>4)+bias[y][0])/5,right=((i&15)+bias[y][1])/5;
            pairs[y][i]=(uint8_t)((left<<2)|right);
        }
        ready=1;
    }
    for(unsigned row=0;row<rows;row++,y++){
        const uint8_t *map=pairs[y&1];
        const uint8_t *source=frame+y*GB_VIDEO_PITCH+x*2;
        for(unsigned column=0;column<width;column++){
            unsigned left=map[*source++],right=map[*source++];
            *out++=(uint8_t)((left<<4)|right);
        }
    }
}
#ifndef GB_ENABLE_NEUTRAL_CONTROLS_CACHE
static void copy_four_gray_controls(volatile uint8_t *out){
    copy_control_shades(out,0,GB_VIDEO_GAME_LINES,GB_VIDEO_GAME_PITCH,240-GB_VIDEO_GAME_LINES);
}
#endif
#ifdef GB_ENABLE_NEUTRAL_CONTROLS_CACHE
#define GB_NEUTRAL_CONTROLS_CACHE 1
typedef struct {uint8_t key,x,y,width,rows;} ControlRegion;
/* Bounds in 2-bit bytes and absolute screen rows. The pressed artwork of
 * each control fits in its own region, including adjacent packed pixels. */
static const ControlRegion control_regions[]={
    {JOYPAD_UP,6,173,5,15}, {JOYPAD_DOWN,6,205,5,16},
    {JOYPAD_LEFT,2,189,5,15}, {JOYPAD_RIGHT,10,189,5,15},
    {JOYPAD_A,29,170,9,33}, {JOYPAD_B,20,187,9,33},
    {JOYPAD_SELECT,16,224,11,15}, {JOYPAD_START,28,224,11,15}
};
enum { CONTROL_REGIONS=sizeof(control_regions)/sizeof(control_regions[0]),CONTROL_REGION_BYTES=9*33 };
static gb_video_word_t neutral_controls[(GB_VIDEO_FRAME_BYTES-GB_VIDEO_GAME_UI_BYTES)/8];
static uint8_t pressed_controls[CONTROL_REGIONS][CONTROL_REGION_BYTES];

static void prepare_game_controls(void){
    render_controls_for_mask(0);
    copy_control_shades((volatile uint8_t *)neutral_controls,0,GB_VIDEO_GAME_LINES,GB_VIDEO_GAME_PITCH,
                        240-GB_VIDEO_GAME_LINES);
    for(unsigned i=0;i<CONTROL_REGIONS;i++){
        const ControlRegion *region=control_regions+i;
        render_controls_for_mask(region->key);
        copy_control_shades(pressed_controls[i],region->x,region->y,region->width,region->rows);
    }
}

static void copy_game_controls(volatile uint8_t *out,uint8_t before,uint8_t pressed,int repaint){
    uint8_t changed=before^pressed;
    if(repaint){
        gb_copy_video_words((volatile gb_video_word_t *)out,neutral_controls,sizeof(neutral_controls)/sizeof(*neutral_controls));
        changed=pressed;
    }
    for(unsigned i=0;i<CONTROL_REGIONS&&changed;i++){
        const ControlRegion *region=control_regions+i;
        if(!(changed&region->key))continue;
        changed^=region->key;
        unsigned offset=(region->y-GB_VIDEO_GAME_LINES)*GB_VIDEO_GAME_PITCH+region->x;
        unsigned down=pressed&region->key;
        const uint8_t *source=down?pressed_controls[i]:(const uint8_t *)neutral_controls+offset;
        unsigned source_pitch=down?region->width:GB_VIDEO_GAME_PITCH;
        volatile uint8_t *dest=out+offset;
        for(unsigned row=0;row<region->rows;row++,dest+=GB_VIDEO_GAME_PITCH,source+=source_pitch)
            for(unsigned x=0;x<region->width;x++)dest[x]=source[x];
    }
}
#endif
#endif
static void render_ui(void){
    if(ui_mode==UI_PLAY){render_controls();return;}
    if(ui_mode==UI_HELP){
        memset(frame,255,sizeof(frame));
        text(12,10,"操作说明",0);rectangle(8,29,144,1,5);
        text(8,42,"机身方向键移动\n确定键对应 A\n退出键对应 B\n\n方向和 A / B 也可触屏\n底部是 START / SELECT\n手柄右上角三横线打开菜单\n\n快照记录当前画面和进度\n退出游戏时写入存档\n"
#ifdef GB_ENABLE_AUDIO
            "菜单可开关声音"
#else
            "支持黑白 GB，无声音"
#endif
            ,0);
        button(8,216,144,20,"返回菜单");return;
    }

    memset(frame,255,GB_VIDEO_GAME_UI_BYTES);
    if(ui_mode==UI_HOME){
        rounded(36,58,88,31,6,9);
        rounded(36,56,88,31,6,12);
        rectangle(44,56,72,1,14);
        text(56,65,"选择 ROM",0);
        if(notice)text(4,127,notice,0);
    }else{
        Menu menu=current_menu();
        if(notice)text(4,8,notice,0);
        else text(15,8,loaded?rom_title:"菜单",0);
        rectangle(MENU_LEFT,22,MENU_WIDTH,1,9);
        for(int i=0;i<menu.count;i++){
            int y=MENU_TOP+i*MENU_ROW_HEIGHT;
            if(i==selection)rounded(MENU_LEFT,y,MENU_WIDTH,MENU_ROW_HEIGHT-2,3,3);
            const char *label=menu.items[i].label;
#ifdef GB_ENABLE_AUDIO
            if(menu.items[i].action==MENU_SOUND&&sound_enabled)label="声音：开";
#endif
            text(15,y+2,label,i==selection?15:0);
        }
    }
    render_controls();
}
static void pause_game(void){
    emulator_sync_draw();
#ifdef GB_ENABLE_AUDIO
    gb_audio_suspend();
#endif
    ui_mode=UI_MENU;selection=0;key_pressed=touch_pressed=physical_pressed=0;paint_pending=1;
}
static uint8_t touch_key(int x,int y){
    if(y>=170&&y<188&&x>=24&&x<47)return JOYPAD_UP;
    if(y>=188&&y<207&&x>=6&&x<27)return JOYPAD_LEFT;
    if(y>=188&&y<207&&x>=43&&x<65)return JOYPAD_RIGHT;
    if(y>=205&&y<224&&x>=24&&x<47)return JOYPAD_DOWN;
    if((x-98)*(x-98)+(y-202)*(y-202)<=18*18)return JOYPAD_B;
    if((x-134)*(x-134)+(y-185)*(y-185)<=18*18)return JOYPAD_A;
    if(y>=222&&y<240&&x>=64&&x<108)return JOYPAD_SELECT;
    if(y>=222&&y<240&&x>=111&&x<157)return JOYPAD_START;
    return 0;
}
