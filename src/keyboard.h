#ifndef GB9288_KEYBOARD_H
#define GB9288_KEYBOARD_H

/* K5.0–3 carry the directions; P0.4 and P0.5 are Exit and Confirm. */
static const uint8_t matrix_buttons[] = {
    JOYPAD_RIGHT, JOYPAD_LEFT, JOYPAD_DOWN, JOYPAD_UP, JOYPAD_B, JOYPAD_A
};

typedef struct {
    uint8_t previous;
    uint8_t stable;
    uint8_t blocked;
} KeyMatrix;

static uint8_t matrix_gamepad_mask(uint8_t levels){
    uint8_t pressed=0;
    for(unsigned i=0;i<sizeof(matrix_buttons);i++)
        if(!(levels&(1u<<i)))pressed|=matrix_buttons[i];
    return pressed;
}

static void matrix_reset(KeyMatrix *keys,uint8_t pressed){
    *keys=(KeyMatrix){pressed,pressed,pressed};
}

static uint8_t matrix_sample(KeyMatrix *keys,uint8_t pressed){
    /* Debounce each key independently, including changes during a chord. */
    uint8_t changed=keys->previous^pressed;
    keys->stable=(keys->stable&changed)|(pressed&~changed);
    keys->previous=pressed;
    keys->blocked&=keys->stable;
    return keys->stable&~keys->blocked;
}

#endif
