#define GB_HOST 1
#include "../src/emulator.h"
#include "../tools/checkpoint.h"
#include <assert.h>
int main(int argc,char **argv){
    unsigned n,i;FILE *f;uint32_t values[42];assert(argc==4&&emulator_open(argv[1]));
    f=fopen(argv[2],"rb");assert(f&&checkpoint_read(f));assert(!fclose(f));
    f=fopen(argv[3],"wb");assert(f);
    for(n=0;n<2048;n++){
        i=0;assert(emulator_slice(0,1)>=0);
#define GB_TRACE_VALUE(field) values[i++]=(uint32_t)gb.field;
        GB_CP_FIELDS(GB_TRACE_VALUE)
#undef GB_TRACE_VALUE
        values[i++]=gb.hram_io[IO_DIV];values[i++]=gb.hram_io[IO_LY];values[i++]=gb.hram_io[IO_STAT];
        values[i++]=gb.hram_io[IO_IF];values[i++]=gb.hram_io[IO_IE];values[i++]=gb.hram_io[IO_LCDC];
        values[i++]=gb.hram_io[IO_TIMA];values[i++]=gb.timer_pending;values[i++]=gb.timer_next;
        assert(i==42&&fwrite(values,1,sizeof(values),f)==sizeof(values));
    }
    assert(!fclose(f));emulator_close();return 0;
}
