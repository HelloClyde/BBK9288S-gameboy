"""Build a native application with the pinned SDK and diagnostic options."""
import argparse,hashlib,importlib.util,json,os,shutil,struct,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]

def compact_bss(output,report):
    from d300 import validate_apmk_package

    raw_path=output/'hello.bin'
    exe_path=output/'Hello9288S.exe'
    raw=raw_path.read_bytes()
    packaged=exe_path.read_bytes()
    base=report['image_base']
    symbols=report['symbols']
    start=symbols['__bss_start__']-base
    end=symbols['__bss_end__']-base
    extent=symbols['__payload_end__']-base
    offset,size=struct.unpack_from('<II',packaged,0x98)
    if not (base==0x02700000 and 0<start<end<=extent==len(raw)<=0x100000):
        raise ValueError('The image must fit the firmware download application area')
    if offset!=0x310 or size!=len(raw) or packaged[offset:]!=raw:
        raise ValueError('The D300 payload does not match the linked image')
    if any(raw[start:-4]) or raw[-4:]!=b'\xff'*4:
        raise ValueError('The linked image has data after the start of BSS')

    # The SDK CRT initializes BSS in the firmware's fixed 1 MiB application
    # area. Keep the initialized sections and preserve all linked addresses.
    shortened=raw[:(start+3)&~3]
    updated=bytearray(packaged[:offset+len(shortened)])
    struct.pack_into('<I',updated,8,len(updated))
    struct.pack_into('<I',updated,0x9c,len(shortened))
    pending=output/'compact.tmp'
    pending.write_bytes(updated)
    validate_apmk_package(pending,shortened,0x12345678)
    pending.replace(exe_path)
    raw_path.write_bytes(shortened)
    report.update(raw_sha256=hashlib.sha256(shortened).hexdigest(),
                  d300_sha256=hashlib.sha256(updated).hexdigest(),
                  runtime_extent_bytes=extent,packed_program_bytes=len(shortened),
                  bss_omitted_bytes=len(raw)-len(shortened))

def build_with_sdk(overlay,optimization,forward):
    sdk_root=ROOT/'sdk'
    for directory in ('include','runtime','tools','vendor'):
        shutil.copytree(sdk_root/directory,overlay/directory,ignore=shutil.ignore_patterns('__pycache__'))
    subprocess.run(['git','apply',str(ROOT/'tools/sdk-9288s.patch')],cwd=overlay,check=True)
    spec=importlib.util.spec_from_file_location('_gb_sdk_build',overlay/'tools/build.py')
    sdk=importlib.util.module_from_spec(spec);spec.loader.exec_module(sdk)
    original=sdk.run
    def run(command,**kwargs):
        return original(['-'+optimization if str(value)=='-O2' else value for value in command],**kwargs)
    sdk.run=run
    sys.argv=[str(overlay/'tools/build.py'),*forward]
    sdk.main()

def main():
    parser=argparse.ArgumentParser(add_help=False)
    parser.add_argument('--optimization',choices=['O2','O3','Os'],default='O2')
    parser.add_argument('--compact-bss',action='store_true',help='omit the zero BSS padding from a diagnostic D300 payload')
    parser.add_argument('--toolchain',type=Path,default=Path(os.environ.get('BBK9288S_TOOLCHAIN',ROOT/'sdk/.deps/toolchain')))
    parser.add_argument('--output',type=Path,default=ROOT/'build/native-app')
    args,forward=parser.parse_known_args()
    sdk_root=ROOT/'sdk'
    if not (sdk_root/'tools/build.py').is_file():
        parser.error('Initialize the pinned SDK with git submodule update --init sdk')
    sys.path.insert(0,str(sdk_root/'tools'))
    forward.extend(('--toolchain',str(args.toolchain.resolve()),'--output',str(args.output.resolve())))
    output=args.output.resolve()
    with tempfile.TemporaryDirectory(prefix='gameboy-sdk-') as directory:
        build_with_sdk(Path(directory),args.optimization,forward)
    report=output/'build-report.json';data=json.loads(report.read_text(encoding='utf8'))
    data['compiler_optimization']=args.optimization
    if args.compact_bss:compact_bss(output,data)
    report.write_text(json.dumps(data,indent=2)+'\n',encoding='utf8')
    if args.compact_bss:print('COMPACT BUILD OK',data['d300_sha256'])
if __name__=='__main__':main()
