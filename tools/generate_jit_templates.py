"""Build relocatable C33 snippets for pure GB register instructions.

No game ROM is used. Templates come from the interpreter's instruction bodies,
with native RETs redirected to each snippet's end where necessary.
"""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def run(args):subprocess.run([str(x) for x in args],check=True)
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--toolchain',type=Path,default=ROOT/'sdk/.deps/toolchain');a=p.parse_args()
    tc=a.toolchain/'bin';work=ROOT/'build/fullspeed/jit-templates';work.mkdir(parents=True,exist_ok=True)
    text=(ROOT/'third_party/peanut_gb/peanut_gb.h').read_text(encoding='utf8')
    cpu=text[text.index('unsigned __gb_run_cpu('):text.index('\nvoid gb_run_frame(')]
    matches=list(re.finditer(r'^\tcase 0x([0-9A-F]{2}):[^\n]*\n',cpu,re.M));bodies={}
    for i,m in enumerate(matches):
        end=matches[i+1].start() if i+1<len(matches) else cpu.index('\n\tdefault:',m.end())
        body=cpu[m.end():end]
        body=re.sub(r'\s*PGB_OP\([0-9A-F]+\)\n','\n',body)
        body=re.sub(r'#ifdef PEANUT_GB_FAST_LOOPS\n.*?#endif\n','',body,flags=re.S)
        body=re.sub(r'\s*break;\s*$','',body)
        bodies[int(m[1],16)]=body
    reg16={1:'bc.reg',0x11:'de.reg',0x21:'hl.reg',0x31:'sp.reg'}
    reg8={6:'bc.bytes.b',0x0e:'bc.bytes.c',0x16:'de.bytes.d',0x1e:'de.bytes.e',0x26:'hl.bytes.h',0x2e:'hl.bytes.l',0x3e:'a'}
    pure=[0,3,4,5,7,9,0x0b,0x0c,0x0d,0x0f,0x13,0x14,0x15,0x17,0x19,0x1b,0x1c,0x1d,0x1f,0x23,0x24,0x25,0x27,0x29,0x2b,0x2c,0x2d,0x2f,0x33,0x37,0x39,0x3b,0x3c,0x3d,0x3f,0xf9]
    pure += [op for op in range(0x40,0xc0) if op&7!=6 and (op>=0x80 or (op>>3)&7!=6)]
    immediate=[0xc6,0xce,0xd6,0xde,0xe6,0xee,0xf6,0xfe,0xe8,0xf8]
    ops=sorted(set(pure+list(reg16)+list(reg8)+immediate));lengths={op:1 for op in ops}
    source='#define PEANUT_GB_HEADER_ONLY\n#define ENABLE_SOUND 0\n#include "'+(ROOT/'third_party/peanut_gb/peanut_gb.h').as_posix()+'"\n#undef PGB_CPU\n#define PGB_CPU(g) (*cpu)\n'
    for op in ops:
        if op in reg16:body=f'cpu->{reg16[op]}=(uint16_t)immediate;';lengths[op]=3
        elif op in reg8:body=f'cpu->{reg8[op]}=(uint8_t)immediate;';lengths[op]=2
        else:
            body=bodies[op]
            if op in immediate:
                body=re.sub(r'__gb_read\(gb,\s*PGB_CPU\(gb\)\.pc\.reg\+\+\)', '(uint8_t)immediate',body);lengths[op]=2
            assert '__gb_read' not in body and '__gb_write' not in body and 'gb->' not in body and 'inst_cycles' not in body,hex(op)
        source+=f'void gb_jit_op_{op:02X}(struct cpu_registers_s *cpu,unsigned immediate){{\ndo{{\n{body}\n}}while(0);\n}}\n'
    src=work/'templates.c';src.write_text(source,encoding='utf8');asm=work/'templates.s'
    flags=['--target=s1c33-none-elf','-O2','-ffreestanding','-fno-builtin','-fno-stack-protector','-fno-common','-I'+str(ROOT/'src/freestanding')]
    run([tc/'clang.exe',*flags,'-S',src,'-o',asm]);assembly=asm.read_text()
    accepted=[]
    for op in ops:
        name=f'gb_jit_op_{op:02X}';start=assembly.index(name+':');end=assembly.index('.Lfunc_end',start)
        body=assembly[start:end];instructions=re.findall(r'^\s+([a-z][a-z0-9.]*)\s',body,re.M)
        # Absolute global references and outgoing calls cannot be relocated by
        # simply copying a snippet. Keep those instructions in the interpreter.
        if re.search(r'\bcall(?:\.d)?\b|@(?:h|m|l)\b|\bret\.d\b',body):continue
        assert instructions and instructions.count('ret')>=1,name
        if instructions[-1]!='ret' or instructions.count('ret')!=1:
            label='.Ljit_exit_'+name
            body=re.sub(r'(?m)^(\s*)ret\s*$',r'\1jp\t'+label,body)
            body+='\n'+label+':\n\tret\n'
            assembly=assembly[:start]+body+assembly[end:]
        accepted.append(op)
    assembly+='\n.text\n'
    snippets={'head':'pushn %r0\nld.w %r0, %r6','context':'ld.w %r6, %r0','tail':'popn %r0\nret','shift':'sll %r7, 8'}
    def load(reg,value):
        if value<=31:return f'ld.w %{reg}, {value}'
        low=value&63
        return f'ext {value>>6}\nld.w %{reg}, {low if low<32 else low-64}'
    for i in range(256):
        snippets[f'imm_{i}']=load('r7',i)
        snippets[f'low_{i}']=load('r10',i)+'\nor %r7, %r10'
    for name,body in snippets.items():
        symbol='gb_jit_'+name;assembly+=f'.globl {symbol}\n.type {symbol},@function\n{symbol}:\n{body}\n.size {symbol},.-{symbol}\n'
    modified=work/'relocatable.s';modified.write_text(assembly,encoding='utf8')
    obj=work/'templates.o';elf=work/'templates.elf';raw=work/'templates.bin';link=work/'templates.ld'
    link.write_text('ENTRY(gb_jit_op_00)\nSECTIONS { . = 0x02000000; .text : { *(.text*) } .rodata : { *(.rodata*) } .data : { *(.data*) } /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) } }\n')
    run([tc/'clang.exe','--target=s1c33-none-elf','-c',modified,'-o',obj]);run([tc/'ld.lld.exe','-T',link,obj,'-o',elf]);run([tc/'llvm-objcopy.exe','-O','binary',elf,raw])
    symbols={}
    for line in subprocess.check_output([str(tc/'llvm-readelf.exe'),'--symbols',str(elf)],text=True).splitlines():
        parts=line.split()
        if len(parts)>=8 and parts[0].rstrip(':').isdigit():symbols[parts[7]]=(int(parts[1],16),int(parts[2]))
    binary=raw.read_bytes();blob=bytearray();descs={};extra={}
    def append(name,strip_ret=False):
        addr,size=symbols[name];data=binary[addr-0x02000000:addr-0x02000000+size]
        if strip_ret:data=data[:-2]
        offset=len(blob);blob.extend(data);return [offset,len(data)]
    cycles_match=re.search(r'static const uint8_t op_cycles\[0x100\] =\s*\{(.*?)\};',cpu,re.S)
    cycles=[int(x) for x in re.findall(r'\b\d+\b',re.sub(r'/\*.*?\*/','',cycles_match[1],flags=re.S))];assert len(cycles)==256
    for op in accepted:descs[op]=append(f'gb_jit_op_{op:02X}',True)+[lengths[op],cycles[op]]
    for name in snippets:extra[name]=append('gb_jit_'+name)
    header='/* Generated by tools/generate_jit_templates.py; no ROM content. */\n'
    header+='typedef struct {uint16_t offset,length;uint8_t bytes,cycles;} GbJitTemplate;\n'
    header+='static const uint8_t gb_jit_bytes[]={\n'+',\n'.join(' '+','.join(f'0x{x:02x}' for x in blob[i:i+24]) for i in range(0,len(blob),24))+'\n};\n'
    header+='static const GbJitTemplate gb_jit_templates[256]={\n'+',\n'.join(' {'+','.join(str(x) for x in descs.get(i,[0,0,0,0]))+'}' for i in range(256))+'\n};\n'
    for name in ['head','context','tail','shift']:
        header+=f'#define GB_JIT_{name.upper()}_OFFSET {extra[name][0]}\n#define GB_JIT_{name.upper()}_LENGTH {extra[name][1]}\n'
    for name,prefix in [('imm','immediate'),('low','low')]:
        header+=f'static const uint16_t gb_jit_{prefix}[256][2]={{\n'+',\n'.join(' {'+','.join(map(str,extra[f'{name}_{i}']))+'}' for i in range(256))+'\n};\n'
    dest=ROOT/'src/generated/jit_templates.h';dest.parent.mkdir(exist_ok=True);dest.write_text(header,encoding='utf8')
    report={'source_sha256':hashlib.sha256(text.encode()).hexdigest(),'supported_opcodes':accepted,'template_bytes':len(blob),'instructions':descs,'snippets':extra}
    (work/'manifest.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf8')
    print('Generated',len(accepted),'pure-register templates;',len(blob),'native bytes')
if __name__=='__main__':main()
