#define GB_HOST 1
#include "../src/emulator.h"
#include "alu_reference.h"
int main(void){
    unsigned failure=alu_reference_check();
    if(failure){printf("ALU mismatch: %08x\n",failure);return 1;}
    puts("PASS: exhaustive ADD/ADC, SUB/SBC, CP, INC/DEC values, carry and preserved flag bits");return 0;
}
