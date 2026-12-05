#define GB_HOST 1
#include "../src/emulator.h"
#include <assert.h>
static uint32_t rng=0x9288;
static unsigned random_value(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static int order(const void *a,const void *b){return compare_sprites((const struct sprite_data *)a,(const struct sprite_data *)b);}
int main(void){
    unsigned test,line,s;assert(emulator_open(NULL));
    for(test=0;test<1008;test++){
        unsigned change=test&3u,tall=test<1000?(test&1u):(test&4u);
        unsigned height=tall?16:8;
        gb.hram_io[IO_LCDC]=(uint8_t)(height==16?LCDC_OBJ_SIZE:0);
        if(test<1000||change==0){
            for(s=0;s<160;s++)gb.oam[s]=(uint8_t)random_value();
            if(test>=1000)for(s=0;s<40;s++)gb.oam[4*s+1]&=127;
        }else{
            for(s=0;s<40;s++){
                uint8_t *object=gb.oam+4*s;
                if(change==1)object[1]+=2; /* Same membership and order. */
                else if(change==2){object[2]^=1;object[3]^=OBJ_FLIP_Y;}
                else object[1]=(uint8_t)(255-object[1]); /* Reorder, including ties. */
            }
        }
        gb9288_oam_changed();
        for(line=0;line<144;line++){
            struct sprite_data expected[40];uint8_t count;unsigned n=0,i;
            const uint8_t *actual;
            for(s=0;s<40;s++){
                int y=gb.oam[s*4];if((int)line<y-16||(int)line>=y-16+(int)height)continue;
                expected[n].sprite_number=(uint8_t)s;expected[n++].x=gb.oam[s*4+1];
            }
            qsort(expected,n,sizeof(expected[0]),order);if(n>10)n=10;
            gb.hram_io[IO_LY]=(uint8_t)line;actual=gb9288_packed_sprites(&gb,&count);
            assert(count==n);for(i=0;i<n;i++)assert(actual[i]==expected[i].sprite_number);
        }
        /* A repeated DMA with identical OAM must retain correct cached lists. */
        gb9288_oam_changed();
    }
    emulator_close();puts("PASS: 145152 sprite-cache rows equal independent visibility/sort reference, translations, priority changes and both heights");return 0;
}
