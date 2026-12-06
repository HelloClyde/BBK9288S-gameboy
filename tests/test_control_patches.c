#define GB_HOST 1
#define GB_ENABLE_TWO_BIT_GAME 1
#define GB_ENABLE_NEUTRAL_CONTROLS_CACHE 1
#include "../src/emulator.h"
#include "../src/ui.h"
#include <assert.h>

enum { PANEL_BYTES=(240-GB_VIDEO_GAME_LINES)*GB_VIDEO_GAME_PITCH };
static uint8_t reference[256][PANEL_BYTES];
static gb_video_word_t guarded[PANEL_BYTES/sizeof(gb_video_word_t)+2];

int main(void){
    gb_video_word_t *panel=guarded+1;
    guarded[0]=0x01234567;
    guarded[sizeof(guarded)/sizeof(*guarded)-1]=0x89abcdef;
    prepare_game_controls();
    for(unsigned mask=0;mask<256;mask++){
        render_controls_for_mask((uint8_t)mask);
        copy_control_shades(reference[mask],0,GB_VIDEO_GAME_LINES,GB_VIDEO_GAME_PITCH,240-GB_VIDEO_GAME_LINES);
        memset(panel,0xff,PANEL_BYTES);
        copy_game_controls((uint8_t *)panel,0,(uint8_t)mask,1);
        assert(!memcmp(panel,reference[mask],PANEL_BYTES));
    }
    for(unsigned before=0;before<256;before++)for(unsigned after=0;after<256;after++){
        memcpy(panel,reference[before],PANEL_BYTES);
        copy_game_controls((uint8_t *)panel,(uint8_t)before,(uint8_t)after,0);
        assert(!memcmp(panel,reference[after],PANEL_BYTES));
    }
    assert(guarded[0]==0x01234567&&guarded[sizeof(guarded)/sizeof(*guarded)-1]==0x89abcdef);
    puts("PASS: 256 full control panels and 65536 incremental input transitions match full rendering");
    return 0;
}
