#define GB_HOST 1
#define GB_ENABLE_AUDIO 1
#include <assert.h>
#include <stdlib.h>
#include "../src/emulator.h"

static void play(unsigned frames){
    for(unsigned i=0;i<frames;i++){
        assert(emulator_frame(i%4==1?JOYPAD_A:0));
        gb_audio_suspend();
    }
}

static void change_last_byte(const char *path){
    FILE *file=fopen(path,"r+b");
    assert(file&&fseek(file,-1,SEEK_END)==0);
    int byte=fgetc(file);
    assert(byte!=EOF&&fseek(file,-1,SEEK_END)==0&&fputc(byte^1,file)!=EOF);
    assert(fclose(file)==0);
}

int main(int argc,char **argv){
    assert(argc==2);
    char rom[PATH_CAP],newest[PATH_CAP],battery[PATH_CAP],backup[PATH_CAP];
    assert(snprintf(rom,sizeof(rom),"%s/check.gb",argv[1])>0);
    FILE *file=fopen(rom,"wb");
    assert(file&&fwrite(demo_rom,1,sizeof(demo_rom),file)==sizeof(demo_rom));
    assert(fclose(file)==0);
    assert(emulator_set_sound(1)&&emulator_open(rom)&&ram_size==8192);
    assert(!emulator_snapshot(1)&&frame_count==0);
    memcpy(battery,save_path,str_length(save_path)+1);
    side_path(backup,battery,1);
    snapshot_path(newest,1);

    play(7);
    gb9288_audio_write(&gb,0x26,0x80);
    gb9288_audio_write(&gb,0x24,0x77);
    gb9288_audio_write(&gb,0x25,0x11);
    gb9288_audio_write(&gb,0x11,0xc0);
    gb9288_audio_write(&gb,0x12,0xf0);
    gb9288_audio_write(&gb,0x13,0x40);
    gb9288_audio_write(&gb,0x14,0x87);
    assert(emulator_slice(0,16)==0&&frame_active&&frame_steps==16);
    ram_write(&gb,8191,0x7a);
    assert(emulator_snapshot(0));
    assert(!io_valid(io_open(battery,"rb")));
    unsigned size=sizeof(GbSnapshot)+ram_size;
    GbSnapshot *expected=calloc(1,size),*actual=calloc(1,size);
    assert(expected&&actual);
    play(12);
    snapshot_capture(expected);
    assert(expected->has_audio&&expected->apu.active==1);
    ram_write(&gb,8191,0x37);
    assert(emulator_snapshot(0));
    assert(emulator_save()&&file_matches(battery,ram,ram_size));
    play(4);
    assert(emulator_snapshot(1)&&frame_count==19&&ram[8191]==0x37&&!ram_dirty);

    change_last_byte(newest);
    emulator_close();
    assert(emulator_open(rom)&&ram[8191]==0x37);
#ifdef PEANUT_GB_PACKED_LCD
    packed_tile_epoch=UINT8_MAX;
    memset(packed_tile_valid,1,sizeof(packed_tile_valid));
#endif
    assert(emulator_snapshot(1)&&frame_count==7&&frame_active&&frame_steps==16);
#ifdef PEANUT_GB_PACKED_LCD
    assert(packed_tile_epoch==1&&!packed_tile_valid[0]&&!packed_tile_valid[3071]);
#endif
    assert(ram[8191]==0x7a&&ram_dirty);
    play(12);
    snapshot_capture(actual);
    assert(memcmp(expected,actual,size)==0);
    assert(emulator_save()&&file_matches(battery,ram,ram_size));
    assert(read_exact(backup,actual->cartridge_ram,ram_size)==1&&actual->cartridge_ram[8191]==0x37);
    emulator_close();

    change_last_byte(rom);
    assert(emulator_open(rom));
    assert(!emulator_snapshot(1)&&frame_count==0&&ram[8191]==0x7a);
    emulator_close();
    free(expected);
    free(actual);
    puts("PASS: snapshot resumes CPU, rendering and audio, survives reopening, validates ROM and recovers previous generation");
    return 0;
}
