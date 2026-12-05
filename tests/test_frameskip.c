#define GB_HOST 1
#define GB_ENABLE_FINE_PACING 1
#include "../src/emulator.h"
#include "../src/timing.h"
#include <assert.h>
#include <stdio.h>

static uint32_t hash_bytes(uint32_t h,const void *p,unsigned n){const uint8_t *b=p;while(n--){h^=*b++;h*=16777619u;}return h;}
static uint32_t cpu_hash(void){
    uint32_t h=hash_bytes(2166136261u,&gb.cpu_reg,sizeof(gb.cpu_reg));
    h=hash_bytes(h,gb.wram,sizeof(gb.wram));h=hash_bytes(h,gb.vram,sizeof(gb.vram));
    h=hash_bytes(h,gb.oam,sizeof(gb.oam));h=hash_bytes(h,gb.hram_io,sizeof(gb.hram_io));
    h=hash_bytes(h,&gb.counter,sizeof(gb.counter));
    return hash_bytes(h,ram,ram_size);
}
static uint32_t cpu_ref[360],image_ref[360];
static uint8_t input(unsigned frame_no){
    if(frame_no>=80&&frame_no<130)return JOYPAD_RIGHT;
    if(frame_no>=140&&frame_no<170)return JOYPAD_A;
    if(frame_no>=180&&frame_no<210)return JOYPAD_B;
    if(frame_no>=240&&frame_no<260)return JOYPAD_START;
    return 0;
}
int main(void){
    unsigned i,j,full_rendered,skipped_rendered,frames;
    uint32_t phase,previous,total;
    static const unsigned cadences[]={1,2,5,7,10,13};
    for(j=0;j<sizeof(cadences)/sizeof(cadences[0]);j++){
        phase=total=frames=0;
        for(i=0;i<100000;i++){
            unsigned n=gb_frames_due(&phase,cadences[j]);assert(n<=GB_MAX_CATCHUP);
            total+=cadences[j];frames+=n;
            assert(frames==(uint64_t)total*4194304u/GB_PHASE_PER_FRAME);
            assert(phase==(uint64_t)total*4194304u%GB_PHASE_PER_FRAME);
        }
    }
    phase=0;assert(gb_frames_due(&phase,0)==0);
    {uint32_t last=0xfffffff8u,now=2;assert(gb_frames_due(&phase,now-last)==1);}
    phase=0;assert(gb_frames_due(&phase,0xffffffffu)==2);
    assert(gb_frames_due(&phase,0)==2);assert(gb_frames_due(&phase,0)==0);
    phase=total=frames=0;
    for(i=0;i<100000;i++){
        unsigned elapsed=(i*57u)%290u+1;
        total+=elapsed;frames+=gb_fine_frames_due(&phase,elapsed);
        assert(frames==(uint64_t)total*32768u/GB_FINE_PHASE_PER_FRAME);
        assert(phase==(uint64_t)total*32768u%GB_FINE_PHASE_PER_FRAME);
    }
    phase=0;
    {uint32_t last=0xffffff80u,now=104;assert(gb_fine_frames_due(&phase,now-last)==1);}
    assert(gb_fine_frames_due(&phase,0xffffffffu)==2);
    assert(gb_fine_frames_due(&phase,0)==2);assert(gb_fine_frames_due(&phase,0)==0);
    assert(gb_fine_ticks_left(0,0)==GB_FINE_PHASE_PER_FRAME/GB_FINE_PHASE_PER_TICK);
    assert(gb_fine_ticks_left(GB_FINE_PHASE_PER_FRAME-1,0)==0);
    assert(gb_fine_ticks_left(GB_FINE_PHASE_PER_FRAME+1,0)==0);
    assert(gb_fine_ticks_left(GB_FINE_PHASE_PER_FRAME-4u*GB_FINE_PHASE_PER_TICK,2)==2);
    assert(gb_fine_ticks_left(GB_FINE_PHASE_PER_FRAME-4u*GB_FINE_PHASE_PER_TICK,4)==0);
    assert(gb_fine_ticks_left(0,0xffffffffu)==0);
    assert(emulator_open(NULL));gb.direct.frame_skip=false;
    for(i=0;i<360;i++){
        assert(emulator_frame(input(i)));cpu_ref[i]=cpu_hash();
        image_ref[i]=hash_bytes(2166136261u,frame,GB_VIDEO_GAME_BYTES);
    }
    full_rendered=rendered_frame_count;emulator_close();
    assert(emulator_open(NULL));assert(gb.direct.frame_skip);previous=0;
    for(i=0;i<360;i++){
        assert(emulator_frame(input(i)));assert(frame_count==i+1);assert(cpu_hash()==cpu_ref[i]);
        if(rendered_frame_count!=previous){
            assert(rendered_frame_count==previous+1);
            assert(hash_bytes(2166136261u,frame,GB_VIDEO_GAME_BYTES)==image_ref[i]);
            previous=rendered_frame_count;
        }
    }
    skipped_rendered=rendered_frame_count;
    assert(full_rendered>300);assert(full_rendered/2==skipped_rendered||full_rendered/2+1==skipped_rendered);
    emulator_close();
    assert(emulator_open(NULL));previous=0;
    for(i=0;i<360;i++){
        static const unsigned budgets[]={1,7,64,511,2048,40000};
        unsigned calls=0;int result;
        assert(emulator_slice(input(i),0)==0);assert(frame_count==i);
        do{
            result=emulator_slice(input(i),budgets[i%6]);
            assert(result>=0);assert(++calls<=40000);
            if(result==0)assert(frame_count==i);
        }while(result==0);
        assert(frame_count==i+1);assert(cpu_hash()==cpu_ref[i]);
        if(rendered_frame_count!=previous){
            assert(rendered_frame_count==previous+1);
            assert(hash_bytes(2166136261u,frame,GB_VIDEO_GAME_BYTES)==image_ref[i]);
            previous=rendered_frame_count;
        }
    }
    assert(rendered_frame_count==skipped_rendered);emulator_close();
    printf("PASS: clock pacing, bounded catch-up, six CPU slice budgets; CPU/timers/images unchanged; %u -> %u rendered frames\n",full_rendered,skipped_rendered);
    return 0;
}
