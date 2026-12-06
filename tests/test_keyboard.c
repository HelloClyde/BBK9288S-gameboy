#include <assert.h>
#include <stdio.h>
#define GB_HOST 1
#include "../src/emulator.h"
#include "../src/keyboard.h"

int main(void){
    KeyMatrix keys;
    uint8_t right=matrix_gamepad_mask(0x3e);
    uint8_t confirm=matrix_gamepad_mask(0x1f);
    uint8_t chord=matrix_gamepad_mask(0x1e);

    assert(matrix_gamepad_mask(0x3f)==0);
    assert(right==JOYPAD_RIGHT);
    assert(confirm==JOYPAD_A);
    assert(chord==(JOYPAD_RIGHT|JOYPAD_A));
    assert(matrix_gamepad_mask(0x3d)==JOYPAD_LEFT);
    assert(matrix_gamepad_mask(0x3b)==JOYPAD_DOWN);
    assert(matrix_gamepad_mask(0x37)==JOYPAD_UP);
    assert(matrix_gamepad_mask(0x2f)==JOYPAD_B);

    matrix_reset(&keys,0);
    assert(matrix_sample(&keys,right)==0);
    assert(matrix_sample(&keys,right)==right);
    for(unsigned tap=0;tap<3;tap++){
        assert(matrix_sample(&keys,chord)==right);
        assert(matrix_sample(&keys,chord)==chord);
        assert(matrix_sample(&keys,right)==chord);
        assert(matrix_sample(&keys,right)==right);
    }
    assert(matrix_sample(&keys,chord)==right);
    assert(matrix_sample(&keys,chord)==chord);
    assert(matrix_sample(&keys,confirm)==chord);
    assert(matrix_sample(&keys,confirm)==confirm);
    assert(matrix_sample(&keys,0)==confirm);
    assert(matrix_sample(&keys,0)==0);

    matrix_reset(&keys,confirm);
    assert(matrix_sample(&keys,confirm)==0);
    assert(matrix_sample(&keys,chord)==0);
    assert(matrix_sample(&keys,chord)==right);
    assert(matrix_sample(&keys,right)==right);
    assert(matrix_sample(&keys,right)==right);
    assert(matrix_sample(&keys,chord)==right);
    assert(matrix_sample(&keys,chord)==chord);
    puts("PASS: native key chords, repeated presses, independent releases and menu handoff");
    return 0;
}
