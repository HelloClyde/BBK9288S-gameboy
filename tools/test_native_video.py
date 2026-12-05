"""Test the video packing and postincrement assembly on a bare S1C33 CPU.

No firmware or NAND is used. This tests instruction results and the native ABI,
not hardware execution time or real LCD performance.
"""
import argparse,hashlib,json,os,socket,struct,subprocess,sys,tempfile,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'sdk/tools'))
from qemu_remote import Remote

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--toolchain',type=Path);p.add_argument('--qemu',type=Path)
    p.add_argument('--benchmark',action='store_true',help='also compare unpaced component throughput in QEMU');a=p.parse_args()
    tc=a.toolchain or Path(os.environ.get('BBK9288S_TOOLCHAIN',ROOT/'sdk/.deps/toolchain'))
    qemu=(a.qemu or ROOT/'sdk/.deps/qemu/qemu-system-s1c33.exe').resolve()
    out=ROOT/'build/native-video-test';out.mkdir(exist_ok=True)
    subprocess.run([sys.executable,str(ROOT/'tools/native_build.py'),'--source',str(ROOT/'tests/native_video.c'),
                    '--include',str(ROOT/'src/freestanding'),'--toolchain',str(tc),'--output',str(out)],check=True)
    with tempfile.TemporaryDirectory(prefix='gameboy-video-') as work:
        run_probe(qemu,out,Path(work)/'video.knl',a.benchmark)

def run_probe(qemu,out,stub,benchmark):
    header=bytearray(64);header[:4]=b'KNL ';struct.pack_into('<I',header,20,4)
    stub.write_bytes(header+struct.pack('<I',0x02000000))
    with socket.socket() as listener:listener.bind(('127.0.0.1',0));port=listener.getsockname()[1]
    log=(out/'qemu.log').open('wb');remote=None
    proc=subprocess.Popen([str(qemu),'-M','bbk9288s','-cpu','c33l05','-kernel',str(stub),'-S','-display','none',
                           '-monitor','none','-serial','none','-gdb',f'tcp:127.0.0.1:{port}'],
                          cwd=qemu.parent,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        for _ in range(100):
            try:remote=Remote(port);break
            except ConnectionRefusedError:
                if proc.poll() is not None:raise RuntimeError('QEMU exited; inspect '+str(out/'qemu.log'))
                time.sleep(.05)
        if remote is None:raise RuntimeError('QEMU GDB timeout')
        remote.sock.settimeout(60)
        report=json.loads((out/'build-report.json').read_text(encoding='utf8'));syms=report['symbols'];base=report['image_base']
        raw=(out/'hello.bin').read_bytes()
        for offset in range(0,len(raw),512):remote.write(base+offset,raw[offset:offset+512])
        remote.write(0x02000200,bytes(28))
        regs=remote.invoke(base)
        checks=struct.unpack('<I',remote.read(syms['native_video_checks'],4))[0]
        assert regs[4]==0x5a17,hex(regs[4]);assert checks==4117,checks
        result={'scope':__doc__,'checks':checks,'result':'PASS','raw_sha256':hashlib.sha256(raw).hexdigest(),
                'qemu':str(qemu),'covers':['postincrement word copies and tails','game-only/full-frame sizes',
                                         '256 four-pixel patterns with layer bits','16 input/output alignment pairs','buffer canaries']}
        (out/'validation.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
        print('PASS: S1C33 native video assembly, packing, alignment and buffer boundaries;',checks,'cases')
        if benchmark:
            results={}
            jobs=[('scalar_full_blit','benchmark_scalar_blit',512),
                  ('word_full_blit','benchmark_full_word_blit',512),
                  ('word_game_blit','benchmark_game_word_blit',512),
                  ('scalar_pack','benchmark_scalar_pack',30000),
                  ('parallel_pack','benchmark_parallel_pack',30000)]
            for label,function,repeats in jobs:
                assert remote.invoke(syms[function],1)[4]==0x5a17
                trials=[]
                for _ in range(3):
                    start=time.perf_counter();regs=remote.invoke(syms[function],repeats);elapsed=time.perf_counter()-start
                    assert regs[4]==0x5a17;trials.append(elapsed)
                median=sorted(trials)[1]
                results[label]={'repetitions':repeats,'seconds':trials,'median_seconds':median,'median_ms_per_call':median/repeats*1000}
                print(label,f'{median/repeats*1000:.6f} ms/call',flush=True)
            results['scope']='Unpaced S1C33 machine code in PC QEMU; not physical hardware timing'
            results['copy_same_bytes_speedup']=results['scalar_full_blit']['median_seconds']/results['word_full_blit']['median_seconds']
            results['copy_game_only_speedup']=results['scalar_full_blit']['median_seconds']/results['word_game_blit']['median_seconds']
            results['packing_speedup']=results['scalar_pack']['median_seconds']/results['parallel_pack']['median_seconds']
            (out/'benchmark.json').write_text(json.dumps(results,indent=2)+'\n',encoding='utf8')
    finally:
        if remote:remote.sock.close()
        if proc.poll() is None:proc.terminate()
        proc.wait(timeout=10);log.close()
if __name__=='__main__':main()
