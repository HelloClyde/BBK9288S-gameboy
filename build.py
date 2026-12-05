"""Build the native 9288S D300 emulator application."""
import argparse, hashlib, json, os, shutil, subprocess, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parent
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--toolchain',type=Path)
    p.add_argument('--stage-dir',type=Path,help='write the build and its report to a separate directory')
    a=p.parse_args()
    if not (ROOT/'sdk/tools/build.py').is_file():
        p.error('Initialize the pinned SDK with git submodule update --init sdk')
    tc=a.toolchain or Path(os.environ.get('BBK9288S_TOOLCHAIN',ROOT/'sdk/.deps/toolchain'))
    if not (tc/'bin/clang.exe').is_file():
        p.error('Run python sdk/tools/bootstrap.py, set BBK9288S_TOOLCHAIN or use --toolchain')
    out=a.stage_dir.resolve() if a.stage_dir else ROOT/'build/native'
    subprocess.run([sys.executable,str(ROOT/'tools/native_build.py'),'--compact-bss','--source',str(ROOT/'src/9288s.c'),
                    '--include',str(ROOT/'src/freestanding'),'--title','gameboy','--icon',str(ROOT/'assets/gameboy-icon.bin'),
                    '--toolchain',str(tc),'--output',str(out)],check=True)
    target=out/'Hello9288S.exe'
    if not a.stage_dir:
        target=ROOT/'dist/gameboy.exe'
        target.parent.mkdir(exist_ok=True)
        shutil.copyfile(out/'Hello9288S.exe',target)
    report=json.loads((out/'build-report.json').read_text(encoding='utf8'));report['upstream']=json.loads((ROOT/'upstream.json').read_text(encoding='utf8'))
    report['features']={'display':[160,240,4],'gb_display':[160,144],'sound':True,'rom_max_bytes':8388608,'ram_max_bytes':131072,'cache_slots':8}
    report['features']['audio']={'default_enabled':False,'sample_rate_hz':8000,'channels':1,'sample_bits':16,
                                'backend':'firmware mixer PCM callback','fallback':'paced PCM writes'}
    report['features']['file_picker']='firmware FileDialog; GBK paths; *.gb|*.gbc||'
    report['features']['runtime']={'clock':'calibrated hardware pacing with ROS clock fallback','cpu_steps_per_slice':4096,
                                   'rom_preload_max_bytes':1048576,
                                   'complete_frame_buffers':True,'conditional_background_yield':True,'native_deferred_blits_suspended':True}
    report['features']['video']={'packing':'2-bit game buffer, 4-bit LCD','copy':'S1C33 ld.w with postincrement',
                                 'game_only_refresh':True,'full_frame_bytes':19200,'game_frame_bytes':11520,
                                 'game_buffer_bytes':5760,
                                 'frame_skip':1,'logical_target_fps':4194304/70224,'render_target_fps':4194304/70224/2}
    (out/'build-report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
    print(target, target.stat().st_size, 'bytes');print('SHA256',hashlib.sha256(target.read_bytes()).hexdigest())
if __name__=='__main__':main()
