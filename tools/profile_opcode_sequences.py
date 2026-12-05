"""Collect generic native instruction pairs/triples, without retaining ROM data."""
import argparse,json,re,struct,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
IMM16={1,0x11,0x21,0x31,8,0xc2,0xc3,0xc4,0xca,0xcc,0xcd,0xd2,0xd4,0xda,0xdc,0xea,0xfa}
IMM8={6,0xe,0x16,0x1e,0x26,0x2e,0x36,0x3e,0x10,0x18,0x20,0x28,0x30,0x38,0xc6,0xce,0xd6,0xde,0xe0,0xe6,0xe8,0xee,0xf0,0xf6,0xf8,0xfe,0xcb}
CONTROL={0x18,0x20,0x28,0x30,0x38,0xc3,0xc2,0xca,0xd2,0xda,0xe9,0xcd,0xc4,0xcc,0xd4,0xdc,0xc9,0xc0,0xc8,0xd0,0xd8,*range(0xc7,0x100,8)}
LENGTHS=[3 if op in IMM16 else 2 if op in IMM8 else 1 for op in range(256)]
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('rom',type=Path,help='local Game Boy ROM to profile')
    args=parser.parse_args()
    work=ROOT/'build/fullspeed/opcode-profile';work.mkdir(parents=True,exist_ok=True)
    native=(ROOT/'src/generated/native_cpu.h').read_text();supported=[int(x) for x in re.search(r'gb9288_native_supported\[256\]=\{([^}]+)',native)[1].split(',')]
    # Countdown and bulk-copy recognizers own these entry points; do not count
    # combinations which the native decoder will deliberately leave to them.
    supported=[int(value and op not in CONTROL and op not in {0x0b,0x1b,0x2b,0x22,0xcb}) for op,value in enumerate(supported)]
    masks='static const unsigned char gb_profile_supported[256]={'+','.join(map(str,supported))+'};\n'
    masks+='static const unsigned char gb_profile_lengths[256]={'+','.join(map(str,LENGTHS))+'};\n'
    (work/'profile_masks.h').write_text(masks,encoding='utf8')
    exe=work/'profile.exe';subprocess.run(['gcc','-O2','-std=c99','-I'+str(work),str(ROOT/'tools/profile_opcode_sequences.c'),'-o',str(exe)],check=True)
    binary=work/'counts.bin';subprocess.run([str(exe),str(args.rom),str(binary)],check=True)
    data=binary.read_bytes();counts=struct.unpack_from('<65536I',data)
    pairs=sorted(([key>>8,key&255,count] for key,count in enumerate(counts) if count),key=lambda v:-v[-1])
    triples=[]
    for offset in range(65536*4,len(data),8):
        key,count=struct.unpack_from('<II',data,offset)
        if key:key-=1;triples.append([key>>16,(key>>8)&255,key&255,count])
    triples.sort(key=lambda v:-v[-1])
    result={'purpose':'Generic instruction sequence frequency; no ROM bytes, addresses or cartridge data','pairs':pairs,'triples':triples}
    target=ROOT/'tools/profiles/native-opcode-sequences.json';target.parent.mkdir(exist_ok=True)
    # The additional sequences use separate late-opening checkpoints. Retain them
    # when refreshing the ordinary gameplay frequency table.
    if target.exists():
        previous=json.loads(target.read_text(encoding='utf8'))
        for name in ('long_sequences','terminal_sequences','additional_sequences'):
            if name in previous:result[name]=previous[name]
    target.write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
    print('Pairs',len(pairs),'triples',len(triples));print('Top pairs',pairs[:12]);print('Top triples',triples[:12])
if __name__=='__main__':main()
