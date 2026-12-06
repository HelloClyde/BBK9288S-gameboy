"""Host integration tests and optional Peanut-GB upstream CPU/PPU regressions."""
import argparse,re,shutil,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def run(args):subprocess.run([str(x) for x in args],cwd=ROOT,check=True)
def main():
    p=argparse.ArgumentParser();p.add_argument('--upstream',type=Path,help='Peanut-GB checkout for CPU/timing/DMG-acid2 tests');a=p.parse_args()
    work=ROOT/'build/test-data';work.mkdir(parents=True,exist_ok=True)
    # Delete only files produced by this test's explicit fixture names.
    for name in ['demo.SAV','demo.BAK','demo.TMP','demo.BAD','banks.SAV','banks.BAK','banks.TMP']:
        (work/name).unlink(missing_ok=True)
    run(['gcc','-O2','-std=c99','tests/test_video.c','-o','build/test-video.exe']);run([ROOT/'build/test-video.exe'])
    run(['gcc','-O2','-std=c99','tests/test_keyboard.c','-o','build/test-keyboard.exe']);run([ROOT/'build/test-keyboard.exe'])
    run(['gcc','-O2','-std=c99','tests/test_frameskip.c','-o','build/test-frameskip.exe']);run([ROOT/'build/test-frameskip.exe'])
    run(['gcc','-O2','-std=c99','tests/test_audio.c','-o','build/test-audio.exe']);run([ROOT/'build/test-audio.exe'])
    run(['gcc','-O2','-std=c99','tests/test_core.c','-o','build/test-core.exe']);run([ROOT/'build/test-core.exe'])
    run(['gcc','-O2','-std=c99','tests/test_control_patches.c','-o','build/test-control-patches.exe']);run([ROOT/'build/test-control-patches.exe'])
    run(['gcc','-O2','-std=c99','tests/test_alu.c','-o','build/test-alu.exe']);run([ROOT/'build/test-alu.exe'])
    for name,defines in [('packed',[]),('callback',['-DGB_DISABLE_PACKED_LCD=1'])]:
        target=ROOT/('build/test-halt-'+name+'.exe')
        run(['gcc','-O2','-std=c99',*defines,'tests/test_halt_clock.c','-o',target]);run([target])
    halt_results=[]
    packed_halt=['PACKED_HALT_DRAW','PACKED_SPRITES','SHARED_SPRITE_COMMANDS','HALT_SUFFIX_REUSE','DIRECT_BACKGROUND_ROWS']
    sweep=['HALT_BACKGROUND_SWEEP','HALT_VIEWPORT','TWO_BIT_GAME','WORLD_BACKGROUND','CIRCULAR_WORLD_COPY',
           'NARROW_RENDER_KEYS','HALT_SPRITE_CACHE','GLOBAL_SPRITE_SORT','PACKED_SPRITE_ROWS','SWEEP_SPRITE_LIST',
           'HALF_BYTE_WORLD_ROWS','PADDED_WORLD_SEAM']
    timed_halt=['LCD_EVENT_BATCH','LYC_EVENT_BATCH','TIMER_OVERFLOW_BATCH','TIMED_HALT_BATCH','LY_PACKED_RANGE']
    for name,defines in [('fast',[]),('packed-halt',packed_halt),('background-sweep',packed_halt+sweep),
                         ('timed-lyc',packed_halt+sweep+timed_halt),('reference',[])]:
        flags=['-DGB_ENABLE_'+flag+'=1' for flag in defines]
        if name=='reference':flags.append('-DGB_DISABLE_FAST_HALT=1')
        target=ROOT/('build/test-halt-cases-'+name+'.exe')
        run(['gcc','-O2','-std=c99',*flags,'tests/test_halt_cases.c','-o',target])
        halt_results.append(subprocess.check_output([str(target)],cwd=ROOT))
    assert all(result==halt_results[-1] for result in halt_results[:-1]),'HALT batch state/image differs from event stepping'
    print('PASS: HALT state/image equal event stepping across 512 contexts and 28 repeated sweeps; RTC, window state, partial scans and invalidation',flush=True)
    lcd_results=[]
    lcd_batch=['-DGB_ENABLE_LCD_EVENT_BATCH=1']
    for name,defines in [('ordinary',[]),('batched',lcd_batch),
                         ('reuse-deadline',[*lcd_batch,'-DGB_ENABLE_LCD_REUSE_DEADLINE=1']),
                         ('lyc',[*lcd_batch,'-DGB_ENABLE_LCD_REUSE_DEADLINE=1',
                                 '-DGB_ENABLE_LYC_EVENT_BATCH=1','-DGB_ENABLE_TIMER_OVERFLOW_BATCH=1']),
                         ('vblank',[*lcd_batch,'-DGB_ENABLE_LCD_REUSE_DEADLINE=1',
                                    '-DGB_ENABLE_LYC_EVENT_BATCH=1','-DGB_ENABLE_TIMER_OVERFLOW_BATCH=1',
                                    '-DGB_ENABLE_VBLANK_EVENT_BATCH=1'])]:
        target=ROOT/('build/test-lcd-events-'+name+'.exe')
        run(['gcc','-O2','-std=c99',*defines,'tests/test_lcd_event_batch.c','-o',target])
        lcd_results.append(subprocess.check_output([str(target)],cwd=ROOT))
    assert all(result==lcd_results[0] for result in lcd_results[1:]),'Batched LCD register observations or frames differ from ordinary events'
    print('PASS: 144 LCD contexts match ordinary events; STAT/LY reads, LYC/STAT writes, VBlank and TIMA',flush=True)
    run(['gcc','-O2','-std=c99','tests/test_fast_cpu.c','-o','build/test-fast-cpu.exe']);run([ROOT/'build/test-fast-cpu.exe'])
    run(['gcc','-O2','-std=c99','tests/test_fast_8bit.c','-o','build/test-fast-8bit.exe']);run([ROOT/'build/test-fast-8bit.exe'])
    run(['gcc','-O2','-std=c99','tests/test_fast_blocks.c','-o','build/test-fast-blocks.exe']);run([ROOT/'build/test-fast-blocks.exe'])
    run(['gcc','-O2','-std=c99','tests/test_bulk_transfers.c','-o','build/test-bulk-transfers.exe']);run([ROOT/'build/test-bulk-transfers.exe'])
    run(['gcc','-O2','-std=c99','tests/test_tile_renderer.c','-o','build/test-tile-renderer.exe']);run([ROOT/'build/test-tile-renderer.exe'])
    run(['gcc','-O2','-std=c99','-DGB_ENABLE_WORLD_BACKGROUND=1','-DGB_ENABLE_SHIFTED_WORLD_BACKGROUND=1','-DGB_ENABLE_SPECIALIZED_PIXEL_COPY=1','tests/test_tile_renderer.c','-o','build/test-shifted-world.exe']);run([ROOT/'build/test-shifted-world.exe'])
    run(['gcc','-O2','-std=c99','-DGB_ENABLE_WORLD_BACKGROUND=1','-DGB_ENABLE_TWO_BIT_GAME=1','-DGB_ENABLE_CIRCULAR_WORLD_COPY=1',
         '-DGB_ENABLE_HALF_BYTE_WORLD_ROWS=1','-DGB_ENABLE_PADDED_WORLD_SEAM=1',
         'tests/test_tile_renderer.c','-o','build/test-circular-world.exe']);run([ROOT/'build/test-circular-world.exe'])
    run(['gcc','-O2','-std=c99','tests/test_sprite_cache.c','-o','build/test-sprite-cache.exe']);run([ROOT/'build/test-sprite-cache.exe'])
    run(['gcc','-O2','-std=c99','-DGB_ENABLE_GLOBAL_SPRITE_SORT=1','tests/test_sprite_cache.c','-o','build/test-global-sprite-cache.exe']);run([ROOT/'build/test-global-sprite-cache.exe'])
    reuse=['GLOBAL_SPRITE_SORT','PACKED_SPRITE_ROWS','SHARED_SPRITE_COMMANDS','SPRITE_LIST_REUSE']
    run(['gcc','-O2','-std=c99',*['-DGB_ENABLE_'+flag+'=1' for flag in reuse],
         'tests/test_sprite_cache.c','-o','build/test-sprite-list-reuse.exe']);run([ROOT/'build/test-sprite-list-reuse.exe'])
    run(['gcc','-O2','-std=c99','tests/test_packed_sprites.c','-o','build/test-packed-sprites.exe']);run([ROOT/'build/test-packed-sprites.exe'])
    run(['gcc','-O2','-std=c99','-DGB_ENABLE_SHARED_SPRITE_COMMANDS=1','tests/test_packed_sprites.c','-o','build/test-shared-sprite-commands.exe']);run([ROOT/'build/test-shared-sprite-commands.exe'])
    strips=[*reuse,'TWO_BIT_GAME','PACKED_HALT_DRAW','HALT_SPRITE_CACHE','COMBINED_SPRITE_MASKS',
            'PACKED_SPRITE_STRIPS','ADJACENT_SPRITE_PAIRS']
    run(['gcc','-O2','-std=c99',*['-DGB_ENABLE_'+flag+'=1' for flag in strips],
         'tests/test_packed_sprites.c','-o','build/test-sprite-strips.exe']);run([ROOT/'build/test-sprite-strips.exe'])
    ppu_results=[]
    world=['-DGB_ENABLE_WORLD_BACKGROUND=1','-DGB_ENABLE_SPECIALIZED_PIXEL_COPY=1','-DGB_ENABLE_PACKED_SPRITES=1','-DGB_ENABLE_GLOBAL_SPRITE_SORT=1','-DGB_ENABLE_SHARED_SPRITE_COMMANDS=1','-DGB_ENABLE_DIRECT_BACKGROUND_ROWS=1']
    incremental=[*world,'-DGB_ENABLE_TWO_BIT_GAME=1','-DGB_ENABLE_COMPACT_WORLD_ROWS=1',
                 '-DGB_ENABLE_INCREMENTAL_WORLD_ROWS=1','-DGB_ENABLE_CIRCULAR_WORLD_COPY=1']
    scanline_ranges=[*incremental,'-DGB_ENABLE_PACKED_HALT_DRAW=1','-DGB_ENABLE_LY_PACKED_RANGE=1',
                     '-DGB_ENABLE_HALT_VIEWPORT=1','-DGB_ENABLE_HALT_BACKGROUND_SWEEP=1',
                     '-DGB_ENABLE_NARROW_RENDER_KEYS=1','-DGB_ENABLE_HALT_SUFFIX_REUSE=1',
                     '-DGB_ENABLE_HALT_SPRITE_CACHE=1','-DGB_ENABLE_SWEEP_SPRITE_LIST=1']
    world_tiles=[*scanline_ranges,'-DGB_ENABLE_WORLD_TILE_PAIRS=1','-DGB_ENABLE_WORLD_PREFIX_CACHE=1']
    tile_groups=[*world_tiles,'-DGB_ENABLE_WORLD_TILE_EPOCHS=1','-DGB_ENABLE_WORLD_TILE_BACKGROUND_REUSE=1']
    solid_palettes=[*tile_groups,'-DGB_ENABLE_SPRITE_LINE_CACHE=1',
                    '-DGB_ENABLE_BG_PAIR_PALETTE=1','-DGB_ENABLE_CONSTANT_BG_PALETTE=1',
                    '-DGB_ENABLE_SOLID_TILE_SWEEP=1','-DGB_ENABLE_FULL_WINDOW_ROWS=1',
                    '-DGB_ENABLE_IDLE_VIDEO_PRIME=1','-DGB_ENABLE_BATCHED_TILE_ROWS=1',
                    '-DGB_ENABLE_FLAT_SWEEP_FILL=1','-DGB_ENABLE_WORLD_UNIFORM_TILE_ROWS=1']
    device_flags=re.findall(r'^#define (GB_(?:ENABLE|DISABLE)_[A-Z0-9_]+) 1$',
                            (ROOT/'src/9288s.c').read_text(encoding='utf8'),re.M)
    device_ppu=['-D'+flag+'=1' for flag in device_flags if not flag.startswith('GB_ENABLE_NATIVE_')]
    run(['gcc','-O2','-std=c99',*device_ppu,'tests/test_snapshot.c','-o','build/test-snapshot.exe'])
    with tempfile.TemporaryDirectory(prefix='snapshot-test-',dir=ROOT/'build') as fixture:
        run([ROOT/'build/test-snapshot.exe',fixture])
    for name,defines in [('packed',[]),('optimized',[*world,'-DGB_ENABLE_SHIFTED_WORLD_BACKGROUND=1']),
                         ('incremental',incremental),('scanline-ranges',scanline_ranges),('world-tiles',world_tiles),
                         ('sprite-lines',[*world_tiles,'-DGB_ENABLE_SPRITE_LINE_CACHE=1']),
                          ('tile-groups',[*tile_groups,'-DGB_ENABLE_SPRITE_LINE_CACHE=1']),
                         ('solid-palettes',solid_palettes),
                         ('tile-edits',[*solid_palettes,'-DGB_ENABLE_WORLD_TILE_REPAIR=1',
                                       '-DGB_ENABLE_WORLD_TILE_HISTORY=1','-DGB_ENABLE_SCROLL_SWEEP_DIRECT=1',
                                       '-DGB_ENABLE_SCROLL_WORLD_BANDS=1',
                                       '-DGB_ENABLE_FRAME_BUFFER_SWAP=1',
                                       '-DGB_ENABLE_SCROLL_SWEEP_SPRITE_COMMANDS=1','-DGB_ENABLE_PACKED_SPRITE_ROWS=1',
                                       '-DGB_ENABLE_COMBINED_SPRITE_MASKS=1','-DGB_ENABLE_ADJACENT_SPRITE_PAIRS=1',
                                       '-DGB_ENABLE_HALF_BYTE_WORLD_ROWS=1','-DGB_ENABLE_PADDED_WORLD_SEAM=1']),
                         ('device-renderer',device_ppu),('reference',['-DGB_DISABLE_PACKED_LCD=1'])]:
        target=ROOT/('build/test-ppu-'+name+'.exe')
        run(['gcc','-O2','-std=c99',*defines,'tests/test_ppu_cache.c','-o',target])
        ppu_results.append(subprocess.check_output([str(target)],cwd=ROOT))
    assert all(result==ppu_results[-1] for result in ppu_results[:-1]),'Complete packed PPU/cache differs from byte renderer'
    print(f'PASS: {len(ppu_results[-1].splitlines())} complete PPU frames equal byte renderer; '
          'sprites, maps, windows, scrolling, palettes and cache invalidation',flush=True)
    run(['gcc','-O2','-std=c99','src/host.c','-o','build/gb-headless.exe']);run([ROOT/'build/gb-headless.exe'])
    from PIL import Image
    Image.open(ROOT/'build/host.ppm').save(ROOT/'build/host.png')
    if a.upstream:
        upstream=a.upstream.resolve();stage=ROOT/'build/upstream-regression';stage.mkdir(exist_ok=True)
        shutil.copytree(upstream/'test',stage/'test',dirs_exist_ok=True)
        shutil.copyfile(ROOT/'third_party/peanut_gb/peanut_gb.h',stage/'peanut_gb.h')
        shutil.copyfile(ROOT/'third_party/peanut_gb/alu_flags.h',stage/'alu_flags.h')
        shutil.copyfile(ROOT/'third_party/peanut_gb/event_gap.h',stage/'event_gap.h')
        run(['gcc','-O2','-DPEANUT_GB_FAST_ALU=1',stage/'test/test.c','-o',stage/'test.exe']);run([stage/'test.exe'])
if __name__=='__main__':main()
