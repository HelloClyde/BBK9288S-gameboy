/* Cross-build trace: strip host pointers, retain complete emulated state. */
#define GB_HOST 1
#ifndef EMULATOR_HEADER
#define EMULATOR_HEADER "../src/emulator.h"
#endif
#include EMULATOR_HEADER
#include <assert.h>

static uint32_t hash_bytes(uint32_t h,const void *p,unsigned n){
    const uint8_t *b=p;while(n--){h^=*b++;h*=16777619u;}return h;
}
#include "state_digest.h"
#include "input_sequence.h"
int main(int argc,char **argv){
    unsigned i,n=argc>2?(unsigned)strtoul(argv[2],NULL,10):2400;
    assert(argc>=2&&emulator_open(argv[1]));
    for(i=0;i<n;i++){
        int result;do{result=emulator_slice(input(i),512);if(result<0){fprintf(stderr,"frame=%u steps=%u pc=%04x fault=%d\n",i,frame_steps,gb.cpu_reg.pc.reg,core_fault);return 3;}}while(!result);
        printf("%u %08x %08x %u\n",i,state_digest(),hash_bytes(2166136261u,complete_frame,sizeof(complete_frame)),rendered_frame_count);
    }
    emulator_close();return 0;
}
