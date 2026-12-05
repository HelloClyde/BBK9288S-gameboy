#ifndef GB9288_BENCHMARK_SCENES_H
#define GB9288_BENCHMARK_SCENES_H

#ifndef GB_BENCHMARK_CART_FRAMES
#define GB_BENCHMARK_CART_FRAMES 50
#endif
#ifndef GB_BENCHMARK_WARM_FRAMES
#define GB_BENCHMARK_WARM_FRAMES 120
#endif

static uint8_t benchmark_walk_keys(unsigned frame){
    if(frame>=120)frame%=120;
    if(frame<30)return JOYPAD_RIGHT;
    if(frame<60)return JOYPAD_DOWN;
    if(frame<90)return JOYPAD_LEFT;
    return JOYPAD_UP;
}

#endif
