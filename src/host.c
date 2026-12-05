/* Headless desktop runner for diagnostics; does not emulate the 9288S firmware. */
#define GB_HOST 1
#include "emulator.h"
#include "ui.h"
#include <stdlib.h>
int main(int argc,char **argv){
    unsigned i,n=argc>2?(unsigned)atoi(argv[2]):120;FILE *f;const char *path=argc>1?argv[1]:NULL;
    if(!emulator_open(path)){fprintf(stderr,"open: %s\n",emu_error);return 1;}
    for(i=0;i<n;i++)if(!emulator_frame(0)){fprintf(stderr,"frame: %s\n",emu_error);return 1;}
    ui_mode=UI_PLAY;render_ui();f=fopen("build/host.ppm","wb");if(!f)return 1;
    fprintf(f,"P6\n160 240\n255\n");
    for(i=0;i<160*240;i++){unsigned char c=(unsigned char)(((frame[i/2]>>((i&1)?0:4))&15)*17);fputc(c,f);fputc(c,f);fputc(c,f);}fclose(f);
    printf("%s: %u frames, %u ROM cache misses, %u bytes cart RAM\n",rom_title,frame_count,cache_misses,ram_size);
    if(!emulator_save()){fprintf(stderr,"save: %s\n",emu_error);return 1;}
    emulator_close();return 0;
}
