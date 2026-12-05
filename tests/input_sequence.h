/* Deterministic input for cross-build regression and benchmark snapshots. */
static uint8_t input(unsigned i){
    if(i>=720&&i<780)return JOYPAD_START;
    if(i>=1000&&i<1060)return JOYPAD_START;
    if(i>=1200&&i<1260)return JOYPAD_A;
    if(i>=1300&&i<1500)return JOYPAD_B;
    if(i>=2500&&i<2540)return JOYPAD_START;
    if(i>=2800&&i<2860)return JOYPAD_A;
    if(i>=3500&&i<3650)return JOYPAD_RIGHT;
    if(i>=4000&&i<14000){
        if(i%400>=360&&i%400<368)return JOYPAD_START;
        if(i%40<8)return JOYPAD_A;
    }
    if(i>=15000&&i<15080)return JOYPAD_B;
    if(i>=16500&&i<16660)return JOYPAD_RIGHT;
    if(i>=17000&&i<17100)return JOYPAD_UP;
    return 0;
}
