#define GB_HOST 1
#define GB_PROFILE_SUPERS 1
#include "../src/emulator.h"
#include "../tests/input_sequence.h"
#include <assert.h>
int main(int argc,char **argv){
    unsigned i;FILE *f;assert(argc==3&&emulator_open(argv[1]));
    for(i=0;i<20000;i++)assert(emulator_frame(input(i)));
    f=fopen(argv[2],"wb");assert(f);
    assert(fwrite(gb_pair_profile,1,sizeof(gb_pair_profile),f)==sizeof(gb_pair_profile));
    assert(fwrite(gb_triple_profile,1,sizeof(gb_triple_profile),f)==sizeof(gb_triple_profile));assert(!fclose(f));
    emulator_close();return 0;
}
